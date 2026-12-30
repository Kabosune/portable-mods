/*
 * thrown.h - Pure-C11 grenades in the air: flight, bounce, roll, rest, stick, a fuse and a magnet. Built on projectile.h.
 *
 * The host answers the same question as there, "what lies between these two points?", and adds which way the surface faces
 * and what the thing does there: bounce off, stick, or burst at once. What happens when it goes off stays with the host.
 *
 * "Up" is against prj_desc.accel. Zero OS or third-party dependencies. Compiles cleanly under C11 with strict warnings.
 */
#ifndef PRJ_THROWN_H
#define PRJ_THROWN_H

#include "projectile.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct prj_bounce {
    float shallow, sharp;      /* speed kept when it skims the surface, and when it hits it head on */
    float along_normal;        /* on top of that, for the part away from the surface */
    float randomness;          /* from the third contact on: sideways, up to this share of the speed */
    float extra_up;            /* the same upwards, but rarely much */
    float roll_per_sec;        /* speed left after rolling for a second */
    float roll_speed;          /* slower than this it rolls on anything that faces up */
    float rest_speed;          /* slower than this it stops for good on level ground */
    float skin;                /* kept off the surface: a few thousandths of its own size are enough */
} prj_bounce;

typedef enum prj_touch_action { PRJ_BOUNCES = 0, PRJ_STICKS, PRJ_BURSTS } prj_touch_action;

typedef struct prj_touch {
    float at;                  /* how far along the piece, 0..length */
    float normal[3];           /* of the surface, unit length */
    int   action;              /* prj_touch_action */
    int   id;                  /* the host's own */
} prj_touch;

/* Returns 1 and fills `out` when something is in the way. A surface it moves away from is not in the way */
typedef int (*prj_touch_fn)(void *user, const prj_sweep *sweep, prj_touch *out);

/* Pulls it while it flies. accel 0 = none */
typedef struct prj_magnet { float at[3], range, accel; } prj_magnet;

typedef enum prj_mode { PRJ_GONE = 0, PRJ_FLYING, PRJ_ROLLING, PRJ_RESTING, PRJ_STUCK } prj_mode;

typedef struct prj_thrown {
    prj_state st;
    int       mode;            /* prj_mode */
    float     normal[3];       /* of the surface it rolls on, rests on or sticks to */
    int       contacts;
    float     fuse_sec;        /* left. Below 0 = no fuse */
    float     stick_fuse_sec;  /* 0 or more: sticking sets the fuse to this. Below 0: it leaves the fuse alone */
    float     hit_speed;       /* into the surface, at the last contact */
    float     first_contact_sec; /* st.age_sec at the first contact, below 0 before it. The age goes on while it lies still */
    prj_touch last;            /* the last contact */
    uint32_t  rng;
} prj_thrown;

enum {
    PRJ_TEV_BOUNCE = 1 << 0,
    PRJ_TEV_STUCK  = 1 << 1,
    PRJ_TEV_REST   = 1 << 2,
    PRJ_TEV_BURST  = 1 << 3,   /* touched something that sets it off */
    PRJ_TEV_FUSE   = 1 << 4    /* the fuse ran out */
};

/* As prj_launch(). fuse_sec below 0 = none. The same seed gives the same bounces. Returns 0 when nothing was launched */
int prj_throw(const prj_desc *d, const float origin[3], const float dir[3], const float owner_vel[3], float fuse_sec, uint32_t seed, prj_thrown *t);

/* Returns the events of this step. After BURST or FUSE the mode is PRJ_GONE and st.pos is where it went off. magnet may be NULL */
int prj_thrown_step(const prj_desc *d, const prj_bounce *b, prj_thrown *t, float dt_sec, const prj_magnet *magnet, prj_touch_fn touch, void *user);

/* What it was stuck to or lying on is gone: it falls */
void prj_let_go(prj_thrown *t);

/* A throw is aimed a little higher: lift_deg when level or looking down, less the further up, none straight up.
 * dir and up must be unit vectors. Writes a unit vector */
void prj_lift(const float dir[3], const float up[3], float lift_deg, float out[3]);
/* What a thrower adds: only the level speed towards the aim, never less than 0, along the whole aim direction */
void prj_forward_speed(const float vel[3], const float dir[3], const float up[3], float out[3]);

#ifdef __cplusplus
}
#endif
#endif /* PRJ_THROWN_H */
