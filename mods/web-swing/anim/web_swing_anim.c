// SPDX-License-Identifier: GPL-3.0-only
/*
 * web_swing_anim.c - See web_swing_anim.h. Two parts, kept in the order and with the names of their sources so
 * that a newer version can be compared line by line (SOURCE.txt):
 *   "which clip"          swing.c of Web Shooters 0.1.1: play .. choose_clip, and the choices in attach and release
 *   "how it plays", "the pose"   anim.c of Web Shooters: advance and put_pose with what they call
 * What Animations: Full has beyond Web Shooters is in wsa_motion.c, called from the places marked "Full:".
 *
 * Inside, places are in the solver's Y-up world. A body's own axes are x = its left, y = up, z = forward.
 */
#include "web_swing_anim.h"

#include "wsa_math.h"
#include "wsa_clips.h"
#include "wsa_motion.h"

enum {
    J_ROOT = WSA_HIPS, J_SPINE1 = WSA_SPINE, J_SPINE2 = WSA_CHEST, J_NECK = WSA_NECK, J_HEAD = WSA_HEAD, J_WAIST = WSA_PELVIS,
    J_CLAV_L = WSA_CLAVICLE_L, J_ARM1_L = WSA_UPPER_ARM_L, J_ARM1_R = WSA_UPPER_ARM_R, J_ARM2_L = WSA_FOREARM_L,
    J_ARM2_R = WSA_FOREARM_R, J_WRIST_L = WSA_HAND_L, J_WRIST_R = WSA_HAND_R, J_LEG1_L = WSA_THIGH_L, J_LEG1_R = WSA_THIGH_R,
    J_LEG2_L = WSA_SHIN_L, J_LEG2_R = WSA_SHIN_R, J_ANKLE_L = WSA_FOOT_L, ARM = 6, NO_CLIP = -1, SIDE_UNSET = 2
};
static const int PARENT[WSA_JOINTS] = { -1, 0, 1, 2, 3, 0, 2, 2, 6, 7, 8, 9, 10, 11, 5, 5, 14, 15, 16, 17 };

/* ---- which clip: the choices of the original's swing core, made from what the solver reports ---- */

static const float CLIP_LEN[WSA_CLIP_COUNT] = {
#define X(id, seconds, loops) seconds,
    WSA_CLIPS(X)
#undef X
};
static const char* const CLIP_NAME[WSA_CLIP_COUNT] = {
#define X(id, seconds, loops) #id,
    WSA_CLIPS(X)
#undef X
};
static const float PERF[2] = { 4.2f, 3.7f }; /* length of the one / two hand performance, s */
#define SKID_END 6.4f
#define EQUIP_EARLY 0.25f

static float since(const ws_state_t* w, double t) { return (float)(w->now - t); }

static void play(wsa_state_t* a, const ws_state_t* w, int id, float blend, int loops, float phase) {
    if (a->pick.id == id) {
        return;
    }
    a->pick.id = a->pick.shown = id;
    a->pick.t = w->now;
    a->pick.from = phase;
    a->pick.blend = blend;
    a->pick.loops = loops;
}
static int clip_done(const wsa_state_t* a, const ws_state_t* w, float early) {
    return a->pick.shown < 0 || (!a->pick.loops && since(w, a->pick.t) >= CLIP_LEN[a->pick.shown] - early);
}
static void stop_clip(wsa_state_t* a) {
    a->pick.id = a->pick.shown = NO_CLIP;
    a->pick.blend = 0.25f;
}
static float chance(wsa_state_t* a) {
    a->pick.seed = a->pick.seed * 1664525u + 1013904223u;
    return (float)(a->pick.seed >> 8) * (1.0f / 16777216.0f);
}

/* The rays the solver leaves out, because only the choice of a trick needs them. Returns the height of the hit. */
static int ray_down(const ws_input_t* in, const ws_state_t* w, vec a, vec b, vec* point, float* up) {
    float from[3], to[3];
    ws_raycast_hit_t h;
    if (!in->raycast || !ws_finite3(a) || !ws_finite3(b)) {
        return 0;
    }
    memset(&h, 0, sizeof h);
    ws_to_host(from, ws_mul(a, w->scale));
    ws_to_host(to, ws_mul(b, w->scale));
    if (!in->raycast(from, to, WS_RAY_SOLID, &h, in->host_ctx)) {
        return 0;
    }
    vec p = ws_from_host(h.point), n = ws_from_host(h.normal);
    if (!ws_usable(p) || !ws_usable(n)) {
        return 0;
    }
    *point = ws_mul(p, 1 / w->scale);
    *up = ws_unit(n, Y).y;
    return 1;
}
static float ground_below(const ws_input_t* in, const ws_state_t* w) {
    static const float FEET[8][2] = { { 1, 1 }, { -1, -1 }, { -1, 0.5f }, { 1, -0.5f }, { 0.5f, -1 }, { -0.5f, 1 }, { 0.5f, 0 }, { -0.5f, 0 } };
    vec p = w->p, h;
    float g = 99, up, foot = 0.22f, foot_ray = 1.2f;
    if (ray_down(in, w, p, ws_v3(p.x, p.y - 70, p.z), &h, &up)) {
        g = p.y - w->mid - h.y;
    }
    if (g > 0.15f && w->v.y < 2) {
        for (int k = 0; k < 8; k++) {
            vec a = ws_v3(p.x + FEET[k][0] * foot * w->body_k, p.y, p.z - FEET[k][1] * foot * w->body_k);
            if (ray_down(in, w, a, ws_v3(a.x, a.y - w->mid - foot_ray, a.z), &h, &up) && up > 0.5f && p.y - w->mid - h.y < g) {
                g = p.y - w->mid - h.y;
            }
        }
    }
    return g;
}

static void thrown(wsa_state_t* a, const ws_state_t* w) {
    float g = w->show.throw_ground;
    a->pick.cast_until = w->now + 0.45;
    a->pick.arc = 0;
    a->pick.id = NO_CLIP;
    a->pick.low = g < 1;
    a->pick.wall_on = 0;
    if ((w->web.tow && g < 1) || (w->show.throw_flying && g < 0.3f && w->show.throw_speed > SKID_END)) {
        play(a, w, WSA_CLIP_castskid, 0.2f, 0, 0);
    } else if (w->show.throw_rise > 0) {
        play(a, w, w->web.hand ? WSA_CLIP_up2 : WSA_CLIP_up1, 0.2f, 0, 0);
    } else {
        play(a, w, w->web.hand ? WSA_CLIP_down2 : WSA_CLIP_down1, 0.2f, 0, 0);
    }
}
static void released(wsa_state_t* a, const ws_input_t* in, const ws_state_t* w) {
    float arc = w->show.arc, pick = chance(a), g = ground_below(in, w); /* the trick belongs to the place on the arc, not to the speed */
    int id;
    a->pick.id = NO_CLIP;
    if (g < 1) {
        id = WSA_CLIP_rground;
    } else if (w->show.over_edge || arc > 67) {
        id = pick < 0.5f ? WSA_CLIP_r90 : WSA_CLIP_r90b;
    } else if (arc > 22) {
        id = pick >= 0.5f ? WSA_CLIP_r45c : g < 5 ? WSA_CLIP_r45 : WSA_CLIP_r45b;
    } else if (arc > -22) {
        id = WSA_CLIP_r0;
    } else if (arc > -67) {
        id = WSA_CLIP_rm45;
    } else {
        id = pick < 0.5f ? WSA_CLIP_rm90 : WSA_CLIP_rm45;
    }
    if (!(w->show.plain && a->pick.wall_on)) {
        play(a, w, id, 0.2f, 0, 0);
    }
}

static void swing_pose(wsa_state_t* a, const ws_state_t* w) {
    static const int ARC[2][3][5] = { /* hand, side (left, none, right), place */
        { { WSA_CLIP_a1l, WSA_CLIP_a2l, WSA_CLIP_a3l, WSA_CLIP_a4l, WSA_CLIP_a5l },
          { WSA_CLIP_a1, WSA_CLIP_a2, WSA_CLIP_a3, WSA_CLIP_a4, WSA_CLIP_a5 },
          { WSA_CLIP_a1r, WSA_CLIP_a2r, WSA_CLIP_a3r, WSA_CLIP_a4r, WSA_CLIP_a5r } },
        { { WSA_CLIP_b1l, WSA_CLIP_b2l, WSA_CLIP_b3l, WSA_CLIP_b4l, WSA_CLIP_b5l },
          { WSA_CLIP_b1, WSA_CLIP_b2, WSA_CLIP_b3, WSA_CLIP_b4, WSA_CLIP_b5 },
          { WSA_CLIP_b1r, WSA_CLIP_b2r, WSA_CLIP_b3r, WSA_CLIP_b4r, WSA_CLIP_b5r } }
    };
    static const int LOW[2][4] = { { WSA_CLIP_gl1, WSA_CLIP_gl2, WSA_CLIP_gl3, WSA_CLIP_gl4 }, { WSA_CLIP_gr1, WSA_CLIP_gr2, WSA_CLIP_gr3, WSA_CLIP_gr4 } };
    float deg = w->deg, roll = w->show.roll, age = since(w, w->web.t);
    int hand = w->web.hand;
    if (w->web.calm && w->ground > 0.5f && ws_len(ws_sub(w->v, w->web.va)) < (a->pick.id == WSA_CLIP_hang ? 4 : 2.5f)) {
        play(a, w, WSA_CLIP_hang, 0.5f, 1, 0);
        return;
    }
    /* close to the ground: the ground arcs under 70 cm, the flat pose above, until 5 m */
    a->pick.low = w->ground < (a->pick.low ? 5 : 1.5f);
    if (a->pick.low) {
        if (w->ground < 0.7f) {
            play(a, w, LOW[roll >= 5][deg < -67 ? 0 : deg < -22 ? 1 : deg < 34 ? 2 : 3], 0.35f, 1, 0);
        } else {
            play(a, w, WSA_CLIP_low, 0.4f, 1, ws_mod(age, PERF[0]) / PERF[0]);
        }
        return;
    }
    if (ws_len(w->v) < 3 && ws_abs(deg) < 25) {
        play(a, w, WSA_CLIP_hang, 0.5f, 1, 0);
        return;
    }
    float width = hand ? 45 : 60;
    int k = (int)ws_clamp(ws_floor(deg / width + 0.5f) + 3, 1, 5);
    if (a->pick.arc && ws_abs(deg - (float)(a->pick.arc - 3) * width) < width * 0.62f) {
        k = a->pick.arc; /* no flicker on the borders */
    }
    int side = roll > 22 ? 1 : roll < -22 ? -1 : 0;
    if (side != a->pick.side && a->pick.side != SIDE_UNSET && ws_abs(ws_abs(roll) - 22) < 6) {
        side = a->pick.side;
    }
    a->pick.arc = k;
    a->pick.side = side;
    play(a, w, ARC[hand][side + 1][k - 1], 0.35f, 1, ws_mod(age, PERF[hand]) / PERF[hand]);
}
static void skid_pose(wsa_state_t* a, const ws_state_t* w) {
    static const int POSE[2][6] = { { WSA_CLIP_m_fast, WSA_CLIP_m_back, WSA_CLIP_m_left, WSA_CLIP_m_right, WSA_CLIP_m_leftt, WSA_CLIP_m_rightt },
                                    { WSA_CLIP_f_fast, WSA_CLIP_f_back, WSA_CLIP_f_left, WSA_CLIP_f_right, WSA_CLIP_f_leftt, WSA_CLIP_f_rightt } };
    vec f = ws_unit(ws_flat(w->fwd), FORWARD), v = ws_unit(ws_flat(w->v), w->fwd);
    float angle = WS_DEG * ws_atan2(ws_dot(v, ws_right(f)), ws_dot(v, f)); /* right > 0 */
    int k = ws_abs(angle) < 45 ? 0 : ws_abs(angle) > 135 ? 1 : (angle > 0 ? 3 : 2) + (w->show.steer > 0.1f ? 0 : 2);
    if (a->pick.skid >= 0 && since(w, a->pick.skid_t) < 0.3f) {
        k = a->pick.skid;
    }
    if (k != a->pick.skid) {
        a->pick.skid = k;
        a->pick.skid_t = w->now;
    }
    play(a, w, POSE[a->pick.second_skid][k], 0.3f, 0, 0);
}
static void choose_clip(wsa_state_t* a, const ws_state_t* w) {
    if (w->mode != WS_SKID) {
        a->pick.skid = -1;
    }
    if (a->pick.wall_on && w->now < a->pick.wall_until) {
        return;
    }
    a->pick.wall_on = 0;
    if (w->mode == WS_SWING) {
        if (w->now <= a->pick.cast_until) {
            return;
        }
        if (w->web.tow && w->ground < 1) {
            play(a, w, a->pick.second_skid ? WSA_CLIP_f_fast : WSA_CLIP_m_fast, 0.3f, 1, 0);
        } else {
            swing_pose(a, w);
        }
    } else if (w->mode == WS_SKID) {
        skid_pose(a, w);
    } else if (w->v.y < -30) {
        play(a, w, WSA_CLIP_freefall, 0.5f, 1, 0);
    } else if (a->pick.id == WSA_CLIP_fallinto) {
        if (clip_done(a, w, 0.5f)) {
            play(a, w, WSA_CLIP_fallloop, 0.8f, 1, 0);
        }
    } else if (a->pick.id != WSA_CLIP_fallloop && a->pick.id != WSA_CLIP_freefall && (a->pick.id < 0 || clip_done(a, w, 0.4f))) {
        play(a, w, WSA_CLIP_fallinto, 0.6f, 0, 0);
    }
}

/* In the order things happened in this step. */
static void pick_clip(wsa_state_t* a, const ws_input_t* in, const ws_state_t* w) {
    int threw = 0;
    float h = in->body_height_m;
    if (!w->show.ran) {
        return; /* paused */
    }
    a->pick.second_skid = (h > 0.7f && h < 3.0f ? h : 1.5f) < 1.45f;
    for (int i = 0; i < w->show.cues; i++) {
        switch ((ws_cue_t)w->show.cue[i]) {
        case WS_CUE_EQUIP:
            a->pick.id = NO_CLIP;
            play(a, w, WSA_CLIP_equip, 0.2f, 0, 0);
            a->pick.equipping = 1;
            break;
        case WS_CUE_HOLSTER:
            if (a->pick.equipping) {
                a->pick.equipping = 0;
                stop_clip(a);
            }
            break;
        case WS_CUE_THROW:
            threw = 1;
            thrown(a, w);
            break;
        case WS_CUE_WALL:
            a->pick.wall_on = 1;
            a->pick.wall_until = w->now + 0.35;
            a->pick.id = NO_CLIP;
            play(a, w, WSA_CLIP_wall, 0.1f, 0, 0);
            break;
        case WS_CUE_DROP:
        case WS_CUE_SKID:
        case WS_CUE_JUMP:
            a->pick.id = NO_CLIP;
            break;
        case WS_CUE_RELEASE:
            released(a, in, w);
            break;
        case WS_CUE_BACK:
            a->pick.wall_on = 0;
            stop_clip(a);
            break;
        }
    }
    if (a->pick.equipping) {
        if (w->held || threw) {
            a->pick.equipping = 0;
        } else if (clip_done(a, w, EQUIP_EARLY) || w->show.blocked) {
            a->pick.equipping = 0;
            stop_clip(a);
        }
    }
    if (w->held) {
        choose_clip(a, w);
    }
}

/* ---- the clips ---- */

static quat key_turn(const int16_t* k, int j) { return q4(k[j * 4], k[j * 4 + 1], k[j * 4 + 2], k[j * 4 + 3]); }

/* The clip's pose t seconds in: a smooth curve through the keys. A clip that doesn't loop stays on its last pose. */
static void clip_pose(int clip, float t, wsa_body_t* p) { wsa_key_pose(&wsa_clip_data[clip], wsa_clip_key, t / CLIP_LEN[clip], p); }
void wsa_key_pose(const wsa_clip_data_t* c, const int16_t (*key)[WSA_KEY_VALUES], float x, wsa_body_t* p) {
    int n = c->keys, spans = c->loops ? n : n - 1;
    x = c->loops ? x - ws_floor(x) : ws_01(x);
    x *= (float)spans;
    int i = (int)x;
    if (i >= spans) {
        i = spans - 1;
    }
    x -= (float)i;
    const int16_t* k[4];
    for (int d = 0; d < 4; d++) {
        int at = i + d - 1;
        at = c->loops ? (at + n) % n : at < 0 ? 0 : at >= n ? n - 1 : at;
        k[d] = key[c->first + at];
    }
    float x2 = x * x, x3 = x2 * x;
    const float w[4] = { (-x3 + 2 * x2 - x) / 2, (3 * x3 - 5 * x2 + 2) / 2, (-3 * x3 + 4 * x2 + x) / 2, (x3 - x2) / 2 };
    for (int j = 0; j < WSA_JOINTS; j++) {
        quat a = key_turn(k[1], j), s = { 0, 0, 0, 0 };
        for (int d = 0; d < 4; d++) {
            quat q = key_turn(k[d], j);
            float f = qdot(a, q) < 0 ? -w[d] : w[d];
            s = q4(s.x + q.x * f, s.y + q.y * f, s.z + q.z * f, s.w + q.w * f);
        }
        p->j[j] = qunit(s);
    }
    float v[5] = { 0, 0, 0, 0, 0 };
    for (int m = 0; m < 5; m++) {
        for (int d = 0; d < 4; d++) {
            v[m] += k[d][WSA_JOINTS * 4 + m] * w[d] / 8192.f;
        }
    }
    p->move = ws_v3(v[0], v[1], v[2]);
    p->grip[0] = ws_01(v[3]);
    p->grip[1] = ws_01(v[4]);
}

/* ---- how it plays ---- */

/* What the player part of the original reads from its swing core. */
typedef struct swing_view {
    const ws_state_t* state;
    const ws_output_t* out;
    int   holds, on, hand, clip, full, move; /* Full: the move that plays instead of the clip */
    float phase, time, blend;
    vec   pos, vel, fwd, up, to;
    uint32_t events;
} swing_view_t;

/* The swing may turn the player round from one frame to the next (letting go, a wall). A body has weight: it follows like a
 * damped spring, about 1 / LEAN s behind. Turns are twice the sine of half the angle here. */
#define LEAN 26.f
static void lean_on(wsa_state_t* a, float dt) {
    quat before = a->f.lean;
    vec up = ws_unit(a->f.up, Y), side = ws_unit(ws_cross(up, a->f.fwd), qrot(a->f.lean, X)), ahead = ws_cross(side, up);
    quat to = axes(side, up, ahead);
    if (a->tilt <= 0) {
        a->f.lean = a->lean_to = to;
        a->lean_v = NONE;
        return;
    }
    /* an even turn goes straight through, only what is faster than that is smoothed: else the body would always be late */
    vec on = way_from(a->lean_to, to);
    float turn = ws_len(on), most = 7 * dt;
    if (turn > most) {
        on = ws_mul(on, most / turn);
    }
    a->f.lean = way_on(on, a->f.lean);
    a->lean_to = to;
    float k = damp(LEAN * dt);
    vec e = way_from(to, a->f.lean), t = ws_mul(ws_add(a->lean_v, ws_mul(e, LEAN)), dt);
    a->lean_v = ws_mul(ws_sub(a->lean_v, ws_mul(t, LEAN)), k);
    a->f.lean = way_on(ws_mul(ws_add(e, t), k), to);
    if (a->minimal || a->settle > 0 || a->m.on) { /* calmly, whatever happens: never more than about 6 degrees in 1/60 s (Full: 11) */
        float far_ = ws_len(way_from(a->f.lean, before)), step = (a->minimal || a->settle > 0 ? 6 : 11.5f) * dt;
        if (far_ > step) {
            a->f.lean = qmix(before, a->f.lean, step / far_);
        }
    }
}

/* Minimal: the body stays upright. It leans less than half as far as the swing says and never over 25 degrees, also upside down, and
 * faces where it goes; when that is straight up or down, it keeps facing where it did. */
static void upright(wsa_state_t* a, const swing_view_t* v, float dt) {
    vec up = ws_unit(v->up, Y), to = ws_flat(v->fwd), was = a->heading;
    if (up.y < 0) {
        to = NONE;
    }
    if (ws_dot(was, was) < .5f || a->tilt <= 0) {
        was = ws_unit(to, Z);
    }
    if (ws_len(to) > .3f) {
        to = ws_unit(to, was);
        float angle = angle_of(ws_dot(ws_cross(was, to), Y), ws_dot(was, to)), step = ws_clamp(angle, -4 * dt, 4 * dt);
        was = ws_unit(ws_add(was, ws_mul(ws_cross(Y, was), step)), was);
    }
    a->heading = was;
    a->f.up = ws_unit(ws_v3(up.x * .46f, 1, up.z * .46f), Y);
    a->f.fwd = was;
}

/* Now and then a look at whoever is watching: near the top of a swing on one hand, or while hanging still. The eyes go first, then
 * the head, then chest and hips; when it is over they come back the same way. Anything else that happens ends it at once. */
static int one_hand(int clip) { return clip >= WSA_CLIP_a1 && clip <= WSA_CLIP_a5r; }
static int calm(int clip, float rising) {
    if (clip == WSA_CLIP_a3 || clip == WSA_CLIP_a3l || clip == WSA_CLIP_a3r) {
        return rising > 0;
    }
    return clip == WSA_CLIP_hang || clip == WSA_CLIP_a4 || clip == WSA_CLIP_a5 || clip == WSA_CLIP_a4l || clip == WSA_CLIP_a5l ||
           clip == WSA_CLIP_a4r || clip == WSA_CLIP_a5r;
}
static void look_on(wsa_state_t* a, const swing_view_t* v, const vec* eye, int clip, int one, float dt) {
    static const float FAST[4] = { 24, 12, 7.5f, 5.5f };
    const int hang = clip == WSA_CLIP_hang;
    a->look.clock += dt;
    if (a->look.clock > 1000) {
        a->look.clock -= 1000;
    }
    if (v->holds) {
        a->look.wait -= dt;
    }
    int may = eye && v->holds && ((one && one_hand(clip)) || hang);
    vec d = qrot(qconj(a->f.lean), ws_sub(eye ? *eye : v->pos, ws_add(v->pos, a->f.up)));
    float dice = a->look.clock * 7.3f;
    dice -= ws_floor(dice);
    if (may && calm(clip, v->vel.y) && a->look.wait <= 0 && a->look.cut >= 1 && a->look.left <= 0 && v->time > (hang ? .7f : .06f)) {
        a->look.left = hang ? 2.2f + .8f * dice : .95f + .3f * dice;
        a->look.wait = 7 + 8 * dice;
        a->look.side = d.x < 0 && (d.z > 0 || -d.x > -d.z * .4f) ? -1.f : 1.f; /* straight behind: over the left shoulder, the right arm is up */
        a->f.look_yaw = a->look.side * .3f;
        a->f.look_pitch = 0;
        a->f.look_free = (float)hang;
    }
    float* now = a->look.kept;
    if (!(a->look.left > 0 || now[1] > .001f || now[3] > .001f)) {
        a->look.cut = 1;
        for (int i = 0; i < 4; i++) {
            a->f.look[i] = now[i] = 0;
        }
        return;
    }
    if (!may && a->look.cut >= 1 && a->look.left > .7f) {
        a->look.wait = 3; /* hardly seen: another one soon */
    }
    if (!may) {
        a->look.cut = toward(a->look.cut, 0, dt / (a->f.look_free > 0 ? .4f : .15f));
    }
    if (a->look.cut <= 0) {
        a->look.left = 0;
        a->look.cut = 1;
        for (int i = 0; i < 4; i++) {
            a->f.look[i] = now[i] = a->look.v[i] = 0;
        }
        return;
    }
    float yaw = angle_of(d.x, d.z), high = ws_sqrt(d.x * d.x + d.z * d.z), side = a->look.side, near_ = 1 - 1 / (1 + dt * 14);
    if (yaw * side < -.6f) {
        yaw += side * 6.2832f;
    }
    float goal = side * ws_clamp(yaw * side, -.6f, a->f.look_free > 0 ? 3.3f : 2.45f);
    a->f.look_yaw = toward(a->f.look_yaw, a->f.look_yaw + (goal - a->f.look_yaw) * near_, 9 * dt);
    a->f.look_pitch += (ws_clamp(-angle_of(d.y, high), -.5f, .45f) - a->f.look_pitch) * near_;
    for (int i = 0; i < 4; i++) {
        float w = i == 3 && a->f.look_free > 0 ? 5 : FAST[i], k = damp(w * dt), to = a->look.left > 0 ? 1.f : 0.f, e = now[i] - to,
              t = (a->look.v[i] + w * e) * dt;
        a->look.v[i] = (a->look.v[i] - w * t) * k;
        now[i] = to + (e + t) * k;
        a->f.look[i] = now[i] * smooth(a->look.cut);
    }
    a->look.left -= dt;
}

/* Legs and the free arm have weight: when the player speeds up or is braked they lag, swing past and settle. */
static void sway_on(wsa_state_t* a, const swing_view_t* v, int clip, float dt) {
    int loose = v->holds && clip >= 0 && (clip <= WSA_CLIP_b5r || (clip >= WSA_CLIP_low && clip <= WSA_CLIP_gr4) ||
                clip == WSA_CLIP_fallinto || clip == WSA_CLIP_fallloop || clip == WSA_CLIP_calm);
    vec to = NONE;
    if (v->holds && a->moved && dt > .001f) {
        to = ws_mul(ws_sub(a->vel, v->vel), 1 / (dt * 32));
        float l = ws_len(to);
        if (l > 1) {
            to = ws_mul(to, 1 / l);
        }
    }
    a->vel = v->vel;
    a->moved = v->holds;
    a->sway_on = toward(a->sway_on, (float)loose, dt / .3f);
    float h = dt > .034f ? .034f : dt;
    a->sway_v = ws_add(a->sway_v, ws_mul(ws_sub(ws_mul(ws_sub(to, a->sway), 64), ws_mul(a->sway_v, 7)), h));
    a->sway = ws_add(a->sway, ws_mul(a->sway_v, h));
    float l = ws_len(a->sway);
    if (l > 1.2f) {
        a->sway = ws_mul(a->sway, 1.2f / l);
    }
    a->f.sway = ws_mul(a->sway, smooth(a->sway_on) * (a->minimal ? .4f : 1));
}

static int sliding(int clip) { return clip == WSA_CLIP_castskid || (clip >= WSA_CLIP_m_fast && clip <= WSA_CLIP_f_rightt); }
/* Coming down has weight: the harder the landing, the deeper hips and knees give way, and up again. `fall`: the speed one frame ago. */
static void land_on(wsa_state_t* a, const swing_view_t* v, int clip, float fall, float dt) {
    int skid = sliding(clip) && v->holds;
    if (v->events & WS_EV_LAND) {
        a->dip_v += ws_clamp(fall * .018f, .05f, .24f) * (a->minimal ? .45f : wsm_on_ground(v->move) ? .1f : 1) * 2.718f * 12;
        a->f.floor = ws_max(a->f.floor, .01f);
    }
    if (v->full) { /* Full: the knees give over a few frames, not at once */
        a->m.dip = spring(a->m.dip, &a->dip_v, 0, 12, dt);
        a->f.dip = toward(a->f.dip, a->m.dip, 2.2f * dt);
    } else {
        a->f.dip = spring(a->f.dip, &a->dip_v, 0, 12, dt);
    }
    if (a->f.dip < .0005f && a->dip_v < .01f) {
        a->f.dip = a->dip_v = 0;
    }
    a->f.dip = ws_min(a->f.dip, .3f);
    int down = a->f.floor > 0 && (skid || a->f.dip > .02f); /* only after a real landing */
    a->f.floor = toward(a->f.floor, (float)down, dt / (down ? .1f : .3f));
    if (wsm_on_ground(v->move)) { /* Full: a roll has other things on the floor than feet, and its own way down */
        int up = v->move == WSM_g_roll && a->m.age > .6f; /* on the feet again */
        a->f.floor = toward(ws_max(a->f.floor, up ? .01f : 0), up ? 1.f : 0.f, dt / .08f);
        a->dip_v = a->m.dip = 0;
    }
    if (v->holds && !skid) {
        a->f.floor = a->minimal ? toward(a->f.floor, 0, dt / .15f) : 0; /* in the air there is none */
    }
}

/* A web beside or behind the player: a turn towards it from the hips up, or the arm would have to reach through the back. */
static void twist_on(wsa_state_t* a, const swing_view_t* v, float hip, int on, float dt) {
    float goal = 0;
    if (on && v->holds) {
        vec d = qrot(qconj(a->f.lean), ws_sub(a->f.anchor, ws_add(v->pos, ws_mul(a->f.up, hip * 1.4f))));
        float flat = ws_sqrt(d.x * d.x + d.z * d.z), l = ws_len(d), angle = angle_of(d.x, d.z), side = angle < 0 ? -1.f : 1.f;
        if (ws_abs(angle) > 2.6f && a->twist_to * side < 0) { /* straight behind: stay on the side it turned to */
            angle += 6.2832f * -side;
            side = -side;
        }
        float free_ = side > 0 ? a->minimal ? .1f : .7f : 1.1f; /* it is the right arm: there it reaches further round */
        float from = a->minimal ? .2f : .5f;                    /* Minimal has no other hand and no lean to help */
        if (angle * side > free_) {
            goal = side * ws_clamp(angle * side - free_, 0, a->minimal ? 2.6f : 2.1f) * ramp((flat / (l + 1e-3f) - from) / .35f);
        }
    }
    a->twist_to = goal;
    float was = a->f.twist, most = (a->minimal ? 4.5f : 6) * dt;
    a->f.twist = spring(was, &a->twist_v, goal, 13, dt);
    if (ws_abs(a->f.twist - was) > most) {
        a->f.twist = toward(was, a->f.twist, most);
        a->twist_v = ws_clamp(a->twist_v, -6, 6);
    }
}

#define SLIP .2f
#define QUICK 7.f /* of a cross-fade: about 9 degrees a frame at 60, at its fastest half as much again */
static int two_hands(int clip) {
    return (clip >= WSA_CLIP_b1 && clip <= WSA_CLIP_b5r) || clip == WSA_CLIP_up2 || clip == WSA_CLIP_down2 || clip == WSA_CLIP_hang;
}
static int hinge(int j) { return (j >= J_ARM2_L && j <= J_ARM2_R) || (j >= J_LEG2_L && j <= J_LEG2_R); }

static void advance(wsa_state_t* a, const swing_view_t* v, const vec* eye, float hip, int minimal, float dt) {
    int clip = v->clip;
    float blend = v->blend > .02f ? v->blend : clip < 0 ? .25f : .1f, phase = v->phase, time = v->time;
    /* a millionth left over by rounding is no pose to fade from: it once made 12 cm out of nothing, next to the original */
    const int shown = a->upper > 1e-4f || a->lower > 1e-4f, asked = clip;
    if (minimal) { /* one pose for everything, on its own clock: so there is nothing to fade between */
        if (clip == WSA_CLIP_equip && !v->holds) {
            clip = -1;
        }
        if (clip >= 0) {
            clip = WSA_CLIP_calm;
        }
        a->calm_time += dt;
        if (a->calm_time >= CLIP_LEN[WSA_CLIP_calm]) {
            a->calm_time -= CLIP_LEN[WSA_CLIP_calm];
        }
        phase = a->calm_time / CLIP_LEN[WSA_CLIP_calm];
        time = a->clip == WSA_CLIP_calm ? a->clip_time : 0;
        blend = ws_max(blend, .3f);
    }
    int trick = clip >= WSA_CLIP_r0 && clip <= WSA_CLIP_r90b;
    a->missed = trick && (a->missed || (!shown && time > .1f));
    if (a->missed) { /* switched on in the middle of a somersault: there is no way into it, so just a fall */
        clip = WSA_CLIP_fallloop;
        phase = time / CLIP_LEN[clip];
    }
    const int move = a->missed && v->full ? WSM_AIR : v->move, before = a->m.playing;
    if (minimal != a->minimal) { /* changed in mid swing: over to the other without hurry */
        a->minimal = minimal;
        a->settle = .6f;
    }
    if (a->settle > 0) {
        a->settle -= dt;
        blend = ws_max(blend, .3f);
    }
    if (clip >= 0) {
        wsa_body_t next;
        if (move >= 0) { /* Full: its own move */
            wsm_pose(a, move, &next);
            blend = shown ? a->m.blend : ws_max(a->m.blend, .11f);
        } else {
            clip_pose(clip, phase * CLIP_LEN[clip], &next);
        }
        if (move >= 0 ? move != before || a->m.age < a->m.time - .001f : before >= 0 || clip != a->clip || time < a->clip_time - .001f) { /* another clip, or the same one again */
            if (shown) {
                for (int j = 0; j < WSA_JOINTS; j++) {
                    a->off.j[j] = qmul(a->now.j[j], qconj(next.j[j]));
                    float turn = ws_len(way_from(a->now.j[j], next.j[j])); /* a long way round takes longer (a somersault cut short) */
                    a->fade[j] = turn / QUICK > blend && !hinge(j) ? turn / QUICK : blend; /* hinges would bend the wrong way */
                }
                a->since = 0;
                a->off.move = ws_sub(a->now.move, next.move);
                for (int h = 0; h < 2; h++) {
                    a->off.grip[h] = a->now.grip[h] - next.grip[h];
                }
                a->blend = a->left = blend;
            } else { /* from the host's own pose: the ramps below do it */
                a->left = 0;
                a->since = 9;
            }
        }
        a->left = a->left > dt ? a->left - dt : 0;
        a->since = ws_min(a->since + dt, 9);
        float k = a->left > 0 ? smooth(a->left / a->blend) : 0;
        for (int j = 0; j < WSA_JOINTS; j++) {
            float part = a->since < a->fade[j] ? smooth(1 - a->since / a->fade[j]) : 0;
            a->now.j[j] = part > 0 ? qunit(qmul(qmix(ONE, a->off.j[j], part), next.j[j])) : next.j[j];
        }
        a->now.move = ws_add(next.move, ws_mul(a->off.move, k));
        for (int h = 0; h < 2; h++) {
            a->now.grip[h] = ws_01(next.grip[h] + a->off.grip[h] * k);
        }
        a->clip_time = time;
    }
    a->clip = clip;
    a->m.playing = clip >= 0 ? move : WSM_NONE;
    a->m.time = a->m.age;
    a->upper = toward(a->upper, clip >= 0 ? 1.f : 0.f, dt / blend);
    a->lower = toward(a->lower, clip >= 0 && !wsa_clip_data[clip].upper ? 1.f : 0.f, dt / blend);
    if (v->holds) {
        a->f.fwd = v->fwd;
        a->f.up = v->up;
        if (minimal) {
            upright(a, v, dt);
        }
        if (v->full) { /* Full: by the forces too */
            a->f.up = wsm_up(a, v->state, a->f.up);
        }
        lean_on(a, dt);
    }
    a->tilt = toward(a->tilt, clip >= 0 && v->holds ? 1.f : 0.f, dt / .2f);
    int on = clip >= 0 && v->on, two = !minimal && ((two_hands(clip) && !v->full) || v->hand == 1); /* hand 1: both hold it, the right one is the upper one */
    a->slip_left = a->slip_left > dt ? a->slip_left - dt : 0;
    if (on) {
        vec to = v->to;
        if (a->reach[0] <= 0 && a->reach[1] <= 0) {
            a->slip_left = 0;
        } else if (ws_len(ws_sub(to, a->to)) > 1) { /* another web: the arm swings over to it */
            a->slip = ws_sub(a->f.anchor, to);
            a->slip_left = SLIP;
        }
        a->to = to;
        a->f.anchor = ws_add(to, ws_mul(a->slip, smooth(a->slip_left / SLIP)));
    }
    for (int h = 0; h < 2; h++) {
        a->reach[h] = toward(a->reach[h], on && (h == 0 || two) ? 1.f : 0.f, dt / (minimal ? on ? .2f : .4f : !on ? .18f : two ? .3f : .1f));
    }
    if (on) {
        a->f.both = a->reach[0] <= 0 && a->reach[1] <= 0 ? (float)two : toward(a->f.both, (float)two, dt / .2f);
    }

    a->f.calm = minimal;
    a->f.rest = minimal ? 1 : toward(a->f.rest, clip == WSA_CLIP_hang ? 1.f : 0.f, dt / .3f);
    a->f.pose = a->now;
    a->borrow = toward(a->borrow, on && two && !two_hands(clip) ? 1.f : 0.f, dt / .3f); /* both hands in a clip for one: the left arm goes up as the right one does */
    for (int j = J_CLAV_L; a->borrow > 0 && j <= J_WRIST_L; j += 2) {
        quat r = a->now.j[j + 1];
        a->f.pose.j[j] = qmix(a->now.j[j], q4(r.x, -r.y, -r.z, r.w), smooth(a->borrow));
    }
    a->f.pose.grip[0] = mix(a->now.grip[0], a->now.grip[1], smooth(a->borrow));
    if (minimal) {
        static const quat FLAT[2] = { { -.105f, 0, 0, .9945f }, { -.165f, 0, 0, .9863f } }; /* the ankles of the calm pose with both soles level */
        a->f.pose.grip[1] = mix(a->f.pose.grip[1], 1, smooth(a->reach[0]));
        quat level = qmix(ONE, between(Y, qrot(qconj(a->f.lean), Y)), .7f * smooth(a->tilt)); /* the head stays up in a lean: it looks ahead */
        a->f.pose.j[J_HEAD] = qmul(level, a->f.pose.j[J_HEAD]);
        for (int s = 0; s < 2; s++) {
            a->f.pose.j[J_ANKLE_L + s] = qmix(a->f.pose.j[J_ANKLE_L + s], FLAT[s], smooth(a->f.floor));
        }
    }
    a->f.upper = smooth(a->upper);
    a->f.lower = smooth(a->lower);
    a->f.tilt = smooth(a->tilt);
    for (int h = 0; h < 2; h++) {
        a->f.reach[h] = smooth(a->reach[h]);
    }
    look_on(a, v, eye, clip, !two, dt);
    float fall = -a->vel.y;
    sway_on(a, v, clip, dt);
    if (v->full) {
        a->f.sway = NONE; /* Full: wsm_follow() does it for every joint */
        wsm_follow(a, v->state, v->out, clip, dt);
        wsm_look(a, v->state, v->out, dt);
    } else {
        a->f.stretch = 1;
    }
    land_on(a, v, asked, fall, dt);
    twist_on(a, v, hip, on, dt);
    a->f.dt = dt;
    a->f.number++;
}

/* ---- the pose ---- */

typedef struct fit { /* the skeleton in the body's own axes */
    vec   offset[WSA_JOINTS], hold[2], sole[2];
    float hip, head_r, head_top, back;
} fit_t;

static void chain_from(chain_t* c, int from) {
    for (int j = from; j < WSA_JOINTS; j++) {
        int up = PARENT[j];
        quat q = up < 0 ? c->q0 : c->q[up];
        c->q[j] = qunit(qmul(q, c->lq[j]));
        c->p[j] = ws_add(up < 0 ? c->p0 : c->p[up], qrot(q, c->lp[j]));
    }
}

/* Two-bone reach: the wrist goes to `goal`, or as far towards it as the arm is long, the elbow to the side of `out`.
 * Built from nothing, not turned on from the clip's arm: so the arm can't be wrung, whatever the clip does. */
static void reach(chain_t* c, int right, vec goal, vec out, vec line, float how) {
    int a1 = J_ARM1_L + right, a2 = J_ARM2_L + right, wr = J_WRIST_L + right;
    float a = ws_len(c->lp[a2]), b = ws_len(c->lp[wr]);
    if (a < 1e-4f || b < 1e-4f) {
        return;
    }
    vec s = c->p[a1], way_to = ws_sub(goal, s), dir = ws_unit(way_to, Y);
    float d = ws_clamp(ws_len(way_to), ws_abs(a - b) + .15f * ws_min(a, b), (a + b) * .995f);
    float along = (a * a - b * b + d * d) / (2 * d), high = ws_sqrt(a * a - along * along);
    vec aside = ws_unit(ws_sub(out, ws_mul(dir, ws_dot(out, dir))), ws_cross(dir, Z));
    vec x = ws_unit(ws_add(ws_mul(dir, along), ws_mul(aside, high)), dir), fore = ws_unit(ws_sub(ws_mul(dir, d), ws_mul(x, a)), dir);
    /* in the T pose the arm points to the side (x), and the elbow bends it ahead (z) */
    float cosine = ws_clamp(ws_dot(x, fore), -1, 1), ch = ws_sqrt((1 + cosine) / 2), sh = ws_sqrt((1 - cosine) / 2);
    vec z = ws_unit(ws_sub(fore, ws_mul(x, cosine)), ws_mul(aside, -1));
    if (right) {
        x = ws_mul(x, -1);
    }
    quat upper = axes(x, ws_cross(z, x), z), bend = q4(0, right ? sh : -sh, 0, ch);
    c->lq[a1] = qmix(c->lq[a1], qunit(qmul(qconj(c->q[PARENT[a1]]), upper)), how);
    c->lq[a2] = qmix(c->lq[a2], bend, how);
    /* the fist: turned so that the web runs out on the thumb's side, as far as a forearm turns */
    quat arm = qmul(upper, bend);
    vec l = qrot(qconj(arm), line);
    float m2 = ws_sqrt(l.y * l.y + l.z * l.z);
    if (m2 > .15f && l.y > 0) {
        float co = ws_clamp(l.z / m2, -.85f, 1), w = how * ramp((m2 - .15f) / .4f) * (l.z > 0 ? 1 : ws_01(l.y / m2 * 3));
        quat roll = q4(-ws_sqrt((1 - co) / 2), 0, 0, ws_sqrt((1 + co) / 2));
        c->lq[wr] = qmix(c->lq[wr], roll, w);
    }
    chain_from(c, a1);
}

/* Keeps the web hand out of face and hair: near the head it goes round to `side` (-1 right, 1 left) and to the front. From the far
 * side there is no way round: there the arm lets go of the line (*how) and stays where the clip has it. In hip heights from the head. */
static vec clear_of_head(const fit_t* fit, vec o, float side, float front, float* how) {
    float r = fit->head_r, out = ws_sqrt(o.x * o.x + o.z * o.z);
    float level = ramp((o.y + .3f) / .2f) * ramp((fit->head_top + .3f - o.y) / .2f), w = level * ramp((1.6f * r - out) / (.9f * r));
    if (out > .75f * r) {
        *how *= 1 - level * ramp((out / r - .75f) / .25f) * ramp(-.25f - (o.x * side + o.z * front) / out * 2.5f);
    }
    return ws_add(o, ws_v3((side * r * 1.1f - o.x) * w, 0, (front * r * 1.1f - o.z) * w));
}

/* Both hands on it: in front of the forehead, where they leave the eyes free. A web well ahead is held out ahead. */
static vec both_hold(const fit_t* fit, int left, vec line, float arm, float rest) {
    vec chest = ws_v3(0, -.15f, 0), from = ws_sub(fit->hold[left], chest);
    float f = ws_sqrt(line.y * line.y + line.z * line.z), ahead = line.z <= 0 ? 0 : line.y <= 0 ? 1 : ramp((line.z / (f + 1e-5f) - .64f) / .3f);
    vec far_ = ws_add(ws_mul(line, arm * (left ? .72f : .9f)), ws_v3(left ? .05f : -.05f, 0, 0));
    if (line.y < 0 && rest > 0) { /* a web that runs down (standing above it): held in front of the belly, not up at the face */
        float w = rest * ramp(line.y * -2.5f);
        vec low = ws_v3(left ? .05f : -.05f, -.5f, .34f);
        from = ws_add(ws_mul(from, 1 - w), ws_mul(ws_sub(low, chest), w));
        ahead = mix(ahead, ramp(line.z / .6f), w);
    }
    from.x += line.x * .35f;
    if (line.z < 0) {
        from.z += line.z * .47f * fit->back;
    }
    return ws_add(chest, ws_add(ws_mul(from, 1 - ahead), ws_mul(far_, ahead)));
}

/* The arms from one frame to the next: a little behind while they follow a web, and never faster than an arm can be. */
static void arms_on(wsa_state_t* a, chain_t* c, const float how[2]) {
    if (a->arm.number != a->f.number) {
        a->arm.set = a->arm.set && a->f.number - a->arm.number == 1;
        memcpy(a->arm.was, a->arm.now, sizeof a->arm.was);
        a->arm.number = a->f.number;
    }
    for (int i = 0; i < ARM; i++) {
        quat to = c->lq[J_ARM1_L + i];
        if (a->arm.set) {
            float x = a->f.dt / .03f, w = mix(1, 1 - 1 / (1 + x + .48f * x * x), how[!(i & 1)]);
            vec e = way_from(to, a->arm.was[i]);
            float l = ws_len(e), most = (i < 4 ? 20.f : 12.f) * a->f.dt;
            if (l * w > most) {
                w = most / l;
            }
            to = qmix(a->arm.was[i], to, w);
        }
        c->lq[J_ARM1_L + i] = a->arm.now[i] = to;
    }
    a->arm.set = 1;
    chain_from(c, J_ARM1_L);
}

/* One leg bent or stretched until the ankle is at `goal`; the foot stays turned like `foot`, the knee goes on pointing where it did,
 * or, with `off`, along a wall with this normal. */
static void leg_to(chain_t* c, int s, vec goal, quat foot, vec off) {
    int j1 = J_LEG1_L + s, j2 = J_LEG2_L + s, j3 = J_ANKLE_L + s;
    vec h = c->p[j1], k = c->p[j2], at = c->p[j3], to = ws_sub(goal, h);
    float la = ws_len(ws_sub(k, h)), lb = ws_len(ws_sub(at, k)), d = ws_clamp(ws_len(to), ws_abs(la - lb) + .01f * la, (la + lb) * .999f);
    if (la < 1e-4f || lb < 1e-4f) {
        return;
    }
    vec dir = ws_unit(to, ws_v3(0, -1, 0)), was = ws_unit(ws_sub(at, h), dir), knee = ws_sub(k, h), out = ws_sub(knee, ws_mul(was, ws_dot(knee, was)));
    vec ahead = qrot(c->q[J_ROOT], ws_v3(0, 0, .02f * la)); /* a straight leg bends ahead */
    out = ws_add(out, ahead);
    float in = ws_dot(out, off);
    if (in < 0) {
        out = ws_add(ws_sub(out, ws_mul(off, in)), qrot(c->q[J_ROOT], ws_v3(s ? in : -in, 0, 0)));
    }
    out = ws_unit(ws_sub(out, ws_mul(dir, ws_dot(out, dir))), ahead);
    float along = (la * la - lb * lb + d * d) / (2 * d), high = ws_sqrt(la * la - along * along);
    vec bent = ws_add(ws_mul(dir, along), ws_mul(out, high));
    quat q1 = qmul(between(knee, bent), c->q[j1]), q2 = qmul(between(ws_sub(at, k), ws_sub(ws_mul(dir, d), bent)), c->q[j2]);
    c->lq[j1] = qunit(qmul(qconj(c->q[PARENT[j1]]), q1));
    c->lq[j2] = qunit(qmul(qconj(q1), q2));
    c->lq[j3] = qunit(qmul(qconj(q2), foot));
}

/* Full: at a wall. What would be inside it, a foot, a knee or a free hand, is on it. */
static void off_wall(const wsa_state_t* a, chain_t* c, const fit_t* fit, const float used[2]) {
    vec n = a->m.brick_n;
    float w = smooth(a->m.at_wall), hip = fit->hip;
    if (w <= 0) {
        return;
    }
    for (int s = 0; s < 2; s++) {
        vec foot = c->p[J_ANKLE_L + s];
        float in = ws_dot(ws_sub(foot, a->m.brick), n) - .07f * hip, knee = ws_dot(ws_sub(c->p[J_LEG2_L + s], a->m.brick), n) - .07f * hip;
        for (int i = 0; i < 2; i++) {
            vec at = ws_add(foot, qrot(c->q[J_ANKLE_L + s], ws_mul(fit->sole[i], hip)));
            in = ws_min(in, ws_dot(ws_sub(at, a->m.brick), n));
        }
        if (in < 0 || knee < 0) {
            float much = w * ws_01(-ws_min(in, knee) / (.06f * hip));
            leg_to(c, s, ws_add(foot, ws_mul(n, -ws_min(in, 0) * w)), c->q[J_ANKLE_L + s], ws_mul(n, much));
        }
        chain_from(c, J_LEG1_L);
        vec hand = c->p[J_WRIST_L + s];
        float deep = ws_dot(ws_sub(hand, a->m.brick), n) - .05f * hip;
        if (deep < 0 && used[!s] <= 0) {
            vec elbow = ws_add(ws_mul(n, .4f), ws_add(ws_mul(Y, -.6f), qrot(c->q[J_SPINE2], ws_v3(s ? -1.f : 1.f, 0, 0))));
            reach(c, s, ws_add(hand, ws_mul(n, -deep)), elbow, Y, w * ws_01(-deep / (.08f * hip)));
        }
    }
}

/* Hips down by the dip, the lowest foot on the floor, and the legs bent to match: the feet turn as they did, and don't slide. */
static void legs_on(const wsa_state_t* a, chain_t* c, const fit_t* fit, float ground) {
    float hip = fit->hip, low = 9, sink = a->f.dip * hip;
    vec goal[2];
    quat foot[2];
    for (int s = 0; s < 2; s++) {
        goal[s] = c->p[J_ANKLE_L + s];
        foot[s] = c->q[J_ANKLE_L + s];
        for (int i = 0; i < 2; i++) {
            low = ws_min(low, goal[s].y + qrot(foot[s], ws_mul(fit->sole[i], hip)).y - ground);
        }
    }
    for (int s = 0; s < 2 && low > 0; s++) { /* a hand on the floor: no lower than that */
        float y = c->p[J_WRIST_L + s].y - ground - .07f * hip;
        if (y < low) {
            low = y > 0 ? y : 0;
        }
    }
    float lift = -low * smooth(a->f.floor);
    for (int s = 0; s < 2; s++) {
        goal[s].y += lift;
        float least = (ws_len(c->lp[J_LEG2_L + s]) + ws_len(c->lp[J_ANKLE_L + s])) * .36f; /* a knee bends no further */
        float far_ = ws_len(ws_sub(goal[s], ws_add(c->p[J_LEG1_L + s], ws_v3(0, lift - sink, 0))));
        if (far_ < least) {
            sink = sink > least - far_ ? sink - (least - far_) : 0;
        }
    }
    c->lp[J_ROOT] = ws_add(c->lp[J_ROOT], qrot(qconj(c->q0), ws_v3(0, lift - sink, 0)));
    chain_from(c, 0);
    if (sink < 1e-4f) {
        return;
    }
    for (int s = 0; s < 2; s++) {
        leg_to(c, s, goal[s], foot[s], NONE);
    }
    chain_from(c, J_LEG1_L);
}

/* How the look at the camera is shared out, in radians: hips and chest only help when it is far round. Hanging on the web the whole
 * body swivels on it, or the raised arms would be in front of the face. */
typedef struct look_share { float hips, chest, head, eyes; } look_share_t;
static look_share_t look_shares(const wsa_state_t* a) {
    float s = a->f.look_yaw < 0 ? -1.f : 1.f, y = a->f.look_yaw * s;
    float hips = a->f.look_free > 0 ? ws_clamp(y * 1.03f, 0, 3.3f) : ws_clamp((y - .8f) * .5f, 0, .45f), chest = ws_clamp((y - hips - .5f) * .6f, 0, .45f);
    hips *= a->f.look[3] * a->f.tilt;
    chest *= a->f.look[2] * a->f.tilt;
    float head = ws_clamp(y, -.6f, 1.2f + hips + chest); /* never further than the neck can follow by now */
    look_share_t l = { s * hips, s * chest, s * head, s * ws_clamp(y - head, 0, .35f) };
    return l;
}
static float chin(const wsa_state_t* a) { return a->f.look_free > 0 ? .1f : 0; } /* hanging: the head a little down, the eyes up again */
static void turn_head(const wsa_state_t* a, chain_t* c, const look_share_t* l) {
    float side = a->f.look_yaw < 0 ? -1.f : 1.f, w = a->f.look[1];
    quat to = qmul(a->f.lean, qmul(turn_about(Y, l->head), qmul(turn_about(X, a->f.look_pitch + chin(a)), turn_about(Z, -side * .13f)))); /* a little on one side */
    quat turn = qmul(qconj(c->q[J_SPINE2]), to);
    float far_ = ws_len(way_from(turn, ONE));
    if (far_ > 1.23f) { /* 76 degrees is as far as a neck goes */
        turn = qmix(ONE, turn, 1.23f / far_);
    }
    quat neck = qmix(ONE, turn, .42f);
    c->lq[J_NECK] = qmix(c->lq[J_NECK], qunit(neck), w);
    c->lq[J_HEAD] = qmix(c->lq[J_HEAD], qunit(qmul(qconj(neck), turn)), w);
    chain_from(c, J_NECK);
}

/* Full: whatever the floor, a wall or a look wants of them, neck and legs are never faster than a body's. */
static void steady(wsa_state_t* a, chain_t* c) {
    static const int J[8] = { J_NECK, J_HEAD, J_LEG1_L, J_LEG1_R, J_LEG2_L, J_LEG2_R, J_ANKLE_L, J_ANKLE_L + 1 };
    if (a->m.shown.number != a->f.number) {
        a->m.shown.set = a->m.shown.set && a->f.number - a->m.shown.number == 1;
        memcpy(a->m.shown.was, a->m.shown.now, sizeof a->m.shown.was);
        a->m.shown.number = a->f.number;
    }
    float ground = a->f.reach[0] > 0 ? 0 : a->f.dip > 0 ? 1 : a->f.floor; /* only a landing may fold the knees at once */
    for (int i = 0; i < 8; i++) {
        quat to = c->lq[J[i]];
        if (a->m.shown.set) {
            float l = ws_len(way_from(to, a->m.shown.was[i])), most = (i < 2 ? 11.f : 19 + 9 * ground * (1 - .8f * a->m.at_wall)) * a->f.dt;
            if (l > most) {
                to = qmix(a->m.shown.was[i], to, most / l);
            }
        }
        c->lq[J[i]] = a->m.shown.now[i] = to;
    }
    a->m.shown.set = 1;
    chain_from(c, J_NECK);
}

static void put_pose(wsa_state_t* a, const fit_t* fit, const wsa_body_t* host, vec host_hips, quat facing, vec feet, chain_t* c, look_share_t* l) {
    c->q0 = facing;
    c->p0 = feet;
    *l = look_shares(a);
    vec sway = qrot(qconj(a->f.lean), a->f.sway);
    for (int j = 0; j < WSA_JOINTS; j++) {
        int low = j == J_ROOT || j == J_WAIST || j >= J_LEG1_L;
        float w = low ? a->f.lower : a->f.upper;
        quat ours = a->f.pose.j[j];
        if (j == J_ROOT) {
            ours = qmul(turn_about(Y, l->hips + a->f.twist * .64f), ours);
        } else if (j == J_SPINE1 || j == J_SPINE2) {
            ours = qmul(turn_about(Y, l->chest / 2 + a->f.twist * .18f), ours);
        } else if (j == J_LEG1_L || j == J_LEG1_R || (j == J_ARM1_L && a->f.both < 1)) {
            float much = j == J_LEG1_L ? .32f : j == J_LEG1_R ? .24f : .3f * (1 - a->f.both);
            ours = qmul(turn_about(X, -sway.z * much), qmul(turn_about(Z, sway.x * much * .7f), ours));
        }
        c->lp[j] = fit->offset[j];
        if (j == J_ROOT) { /* the whole body: leaning with the web, about the hips */
            quat fix = qmix(ONE, qmul(qconj(c->q0), a->f.lean), a->f.tilt);
            ours = qmul(fix, ours);
            vec p = ws_add(ws_v3(0, fit->hip, 0), qrot(fix, ws_mul(a->f.pose.move, fit->hip)));
            c->lp[j] = ws_add(ws_mul(host_hips, 1 - w), ws_mul(p, w));
        }
        c->lq[j] = qmix(host->j[j], qunit(ours), w);
        if (a->f.dip > 0) { /* the chest goes down with a landing, the arms go out */
            if (j == J_SPINE1) {
                c->lq[j] = qmul(turn_about(X, a->f.dip * 1.3f), c->lq[j]);
            } else if (j == J_HEAD) {
                c->lq[j] = qmul(turn_about(X, -a->f.dip * .8f), c->lq[j]);
            } else if (j == J_ARM1_L || j == J_ARM1_R) {
                c->lq[j] = qmul(turn_about(Z, (j == J_ARM1_L ? 1.7f : -1.7f) * a->f.dip), c->lq[j]);
            }
        }
    }
    chain_from(c, 0);
    if (a->f.dip > 0 || a->f.floor > 0) {
        legs_on(a, c, fit, feet.y);
    }
    if (a->f.look[0] > 0 || a->f.look[1] > 0) {
        turn_head(a, c, l);
    }
    if (a->m.on) { /* Full: it looks where it goes, unless it looks at the camera */
        wsm_head(a, c, 1 - a->f.look[1]);
    }

    float hand_w[2] = { a->f.reach[0] * a->f.upper, a->f.reach[1] * a->f.upper }, used[2] = { 0, 0 }, hip = fit->hip; /* right, left */
    quat chest = c->q[J_SPINE2], out_of = qconj(chest);
    for (int k = 0; k < 2; k++) {
        int right = !k, a1 = J_ARM1_L + right; /* the right arm first */
        float how = hand_w[k];
        if (how <= 0) {
            continue;
        }
        float arm = ws_len(c->lp[a1 + 2]) + ws_len(c->lp[a1 + 4]), side = right ? -1.f : 1.f;
        vec s = c->p[a1], to = ws_sub(a->f.anchor, s);
        float far_ = ws_len(to);
        how *= ws_01(far_ / arm * 2 - 1); /* too near to point at */
        if (how <= 0) {
            continue;
        }
        vec dir = ws_mul(to, 1 / far_), line = qrot(out_of, dir), at = c->p[J_HEAD];
        vec one = ws_mul(qrot(out_of, ws_sub(ws_add(s, ws_mul(dir, arm * .97f * a->f.stretch)), at)), 1 / hip);
        one.x += side * .16f * a->f.rest * ramp((-.45f - line.y) / .4f); /* straight down: beside the hip, not in it */
        float one_how = how;
        one = clear_of_head(fit, one, side * .97f, .22f, &one_how);
        vec goal = ws_add(one, ws_mul(ws_sub(both_hold(fit, k, line, arm / hip, a->f.rest), one), k ? 1 : a->f.both));
        how = k ? how : mix(one_how, how, a->f.both);
        /* behind the back or under the body: let go of the line a little instead of twisting round */
        how *= mix(ws_01((line.z + line.y * .6f + .85f) / .5f), 1, a->f.rest * a->f.both * ramp((-.2f - line.y) / .3f));
        vec elbow = ws_v3(side, -.8f * ws_01(line.z), mix(-.45f, -.1f, a->f.both));
        if (k) { /* the second hand is below the first one, seen along the web */
            float over = ws_dot(ws_sub(goal, ws_mul(qrot(out_of, ws_sub(c->p[J_WRIST_R], at)), 1 / hip)), line) + .04f;
            if (over > 0) {
                goal = ws_sub(goal, ws_mul(line, over * a->f.both));
            }
        }
        if (a->f.calm) { /* Minimal: up to the web and down again in front of the body, not the short way behind the back */
            vec from = ws_mul(qrot(out_of, ws_sub(s, at)), 1 / hip), up = ws_sub(goal, from),
                hang = ws_sub(ws_mul(qrot(out_of, ws_sub(c->p[a1 + 4], at)), 1 / hip), from);
            float la = ws_len(up), lb = ws_len(hang), w = how, bow = (1 - ws_dot(up, hang) / (la * lb + 1e-5f)) * w * (1 - w);
            vec way = ws_add(ws_add(ws_mul(up, w * w / (la + 1e-5f)), ws_mul(hang, (1 - w) * (1 - w) / (lb + 1e-5f))), ws_v3(side * .5f * bow, 0, bow * 1.2f));
            goal = ws_add(from, ws_mul(ws_unit(way, Z), mix(lb, la, w)));
            how = ramp(w * 4);
        }
        vec ball = ws_v3(0, .1f, 0), off = ws_sub(goal, ball); /* wherever that is: not in the head */
        float room = fit->head_r * 1.28f;
        if (ws_len(off) < room) {
            goal = ws_add(ball, ws_mul(ws_unit(off, Z), room));
        }
        reach(c, right, ws_add(at, qrot(chest, ws_mul(goal, hip))), qrot(chest, elbow), dir, how);
        used[k] = how;
    }
    if (a->m.on) {
        off_wall(a, c, fit, used);
        steady(a, c);
    }
    arms_on(a, c, used);
}

/* ---- public ---- */

/* A body's own axes (x left, y up, z forward) <-> the public ones (+X right, +Y forward, +Z up): the same turn both ways. */
static vec swap(vec a) { return ws_v3(-a.x, a.z, a.y); }
static vec from_body(const float a[3]) { return swap(ws_v3(a[0], a[1], a[2])); }
static quat body_quat(const float q[4]) { return q4(-q[0], q[2], q[1], q[3]); }
static void put_local(float o[4], quat q) { o[0] = -q.x; o[1] = q.z; o[2] = q.y; o[3] = q.w; }
static void put_world(float o[4], quat q) { /* public world <- solver world <- body <- public body */
    static const quat S = { .70710678f, 0, 0, .70710678f }, L = { 0, -.70710678f, -.70710678f, 0 };
    q = qunit(qmul(S, qmul(q, L)));
    float s = q.w < 0 ? -1.f : 1.f;
    o[0] = q.x * s; o[1] = q.y * s; o[2] = q.z * s; o[3] = q.w * s;
}

void wsa_params_defaults(wsa_params_t* p) {
    if (p) {
        p->style = WSA_FULL;
        p->look_at_camera = 1;
    }
}

const char* wsa_joint_name(wsa_joint_t j) {
    static const char* const NAME[WSA_JOINTS] = {
        "Hips", "Spine", "Chest", "Neck", "Head", "Pelvis", "Clavicle_L", "Clavicle_R", "UpperArm_L", "UpperArm_R",
        "Forearm_L", "Forearm_R", "Hand_L", "Hand_R", "Thigh_L", "Thigh_R", "Shin_L", "Shin_R", "Foot_L", "Foot_R"
    };
    return (unsigned)j < WSA_JOINTS ? NAME[j] : "?";
}
int wsa_joint_parent(wsa_joint_t j) { return (unsigned)j < WSA_JOINTS ? PARENT[j] : -1; }

void wsa_skeleton_default(wsa_skeleton_t* k, float height_m) {
    /* for 1.8 m, from common body proportions; the same numbers as OFFSET in tools/rig.py, there with x to the left, y up */
    static const float AT[WSA_JOINTS][3] = {
        { 0, 0, .95f }, { 0, 0, .06f }, { 0, 0, .20f }, { 0, 0, .27f }, { 0, .01f, .10f }, { 0, 0, 0 },
        { -.03f, 0, .235f }, { .03f, 0, .235f }, { -.16f, 0, .02f }, { .16f, 0, .02f }, { -.29f, 0, 0 }, { .29f, 0, 0 },
        { -.26f, 0, 0 }, { .26f, 0, 0 }, { -.095f, 0, -.02f }, { .095f, 0, -.02f }, { 0, 0, -.43f }, { 0, 0, -.43f }, { 0, 0, -.42f }, { 0, 0, -.42f }
    };
    static const wsa_skeleton_t REST = {
        { { 0, 0, 0 } }, .15f, .22f, { { .09f, .11f, .33f }, { -.08f, .16f, .24f } }, .5f, { 0, -.06f, -.084f }, { 0, .17f, -.084f }
    };
    if (!k) {
        return;
    }
    float size = height_m > 0.3f && height_m < 30 ? height_m / 1.8f : 1;
    *k = REST;
    for (int j = 0; j < WSA_JOINTS; j++) {
        for (int i = 0; i < 3; i++) {
            k->offset[j][i] = AT[j][i] * size;
        }
    }
}

void wsa_state_init(wsa_state_t* a) {
    if (!a) {
        return;
    }
    memset(a, 0, sizeof *a);
    a->ready = 1;
    a->pick.id = a->pick.shown = a->pick.skid = a->clip = NO_CLIP;
    a->pick.side = SIDE_UNSET;
    a->pick.seed = 0x5eb5eb;
    a->look.wait = 3;
    a->look.cut = 1;
    a->f.stretch = 1;
    a->m.move = a->m.playing = WSM_NONE;
    a->m.seed = 0x51de5;
    a->m.last[0] = a->m.last[1] = a->m.last[2] = WSM_NONE;
    a->m.felt = Y;
    a->m.gaze = FORWARD;
    a->f.lean = a->lean_to = ONE;
    a->f.up = Y;
    a->f.fwd = FORWARD;
    for (int j = 0; j < WSA_JOINTS; j++) {
        a->off.j[j] = a->now.j[j] = a->f.pose.j[j] = ONE;
    }
}

static void read_skeleton(const wsa_skeleton_t* k, fit_t* fit) {
    for (int j = 0; j < WSA_JOINTS; j++) {
        fit->offset[j] = from_body(k->offset[j]);
    }
    fit->hip = ws_max(fit->offset[J_ROOT].y, .01f);
    fit->hold[0] = from_body(k->hold[0]);
    fit->hold[1] = from_body(k->hold[1]);
    fit->sole[0] = from_body(k->heel);
    fit->sole[1] = from_body(k->toe);
    fit->head_r = k->head_radius;
    fit->head_top = k->head_top;
    fit->back = k->hold_back;
}

/* The host's own pose, or standing with the arms down. */
static vec read_host(const wsa_host_pose_t* host, const fit_t* fit, wsa_body_t* b) {
    vec hips = fit->offset[J_ROOT];
    for (int j = 0; j < WSA_JOINTS; j++) {
        b->j[j] = ONE;
    }
    b->move = NONE;
    b->grip[0] = b->grip[1] = .35f;
    if (!host) {
        for (int s = 0; s < 2; s++) {
            b->j[J_ARM1_L + s] = turn_about(Z, s ? 1.36f : -1.36f);
            b->j[J_ARM2_L + s] = turn_about(Y, s ? .26f : -.26f);
        }
        return hips;
    }
    for (int j = 0; j < WSA_JOINTS; j++) {
        quat q = body_quat(host->rot[j]);
        if (ws_abs(q.x) < 4 && ws_abs(q.y) < 4 && ws_abs(q.z) < 4 && ws_abs(q.w) < 4) { /* false for NaN */
            b->j[j] = qunit(q);
        }
    }
    vec h = from_body(host->hips);
    b->grip[0] = ws_01(host->grip[1]);
    b->grip[1] = ws_01(host->grip[0]);
    return ws_usable(h) ? h : hips;
}

void wsa_step(const wsa_params_t* params, const wsa_input_t* in, wsa_state_t* a, wsa_output_t* out) {
    if (!in || !a || !out || !in->swing_input || !in->swing_state || !in->swing) {
        return;
    }
    const ws_state_t* w = in->swing_state;
    const ws_output_t* o = in->swing;
    wsa_params_t p;
    wsa_params_defaults(&p);
    if (params) {
        p = *params;
    }
    if (!a->ready) {
        wsa_state_init(a); /* a zeroed state */
    }
    wsa_skeleton_t generic;
    fit_t fit;
    if (!in->skeleton) {
        wsa_skeleton_default(&generic, in->swing_input->body_height_m);
    }
    read_skeleton(in->skeleton ? in->skeleton : &generic, &fit);

    /* the clip is followed in every style, so that a change of style fits what is going on */
    pick_clip(a, in->swing_input, w);
    float age = 0, phase = 0;
    int shown = a->pick.shown;
    if (shown >= 0) {
        age = since(w, a->pick.t);
        phase = a->pick.from + age / CLIP_LEN[shown];
        phase = a->pick.loops ? ws_mod(phase, 1) : ws_01(phase);
    }
    swing_view_t v;
    memset(&v, 0, sizeof v);
    v.clip = v.move = NO_CLIP;
    v.state = w;
    v.out = o;
    v.pos = ws_from_host(o->pos);
    v.vel = ws_from_host(o->vel);
    v.fwd = ws_from_host(o->fwd);
    v.up = ws_from_host(o->up);
    if (p.style != WSA_OFF) {
        v.holds = o->holds_player;
        v.clip = shown;
        v.phase = phase;
        v.time = age;
        v.blend = a->pick.blend;
        v.on = o->web_on;
        v.hand = o->web_on && p.style != WSA_MINIMAL ? o->web_hand : 0;
        v.to = ws_from_host(o->web_anchor);
        v.events = o->events;
    }
    int looks = in->eye && p.look_at_camera && (p.style == WSA_FULL || p.style == WSA_CLASSIC);
    vec eye = looks ? ws_from_host(in->eye) : v.pos;
    int see = looks && ws_usable(eye);
    float dt = in->swing_input->dt_sec;
    dt = ws_finite(dt) ? ws_clamp(dt, 0, .1f) : 0;
    v.full = p.style == WSA_FULL;
    if (!v.full) {
        wsm_off(a);
    } else {
        fit.hold[0] = ws_v3(-.07f, .43f, .09f); /* both hands on it: high, one above the other, the face free */
        fit.hold[1] = ws_v3(.05f, .20f, .17f);
        v.move = dt > 0 ? wsm_choose(a, w, o, shown, dt) : a->m.move;
        if (v.move >= 0 && v.clip < 0) {
            v.clip = WSA_CLIP_m_fast; /* a landing goes on after the swing is over: something on the ground */
        }
    }
    if (dt > 0) { /* else nothing moves on: the last pose stays, at the player's place */
        advance(a, &v, see ? &eye : 0, fit.hip, p.style == WSA_MINIMAL, dt);
    }

    wsa_body_t host;
    vec host_hips = read_host(in->host, &fit, &host), feet = ws_from_host(in->pos), fwd = ws_from_host(in->fwd);
    feet = ws_usable(feet) ? feet : v.pos;
    fwd = ws_unit(ws_flat(ws_usable(fwd) ? fwd : FORWARD), FORWARD);
    quat facing = axes(ws_cross(Y, fwd), Y, fwd);
    chain_t c;
    look_share_t look = { 0, 0, 0, 0 };
    memset(out, 0, sizeof *out);
    out->active = a->f.upper > 0 || a->f.lower > 0 || a->f.dip > 0;
    if (out->active) {
        put_pose(a, &fit, &host, host_hips, facing, feet, &c, &look);
    } else {
        a->arm.set = 0;
        c.q0 = facing;
        c.p0 = feet;
        for (int j = 0; j < WSA_JOINTS; j++) {
            c.lq[j] = host.j[j];
            c.lp[j] = j ? fit.offset[j] : host_hips;
        }
        chain_from(&c, 0);
    }
    for (int j = 0; j < WSA_JOINTS; j++) {
        put_local(out->rot[j], qunit(c.lq[j]));
        put_world(out->world_rot[j], c.q[j]);
        ws_to_host(out->world_pos[j], c.p[j]);
    }
    memcpy(out->hips, out->world_pos[J_ROOT], sizeof out->hips);
    memcpy(out->hips_rot, out->world_rot[J_ROOT], sizeof out->hips_rot);
    for (int h = 0; h < 2; h++) {
        int right = !h;
        vec along = qrot(c.q[J_WRIST_L + right], ws_v3(right ? -.06f : .06f, 0, 0));
        ws_to_host(out->web_hand[h], ws_add(c.p[J_WRIST_L + right], ws_mul(along, fit.hip)));
        out->grip[h] = mix(host.grip[right], a->f.pose.grip[right], a->f.upper);
    }
    wsm_hands(a, out->grip, out);
    out->load = a->m.on ? a->m.load : 0;
    out->move_name = a->m.on && a->m.playing >= 0 ? a->m.playing < WSM_COUNT ? wsm_move_data[a->m.playing].name : "air" : "";
    out->eye_yaw = look.eyes * a->f.look[0];
    out->eye_up = chin(a) * a->f.look[0];
    out->upper = a->f.upper;
    out->lower = a->f.lower;
    out->clip = p.style == WSA_OFF ? NO_CLIP : shown < 0 && v.full ? NO_CLIP : a->clip;
    out->clip_name = out->clip >= 0 ? CLIP_NAME[out->clip] : "";
    out->clip_time = age;
    out->clip_phase = phase;
    out->clip_blend = a->pick.blend;
    out->clip_loops = a->pick.loops;
}
