// SPDX-License-Identifier: GPL-3.0-only
/* web_swing_sound.c - See web_swing_sound.h. */
#include "web_swing_sound.h"

#include "../core/web_swing.h"

#include <string.h>

typedef struct layer { uint32_t event; float delay, time, attack, from, to, q, gain; int tone; } layer_t; /* from .. to: Hz */
static const layer_t LAYER[] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* shoot: a short bright spit, a falling chirp, a thin tail running away */
    { WS_EV_FIRE, 0, 0.13f, 0.002f, 5200, 1500, 0.45f, 0.95f, 0 }, { WS_EV_FIRE, 0, 0.07f, 0.001f, 1900, 420, 0, 0.30f, 1 },
    { WS_EV_FIRE, 0.03f, 0.26f, 0.04f, 2400, 4200, 0.30f, 0.30f, 0 },
    /* the web takes the weight: a twang and a whoosh */
    { WS_EV_SWING_START, 0, 0.16f, 0.004f, 240, 150, 0, 0.32f, 1 }, { WS_EV_SWING_START, 0, 0.55f, 0.16f, 420, 1500, 0.50f, 0.70f, 0 },
    /* can't: two dull clicks */
    { WS_EV_CANNOT, 0, 0.05f, 0.001f, 330, 190, 0, 0.45f, 1 }, { WS_EV_CANNOT, 0, 0.03f, 0.001f, 2400, 1200, 0.5f, 0.35f, 0 },
    { WS_EV_CANNOT, 0.09f, 0.05f, 0.001f, 270, 150, 0, 0.40f, 1 }, { WS_EV_CANNOT, 0.09f, 0.03f, 0.001f, 2000, 1000, 0.5f, 0.30f, 0 },
    /* on: a strap, then a click up. off: the other way round */
    { WS_EV_EQUIP, 0, 0.17f, 0.03f, 1300, 3200, 0.45f, 0.50f, 0 }, { WS_EV_EQUIP, 0.15f, 0.09f, 0.002f, 620, 940, 0, 0.32f, 1 },
    { WS_EV_EQUIP, 0.15f, 0.03f, 0.001f, 4200, 2600, 0.5f, 0.45f, 0 },
    { WS_EV_UNEQUIP, 0, 0.09f, 0.002f, 900, 560, 0, 0.30f, 1 }, { WS_EV_UNEQUIP, 0, 0.03f, 0.001f, 3800, 2200, 0.5f, 0.40f, 0 },
    { WS_EV_UNEQUIP, 0.05f, 0.19f, 0.03f, 3000, 1100, 0.45f, 0.45f, 0 },
    { WS_EV_LAND, 0, 0.17f, 0.003f, 118, 52, 0, 0.75f, 1 }, { WS_EV_LAND, 0, 0.22f, 0.004f, 900, 220, 0.7f, 0.60f, 0 },
    { WS_EV_HIT, 0, 0.13f, 0.002f, 180, 68, 0, 0.80f, 1 }, { WS_EV_HIT, 0, 0.16f, 0.002f, 1700, 300, 0.7f, 0.75f, 0 },
    { WS_EV_RELEASE, 0, 0.12f, 0.004f, 3600, 1600, 0.4f, 0.28f, 0 },
};
enum { LAYERS = sizeof LAYER / sizeof *LAYER, SWAY = 32 };

static float white(wss_state_t* s) {
    s->rnd ^= s->rnd << 13;
    s->rnd ^= s->rnd >> 17;
    s->rnd ^= s->rnd << 5;
    return (float)(int32_t)s->rnd * (1 / 2147483648.0f);
}
static float clamp(float v, float lo, float hi) { return !(v > lo) ? lo : v > hi ? hi : v; }
static float sine(float x) { /* x in turns */
    x -= (float)(int)x;
    if (x < 0) {
        x += 1;
    }
    x = x < 0.25f ? x * 4 : x < 0.75f ? 2 - x * 4 : x * 4 - 4;
    return x * (1.5707963f - x * x * (0.6459641f - x * x * (0.0796926f - x * x * 0.0046818f)));
}
static float band(const wss_state_t* s, wss_filter_t* f, float in, float hz, float q) { /* q: 0 narrow .. 1 wide */
    float k = clamp(6.2831853f * hz / (float)s->rate, 0, 0.8f);
    f->low += k * f->band;
    f->band += k * (in - f->low - (0.05f + q) * f->band);
    if (!(f->band < 100 && f->band > -100)) {
        f->low = f->band = 0;
    }
    return f->band * (0.05f + q);
}

void wss_init(wss_state_t* s, int sample_rate) {
    if (s) {
        memset(s, 0, sizeof *s);
        s->rate = sample_rate >= 8000 && sample_rate <= 192000 ? sample_rate : 48000;
        s->rnd = 0x1234567;
    }
}

void wss_events(wss_state_t* s, uint32_t events) {
    if (!s || !s->rate) {
        return;
    }
    float pitch = 1 + 0.07f * white(s); /* no two shots are quite the same */
    for (int i = 1; i < LAYERS; i++) {
        if (!(events & LAYER[i].event)) {
            continue;
        }
        int to = 0; /* a free voice, or the one nearest its end */
        for (int k = 0; k < WSS_VOICES; k++) {
            const layer_t *a = &LAYER[s->voice[k].layer], *b = &LAYER[s->voice[to].layer];
            if (!s->voice[k].layer) {
                to = k;
                break;
            }
            if (a->delay + a->time - s->voice[k].t < b->delay + b->time - s->voice[to].t) {
                to = k;
            }
        }
        memset(&s->voice[to], 0, sizeof s->voice[to]);
        s->voice[to].layer = i;
        s->voice[to].pitch = pitch;
        s->voice[to].gain = 1;
    }
}
void wss_loops(wss_state_t* s, const float loops[WSS_LOOPS]) {
    for (int i = 0; s && i < WSS_LOOPS; i++) {
        s->loop[i].want = loops ? clamp(loops[i], 0, 1) : 0;
    }
}

static float voice(wss_state_t* s, int i) {
    const layer_t* l = &LAYER[s->voice[i].layer];
    s->voice[i].t += 1.0f / (float)s->rate;
    float t = s->voice[i].t - l->delay, k = t / l->time;
    if (t < 0) {
        return 0;
    }
    if (k >= 1) {
        s->voice[i].layer = 0;
        return 0;
    }
    float hz = (l->from + (l->to - l->from) * k * (2 - k)) * s->voice[i].pitch, e = (1 - k) * (1 - k) * clamp(t / l->attack, 0, 1);
    if (l->tone) {
        s->voice[i].phase += hz / (float)s->rate;
        if (s->voice[i].phase >= 1) {
            s->voice[i].phase -= 1;
        }
        return sine(s->voice[i].phase) * e * l->gain * s->voice[i].gain;
    }
    return band(s, &s->voice[i].f, white(s), hz, l->q) * 2.2f * e * l->gain * s->voice[i].gain;
}

/* In the order of wsf_scene_t.loop. *wide is the stereo part. */
static float loop(wss_state_t* s, int i, float* wide) {
    wss_filter_t *a = &s->loop[i].a, *b = &s->loop[i].b;
    float rate = (float)s->rate;
    s->loop[i].vol += (s->loop[i].want - s->loop[i].vol) * (1.0f / (0.05f * rate));
    if (s->loop[i].vol < 0.0005f && s->loop[i].want <= 0) {
        s->loop[i].vol = 0;
        return 0;
    }
    float v = s->loop[i].vol, n = white(s), sway = s->loop[i].sway, out;
    switch (i) {
    case 0: out = band(s, a, n, (260 + 380 * v) * sway, 0.55f) * 2.6f; break;
    case 1: out = band(s, a, n, (520 + 620 * v) * sway, 0.45f) * 2.4f; break;
    case 2: /* small strained creaks, at random times */
        if (s->loop[i].slow <= 0) {
            s->loop[i].slow = 0.03f + 0.11f * (white(s) + 1);
            s->loop[i].grit = 0.4f + 0.3f * (white(s) + 1);
        }
        s->loop[i].slow -= 1.0f / rate;
        s->loop[i].grit *= 0.9997f;
        out = band(s, a, n * s->loop[i].grit, (210 + 90 * v) * sway, 0.03f) * 26;
        out += band(s, b, n * s->loop[i].grit, 1350 * sway, 0.1f) * 1.6f;
        break;
    case 3: out = band(s, a, n, (800 + 1500 * v) * sway, 0.6f) * 2.0f; break;
    case 4: out = band(s, a, n, 130 * sway, 0.5f) * 5.0f; break;
    default: /* grit over a low scrape */
        if (s->loop[i].slow <= 0) {
            s->loop[i].slow = 0.004f + 0.012f * (white(s) + 1);
            s->loop[i].grit = white(s) * 0.5f + 0.6f;
        }
        s->loop[i].slow -= 1.0f / rate;
        out = band(s, a, n * s->loop[i].grit, 2100 * sway, 0.7f) * 1.7f;
        out += band(s, b, n, 300, 0.5f) * 2.0f;
    }
    out *= v * 0.5f;
    *wide += out * s->loop[i].pan;
    return out;
}

void wss_render(wss_state_t* s, int16_t* out, int frames, float volume) {
    if (!s || !out || !s->rate) {
        return;
    }
    const float loud = 0.55f * clamp(volume, 0, 2);
    for (int n = 0; n < frames; n++) {
        float v = 0, wide = 0;
        s->t += 1.0f / (float)s->rate;
        if (s->t > 100) {
            s->t -= 100;
        }
        for (int i = 0; n % SWAY == 0 && i < WSS_LOOPS; i++) { /* the slow swaying of a loop: never faster than three times a second */
            if (s->loop[i].vol > 0 || s->loop[i].want > 0) {
                s->loop[i].sway = 1 + 0.18f * sine(s->t * (0.31f + 0.13f * (float)i)) + 0.09f * sine(s->t * (1.13f + 0.21f * (float)i));
                s->loop[i].pan = 0.35f * sine(s->t * (0.17f + 0.07f * (float)i) + 0.2f * (float)i);
            }
        }
        for (int i = 0; i < WSS_VOICES; i++) {
            if (s->voice[i].layer) {
                v += voice(s, i);
            }
        }
        for (int i = 0; i < WSS_LOOPS; i++) {
            v += loop(s, i, &wide);
        }
        for (int side = 0; side < 2; side++) {
            float x = clamp((side ? v - wide : v + wide) * loud, -1.5f, 1.5f);
            x -= x * x * x * (4.0f / 27); /* rounds off instead of clipping */
            out[n * 2 + side] = (int16_t)(x * 32000);
        }
    }
}

int wss_sounding(const wss_state_t* s) {
    for (int i = 0; s && i < WSS_VOICES; i++) {
        if (s->voice[i].layer) {
            return 1;
        }
    }
    for (int i = 0; s && i < WSS_LOOPS; i++) {
        if (s->loop[i].vol > 0 || s->loop[i].want > 0) {
            return 1;
        }
    }
    return 0;
}
