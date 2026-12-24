// SPDX-License-Identifier: GPL-3.0-only
/* web_swing_fx.c - See web_swing_fx.h. Inside, everything is in the solver's Y-up axes, meters. */
#include "web_swing_fx.h"

#include "../core/ws_math.h"

typedef ws_vec3_t vec;

#define SHOOT_TIME 0.09f
#define LOOSE_TIME 0.55f
#define FAN_STAYS  4.0f
#define THREADS    9

static const vec UP = { 0, 1, 0 };
static const vec SIDE = { 1, 0, 0 };

static float mix(float a, float b, float k) { return a + (b - a) * k; }
static vec lerp(vec a, vec b, float k) { return ws_add(a, ws_mul(ws_sub(b, a), k)); }
static float cos_(float a) { float s, c; ws_sincos(a, &s, &c); return c; }
static void sides(vec d, vec* a, vec* b) { /* two directions square to d */
    *a = ws_unit(ws_cross(d, ws_abs(d.y) < 0.9f ? UP : SIDE), SIDE);
    *b = ws_cross(d, *a);
}
static float noise(uint32_t seed) { /* 0..1, always the same for a seed */
    seed = (seed ^ 61) ^ (seed >> 16);
    seed *= 9;
    seed ^= seed >> 4;
    seed *= 0x27d4eb2d;
    seed ^= seed >> 15;
    return (float)(seed & 0xffff) / 65536.0f;
}
static float dice(wsf_state_t* s) { return noise(++s->dice * 7919u); }

void wsf_params_defaults(wsf_params_t* p) {
    if (p) {
        p->webs = p->aim_marker = p->dust = 1;
        p->cuffs = 0;
    }
}
void wsf_state_init(wsf_state_t* s) {
    if (s) {
        memset(s, 0, sizeof *s);
        s->ready = 1;
        s->scale = 1;
    }
}

/* ---- webs ---- */

/* The rope's length here is only for the look: a web that gets shorter hangs through a little, then is wound in at 2.5 m/s. */
static float slack_of(float* rope, float distance, float dt) {
    if (distance >= *rope || *rope <= 0) {
        *rope = distance;
    } else {
        *rope = ws_max(distance, *rope - 2.5f * dt);
    }
    return ws_min(*rope - distance, distance * 0.05f);
}
/* A line from a to b that is `slack` meters longer than the straight way: a flat parabola. */
static void shape(vec a, vec b, float slack, float out[WSF_POINTS][3]) {
    float l = ws_len(ws_sub(b, a)), deep = ws_sqrt(0.375f * l * ws_max(slack, 0));
    for (int i = 0; i < WSF_POINTS; i++) {
        float t = (float)i / (float)(WSF_POINTS - 1);
        t = t * (0.35f + 0.65f * t);
        vec p = i + 1 < WSF_POINTS ? lerp(a, b, t) : b;
        p.y -= deep * 4 * t * (1 - t);
        ws_to_host(out[i], p);
    }
}
static void splats(wsf_state_t* s, const ws_state_t* w, const ws_output_t* o, vec hand, int show, float dt, wsf_scene_t* out) {
    vec to = ws_from_host(o->web_anchor), normal = ws_from_host(o->web_normal);
    if (o->web_on && show && o->web_age_sec + dt >= SHOOT_TIME) {
        int cur = (s->fan_next + WSF_SPLATS - 1) % WSF_SPLATS;
        if (!s->was_on) {
            cur = s->fan_next;
            s->fan_next = (cur + 1) % WSF_SPLATS;
            s->fan[cur].seed = ++s->seed * 977;
            s->fan[cur].on = 1;
            s->fan[cur].age = 0;
        }
        s->fan[cur].p = to; /* the wall may move */
        s->fan[cur].out = ws_unit(ws_add(ws_mul(normal, 0.8f), ws_mul(ws_unit(ws_sub(hand, to), normal), 0.35f)), normal);
        s->fan[cur].held = 1;
        s->was_on = 1;
    } else if (!o->web_on) {
        s->was_on = 0;
        for (int i = 0; i < WSF_SPLATS; i++) {
            s->fan[i].held = 0;
        }
    }
    (void)w;
    for (int i = 0; i < WSF_SPLATS; i++) {
        if (!s->fan[i].on) {
            continue;
        }
        s->fan[i].age = s->fan[i].held ? ws_min(s->fan[i].age + dt, 1) : ws_max(s->fan[i].age, 1) + dt;
        if (s->fan[i].age > 1 + FAN_STAYS) {
            s->fan[i].on = 0;
            continue;
        }
        wsf_splat_t* f = &out->splat[i];
        f->on = show;
        f->seed = s->fan[i].seed;
        ws_to_host(f->at, s->fan[i].p);
        ws_to_host(f->out, s->fan[i].out);
        f->grown = ws_clamp(s->fan[i].age / 0.12f, 0.2f, 1);
        f->fade = 1 - ws_01(s->fan[i].age - FAN_STAYS);
    }
}

/* ---- dust: this module's own, where the original started effects of its game ---- */

static void puffs(wsf_state_t* s, vec at, vec normal, int count, float speed, float size) {
    vec u, v;
    sides(normal, &u, &v);
    for (int i = 0; i < count; i++) {
        float angle = (float)i / (float)count * 2 * WS_PI + dice(s), out = speed * (0.5f + 0.7f * dice(s));
        int k = s->puff_next;
        s->puff_next = (k + 1) % WSF_PUFFS;
        vec way = ws_add(ws_mul(u, cos_(angle)), ws_mul(v, ws_sin(angle)));
        s->puff[k].p = ws_add(at, ws_add(ws_mul(way, 0.12f), ws_mul(normal, 0.06f)));
        s->puff[k].v = ws_add(ws_mul(way, out), ws_mul(normal, 0.35f * speed * dice(s)));
        s->puff[k].age = 0;
        s->puff[k].life = 0.35f + 0.35f * dice(s);
        s->puff[k].size = size * (0.7f + 0.6f * dice(s));
    }
}
static void dust(wsf_state_t* s, const ws_output_t* o, int on, float dt, wsf_scene_t* out) {
    if (on && o->events & WS_EV_HIT) { /* event_pos is the most telling one's: a hit before a landing */
        puffs(s, ws_from_host(o->event_pos), ws_from_host(o->event_normal), 8, 1.8f, 0.16f);
    } else if (on && o->events & WS_EV_LAND) {
        puffs(s, ws_from_host(o->event_pos), ws_from_host(o->event_normal), 12, 2.4f, 0.2f);
    }
    s->skid_dust = o->mode == WS_SKID ? s->skid_dust - dt : 0;
    if (on && o->mode == WS_SKID && s->skid_dust <= 0) {
        s->skid_dust = 0.2f;
        puffs(s, ws_from_host(o->pos), UP, 4, 1.1f, 0.18f);
    }
    for (int i = 0; i < WSF_PUFFS; i++) {
        if (s->puff[i].life <= 0) {
            continue;
        }
        s->puff[i].age += dt;
        float t = s->puff[i].age / s->puff[i].life;
        if (t >= 1) {
            s->puff[i].life = 0;
            continue;
        }
        s->puff[i].p = ws_mad(s->puff[i].p, s->puff[i].v, dt);
        s->puff[i].v = ws_mul(s->puff[i].v, ws_exp(-5 * dt));
        wsf_puff_t* p = &out->puff[out->puffs++];
        ws_to_host(p->at, s->puff[i].p);
        p->size = s->puff[i].size * (0.45f + 0.9f * t);
        p->alpha = (1 - t) * (1 - t) * 0.6f;
    }
}

/* ---- how loud each loop is: by speed (0..20 m/s), the web's angle (20..75 degrees from straight up) and length (10..50 m) ---- */

static float volume(float v) { return v > 0.02f ? ws_min(v, 1) : 0; }
static void loops(const ws_state_t* w, float out[6]) {
    float s = ws_01(ws_len(w->v) / 20), a = ws_01((w->show.lean - 20) / 55);
    float l = ws_01(((w->web_on ? ws_len(ws_sub(w->web.p, w->p)) : 0) - 10) / 40), m = 0.5f * mix(0.1f, 1, s);
    int attached = w->mode == WS_SWING && !w->drag;
    float on = attached ? 1.f : 0.f;
    out[0] = volume(m * on * mix(1, 0.7f, l) * mix(1, 0.5f, a) * (1 - a));
    out[1] = volume(m * on * mix(1, 0.7f, l) * mix(1, 0.5f, a) * a);
    out[2] = volume(m * on * 2 * mix(0.75f, 1.5f, l) * mix(1, 0.5f, a));
    out[3] = volume(m * (attached ? 1.5f * mix(0.5f, 1, a) : 0.8f) * mix(0.2f, 1, s));
    out[4] = volume(m * on * mix(1, 0.5f, a) * mix(0.01f, 1, ws_01((s - 0.7f) / 0.3f)));
    out[5] = volume(w->mode == WS_SKID || w->drag ? s * 0.55f : 0);
}

void wsf_step(const wsf_params_t* params, const ws_input_t* in, const ws_state_t* w, const ws_output_t* o, const float (*hands)[3],
              wsf_state_t* s, wsf_scene_t* out) {
    if (!in || !w || !o || !s || !out) {
        return;
    }
    wsf_params_t p;
    wsf_params_defaults(&p);
    if (params) {
        p = *params;
    }
    if (!s->ready) {
        wsf_state_init(s);
    }
    memset(out, 0, sizeof *out);
    float dt = ws_finite(in->dt_sec) ? ws_clamp(in->dt_sec, 0, 0.1f) : 0;

    /* the strand just let go: gone when the next one flies, and after LOOSE_TIME */
    if (s->scale != w->scale || w->show.blocked) {
        s->loose_on = 0;
        s->scale = w->scale;
    }
    if (w->show.ran) {
        for (int i = 0; i < w->show.cues; i++) {
            if (w->show.cue[i] == WS_CUE_THROW) {
                s->loose_on = 0;
            } else if (w->show.cue[i] == WS_CUE_RELEASE) {
                s->loose_on = 1;
            }
        }
    }
    float age = (float)(w->now - w->show.released);
    if (s->loose_on && !(age < LOOSE_TIME)) {
        s->loose_on = 0;
    }

    vec hand = ws_from_host(o->web_from), to = ws_from_host(o->web_anchor);
    if (hands) {
        vec right = ws_from_host(hands[0]), left = ws_from_host(hands[1]), at = o->web_hand ? lerp(right, left, 0.5f) : right; /* 1: both hold it */
        if (ws_usable(at)) {
            hand = at;
        }
    }
    if (o->web_on && p.webs) {
        float slack;
        if (o->web_age_sec < dt) {
            s->rope = 0;
        }
        slack = slack_of(&s->rope, ws_len(ws_sub(to, hand)), dt);
        if (o->web_age_sec < SHOOT_TIME) {
            slack = 0;
        }
        out->strand[0].on = 1;
        out->strand[0].thin = 1;
        shape(hand, lerp(hand, to, ws_01((o->web_age_sec + dt) / SHOOT_TIME)), slack, out->strand[0].p);
    }
    if (s->loose_on && p.webs) { /* the free end drops and the strand runs back to the wall */
        float k = age / LOOSE_TIME;
        vec e = ws_mad(w->show.from, w->show.vel, 0.25f * k * (1 - 0.5f * k));
        e.y -= 8 * age * age;
        vec a = ws_mul(ws_mad(w->show.to, ws_sub(e, w->show.to), 1 - k * k), w->scale), b = ws_mul(w->show.to, w->scale);
        out->strand[1].on = out->strand[1].loose = 1;
        out->strand[1].thin = 1 - 0.7f * ws_01(k);
        shape(a, b, ws_len(ws_sub(a, b)) * 0.03f, out->strand[1].p);
    }
    splats(s, w, o, hand, p.webs, dt, out);
    dust(s, o, p.dust, dt, out);
    if (o->holds_player) {
        loops(w, out->loop);
    }
    out->cuffs_on = p.cuffs && o->mode != WS_OFF;
    out->aim_on = p.aim_marker && o->mode != WS_OFF && o->aim_ok && !o->web_on;
    memcpy(out->aim, o->aim, sizeof out->aim);
}

/* ---- lines ---- */

typedef struct pen { wsf_line_t* out; int count, max; } pen_t;
static void draw(pen_t* p, vec a, vec b, float ra, float rb, float shade, wsf_part_t part) {
    if (p->count < p->max) {
        wsf_line_t* l = &p->out[p->count++];
        ws_to_host(l->a, a);
        ws_to_host(l->b, b);
        l->ra = ra;
        l->rb = rb;
        l->shade = shade;
        l->part = part;
    }
}

int wsf_strand_lines(const wsf_strand_t* s, const float eye[3], wsf_line_t* out, int max) {
    /* radius around the middle, its own radius, turns, where it starts */
    static const float AT[4][4] = { { .0095f, .0065f, 14, 0 }, { .0095f, .0065f, 14, 2.1f }, { .0095f, .0065f, 14, 4.2f }, { .0155f, .003f, -8.7f, 1 } };
    pen_t pen = { out, 0, max };
    if (!s || !out || !s->on) {
        return 0;
    }
    vec from = eye ? ws_from_host(eye) : ws_v3(0, 0, 0);
    float done = 0; /* meters from the hand */
    int left = 340; /* pieces that may still be drawn as wound threads */
    for (int i = 0; i + 1 < WSF_POINTS; i++) {
        vec a = ws_from_host(s->p[i]), b = ws_from_host(s->p[i + 1]), way = ws_sub(b, a);
        float l = ws_len(way);
        if (l < 1e-4f) {
            continue;
        }
        float t = ws_01(ws_dot(ws_sub(from, a), way) / (l * l)), r = (0.0165f + 0.0002f * done) * s->thin;
        int parts = (int)(l / 0.05f) + 1;
        parts = parts > 60 ? 60 : parts;
        if (eye && parts <= left && l < 20 && ws_len(ws_sub(ws_mad(a, way, t), from)) < 5) {
            vec d = ws_mul(way, 1 / l), u, v;
            left -= parts;
            sides(d, &u, &v);
            for (int n = 0; n < 4; n++) {
                vec last = a;
                float shade = 1;
                for (int k = 0; k <= parts; k++) {
                    float z = l * (float)k / (float)parts, angle = (done + z) * AT[n][2] + AT[n][3], sn, cs;
                    ws_sincos(angle, &sn, &cs);
                    vec q = ws_add(ws_mad(a, d, z), ws_add(ws_mul(u, cs * AT[n][0] * s->thin), ws_mul(v, sn * AT[n][0] * s->thin)));
                    if (k) {
                        draw(&pen, last, q, AT[n][1] * s->thin, AT[n][1] * s->thin, shade, WSF_THREAD);
                    }
                    last = q;
                    shade = 0.80f + 0.2f * sn;
                }
            }
        } else {
            draw(&pen, a, b, r, r, i & 1 ? 0.96f : 0.9f, WSF_THREAD);
        }
        done += l;
    }
    return pen.count;
}

/* Point `k` of thread `t`, from the middle. They run over the wall and bow out a little. */
static vec fan_point(uint32_t seed, int t, float k, vec out) {
    vec u, v;
    sides(out, &u, &v);
    float angle = ((float)t + 0.7f * noise(seed + (uint32_t)t * 7)) * (2 * WS_PI / THREADS), r = (0.35f + 0.55f * noise(seed + (uint32_t)t * 7 + 1)) * k;
    float lift = 0.02f + 0.16f * (1 - k) * (1 - k);
    return ws_add(ws_mul(out, lift), ws_add(ws_mul(u, cos_(angle) * r), ws_mul(v, ws_sin(angle) * r)));
}
int wsf_splat_lines(const wsf_splat_t* f, wsf_line_t* out, int max) {
    pen_t pen = { out, 0, max };
    if (!f || !out || !f->on || f->fade <= 0) {
        return 0;
    }
    vec at = ws_from_host(f->at), n = ws_from_host(f->out);
    float thin = f->fade;
    for (int t = 0; t < THREADS; t++) {
        vec last = ws_add(at, fan_point(f->seed, t, 0, n));
        for (int k = 1; k <= 4; k++) {
            vec q = ws_add(at, fan_point(f->seed, t, (float)k / 4 * f->grown, n));
            draw(&pen, last, q, 0.006f * thin, 0.006f * thin, 0.95f, WSF_THREAD);
            last = q;
        }
        if (f->grown >= 1 && noise(f->seed + (uint32_t)t * 31) > 0.25f) { /* cross threads to the next one */
            for (int ring = 0; ring < 2; ring++) {
                float k = ring ? 0.72f : 0.42f, r = 0.0035f * thin;
                vec a = ws_add(at, fan_point(f->seed, t, k, n)), b = ws_add(at, fan_point(f->seed, (t + 1) % THREADS, k, n));
                vec m = lerp(lerp(a, b, 0.5f), at, 0.12f);
                draw(&pen, a, m, r, r, 0.85f, WSF_THREAD);
                draw(&pen, m, b, r, r, 0.85f, WSF_THREAD);
            }
        }
    }
    return pen.count;
}

int wsf_cuff_lines(const float hand[3], const float elbow[3], const float top[3], wsf_line_t* out, int max) {
    pen_t pen = { out, 0, max };
    if (!hand || !elbow || !top || !out) {
        return 0;
    }
    vec o = ws_from_host(hand), way = ws_sub(o, ws_from_host(elbow)), d = ws_unit(way, UP), t = ws_from_host(top);
    float k = ws_clamp(ws_len(way) / 0.3f, 0.4f, 1.3f); /* the size of the arm */
    t = ws_sub(t, ws_mul(d, ws_dot(t, d)));
    vec u, v;
    sides(d, &u, &v);
    t = ws_unit(t, u);
    vec x = ws_cross(d, t), rear = ws_mad(o, d, -0.150f * k), front = ws_mad(o, d, -0.070f * k), spool = ws_mad(ws_mad(o, d, -0.110f * k), t, 0.068f * k);
    draw(&pen, rear, front, 0.056f * k, 0.050f * k, 1, WSF_LEATHER);
    draw(&pen, ws_mad(front, d, -0.008f * k), ws_mad(front, d, 0.006f * k), 0.055f * k, 0.054f * k, 1, WSF_BRASS);
    draw(&pen, ws_mad(rear, d, -0.006f * k), ws_mad(rear, d, 0.008f * k), 0.061f * k, 0.060f * k, 1, WSF_BRASS);
    draw(&pen, ws_mad(spool, x, -0.026f * k), ws_mad(spool, x, 0.026f * k), 0.022f * k, 0.022f * k, 1, WSF_THREAD);
    return pen.count;
}
