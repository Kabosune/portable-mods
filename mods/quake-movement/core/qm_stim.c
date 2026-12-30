#include "qm_stim.h"

#include <math.h>
#include <string.h>

/* How much weaker a slide's loss of speed per second gets, per unit of extra speed */
#define QM_STIM_SLIDE_SHARE 0.375f
#define QM_STIM_LONG_AGO    1.0e6f
#define QM_STIM_PI          3.14159265f

static float qm_stim_pos(float v) { return isfinite(v) && v > 0.0f ? v : 0.0f; }

void qm_stim_defaults(qm_stim_params_t *p) {
    if (!p) return;
    p->speed_factor = 1.8f;
    p->duration_sec = 3.0f;
    p->speed_extra_sec = 0.5f;
    p->speed_fade_sec = 0.25f;
    p->recharge_sec = 25.0f;
    p->heal_amount = 100.0f;
    p->heal_per_sec = 120.0f;
    p->heal_delay_sec = 2.0f;
}

void qm_stim_init(qm_stim_state_t *st) {
    if (!st) return;
    memset(st, 0, sizeof(*st));
    st->since_damage = QM_STIM_LONG_AGO;
}

void qm_stim_stop(qm_stim_state_t *st) {
    if (!st) return;
    st->effect_left = st->speed_left = 0.0f;
    st->started = st->ended = st->ready = st->denied = 0;
}

void qm_stim_damaged(qm_stim_state_t *st) {
    if (st) st->since_damage = 0.0f;
}

float qm_stim_step(const qm_stim_params_t *p, qm_stim_state_t *st, float dt, int pressed, float missing_health) {
    if (!p || !st) return 0.0f;
    st->started = st->ended = st->ready = st->denied = 0;
    dt = qm_stim_pos(dt);
    const int endless = qm_stim_pos(p->recharge_sec) <= 0.0f;

    const int ran = qm_stim_active(st);
    const float waited = fminf(st->effect_left, dt); /* the recharge starts when the effect ends */
    st->effect_left -= waited;
    st->speed_left = fmaxf(st->speed_left - dt, 0.0f);
    if (st->recharge_left > 0.0f) {
        st->recharge_left = endless ? 0.0f : fmaxf(fminf(st->recharge_left, p->recharge_sec) - (dt - waited), 0.0f);
        st->ready = st->recharge_left <= 0.0f;
    }
    if (pressed && st->recharge_left > 0.0f) {
        st->denied = 1;
    } else if (pressed && qm_stim_pos(p->duration_sec) > 0.0f) {
        st->started = 1;
        st->ready = 0;
        st->effect_left = p->duration_sec;
        st->speed_left = p->duration_sec + qm_stim_pos(p->speed_extra_sec);
        st->recharge_left = endless ? 0.0f : p->recharge_sec;
        st->healed = 0.0f;
    }
    st->ended = ran && !qm_stim_active(st);

    /* The part of this tick with the effect on and the last damage long enough ago */
    const float wait = fmaxf(qm_stim_pos(p->heal_delay_sec) - st->since_damage, 0.0f);
    const float sec = fmaxf(fminf(dt, st->effect_left) - wait, 0.0f);
    const float left = fmaxf(qm_stim_pos(p->heal_amount) - st->healed, 0.0f);
    const float heal = fminf(sec * qm_stim_pos(p->heal_per_sec), fminf(left, qm_stim_pos(missing_health)));
    st->healed += heal;
    st->since_damage = fminf(st->since_damage + dt, QM_STIM_LONG_AGO);
    return heal;
}

int qm_stim_active(const qm_stim_state_t *st) { return st && (st->effect_left > 0.0f || st->speed_left > 0.0f); }

float qm_stim_speed(const qm_stim_params_t *p, const qm_stim_state_t *st) {
    if (!p || !st || !(st->speed_left > 0.0f) || !isfinite(p->speed_factor) || p->speed_factor <= 1.0f) return 1.0f;
    const float fade = qm_stim_pos(p->speed_fade_sec);
    const float left = fade > 0.0f ? fminf(st->speed_left / fade, 1.0f) : 1.0f;
    const float part = left < 1.0f ? 0.5f * (1.0f - cosf(QM_STIM_PI * left)) : 1.0f;
    return 1.0f + (p->speed_factor - 1.0f) * part;
}

float qm_stim_view(const qm_stim_params_t *p, const qm_stim_state_t *st) {
    if (!p || !st || !(st->effect_left > 0.0f) || !(p->duration_sec > 0.0f)) return 0.0f;
    return fminf(st->effect_left / p->duration_sec, 1.0f);
}

float qm_stim_charge(const qm_stim_params_t *p, const qm_stim_state_t *st) {
    if (!p || !st || !(st->recharge_left > 0.0f) || !(p->recharge_sec > 0.0f)) return 1.0f;
    return fmaxf(1.0f - st->recharge_left / p->recharge_sec, 0.0f);
}

void qm_stim_apply(const qm_stim_params_t *p, const qm_stim_state_t *st, qm_params_t *move) {
    const float f = qm_stim_speed(p, st);
    if (!move || f <= 1.0f) return;
    move->max_speed *= f;
    move->sprint_speed *= f;
    move->crouch_speed *= f;
    move->air_wish_cap *= f;
    move->tap_strafe_max_delta *= f;
    move->wall_run_max_speed *= f;
    move->wall_run_back_speed *= f;
    move->wall_run_accel *= f;     /* along the wall */
    move->wall_run_max_climb *= f; /* the climb push stays the same */
    /* The solver multiplies this one by max_speed; the push itself stays the same */
    move->slide_steer_accel /= f;
    if (move->slide_keep_per_sec > 0.0f && move->slide_keep_per_sec < 1.0f) {
        move->slide_keep_per_sec = powf(move->slide_keep_per_sec, fmaxf(1.0f - QM_STIM_SLIDE_SHARE * (f - 1.0f), 0.0f));
    }
}
