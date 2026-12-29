/*
 * look_stick.h - Pure-C11 look stick with Titanfall 2's turn speeds: deadzone, squared curve, a speed per sensitivity
 * level, and the extra speed that builds up at a full push.
 *
 * Separate from aim_assist.h and usable without it. The two belong together, because the extra speed waits while the
 * assist holds a target.
 *
 *   ls_step(&cfg, &st, x, y, dt, aiming, target_held, base, extra);
 *   base  * zoom scale -> through the aim assist -> view
 *   extra * zoom scale -> straight to the view: the slowdown does not touch it
 *
 * The zoom scale is tan(fov / 2) / tan(unzoomed fov / 2) and stays with the host.
 * [0] = yaw, + right. [1] = pitch, + up. Degrees and seconds.
 */
#ifndef LOOK_STICK_H
#define LOOK_STICK_H

#ifdef __cplusplus
extern "C" {
#endif

#define LS_LEVELS 7
#define LS_DEFAULT_LEVEL 2

/* One row of the game's sensitivity tables */
typedef struct ls_speed {
    float yaw, pitch;             /* full push, deg/s */
    float extra_yaw, extra_pitch; /* added while the push stays full, deg/s */
    float extra_delay_sec, extra_ramp_sec;
    float cutoff_deg;             /* for asst_cfg.cutoff_hip_deg / cutoff_aim_deg, which come from the same row */
} ls_speed;

typedef struct ls_cfg {
    int   level;     /* 0..LS_LEVELS-1 */
    float deadzone;  /* 0..0.9 of the push, round */
    float full;      /* a push from here on is a full one */
} ls_cfg;

typedef struct ls_state {
    float full_sec;  /* how long the push has been full */
    int   aiming;
} ls_state;

void ls_defaults(ls_cfg *cfg);
const ls_speed *ls_speed_of(int level, int aiming); /* clamps the level */

/* Turn for this frame. target_held: the assist has a target, which stops the extra speed. dt <= 0 or not finite: no turn. */
void ls_step(const ls_cfg *cfg, ls_state *st, float x, float y, float dt_sec, int aiming, int target_held,
             float base_deg[2], float extra_deg[2]);

#ifdef __cplusplus
}
#endif
#endif /* LOOK_STICK_H */
