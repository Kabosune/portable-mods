// SPDX-License-Identifier: MIT
/*
 * gear_cart.h - Optional: a training drum on a cart that rolls along a set path, notices the player and turns its shield.
 *
 * It never attacks. What it is about to do always shows first: the lantern flares (GC_SIGN), then the drum turns (GC_GUARD),
 * and after a while it gives up (GC_REST). Hits daze it or topple it. Host: draw it, play the events, and hand its target
 * to gear_strike.h. It knows nothing of the player's movement and never changes it.
 *
 * Local frame of practice_town.h: Z-up meters, yaw 0 = +Y, turning left. Pure C11, no allocation.
 */
#ifndef GEAR_CART_H
#define GEAR_CART_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct gc_spec {
    float west, south, east, north, corner; /* The path: a rectangle with round corners. Narrow: up and down one street */
    float start;  /* 0..1 of the way round */
    int   back;   /* 0 = turning left at the corners, 1 = right */
    float speed;  /* m/s */
    float height; /* m from the street to the middle of the drum */
    float size;   /* Radius of the drum, m */
    float plate;  /* Radius of the plate, for a drum of radius 1 */
    float tough;  /* Health at the start. 1 = as a standing dummy; less forgives a slower hit */
    float notice; /* m from which it notices the player, when nothing is in between */
    float sign;   /* s the lantern flares before the drum starts to turn */
    float turn;   /* rad/s the shield turns at most */
    float guard;  /* s it follows the player */
    float rest;   /* s after that in which it notices nobody */
} gc_spec_t;

typedef enum gc_mood {
    GC_ROLL,  /* Calm: the shield looks ahead, the plate back */
    GC_SIGN,  /* It has noticed the player: the lantern flares, nothing turns yet */
    GC_GUARD, /* Turns the shield to the player */
    GC_REST,  /* Has given up for a while: turns back and notices nobody */
    GC_DAZED, /* Was hit: brakes, wobbles, and does not turn */
    GC_DOWN   /* Topples, and stays down */
} gc_mood_t;

typedef enum gc_event {
    GC_EVENT_SIGN   = 1 << 0,
    GC_EVENT_TURN   = 1 << 1,
    GC_EVENT_REST   = 1 << 2,
    GC_EVENT_LANDED = 1 << 3  /* The drum has hit the street */
} gc_event_t;

/* Plain data without pointers. */
typedef struct gc_cart {
    float along;             /* m on its path */
    float speed;
    float pos[3], heading;   /* Of the wagon, on the street */
    float vel[3];
    float yaw, spin;         /* The way the shield looks, and how fast it turns now */
    gc_mood_t mood;
    float time;              /* s in this mood */
    float away;              /* s the player has been far off */
    float fall, fall_speed;  /* rad from upright, once it topples, */
    float fall_way[2];       /* and which way: along the street */
} gc_cart_t;

float gc_path_length(const gc_spec_t* spec);
void  gc_path(const gc_spec_t* spec, float along, float pos[3], float* heading); /* Any along */
void  gc_reset(const gc_spec_t* spec, gc_cart_t* cart);

/* Is the player near enough to be noticed? Only then does it matter whether anything is in between. */
int   gc_in_range(const gc_spec_t* spec, const gc_cart_t* cart, const float player[3]);

/* Moves it on. player: the middle of the body. in_sight: nothing solid in between. Returns gc_event_t bits. */
int   gc_step(const gc_spec_t* spec, gc_cart_t* cart, const float player[3], int in_sight, float dt);

/* A slash met it. weak: the plate, otherwise the shield, which rattles it for a moment. way: the player's velocity. */
void  gc_hit(const gc_spec_t* spec, gc_cart_t* cart, int weak, int down, const float way[3]);

#ifdef __cplusplus
}
#endif

#endif /* GEAR_CART_H */
