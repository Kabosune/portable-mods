/*
 * rope_line.h - One elastic-free line between a fixed point and a moving body.
 *
 * Self-contained part of the rope-swing module: attach, length, reel, catch, pull and release,
 * with all state in rl_line_t. It knows nothing about players, input or anchors, so a body can
 * hang from any number of lines at once (see the solve order below).
 *
 * Units: meters, seconds. Any right-handed frame works; the line has no idea which way is up.
 * Zero OS or third-party dependencies. Compiles cleanly under C11 with strict warnings.
 */

#ifndef ROPE_LINE_H
#define ROPE_LINE_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct rl_params {
    float reel_speed;     /* Fastest the line shortens (m/s), 0 = never reels */
    float reel_accel;     /* How quickly reeling starts and stops (m/s^2) */
    float reel_power;     /* 0..1 share of the spin-up from shortening that is kept (1 = real physics) */
    float take_up_speed;  /* How fast slack is gathered in (m/s) */
    float catch_time;     /* Time constant of the soft catch when the line pulls tight (s) */
    float catch_keep;     /* 0..1 share of the caught energy turned into swing speed */
    float min_length;     /* The line never gets shorter than this (m) */
} rl_params_t;

typedef struct rl_line {
    int   active;
    float pivot[3];       /* Fixed end */
    float length;         /* Current line length (m) */
    float target_length;  /* Reel goal; set it to `length` for a fixed line (m) */
    float rate;           /* Length change (m/s, negative while reeling in) */
    int   taut;           /* 1 when the line carried the body in the last step */
    float pull;           /* Output: how hard the line pulled in the last step (m/s^2 along the line) */
    float step_length;    /* Length at the start of the current step (m) */
    float step_time;
} rl_line_t;

void rl_params_defaults(rl_params_t* out);

/* Attach at the current distance, so there is never a snap. Returns 0 on bad input. */
int  rl_attach(rl_line_t* line, const float pivot[3], const float body[3]);
void rl_release(rl_line_t* line);

/* Ask the line to reel in to `length`. Longer than the current length is ignored. */
void rl_reel_to(rl_line_t* line, float length);

/*
 * One physics step of h seconds, for one or more lines on one body:
 *
 *   for each line: rl_begin(line, params, pos, vel, h)       reel, catch, take up slack
 *   vel += accel * h/2;  next = pos + vel * h                (caller)
 *   repeat (once for one line, 4-8 times for several):
 *       for each line: rl_solve_position(line, pos, next, vel, h)
 *   vel += accel * h/2                                       (caller)
 *   repeat likewise: for each line: rl_solve_velocity(line, next, vel)
 *   for each line: rl_end(line, params, next, vel)
 *
 * This is velocity Verlet with the constraint solved along the line (RATTLE), so a free swing
 * keeps its energy instead of slowly losing or gaining it.
 */
void rl_begin(rl_line_t* line, const rl_params_t* params, const float pos[3], float vel[3], float h);
void rl_solve_position(rl_line_t* line, const float pos[3], float next[3], float vel[3], float h);
void rl_solve_velocity(rl_line_t* line, const float pos[3], float vel[3]);
void rl_end(rl_line_t* line, const rl_params_t* params, const float pos[3], float vel[3]);

#ifdef __cplusplus
}
#endif

#endif /* ROPE_LINE_H */
