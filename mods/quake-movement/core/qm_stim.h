/*
 * qm_stim.h - Stim, a pilot skill: faster movement and healing for a few seconds, then a recharge.
 *
 *   qm_stim_params_t sp;  qm_stim_defaults(&sp);
 *   qm_stim_state_t  st;  qm_stim_init(&st);
 *   each tick:
 *     float heal = qm_stim_step(&sp, &st, dt, pressed, missing);  health for the host to add; missing = full minus now
 *     qm_params_t moved = params;                           a copy for this tick only
 *     qm_stim_apply(&sp, &st, &moved);
 *     qm_step(&moved, ...);
 *
 * qm_physics.h knows nothing about it. A host that never calls this file, or whose Stim is not running, moves exactly as before:
 * qm_stim_apply then leaves every bit of the copy alone. Sources for the numbers: ../TITANFALL_INTEGRATION.md.
 */
#ifndef QM_STIM_H
#define QM_STIM_H

#include "qm_physics.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct qm_stim_params {
    float speed_factor;    /* speed limits times this while it runs, 1 = no faster */
    float duration_sec;    /* healing and view effect */
    float speed_extra_sec; /* the speed lasts this much longer, fade included */
    float speed_fade_sec;  /* the extra speed eases out over the last part of that, along half a cosine */
    float recharge_sec;    /* starts when duration_sec is over, 0 = endless uses */
    float heal_amount;     /* most health one use gives back, 0 = no healing */
    float heal_per_sec;
    float heal_delay_sec;  /* no healing until this long after the last damage */
} qm_stim_params_t;

typedef struct qm_stim_state {
    float effect_left;     /* s */
    float speed_left;      /* s */
    float recharge_left;   /* s, 0 = ready */
    float since_damage;    /* s */
    float healed;          /* health given back by this use */
    /* Events of the last step */
    int   started;
    int   ended;           /* the speed is gone */
    int   ready;           /* the recharge has finished */
    int   denied;          /* pressed while recharging */
} qm_stim_state_t;

void  qm_stim_defaults(qm_stim_params_t *p);           /* the game's multiplayer values */
void  qm_stim_init(qm_stim_state_t *st);               /* ready to use, nothing running: spawn, reset, teleport */
void  qm_stim_stop(qm_stim_state_t *st);               /* ends it now, the recharge goes on: death, another skill */
void  qm_stim_damaged(qm_stim_state_t *st);            /* the player was hurt */
/* missing_health: what the player lacks right now, 0 without a health system. Never returns more than that. */
float qm_stim_step(const qm_stim_params_t *p, qm_stim_state_t *st, float dt, int pressed, float missing_health);

int   qm_stim_active(const qm_stim_state_t *st);       /* faster, healing or both */
float qm_stim_speed(const qm_stim_params_t *p, const qm_stim_state_t *st);  /* factor on the speed limits now, 1 = none */
float qm_stim_view(const qm_stim_params_t *p, const qm_stim_state_t *st);   /* 1 at the start, falls evenly to 0 */
float qm_stim_charge(const qm_stim_params_t *p, const qm_stim_state_t *st); /* 0 just used .. 1 ready */
void  qm_stim_apply(const qm_stim_params_t *p, const qm_stim_state_t *st, qm_params_t *move);

#ifdef __cplusplus
}
#endif
#endif /* QM_STIM_H */
