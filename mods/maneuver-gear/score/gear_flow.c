// SPDX-License-Identifier: MIT
#include "gear_flow.h"

#include <math.h>
#include <string.h>

#define GF_GROW     0.5f  /* Combo steps for a fresh move */
#define GF_RECOVER  0.4f  /* Wear a fresh move takes off each of the others */
#define GF_REST     15.0f /* s in which one step of wear goes by itself */
#define GF_WEAR_MAX 5.0f
#define GF_HOLD     0.25f /* s a cable has to hold, so that a tap is only a tap */
#define GF_TOWED    0.5f  /* s behind a vehicle */
#define GF_SLOW     0.20f /* Share of the preset's top speed under which nothing counts and time runs fastest, */
#define GF_FAST     0.45f /* and from which it runs at its usual pace */
#define GF_SLOW_MOST 12.0f /* m/s: that limit in the fastest presets */
#define GF_DRAIN    2.5f  /* Times as fast when slow */
#define GF_FALL     0.8f  /* Combo steps lost per second once the time is out, times the drain */

static const struct { const char* name; float points; } k_moves[GF_MOVES] = {
    {"Hook", 50.0f},      {"Release", 75.0f},      {"Tap boost", 75.0f}, {"Rush jump", 100.0f},
    {"Wall kick", 125.0f}, {"Edge launch", 150.0f}, {"Tow", 150.0f},      {"Slash", 200.0f}
};

static float gf_clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

const char* gf_move_name(gf_move_t m) { return m >= 0 && m < GF_MOVES ? k_moves[m].name : "?"; }
int         gf_combo(const gf_state_t* s) { return (int)s->combo; }

void gf_cut(gf_state_t* s) {
    s->events = 0;
    s->since_hook = 9.0f;
    s->towed = 0.0f;
    s->counted[0] = s->counted[1] = 0;
}

void gf_reset(gf_state_t* s) {
    const int best = s->best, last = s->last_score;
    memset(s, 0, sizeof *s);
    s->best = best;
    s->last_score = last;
    s->drain = 1.0f;
    s->age = 99.0f;
    gf_cut(s);
}

static void gf_award(gf_state_t* s, gf_move_t m, float pace) {
    const float fresh = exp2f(-s->wear[m]);
    int i, level;
    s->combo = s->combo > 0.0f ? fminf((float)GF_COMBO_MAX, s->combo + GF_GROW * fresh) : 1.0f;
    s->left += (GF_TIME - s->left) * fresh;
    level = gf_combo(s);
    s->move = m;
    s->fresh = fresh;
    s->age = 0.0f;
    s->points = (int)lroundf(k_moves[m].points * gf_clamp(pace, 0.5f, 1.5f) * fresh * (float)level);
    s->score = s->score > GF_SCORE_MAX - s->points ? GF_SCORE_MAX : s->score + s->points;
    s->events |= GF_EVENT_MOVE;
    for (i = 0; i < GF_MOVES; ++i) s->wear[i] = i == (int)m ? fminf(GF_WEAR_MAX, s->wear[i] + 1.0f) : fmaxf(0.0f, s->wear[i] - GF_RECOVER * fresh);
    if (level > s->level) {
        if (level / GF_LEVEL_STEP > s->level / GF_LEVEL_STEP || level == GF_COMBO_MAX) s->events |= GF_EVENT_LEVEL;
        s->level = level;
    }
    if (s->score > s->best) {
        if (s->best > 0 && !s->passed) s->events |= GF_EVENT_BEST;
        s->passed = 1; /* Also the very first best, which is no news */
        s->best = s->score;
    }
}

/* Time runs out, then the combo falls. Exact for any dt */
static void gf_fade(gf_state_t* s, float dt) {
    float t = dt * s->drain;
    int i;
    s->age = fminf(99.0f, s->age + dt);
    s->since_hook = fminf(9.0f, s->since_hook + dt);
    for (i = 0; i < GF_MOVES; ++i) s->wear[i] = fmaxf(0.0f, s->wear[i] - dt / GF_REST);
    if (s->combo <= 0.0f) return;
    if (t <= s->left) {
        s->left -= t;
        return;
    }
    t -= s->left;
    s->left = 0.0f;
    s->combo -= GF_FALL * t;
    if (s->combo < 1.0f) {
        const float age = s->age;
        const gf_move_t move = s->move;
        s->last_score = s->score;
        gf_reset(s);
        s->age = age;
        s->move = move;
        s->events = GF_EVENT_END;
    }
}

void gf_step(const mg_params_t* gear, gf_state_t* s, const mg_state_t* now, const gm_state_t* moves, int hits, float dt) {
    const uint32_t extra = moves ? moves->events : 0u;
    float speed, slow, pace;
    int i, let_go = 0, fast, special;
    if (!gear || !s || !now) return;
    s->events = 0;
    if (!(dt > 0.0f) || !isfinite(dt)) return;
    speed = sqrtf(now->vel[0] * now->vel[0] + now->vel[1] * now->vel[1] + now->vel[2] * now->vel[2]);
    if (!isfinite(speed)) speed = 0.0f;
    pace = speed / fmaxf(gear->top_speed, 1.0f);
    slow = fminf(GF_SLOW * gear->top_speed, GF_SLOW_MOST);
    fast = speed >= slow;
    s->drain = moves && moves->towed_by ? 1.0f : GF_DRAIN + (1.0f - GF_DRAIN) * gf_clamp((speed - slow) / fmaxf(GF_FAST * gear->top_speed - slow, 0.1f), 0.0f, 1.0f);
    gf_fade(s, dt);

    for (i = 0; i < 2; ++i) {
        const mg_hook_t* h = &now->hook[i];
        if (h->phase == MG_HOOK_ATTACHED) {
            if ((h->events & MG_HOOK_CAUGHT) != 0) s->counted[i] = 0;
            if (s->counted[i] || h->time < GF_HOLD || !fast || (moves && moves->towed_by)) continue;
            s->counted[i] = 1;
            if (s->since_hook > GF_HOLD) gf_award(s, GF_HOOK, pace);
            s->since_hook = 0.0f;
            continue;
        }
        if ((h->events & MG_HOOK_RELEASED) && s->counted[i] && (h->release == MG_RELEASE_BUTTON || h->release == MG_RELEASE_PASSED)) let_go = 1;
        s->counted[i] = 0;
    }
    special = (now->events & MG_EVENT_WALL_KICK) || (extra & (GM_EVENT_TAP_BOOST | GM_EVENT_EDGE | GM_EVENT_TOW_OUT));
    if (let_go && fast && !special && !now->on_ground && now->hook[0].phase != MG_HOOK_ATTACHED && now->hook[1].phase != MG_HOOK_ATTACHED) gf_award(s, GF_RELEASE, pace);
    if (moves && moves->towed_by) {
        const float was = s->towed;
        s->towed += dt;
        if (was < GF_TOWED && s->towed >= GF_TOWED) gf_award(s, GF_TOW, pace);
    } else {
        s->towed = 0.0f;
    }
    if (!fast) return;
    if (extra & GM_EVENT_TAP_BOOST) gf_award(s, GF_TAP, pace);
    if (extra & GM_EVENT_RUSH_JUMP) gf_award(s, GF_RUSH, pace);
    if (now->events & MG_EVENT_WALL_KICK) gf_award(s, GF_KICK, pace);
    if (extra & GM_EVENT_EDGE) gf_award(s, GF_EDGE, pace);
    if (hits > 0) gf_award(s, GF_SLASH, pace); /* Two plates with one blow are one move */
}
