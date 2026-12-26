// SPDX-License-Identifier: MIT
#include "gear_release.h"

#include <math.h>
#include <string.h>

void gt_params_default(gt_params_t* out) {
    out->window = 0.10f;
    out->held = 0.45f;
    out->way = 10.0f;
    out->speed = 0.5f;
    out->turn = 0.6f;
    out->below = 10.0f;
}

void gt_reset(gt_state_t* s) {
    memset(s, 0, sizeof *s);
    s->since = -1.0f;
}

/* How much a pull along dir adds to where the flight comes down again, -1..1 */
static float gt_help(const gt_params_t* p, const mg_params_t* gear, const gt_state_t* s, const mg_state_t* now) {
    const float g = fmaxf(gear->gravity, 1.0f), up = now->vel[2], flat = sqrtf(now->vel[0] * now->vel[0] + now->vel[1] * now->vel[1]);
    const float above = fmaxf(now->pos[2] - s->lowest, 0.0f) + p->below, root = sqrtf(up * up + 2.0f * g * above);
    /* s until it is down there: what 1 m/s ahead is worth. Presets with precision brake in the air, so there it is soon gone */
    const float falls = (up + root) / g * (1.0f - 0.9f * gear->precision);
    float gain[3], pull[3] = { 0.0f, 0.0f, 0.0f }, size, load = 0.0f, along;
    int k, i;
    if (flat < 0.15f * gear->top_speed) return s->help; /* Straight up or down: no way ahead to judge by */
    gain[0] = now->vel[0] / flat * falls;
    gain[1] = now->vel[1] / flat * falls;
    gain[2] = flat / g * (1.0f + up / root); /* What 1 m/s upward is worth */
    for (k = 0; k < 2; ++k) {
        const mg_hook_t* h = &now->hook[k];
        float to[3], len;
        if (h->phase != MG_HOOK_ATTACHED) continue;
        for (i = 0; i < 3; ++i) to[i] = h->anchor[i] - now->pos[i] - (i == 2 ? MG_BODY_HEIGHT : 0.0f);
        len = fmaxf(sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]), 0.1f);
        for (i = 0; i < 3; ++i) pull[i] += to[i] / len * (h->tension + 0.01f);
        load += h->tension;
    }
    size = sqrtf(pull[0] * pull[0] + pull[1] * pull[1] + pull[2] * pull[2]) * sqrtf(gain[0] * gain[0] + gain[1] * gain[1] + gain[2] * gain[2]);
    if (load < 0.5f || size < 1e-3f) return s->help; /* A loose cable changes nothing */
    along = pull[0] * gain[0] + pull[1] * gain[1] + pull[2] * gain[2];
    return along / size;
}

int gt_step(const gt_params_t* p, const mg_params_t* gear, gt_state_t* s, const mg_state_t* now, int automatic, float dt) {
    int k, out = 0, by_hand = 0;
    if (!(dt > 0.0f)) return 0;
    for (k = 0; k < 2; ++k) {
        out += now->hook[k].phase == MG_HOOK_ATTACHED;
        by_hand |= (now->hook[k].events & MG_HOOK_RELEASED) && now->hook[k].release == MG_RELEASE_BUTTON;
    }
    if (automatic || now->on_ground) { /* Nothing to praise */
        gt_reset(s);
        return 0;
    }
    if (out) {
        float help;
        if (!s->on_cable) {
            gt_reset(s);
            s->on_cable = 1;
            s->lowest = now->pos[2];
            s->help = gt_help(p, gear, s, now);
        }
        s->time += dt;
        s->way += now->speed * dt;
        s->lowest = fminf(s->lowest, now->pos[2]);
        help = gt_help(p, gear, s, now);
        s->rate += ((help - s->help) / dt - s->rate) * (1.0f - expf(-dt / 0.06f));
        if (help > 0.2f) {
            s->ahead = 1;
            s->since = -1.0f;
        } else if (s->ahead && help <= 0.0f) {
            s->ahead = 0;
            s->since = 0.0f;
            s->sharp = -s->rate;
        } else if (s->since >= 0.0f) {
            s->since += dt;
        }
        s->help = help;
        return 0;
    }
    if (!s->on_cable) return 0;
    s->on_cable = 0;
    s->off = s->since >= 0.0f ? (s->sharp >= p->turn ? s->since : 9.0f) : s->ahead && s->rate <= -p->turn ? fmaxf(s->help / s->rate, -9.0f) : -9.0f;
    s->judged = by_hand && s->time >= p->held && s->way >= p->way && now->speed >= p->speed * gear->top_speed;
    return s->judged && fabsf(s->off) <= p->window;
}
