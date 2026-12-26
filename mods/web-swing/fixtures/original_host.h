// SPDX-License-Identifier: GPL-3.0-only
/*
 * original_host.h - Test only. Runs the unmodified swing core of Web Shooters 0.1.1 behind a stub host.
 *
 * The world belongs to the test and is Z-up (web_swing.h's public frame). original_host.c turns that into the
 * original's Y-up on its own, without web_swing's conversion, so a mistake in either one shows up as a difference.
 */
#ifndef ORIGINAL_HOST_H
#define ORIGINAL_HOST_H

#include "../core/web_swing.h"

/* One world shared by both cores; `player` 0 = the original, 1 = the new core. */
int world_ray(int player, const float from[3], const float to[3], int kind, ws_raycast_hit_t* hit);
int world_actor_to_world(uint64_t actor, const float in[3], float out[3]);
int world_actor_to_local(uint64_t actor, const float in[3], float out[3]);

/* Facts of the original that its WebOut does not carry. */
typedef struct original_extra {
    float    center[3], rope_m, deg, ground_m;
    int      calm, tow, gone;
    uint64_t actor;
    double   now;
    /* what its animation, web and sound parts get */
    int         clip, clip_loop;     /* -1 = none */
    const char* clip_name;
    float       clip_phase, clip_time, clip_blend;
    int         loose_on, loose_hand;
    float       loose_from[3], loose_to[3], loose_normal[3], loose_age;
    float       loops[6];            /* vertical, horizontal, rope, speed, lowest, skid */
    char     release[32], back[32]; /* the words of its last log lines about it */
} original_extra_t;

int  original_clip_count(void);
void original_reset(void);
void original_step(const ws_params_t* tune, const ws_input_t* in, ws_output_t* out, original_extra_t* extra);

#endif /* ORIGINAL_HOST_H */
