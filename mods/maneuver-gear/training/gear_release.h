// SPDX-License-Identifier: MIT
/*
 * gear_release.h - Optional: tells when a cable was let go at the best moment of its swing or pull.
 *
 * The best moment is where the cable stops helping. How far you will have flown when you have come down again only
 * depends on where you are and on your velocity. In free flight that sum stands still; while a cable pulls it goes up as
 * long as the pull points ahead or up enough, and down once the hook is too far behind you. Letting go where it turns
 * carries you further than a bit earlier or later.
 *
 * Reads mg_state_t and never changes it. Pure C11, no allocation.
 */
#ifndef GEAR_RELEASE_H
#define GEAR_RELEASE_H

#include "maneuver_gear.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct gt_params {
    float window; /* s before and after the best moment that count */
    float held;   /* s on cables, */
    float way;    /* m flown on them */
    float speed;  /* and share of the preset's top speed that a release needs to be judged */
    float turn;   /* 1/s: how sharply help has to turn into harm. Slower, and the moment to let go makes no difference */
    float below;  /* m under the lowest point of the swing: how far down the flight after it is looked at */
} gt_params_t;

void gt_params_default(gt_params_t* out);

/* Plain data without pointers. */
typedef struct gt_state {
    int   on_cable;
    float time, way, lowest; /* s, m, height since the first cable of this swing caught */
    float help, rate;        /* -1..1: how much the pull adds to how far you will get; how fast that changes, 1/s */
    float since, sharp;      /* s since it turned from help to harm, < 0: not yet; how fast it did */
    int   ahead;             /* It has clearly helped since the last time it turned */
    float off;               /* The last release: s after the best moment, < 0: before it */
    int   judged;            /* It was a real one: long and fast enough, by the button */
} gt_state_t;

void gt_reset(gt_state_t* s); /* After a teleport too */

/* After every mg_step. Returns 1 in the step in which the last cable was let go at a good moment. */
int  gt_step(const gt_params_t* p, const mg_params_t* gear, gt_state_t* s, const mg_state_t* now, int automatic, float dt);

#ifdef __cplusplus
}
#endif

#endif /* GEAR_RELEASE_H */
