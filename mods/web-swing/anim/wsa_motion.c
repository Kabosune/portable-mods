// SPDX-License-Identifier: GPL-3.0-only
/*
 * wsa_motion.c - See wsa_motion.h. The movement is read, never written, and no rays are cast: everything here comes
 * from the swing's state, so it cannot change the feel. Speeds go through curves that flatten out, so nothing
 * depends on how fast the swing may get.
 *
 * Solver axes (Y-up); a body's own axes are x = its left, y = up, z = forward.
 */
#include "wsa_motion.h"

#define GRAVITY 18.f /* the swing's, m/s2 */

static const float DEGREE = WS_PI / 180;

static float dice(wsa_state_t* a) { /* not the ported player's own, whose order has to stay the original's */
    a->m.seed = a->m.seed * 1664525u + 1013904223u;
    return (float)(a->m.seed >> 8) * (1.0f / 16777216.0f);
}
static float length_of(int move) { return move >= 0 && move < WSM_COUNT ? wsm_move_data[move].seconds : 0; }
static int is_swing(int m) { return m >= WSM_s_tap && m <= WSM_s_skim; }
static int is_cast(int m) { return m >= WSM_c_one && m <= WSM_c_low; }
static int is_trick(int m) { return m >= WSM_t_layout && m <= WSM_t_hop; }
int wsm_on_ground(int m) { return m >= WSM_g_soft && m <= WSM_g_roll; }

/* ---- which move ---- */

static int start(wsa_state_t* a, int move, float blend, float rate) {
    a->m.move = move;
    a->m.age = 0;
    a->m.blend = blend;
    a->m.rate = rate;
    return move;
}
static int go_on(wsa_state_t* a, int move, float blend) { return a->m.move == move ? move : start(a, move, blend, 1); }

/* The trick has to fit the place on the arc, be over before the ground comes, and not be one of the last three. */
static int pick_trick(wsa_state_t* a, const ws_state_t* w) {
    enum { PORTED = WSM_COUNT + 1 }; /* the ported clip for this place on the arc is one of the choices */
    static const int TOP[] = { WSM_t_layout, WSM_t_rest, WSM_t_cork, WSM_t_wheel, WSM_t_double, PORTED },
                     UP[] = { WSM_t_layout, WSM_t_cork, WSM_t_gainer, WSM_t_double, WSM_t_wheel, WSM_t_grab, PORTED },
                     BOTTOM[] = { WSM_t_stride, WSM_t_barrel, WSM_t_grab, WSM_t_reach, WSM_t_gainer, PORTED },
                     DOWN[] = { WSM_t_reach, WSM_t_barrel, WSM_t_stride, PORTED },
                     TAP[] = { WSM_t_gainer, WSM_t_grab, WSM_t_wheel, WSM_t_layout, WSM_t_cork };
    static const struct { const int* list; int n; } PLACE[5] = { { TOP, 6 }, { UP, 7 }, { BOTTOM, 6 }, { DOWN, 4 }, { TAP, 5 } };
    float arc = w->show.arc, high = w->ground < 99 ? ws_max(w->ground, 0) : 99, rise = w->v.y;
    float air = (rise + ws_sqrt(rise * rise + 2 * GRAVITY * high)) / GRAVITY; /* until the ground is there */
    int at = w->last_release == WS_RELEASE_TAP ? 4 : w->show.over_edge || arc > 60 ? 0 : arc > 20 ? 1 : arc > -22 ? 2 : 3;
    int fits[8], n = 0;
    for (int i = 0; i < PLACE[at].n; i++) {
        int id = PLACE[at].list[i];
        float need = id == PORTED ? 1.6f : length_of(id);
        if (need / 1.35f + .25f < air && id != a->m.last[0] && id != a->m.last[1] && id != a->m.last[2]) {
            fits[n++] = id;
        }
    }
    int id = n ? fits[(int)(dice(a) * .9999f * (float)n)] : WSM_t_hop;
    if (id != WSM_t_hop) {
        a->m.last[2] = a->m.last[1];
        a->m.last[1] = a->m.last[0];
        a->m.last[0] = id;
    }
    if (id == PORTED) {
        a->m.ported = 1;
        a->m.move = WSM_NONE;
        return WSM_NONE;
    }
    return start(a, id, .12f, ws_clamp(length_of(id) / ws_max(air - .3f, .1f), 1, 1.35f));
}
static void pick_swing(wsa_state_t* a) { /* never the same one twice in a row */
    int id = (int)(dice(a) * 4.9999f);
    a->m.swing = WSM_s_tap + (id >= a->m.swing - WSM_s_tap ? id + 1 : id);
    a->m.low = dice(a) < .5f ? WSM_s_low : WSM_s_skim;
}

/* The place on the arc as the time of a swing: 0 caught, .44 the bottom, 1 the top. It moves on a little by itself where the
 * arc hardly does (just caught, and at the top), follows a fast swing at once, and goes back slowly. */
static void arc_on(wsa_state_t* a, const ws_state_t* w, float dt) {
    float deg = w->deg, speed = ws_len(ws_sub(w->v, w->web.va)), age = (float)(w->now - w->web.t);
    float to = deg < 0 ? .44f * (1 + deg / 78) : .44f + .5f * deg / 62;
    to += .12f * ws_01((deg - 18) / 30) * ws_01(1.4f - speed / 14);
    to = ws_clamp(ws_max(to, ws_min(.2f, (age - .35f) * .2f)), 0, 1);
    float step = (to - a->m.u) * (1 - ws_exp(-14 * dt));
    a->m.u += ws_clamp(step, -1.1f * dt, (a->m.swing == WSM_s_twirl ? .8f : 4.5f) * dt); /* a whole turn takes its time */
}

int wsm_choose(wsa_state_t* a, const ws_state_t* w, const ws_output_t* o, int clip, float dt) {
    int threw = 0, let_go = 0, jumped = 0, slid = 0, move = a->m.move;
    for (int i = 0; i < w->show.cues && w->show.ran; i++) {
        threw |= w->show.cue[i] == WS_CUE_THROW;
        let_go |= w->show.cue[i] == WS_CUE_RELEASE;
        jumped |= w->show.cue[i] == WS_CUE_JUMP;
        slid |= w->show.cue[i] == WS_CUE_SKID;
    }
    if (!a->m.on) { /* switched on just now */
        a->m.on = 1;
        a->m.ported = 0;
        move = a->m.move = WSM_NONE;
        a->m.set = a->m.known = 0;
        if (a->m.swing < WSM_s_tap || a->m.swing > WSM_s_twirl) {
            pick_swing(a);
        }
    }
    a->m.age += dt * a->m.rate;
    a->m.clock += dt;
    if (a->m.clock > 1000) {
        a->m.clock -= 1000;
    }
    if (threw) {
        pick_swing(a);
        a->m.u = 0;
        a->m.air = (int)(dice(a) * 3.9999f);
    }
    if (o->web_on) {
        arc_on(a, w, dt);
    }
    if (!let_go && !(clip >= WSA_CLIP_r0 && clip <= WSA_CLIP_r90b)) {
        a->m.ported = 0;
    }
    float fall = ws_max(-a->m.vel.y, 0), quick = 1 + .35f * a->m.wind; /* fall: the speed one frame ago */
    ws_vec3_t v = ws_from_host(o->vel);
    float level = ws_len(ws_flat(v)), left = length_of(move) - a->m.age;

    if (clip < 0 || clip == WSA_CLIP_equip) { /* the host has the player */
        if (o->events & WS_EV_LAND) {
            return fall > 15 && level > 2.5f ? start(a, WSM_g_roll, .07f, 1) : fall > 15 ? start(a, WSM_g_hard, .07f, 1) : fall > 4 ? start(a, WSM_g_soft, .07f, 1) : (a->m.move = WSM_NONE);
        }
        if (wsm_on_ground(move) && left > .12f && o->mode <= WS_READY && !(move != WSM_g_roll && a->m.age > .2f && level > 1.2f) && ws_abs(v.y) < 3) {
            return move;
        }
        return a->m.move = WSM_NONE;
    }
    if (clip >= WSA_CLIP_m_fast && clip <= WSA_CLIP_f_rightt) {
        vec ahead = ws_unit(ws_flat(w->fwd), FORWARD);
        vec way = ws_unit(ws_flat(v), ahead), turn = ws_unit(ws_flat(w->cam_f), ahead); /* a skid turns to the camera: no rolling sideways */
        if (slid && fall > 13 && ws_dot(way, ahead) > .7f && ws_dot(way, turn) > .8f && (fall > 22 || dice(a) < .6f)) {
            return start(a, WSM_g_roll, .07f, ws_clamp(level / 14, 1, 1.35f));
        }
        return move == WSM_g_roll && left > .1f ? move : (a->m.move = WSM_NONE);
    }
    if (clip == WSA_CLIP_wall) {
        return a->m.move = WSM_NONE;
    }
    if (o->web_on) {
        if (threw) {
            return start(a, w->show.throw_ground < 1 ? WSM_c_low : w->web.hand ? WSM_c_two : WSM_c_one + (int)(dice(a) * 2.9999f), .07f, quick);
        }
        if (is_cast(move) && left > .06f) {
            return move;
        }
        if (clip == WSA_CLIP_hang) {
            return go_on(a, w->web.hand ? WSM_h_two : WSM_h_one, .55f);
        }
        return go_on(a, a->pick.low ? a->m.low : a->m.swing, is_cast(move) ? .25f : .45f);
    }
    if (let_go) {
        return pick_trick(a, w);
    }
    if (jumped) {
        return start(a, WSM_a_leap, .08f, 1);
    }
    if (a->m.ported) {
        return WSM_NONE;
    }
    if ((is_trick(move) || move == WSM_a_leap) && left > .28f) {
        return move;
    }
    return go_on(a, WSM_AIR, move == WSM_NONE ? .5f : .3f);
}

void wsm_off(wsa_state_t* a) {
    a->m.on = a->m.set = a->m.known = a->m.ported = 0;
    a->m.move = WSM_NONE;
}

/* ---- the pose of a move ---- */

static void mix_pose(wsa_body_t* p, const wsa_body_t* q, float t, int root) {
    if (t <= 0) {
        return;
    }
    for (int j = root ? 0 : 1; j < WSA_JOINTS; j++) {
        p->j[j] = qmix(p->j[j], q->j[j], t);
    }
    p->move = ws_add(p->move, ws_mul(ws_sub(q->move, p->move), t));
    for (int h = 0; h < 2; h++) {
        p->grip[h] = mix(p->grip[h], q->grip[h], t);
    }
}
static void key_pose(int move, float t, wsa_body_t* p) {
    const wsm_move_data_t* d = &wsm_move_data[move];
    float x = t / d->seconds;
    wsa_key_pose(&d->keys, wsm_move_key, x, p);
}
static void mirror(wsa_body_t* p) { /* left and right swapped */
    wsa_body_t o = *p;
    for (int j = 0; j < WSA_JOINTS; j++) {
        int from = j < WSA_CLAVICLE_L ? j : j ^ 1; /* left ones are even, right ones odd */
        quat q = o.j[from];
        p->j[j] = q4(q.x, -q.y, -q.z, q.w);
    }
    p->move.x = -o.move.x;
    p->grip[0] = o.grip[1];
    p->grip[1] = o.grip[0];
}

void wsm_pose(const wsa_state_t* a, int move, wsa_body_t* p) {
    wsa_body_t other;
    if (move != WSM_AIR) {
        key_pose(move, is_swing(move) ? a->m.u : a->m.age, p);
        if (is_trick(move) || move == WSM_a_leap) { /* the legs feel for the ground, the turn goes on */
            key_pose(WSM_a_brace, a->m.clock, &other);
            mix_pose(p, &other, a->m.brace * .8f, 0);
        }
        return;
    }
    /* flying: going up, over the top, falling, diving; two of them at a time */
    float v = a->m.rise;
    int fall = a->m.air & 1 ? WSM_a_side : WSM_a_fall, dive = a->m.air & 2 ? WSM_a_dive : WSM_a_spread;
    int from, to;
    float t;
    if (v > 2) {
        from = WSM_a_float, to = WSM_a_rise, t = ramp((v - 2) / 7);
    } else if (v > -20) {
        from = WSM_a_float, to = fall, t = ramp((-v - 1) / 9);
    } else {
        from = fall, to = dive, t = ramp((-v - 23) / 9);
    }
    key_pose(from, a->m.clock, p);
    if (t > 0) {
        key_pose(to, a->m.clock, &other);
        mix_pose(p, &other, t, 1);
    }
    if (a->m.brace > 0) {
        key_pose(WSM_a_brace, a->m.clock, &other);
        mix_pose(p, &other, a->m.brace, 1);
    }
    if (a->m.air == 1 || a->m.air == 2) {
        mirror(p);
    }
}

/* ---- weight ---- */

/* A body on a rope lines up with what it feels, gravity and the pull together, not only with the rope. */
vec wsm_up(const wsa_state_t* a, const ws_state_t* w, vec up) {
    if (!w->web_on || !a->m.known) {
        return up;
    }
    vec felt = ws_unit(a->m.felt, up);
    float with = .38f * ws_01((float)(w->now - w->web.t) * 3) * ws_01(ws_dot(felt, up) + .3f);
    return ws_unit(ws_add(ws_mul(up, 1 - with), ws_mul(felt, with)), up);
}

/* Lengths of time over which things even out: the same at every frame rate. */
static float ease_in(float speed, float dt) { return 1 - ws_exp(-speed * dt); }

/* The turn that swings a limb pointing along `limb` towards a force, at most `most` radians. */
static vec pushed(vec limb, vec force, float much, float most) {
    vec r = ws_mul(ws_cross(limb, force), much);
    float l = ws_len(r);
    return l > most ? ws_mul(r, most / l) : r;
}
static quat small_turn(vec r) { /* a turn by |r| about r */
    float l = ws_len(r);
    return l > 1e-5f ? turn_about(ws_mul(r, 1 / l), l) : ONE;
}
static float wave(float t, float speed, float shift) { return ws_sin(ws_mod(t * speed + shift, 2 * WS_PI)); }

static void forces(wsa_state_t* a, const ws_state_t* w, const ws_output_t* o, float dt) {
    vec v = ws_from_host(o->vel);
    int held = o->holds_player;
    if (!a->m.known || !held || !a->m.held) { /* no history: standing still on the ground */
        a->m.vel = v;
    }
    a->m.known = 1;
    a->m.held = held;
    vec acc = ws_mul(ws_sub(v, a->m.vel), 1 / ws_max(dt, .001f));
    float l = ws_len(acc);
    acc = ws_mul(acc, 1 / (1 + l / 90)); /* a crash is not a hundred times a turn */
    vec felt = held ? ws_mul(ws_add(acc, ws_v3(0, GRAVITY, 0)), 1 / GRAVITY) : Y;
    a->m.felt = ws_add(a->m.felt, ws_mul(ws_sub(felt, a->m.felt), ease_in(13, dt)));
    float pull = ws_dot(a->m.felt, ws_unit(a->f.up, Y));
    a->m.load = spring(a->m.load, &a->m.load_v, ws_clamp(pull - 1, -1, 2.5f), 15, dt);
    float speed = held ? ws_len(v) : 0;
    a->m.wind += (speed / (speed + 30) - a->m.wind) * ease_in(5, dt);
    a->m.rise += (v.y - a->m.rise) * ease_in(9, dt);
    float side = w->web_on && !w->web.tow ? ws_clamp(w->show.roll / 50, -1, 1) * (a->pick.low ? .5f : 1) : 0;
    a->m.side = spring(a->m.side, &a->m.side_v, side, 7, dt);
    /* the ground is coming */
    float until = w->ground / ws_max(-v.y, .1f), ready = w->mode == WS_AIR && v.y < -2 ? ramp((.62f - until) / .4f) : 0;
    a->m.brace = toward(a->m.brace, ready, dt * (ready > a->m.brace ? 4.5f : 6));
    a->m.vel = v;
}

/* How fast each joint follows (1/s) and how much it swings over: from the middle of the body outwards ever later and looser. */
static const struct { float speed, damping; } LOOSE[WSA_JOINTS] = {
    { 0, 0 }, { 30, .85f }, { 25, .8f }, { 20, .8f }, { 18, .8f }, { 28, .85f }, { 27, .8f }, { 27, .8f }, { 20, .66f }, { 20, .66f },
    { 17, .62f }, { 17, .62f }, { 15, .55f }, { 15, .55f }, { 21, .7f }, { 21, .7f }, { 17, .64f }, { 17, .64f }, { 15, .58f }, { 15, .58f }
};
static int knee(int j) { return j == WSA_SHIN_L || j == WSA_SHIN_R; }
static int elbow(int j) { return j == WSA_FOREARM_L || j == WSA_FOREARM_R; }

static quat hinge_on(int j, quat q) { /* a knee or elbow only bends one way: what the spring made of it, put back on its axis */
    float bent = 2 * angle_of(knee(j) ? q.x : j == WSA_FOREARM_L ? -q.y : q.y, q.w);
    bent = ws_clamp(bent > WS_PI ? bent - 2 * WS_PI : bent, .03f, 2.6f);
    return knee(j) ? turn_about(X, bent) : turn_about(Y, j == WSA_FOREARM_L ? -bent : bent);
}

void wsm_follow(wsa_state_t* a, const ws_state_t* w, const ws_output_t* o, int clip, float dt) {
    wsa_body_t* p = &a->f.pose;
    forces(a, w, o, dt);
    a->f.stretch = 1;
    if (clip < 0 && a->upper <= 0 && a->lower <= 0) {
        a->m.set = 0;
        return;
    }
    const int ground = wsm_on_ground(a->m.move) || o->mode == WS_SKID || (o->web_towing && o->ground_m < 1), web = o->web_on,
              hang = a->m.move == WSM_h_one || a->m.move == WSM_h_two;
    const float free_ = ground || !o->holds_player ? 0 : 1, t = a->m.clock, load = a->m.load, heavy = ws_01(load / 1.6f), light = ws_01(-load / .8f) * (web ? 1.f : 0.f);
    vec add[WSA_JOINTS];
    memset(add, 0, sizeof add);

    /* not only on the web: letting go, the hips swing back by themselves */
    p->j[WSA_HIPS] = qmul(p->j[WSA_HIPS], small_turn(ws_v3(0, -.20f * a->m.side, .26f * a->m.side)));
    if (web && !ground) {
        /* the web arm: the throw snaps out, the web pulls back, and hangs on a straight arm under load */
        float age = o->web_age_sec, catch_ = ramp((age - .07f) / .07f) * ramp((.42f - age) / .26f);
        a->f.stretch = 1 - .24f * catch_ - .10f * light * ramp((age - .3f) / .3f);
        /* under load the shoulder is drawn up, the body gets long, the free arm heavy; without it everything floats and folds */
        add[WSA_CLAVICLE_R].z -= .20f * heavy;
        add[WSA_SPINE].x += -.07f * heavy + .12f * light;
        add[WSA_CHEST].x += -.05f * heavy + .08f * light;
        add[WSA_CHEST].z += .09f * heavy;
        add[WSA_UPPER_ARM_L].z += -.22f * heavy + .16f * light;
        add[WSA_THIGH_L].x += .16f * heavy - .20f * light;
        add[WSA_THIGH_R].x += .16f * heavy - .16f * light;
        add[WSA_SHIN_L].x += -.35f * heavy + .25f * light;
        add[WSA_SHIN_R].x += -.35f * heavy + .25f * light;
        /* a turn: the hips swing out, the chest stays up, the inside leg folds */
        float s = a->m.side, l = ws_max(-s, 0), r = ws_max(s, 0);
        add[WSA_SPINE].z -= .13f * s;
        add[WSA_CHEST].z -= .13f * s;
        add[WSA_CHEST].y -= .12f * s;
        add[WSA_THIGH_L].z += .20f * r;
        add[WSA_THIGH_R].z -= .20f * l;
        add[WSA_THIGH_L].x -= .25f * l;
        add[WSA_THIGH_R].x -= .25f * r;
        add[WSA_SHIN_L].x += .40f * l;
        add[WSA_SHIN_R].x += .40f * r;
    }
    if (free_ > 0) { /* never quite still: breath, balance, and the wind in loose limbs */
        float calm = hang ? .6f : 1, gust = a->m.wind * calm;
        add[WSA_CHEST].x += .022f * wave(t, 2.3f, 0);
        add[WSA_CLAVICLE_L].z += .02f * wave(t, 2.3f, -.5f);
        add[WSA_CLAVICLE_R].z -= .02f * wave(t, 2.3f, -.5f);
        for (int s = 0; s < 2; s++) {
            float k = s ? 1.7f : 0;
            add[WSA_THIGH_L + s].x += (.045f * wave(t, 2.1f, k * 1.9f) + .02f * wave(t, 5.3f, k)) * calm;
            add[WSA_THIGH_L + s].z += .025f * wave(t, 1.7f, 1 + k) * calm;
            add[WSA_SHIN_L + s].x += .07f * wave(t, 2.1f, k * 1.9f - .9f) * calm + .05f * gust * wave(t, 17, k * 3);
            add[WSA_FOOT_L + s].x += .08f * wave(t, 2.1f, k * 1.9f - 1.7f) * calm + .06f * gust * wave(t, 21, k * 2);
            add[WSA_UPPER_ARM_L + s].z += .05f * wave(t, 1.9f, 2 + k * 2) * calm + .025f * gust * wave(t, 15, k);
            add[WSA_FOREARM_L + s].y += .06f * wave(t, 2.6f, k * 2) * calm;
            add[WSA_HAND_L + s].z += .10f * wave(t, 2.6f, k * 2 - .8f) * calm + .07f * gust * wave(t, 23, k * 4);
        }
    }

    /* what pulls at the limbs, seen from the body: more or less than the one g the poses are made for, wind, and the body's own turning */
    quat body = qmul(a->f.lean, p->j[WSA_HIPS]), turned = qmul(qconj(body), a->m.root);
    vec spin = ws_mul(way_from(ONE, a->m.set ? turned : ONE), -1 / ws_max(dt, .001f)); /* in the body's axes, rad/s */
    float fast = ws_len(spin);
    spin = ws_mul(spin, 1 / (1 + fast / 14));
    a->m.root = body;
    a->m.spin += ((a->m.set ? fast : 0) - a->m.spin) * ease_in(12, dt);
    vec up = ws_unit(a->f.up, Y), wind = ws_mul(ws_unit(a->m.vel, NONE), a->m.wind);
    vec pull = ws_sub(ws_mul(up, 1), a->m.felt); /* along the body one g and the load are in the pose already */
    pull = ws_add(pull, ws_mul(up, .7f * load));
    vec force = qrot(qconj(body), ws_sub(ws_mul(pull, .5f), ws_mul(wind, .75f)));
    float strength = ws_len(force);
    force = ws_mul(force, free_ / (1 + .35f * strength));

    quat at[WSA_JOINTS]; /* the joints as they are now, from the body */
    static const int UP[WSA_JOINTS] = { -1, 0, 1, 2, 3, 0, 2, 2, 6, 7, 8, 9, 10, 11, 5, 5, 14, 15, 16, 17 };
    at[0] = ONE;
    const float h = dt / (float)((int)(dt * 125) + 1);
    const int steps = (int)(dt * 125) + 1;
    for (int j = 1; j < WSA_JOINTS; j++) {
        quat parent = at[UP[j]];
        int arm = j >= WSA_CLAVICLE_L && j <= WSA_HAND_R, leg = j >= WSA_THIGH_L, right = j & 1;
        vec along = leg ? (j >= WSA_FOOT_L ? Z : ws_v3(0, -1, 0)) : arm ? ws_v3(right ? -1.f : 1.f, 0, 0) : Y;
        float much = j == WSA_THIGH_L || j == WSA_THIGH_R ? .30f : knee(j) ? .42f : j == WSA_FOOT_L || j == WSA_FOOT_R ? .3f : j == WSA_UPPER_ARM_L || j == WSA_UPPER_ARM_R ? .34f :
                     elbow(j) ? .3f : j == WSA_HAND_L || j == WSA_HAND_R ? .45f : j == WSA_SPINE || j == WSA_CHEST ? .07f : 0;
        vec r = add[j];
        if (much > 0 && free_ > 0) {
            quat q = qmul(parent, p->j[j]);
            vec back = qconj(parent).w != 0 ? qrot(qconj(parent), force) : force, lag = qrot(qconj(parent), spin);
            vec limb = qrot(p->j[j], along);
            (void)q;
            r = ws_add(r, pushed(limb, back, much, .5f));
            if (leg || arm) { /* turning leaves the ends behind */
                vec late = ws_mul(ws_sub(lag, ws_mul(limb, ws_dot(lag, limb))), -.028f);
                float l = ws_len(late);
                r = ws_add(r, l > .3f ? ws_mul(late, .3f / l) : late);
            }
        }
        quat to = knee(j) || elbow(j) ? hinge_on(j, qmul(small_turn(knee(j) ? ws_v3(r.x, 0, 0) : ws_v3(0, r.y, 0)), p->j[j])) : qmul(small_turn(r), p->j[j]);
        if (!a->m.set) {
            a->m.q[j] = to;
            a->m.w[j] = NONE;
        }
        float speed = LOOSE[j].speed * (ground ? 1.7f : a->m.move == WSM_NONE ? 1.25f : 1), c = 2 * speed * LOOSE[j].damping;
        for (int i = 0; i < steps; i++) {
            vec e = way_from(to, a->m.q[j]);
            a->m.w[j] = ws_mul(ws_sub(a->m.w[j], ws_mul(e, speed * speed * h)), 1 / (1 + c * h));
            float l = ws_len(a->m.w[j]);
            if (l > 22) {
                a->m.w[j] = ws_mul(a->m.w[j], 22 / l);
            }
            a->m.q[j] = qmul(small_turn(ws_mul(a->m.w[j], h)), a->m.q[j]);
        }
        a->m.q[j] = qunit(a->m.q[j]);
        if (knee(j) || elbow(j)) {
            a->m.q[j] = hinge_on(j, a->m.q[j]);
        }
        p->j[j] = a->m.q[j];
        if (j == WSA_THIGH_L || j == WSA_THIGH_R) { /* wind and swing may not push a leg further back than a hip goes */
            vec d = qrot(p->j[j], ws_v3(0, -1, 0));
            float back = angle_of(-d.z, ws_max(-d.y, .05f));
            if (back > .6f) {
                p->j[j] = qmul(turn_about(X, (.6f - back) * .75f), p->j[j]);
            }
        }
        at[j] = qmul(parent, p->j[j]);
    }
    a->m.set = 1;

    /* the last wall it ran into stays solid for hands and feet as long as it is near */
    if (o->events & WS_EV_HIT) {
        vec n = ws_from_host(o->event_normal);
        if (ws_abs(n.y) < .5f) {
            a->m.brick = ws_from_host(o->event_pos);
            a->m.brick_n = ws_unit(ws_flat(n), Z);
        }
    }
    vec off = ws_sub(ws_from_host(o->pos), a->m.brick);
    float away = ws_dot(off, a->m.brick_n), along_ = ws_len(ws_flat(ws_sub(off, ws_mul(a->m.brick_n, away))));
    int near = o->holds_player && ws_len(a->m.brick_n) > .5f && away > 0 && away < 1.5f && along_ < 6 && ws_abs(off.y) < 8;
    a->m.at_wall = toward(a->m.at_wall, near ? 1.f : 0.f, dt / .09f);

    /* a wall: turned to it, so that hands and feet meet it */
    float hit = 0;
    if (clip == WSA_CLIP_wall) {
        if (o->events & WS_EV_HIT) {
            vec n = ws_mul(ws_flat(ws_from_host(o->event_normal)), -1), in = qrot(qconj(a->f.lean), n);
            a->m.wall_to = ws_len(n) > .3f ? ws_clamp(angle_of(in.x, in.z), -1.5f, 1.5f) : 0;
        }
        hit = a->m.wall_to;
    }
    a->m.wall = spring(a->m.wall, &a->m.wall_v, hit, 16, dt);
    p->j[WSA_HIPS] = qmul(turn_about(Y, a->m.wall), p->j[WSA_HIPS]);

    /* fingers: the little one closes first, the first finger opens first */
    for (int s = 0; s < 2; s++) {
        int on = web && (s == 0 || o->web_hand) && !ground;
        float age = o->web_age_sec, grip = p->grip[!s];
        for (int i = 0; i < 5; i++) {
            float bend = i ? grip * 1.15f + .05f * (float)(i - 1) + .03f * wave(t, 1.3f, (float)(i + s * 3)) : grip * .9f;
            if (on) { /* two fingers show the way, all fly open, then the fist closes */
                bend = age < .10f ? (i == 1 || i == 2 ? 0 : 1) : age < .19f ? .02f : 1;
            }
            float rate = on ? 34 + 3 * (float)i : 11 + 2 * (float)i;
            a->m.finger[s][i] = spring(a->m.finger[s][i], &a->m.finger_v[s][i], ws_01(bend), rate, dt);
        }
        float wide = on ? (age > .09f && age < .22f ? 1.f : 0.f) : ws_01(1 - grip * 3.2f);
        a->m.spread[s] += (wide - a->m.spread[s]) * ease_in(16, dt);
    }
}

/* ---- the head ---- */

static vec look_at(const wsa_state_t* a, const ws_state_t* w, const ws_output_t* o, float* want) {
    vec v = a->m.vel, ahead = ws_unit(v, ws_unit(a->f.fwd, FORWARD));
    float speed = ws_len(v), t = a->m.clock;
    *want = 1;
    if (o->web_on) {
        vec way = ws_unit(ws_sub(ws_from_host(o->web_anchor), ws_add(ws_from_host(o->pos), a->f.up)), Y);
        float first = ramp((.42f - o->web_age_sec) / .16f); /* after the throw to where it sticks, then on to where the swing goes */
        if (a->m.move == WSM_h_one || a->m.move == WSM_h_two || speed < 4) { /* looking around */
            vec f = ws_unit(ws_flat(a->f.fwd), FORWARD);
            float yaw = .85f * wave(t, .55f, 0) + .35f * wave(t, 1.23f, 2), down = .22f + .2f * wave(t, .8f, 1);
            ahead = qrot(turn_about(Y, yaw), f);
            ahead.y -= down;
        } else {
            ahead.y += .10f + .35f * ws_01((w->deg - 5) / 40); /* up the far side: for the next wall */
            ahead = ws_unit(ahead, FORWARD);
            vec side = ws_v3(-ahead.z, 0, ahead.x);
            ahead = ws_add(ahead, ws_mul(side, .45f * a->m.side)); /* into the turn, ahead of the body */
        }
        return ws_unit(ws_add(ws_mul(ahead, 1 - first), ws_mul(way, first)), ahead);
    }
    if (o->mode == WS_SKID) {
        return ws_unit(ws_add(ws_flat(ahead), ws_v3(0, -.15f, 0)), FORWARD);
    }
    if (o->aim_ok) { /* the next web */
        vec way = ws_unit(ws_sub(ws_from_host(o->aim), ws_add(ws_from_host(o->pos), ws_v3(0, 1.5f, 0))), ahead);
        return ws_unit(ws_add(ws_mul(way, 1 - a->m.brace), ws_mul(ahead, .4f + a->m.brace)), way);
    }
    return ahead;
}

void wsm_look(wsa_state_t* a, const ws_state_t* w, const ws_output_t* o, float dt) {
    float want = 0;
    vec d = look_at(a, w, o, &want);
    if (!o->holds_player || wsm_on_ground(a->m.move) || a->f.upper <= 0) {
        want = 0;
    }
    want *= 1 - ramp((a->m.spin - 3) / 3); /* in a somersault the head goes round with the body */
    a->m.gaze = ws_unit(ws_add(a->m.gaze, ws_mul(ws_sub(d, a->m.gaze), ease_in(11, dt))), d);
    a->m.seen = spring(a->m.seen, &a->m.seen_v, want, 7, dt);
}

void wsm_head(const wsa_state_t* a, chain_t* c, float free_) {
    float k = ws_01(a->m.seen) * free_ * a->f.upper;
    if (k <= 0) {
        return;
    }
    quat chest = c->q[WSA_CHEST], back = qconj(chest);
    vec d = qrot(back, a->m.gaze), up = qrot(back, Y);
    float flat = ws_sqrt(d.x * d.x + d.z * d.z), yaw = angle_of(d.x, d.z), pitch = -angle_of(d.y, flat);
    k *= ramp((2.7f - ws_abs(yaw)) / .8f) * ramp(flat / .35f); /* right behind or straight overhead: the pose's own */
    yaw = 1.15f * yaw / (1 + .45f * ws_abs(yaw)); /* the eyes do the rest */
    pitch = ws_clamp(pitch, -.85f, .7f);
    quat turn = qmul(turn_about(Y, yaw), turn_about(X, pitch));
    vec u = qrot(qconj(turn), up);
    float roll = ws_clamp(angle_of(-u.x, ws_max(u.y, .25f)), -.42f, .42f);
    turn = qmul(turn, turn_about(Z, roll));
    c->lq[WSA_NECK] = qmix(c->lq[WSA_NECK], qmix(ONE, turn, .4f), k);
    c->lq[WSA_HEAD] = qmix(c->lq[WSA_HEAD], qmix(ONE, turn, .62f), k);
    for (int j = WSA_NECK; j <= WSA_HEAD; j++) {
        c->q[j] = qunit(qmul(c->q[j - 1], c->lq[j]));
        c->p[j] = ws_add(c->p[j - 1], qrot(c->q[j - 1], c->lp[j]));
    }
}

/* ---- fingers ---- */

void wsm_hands(const wsa_state_t* a, const float grip[2], wsa_output_t* out) {
    for (int s = 0; s < 2; s++) {
        float k = a->m.on && a->m.set ? a->f.upper : 0;
        for (int i = 0; i < 5; i++) {
            float bend = mix(ws_01(grip[s] * 1.1f + (i ? .04f * (float)(i - 1) : 0)), a->m.finger[s][i], k);
            out->finger[s][i][0] = (i ? 85 : 38) * DEGREE * bend;
            out->finger[s][i][1] = (i ? 95 : 55) * DEGREE * (.12f + .88f * bend);
        }
        out->spread[s] = mix(ws_01(1 - grip[s] * 3), a->m.spread[s], k);
    }
}
