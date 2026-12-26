// SPDX-License-Identifier: MIT
/*
 * gear_walker.h - Optional: a tall three-legged training machine that stomps up and down a street, notices the player and
 * turns its shield. The big sibling of gear_cart.h.
 *
 * It never attacks. Signs come first, as with the carts: the lantern flares and swings to the side it will turn to while the
 * feet are planted (GW_SIGN), then it turns by stepping round (GW_GUARD), and after a while it gives up (GW_REST). The plate
 * is on the back of its body. A slash at a knee, or the first one at the plate, brings it to its knees and the plate down with
 * it (GW_KNEEL); the plate once more after that, and it buckles (GW_DOWN).
 *
 * Feet stand still on the ground; only one is in the air at a time. Host: draw body, hips, knees and feet, play the events,
 * keep the player off with gw_lead_round and gw_overlap, and let gear_strike.h find the hits.
 *
 * Local frame of practice_town.h: Z-up meters, yaw 0 = +Y, turning left. The street is at 0. Pure C11, no allocation.
 */
#ifndef GEAR_WALKER_H
#define GEAR_WALKER_H

#ifdef __cplusplus
extern "C" {
#endif

enum { GW_LEGS = 3 };

typedef struct gw_spec {
    float from[2], to[2]; /* It walks from one to the other and back */
    float start;  /* 0..1 of that way */
    float speed;  /* m/s */
    float height; /* m from the street to the middle of the body when it stands */
    float size;   /* Radius of the body, m */
    float plate;  /* Radius of the plate, for a body of radius 1 */
    float tough;  /* Health at the start. 1 takes a fast hit; less forgives a slower one */
    float notice; /* m from which it notices the player, when nothing is in between */
    float sign;   /* s the lantern flares, and nothing turns */
    float turn;   /* rad/s it turns at most */
    float guard;  /* s it follows the player */
    float rest;   /* s after that in which it notices nobody */
    float kneel;  /* s on its knees */
    float step;   /* s one step takes */
} gw_spec_t;

typedef enum gw_mood { /* The first five as gc_mood_t */
    GW_WALK,  /* Calm: the shield looks along its way, the plate back */
    GW_SIGN,  /* Has noticed the player: stops and plants its feet. The lantern flares and shows the side */
    GW_GUARD, /* Turns the shield to the player */
    GW_REST,  /* Has given up for a while */
    GW_DAZED, /* A blow on the shield: sways, and does not turn */
    GW_KNEEL, /* On its knees, the plate low and looking up a little. Does not turn */
    GW_DOWN   /* Buckles, and stays down */
} gw_mood_t;

typedef enum gw_event {
    GW_EVENT_SIGN   = 1 << 0,
    GW_EVENT_TURN   = 1 << 1,
    GW_EVENT_REST   = 1 << 2,
    GW_EVENT_LANDED = 1 << 3, /* The body has hit the street */
    GW_EVENT_KNELT  = 1 << 4, /* Its knees took the weight */
    GW_EVENT_RISE   = 1 << 5, /* Gets up again */
    GW_EVENT_STEP   = 1 << 6  /* A foot came down; shift by its number for which: GW_EVENT_STEP << leg */
} gw_event_t;
#define GW_EVENT_STEPS (7 * GW_EVENT_STEP)

typedef enum gw_spot { GW_SHIELD, GW_KNEE, GW_PLATE } gw_spot_t;

/* Plain data without pointers. */
typedef struct gw_walker {
    float along, speed;      /* m from `from`; m/s, less than 0 on the way back */
    int   way;               /* 1 = toward `to`, -1 = back */
    float yaw, spin;         /* The way the shield looks, and how fast it turns now */
    int   side;              /* The side it turns to, or is about to: 1 = left, -1 = right, 0 = none */
    gw_mood_t mood;
    float time, away;        /* s in this mood; s the player has been far off */
    float health;            /* 0 = down */
    int   cracked;           /* The plate was hit */
    int   sinks;             /* On the way down to its knees: it cannot fall before it has got there */
    float low, sink;         /* m the body is lower than when it stands, and how fast that grows */
    float sway[2];           /* m the weight is shifted off the lifted foot */
    int   lifted, stepped;   /* The foot in the air, -1 = none; the last one that was */
    float lift_time, settle; /* s it has been; s until the next may go */
    float lift_from[2], lift_to[2];
    /* Where everything is, and how fast it moves */
    float body[3], vel[3];
    float tilt;              /* rad the body bows forward */
    float hip[GW_LEGS][3], knee[GW_LEGS][3], foot[GW_LEGS][3];
    float hip_vel[GW_LEGS][3], knee_vel[GW_LEGS][3], foot_vel[GW_LEGS][3];
} gw_walker_t;

void  gw_reset(const gw_spec_t* spec, gw_walker_t* walker);

/* Is the player near enough to be noticed? Only then does it matter whether anything is in between. */
int   gw_in_range(const gw_spec_t* spec, const gw_walker_t* walker, const float player[3]);

/* Moves it on. player: the middle of the body. in_sight: nothing solid in between. Returns gw_event_t bits. */
int   gw_step(const gw_spec_t* spec, gw_walker_t* walker, const float player[3], int in_sight, float dt);

/* A slash met it. damage: 0..1, of gs_damage. Returns 1 if that brought it down. */
int   gw_hit(const gw_spec_t* spec, gw_walker_t* walker, gw_spot_t spot, float damage);

/* The middle of the plate, and the way it looks */
void  gw_plate(const gw_spec_t* spec, const gw_walker_t* walker, float at[3], float out[3]);

/*
 * Nobody crashes into it: whoever flies at the body or a leg is led round, and a bump becomes a slide. Never adds speed.
 * player: the middle of the body. Returns 1 when it did something. One that is down is no obstacle.
 */
int   gw_lead_round(const gw_spec_t* spec, const gw_walker_t* walker, const float player[3], float vel[3], float dt);

/* Metres to move the player out of it, 0 when outside. dir: which way. Never down into the street. */
float gw_overlap(const gw_spec_t* spec, const gw_walker_t* walker, const float player[3], float dir[3]);

/* Sizes that a host needs to draw it, for a body of radius 1 */
#define GW_HALF  1.15f /* Half the height of the body */
#define GW_STAND 1.50f /* From the middle to a foot at rest */
#define GW_LEG   0.13f /* Radius of a leg, */
#define GW_FOOT  0.24f /* and of a foot */

#ifdef __cplusplus
}
#endif

#endif /* GEAR_WALKER_H */
