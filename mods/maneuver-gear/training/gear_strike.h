// SPDX-License-Identifier: MIT
/*
 * gear_strike.h - Optional: hitting things while flying past them.
 *
 * Give it the way flown and a list of targets; it tells what a slash met and how hard. The whole way between two calls is
 * tested, so nothing is missed at any speed or frame rate. It knows nothing of the movement and never changes it.
 *
 * Same frame and units as maneuver_gear.h. Pure C11, no allocation. Targets may move: positions are for the time of the
 * call, and the way is taken relative to them.
 */
#ifndef GEAR_STRIKE_H
#define GEAR_STRIKE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { GS_MAX_TARGETS = 32, GS_PAST = 40 };

typedef struct gs_params {
    float window;      /* s a press keeps cutting */
    float grace;       /* s before the press that still count: a little late is on time */
    float wait;        /* s from one press to the next. A press shortly before the end is remembered */
    float reach;       /* m from the body to what is hit */
    float reach_speed; /* m more for every m/s, */
    float reach_most;  /* and no more than this much more */
    float full_speed;  /* m/s that bring a fresh target down at once */
} gs_params_t;

void gs_params_default(gs_params_t* out);

typedef struct gs_target {
    float a[3], b[3], radius;       /* The body: a rounded cylinder around the line from a to b */
    float weak[3], weak_radius;     /* The weak spot: a disc, */
    float out[3];                   /* and the way it looks, length 1. It is only met from that side */
    float vel[3];                   /* m/s, for one that moves */
    float health;                   /* 1 = fresh, 0 = down: no longer met */
} gs_target_t;

typedef enum gs_kind { GS_BOUNCE, GS_WEAK } gs_kind_t;

typedef struct gs_hit {
    int       target;
    gs_kind_t kind;
    float     speed;  /* m/s relative to the target */
    float     damage; /* 0 for a bounce */
    int       down;   /* This one finished it */
    float     at[3];  /* Where it was met */
} gs_hit_t;

/* Plain data without pointers. */
typedef struct gs_state {
    float    active;   /* s the cut still goes on; > 0: show it */
    float    wait;     /* s until the next */
    int      count;    /* Slashes begun */
    int      began;    /* One began in this step */
    /* Internal */
    float    queued;
    uint32_t done, bounced;                    /* Targets this slash is through with */
    float    nearest[GS_MAX_TARGETS];
    float    past[GS_PAST][3], past_time[GS_PAST]; /* The way flown just before */
    int      past_count, ready;
    float    last[3];
} gs_state_t;

void  gs_reset(gs_state_t* s); /* After a teleport too */

/* 0..1 of a fresh target's health. Rises with speed and reaches 1 at full_speed. */
float gs_damage(const gs_params_t* p, float speed);

/*
 * Once per movement step: pos is the middle of the body after it, vel its speed. pressed: the button went down since the last
 * call. Takes the damage off the targets' health and returns how many hits it wrote. dt that is not a positive number does nothing.
 */
int   gs_step(const gs_params_t* p, gs_state_t* s, int pressed, const float pos[3], const float vel[3], gs_target_t* targets, int n, float dt, gs_hit_t* out, int max_hits);

#ifdef __cplusplus
}
#endif

#endif /* GEAR_STRIKE_H */
