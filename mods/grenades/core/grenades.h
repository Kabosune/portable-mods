/*
 * grenades.h - Pure-C11 grenades of a fast movement shooter: the throwing hand with its pin, cooking and recharge, and six
 * grenades from the throw to their last effect. Flight, bounces, blasts and pulls come from mods/projectiles.
 *
 * The host keeps the world, the targets, the models and the sound. Every frame it steps the hand and each grenade; the
 * reports say what happens: a blast here, a pull there, a shock. Pull and slow-down are only reported, the host applies them.
 *
 * Units: the data stays in the units it was tuned in, and every field name says which: _u = game units (1 unit = 1 inch),
 * _sec, _deg. Everything passed in or out is meters, seconds and unit vectors. Up is +z.
 *
 * Zero OS or third-party dependencies. Compiles cleanly under C11 with strict warnings.
 */
#ifndef GRENADES_H
#define GRENADES_H

#include "blast.h"
#include "thrown.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GN_METERS_PER_UNIT 0.0254f

typedef enum gn_kind { GN_FRAG = 0, GN_ARC, GN_FIRESTAR, GN_GRAVITY_STAR, GN_SMOKE, GN_SATCHEL, GN_COUNT } gn_kind;

/* What it does once it goes off */
typedef enum gn_effect {
    GN_BLAST = 0,   /* one explosion */
    GN_FIRE,        /* burns from the first contact on */
    GN_CLOUD,       /* smoke at the first contact, which hurts a little later */
    GN_PULL         /* draws people in from the first contact on, then explodes */
} gn_effect;

typedef struct gn_type {
    const char *key, *name;
    gn_effect   effect;

    /* In the hand */
    float pull_sec, toss_sec;            /* until the pin is out, and from letting go to leaving the hand */
    float max_cook_sec;                  /* holding longer throws it anyway. 0 = hold as long as you like */
    int   cooks;                         /* 1 = the fuse runs while it is held */
    int   carried;
    float recharge_sec;                  /* for one more */

    /* In the air */
    float speed_u, lift_deg, fall_u;
    float inherit_forward;               /* share of the thrower's level speed towards the aim */
    float size_u;                        /* of the ball the world sees, full width */
    float bounce_shallow, bounce_sharp, bounce_along, bounce_random, roll_per_sec;
    int   sticks, sticks_to_people;

    /* When it goes off */
    float fuse_sec;                      /* from the pin. 0 = none */
    float contact_fuse_sec;              /* from the first contact. Below 0 = none */
    int   by_hand;                       /* waits for gn_set_off() */
    float chain_sec;                     /* between two that are set off together */
    float health;                        /* 0 = cannot be shot */

    /* What a direct hit does */
    float hit_damage, hit_damage_armour, hit_force;
    /* The blast, or one tick of fire or smoke */
    float blast_damage, blast_damage_armour, blast_inner_u, blast_outer_u, blast_force;

    /* Fire and smoke, counted from the first contact */
    float area_first_sec, area_tick_sec, area_end_sec;
    float first_scale, first_scale_armour; /* the first tick is stronger */
    float sight_sec, sight_u;            /* how long and how far the smoke blocks sight */

    /* Pull: a gentle one at first, then it rises off the surface and pulls hard */
    float rise_at_sec, rise_u, rise_sec, pull_end_sec, blast_at_sec;
    prj_pull gentle, strong;             /* lengths and speeds in units */

    /* Shock: from the edge of the radius to half of it, and all of it from there in */
    float shock_sec[2], shock_fade_sec[2], shock_screen[2];
    float shock_turn, shock_walk;        /* share of turning and walking speed that is lost */
} gn_type;

const gn_type *gn_get(int kind);         /* clamps a bad kind to the first */
int gn_from_key(const char *key);        /* -1 when unknown */

/* ---- The hand ---- */
typedef enum gn_phase { GN_READY = 0, GN_PIN, GN_HELD, GN_TOSS } gn_phase;
typedef struct gn_hand {
    int   kind, phase;
    float clock_sec;                     /* in this phase */
    float pin_sec;                       /* since the pin was pulled */
    float have[GN_COUNT];                /* 1.4 = one, and 40% of the next */
} gn_hand;

typedef struct gn_hand_input {
    float dt_sec;
    int   held, pressed;                 /* the throw button; pressed = went down this frame */
    int   unlimited;                     /* a throw takes nothing away and all are there again; pin, cooking and throw time stay */
    int   stop;                          /* put it back: another weapon, a menu, death. Nothing is used up */
} gn_hand_input;

enum { GN_HEV_PIN = 1 << 0, GN_HEV_THROW = 1 << 1, GN_HEV_NONE_LEFT = 1 << 2, GN_HEV_FORCED = 1 << 3 };
typedef struct gn_hand_output {
    int   events;
    float left_in_frame_sec;             /* with GN_HEV_THROW: how much of the frame it flies already */
    float fuse_left_sec;                 /* with GN_HEV_THROW: for gn_throw() */
    float cook_frac;                     /* 0..1 of the fuse gone, 0 for grenades that do not cook */
} gn_hand_output;

/* types: GN_COUNT of them, e.g. changed copies. NULL = the module's own */
void gn_hand_init(gn_hand *h, const gn_type *types);
void gn_hand_step(gn_hand *h, const gn_type *types, const gn_hand_input *in, gn_hand_output *out);
int  gn_hand_count(const gn_hand *h, int kind);

/* ---- In the world ---- */
/* The host's answer to a sweep goes into prj_touch.action: what was met */
enum { GN_ON_WORLD = 0, GN_ON_PERSON, GN_ON_ARMOUR };

typedef struct gn_live {
    int        kind;
    prj_thrown t;                        /* t.st.pos is where it is. The host may move a stuck one along with its target */
    int        ticks;                    /* of fire or smoke so far */
    int        gone_off;                 /* the blast of a pull, or any other */
    float      set_off_sec;              /* below 0 = not asked for yet */
    float      health;
    float      rise_m;                   /* how far it may rise, once known */
    int        attached;                 /* prj_touch.id of the target it sticks to, or -1 */
    int        on;                       /* GN_ON_... of the last contact */
    float      base[3];                  /* where a risen one stuck */
} gn_live;

enum {
    GN_EV_CONTACT = 1 << 0,              /* touched something: gn_live.t.last, .on */
    GN_EV_STUCK   = 1 << 1,
    GN_EV_BLAST   = 1 << 2,              /* deal `blast` once at `at` */
    GN_EV_START   = 1 << 3,              /* fire, smoke or pull begins */
    GN_EV_TICK    = 1 << 4,              /* deal `blast` `ticks` times at `at`; the first tick of all has its own strength */
    GN_EV_RISE    = 1 << 5,
    GN_EV_SHOCK   = 1 << 6,              /* with GN_EV_BLAST: people in range are shocked, see gn_shock_at() */
    GN_EV_GONE    = 1 << 7               /* it is over: remove it */
};
typedef struct gn_report {
    int       events;
    float     at[3];
    prj_blast blast;                     /* meters; force gives a change of velocity in m/s for prj_push() */
    int       ticks;
    float     first_scale, first_scale_armour; /* times the damage of the first of these ticks. 1 = like the others */
    int       pulling;
    prj_pull  pull;                      /* meters, centred on pull_at. Apply it to everyone near with prj_pull_step() */
    float     pull_at[3];
    int       smoking;                   /* the cloud blocks sight */
    float     smoke_m;
} gn_report;

/* Returns 0 when nothing was thrown */
int gn_throw(const gn_type *g, int kind, const float hand[3], const float aim[3], const float vel[3], float fuse_left_sec, uint32_t seed, gn_live *l);
int gn_step(const gn_type *g, gn_live *l, float dt_sec, prj_touch_fn touch, void *user, gn_report *out);
/* All that wait for the hand go off one after the other, the oldest first, each once it has landed. Returns how many */
int gn_set_off(const gn_type *types, gn_live *const *lives, int count);
/* Shot at. Returns 1 when that destroyed it: it goes off no more */
int gn_damage(gn_live *l, float damage);
/* Seconds since the first contact, below 0 before it */
float gn_contact_age(const gn_live *l);

typedef struct gn_shock {
    float sec, fade_sec;                 /* the last fade_sec of it get weaker */
    float screen;                        /* 0..1 how strong to draw it */
    float turn, walk;                    /* share of turning and walking speed that is lost at full strength */
} gn_shock;
int   gn_shock_at(const gn_type *g, float distance_m, gn_shock *out);
float gn_shock_strength(const gn_shock *s, float age_sec); /* 0..1 */

#ifdef __cplusplus
}
#endif
#endif /* GRENADES_H */
