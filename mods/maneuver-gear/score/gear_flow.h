// SPDX-License-Identifier: MIT
/*
 * gear_flow.h - Optional: a score for flying well. Moves in a row build a combo, and the combo fades when you slow down.
 *
 * Every move wears out as it is repeated and recovers while others are done. How fresh it is decides everything at once: its
 * points, how much the combo grows, and how much time comes back. So one move over and over is soon worth next to nothing and
 * cannot keep a combo alive, while a mix at speed does.
 *
 * It reads mg_state_t and gm_state_t after their step and never changes them. Pure C11, no allocation, no globals.
 */
#ifndef GEAR_FLOW_H
#define GEAR_FLOW_H

#include "gear_moves.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum gf_move {
    GF_HOOK,    /* A cable that held for a moment. Two at once are one */
    GF_RELEASE, /* Let go of the last one in the air, with speed */
    GF_TAP,     /* Tap boost */
    GF_RUSH,    /* Rush jump */
    GF_KICK,    /* Wall kick */
    GF_EDGE,    /* Edge launch */
    GF_TOW,     /* Half a second behind a vehicle */
    GF_SLASH,   /* A hit on the weak spot of a training machine */
    GF_MOVES
} gf_move_t;

typedef enum gf_event {
    GF_EVENT_MOVE  = 1 << 0, /* move, points */
    GF_EVENT_LEVEL = 1 << 1, /* The combo reached GF_LEVEL_STEP, twice that ... or GF_COMBO_MAX, higher than before in this run */
    GF_EVENT_BEST  = 1 << 2, /* Passed an earlier best. Once a run */
    GF_EVENT_END   = 1 << 3  /* The combo is gone; last_score is what the run was worth */
} gf_event_t;

#define GF_TIME       6.0f /* s: the most time there can be on the combo */
#define GF_COMBO_MAX  10
#define GF_LEVEL_STEP 3
#define GF_SCORE_MAX  999999999

/* Plain data without pointers. */
typedef struct gf_state {
    uint32_t  events;     /* gf_event_t bits of this gf_step */
    int       score;      /* Of the run so far. 0 = none */
    int       best;       /* The host's, saved wherever it likes. Set it before a step; it goes up with the score */
    int       last_score; /* Of the run before */
    float     combo;      /* 0 = no run, or 1 to GF_COMBO_MAX. Points are times the whole number, gf_combo() */
    float     left;       /* s of time on the combo at full speed. At 0 the combo falls step by step, until a fresh move */
    float     drain;      /* How many times as fast it runs out right now: 1 in full flight, more when slow */
    gf_move_t move;       /* The newest one, */
    int       points;     /* what it brought, */
    float     fresh;      /* 0..1: how fresh it was, */
    float     age;        /* and s since then */

    /* Internal */
    float wear[GF_MOVES]; /* Each whole step halves the worth */
    float since_hook, towed;
    int   counted[2];     /* This cable has been scored */
    int   level, passed;
} gf_state_t;

void gf_reset(gf_state_t* state);  /* A new run. Keeps best and last_score */
void gf_cut(gf_state_t* state);    /* The player was put somewhere else: the run goes on, the cables are forgotten */

/*
 * After every gm_step (or mg_step, with moves = NULL), with the same dt. hits: slashes that hit a weak spot in this step.
 * Give a new run (gf_reset) to a new preset and to changed flight settings, and keep a best of its own for each preset and
 * for automatic hooks.
 */
void gf_step(const mg_params_t* gear, gf_state_t* state, const mg_state_t* now, const gm_state_t* moves, int hits, float dt);

int         gf_combo(const gf_state_t* state); /* The whole number points are multiplied with. 0 = no run */
const char* gf_move_name(gf_move_t move);

#ifdef __cplusplus
}
#endif

#endif /* GEAR_FLOW_H */
