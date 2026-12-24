// SPDX-License-Identifier: GPL-3.0-only
// Web Shooters, the swing core: aiming, the rope, the states, the choice of clip and the swing camera.
//
// Ported from script/web_swing.template.luau of dreddsy's GTA-6-Webshooters (https://github.com/dreddsy/GTA-6-Webshooters, commit
// 59bf974eae3ba79d773db172b80ae48ead9f6e52, GPL-3.0). The numbers are the original's. It knows nothing of the game but web.h.
//
// How it differs from the original, on purpose:
//  - y is up instead of z: (x, y, z) there is (x, z, -y) here, both right-handed. Left and right keep their meaning.
//  - The body comes from body_h; at 1.8 m it is the original's. The web's units are metres / web_tune.scale (see to_core).
//  - A vehicle is any movable actor. Its speed is measured from the point the web sticks to.
//  - Water, parachutes, ladders and death are the game side's `allowed`.
//  - Added: at most four steps a frame, however long it was; a line test from the old to the new place on every step, so that nothing puts him behind
//    a wall; a top falling speed; giving him back when he is stuck, when there is no ground at all, or when the game moved him itself;
//    no aiming further than the web may be long; the camera stays out of walls closer than 0.3 m too; room for his head under a ceiling;
//    feet out of a slope that climbs faster than he does.
#include "clips.h"
#include "web.h"
#include "wmath.h"

// ---- the numbers ----
// Fortnite's own, as the original has them (cm -> m): ParallelGameplayGameData, GrappleParentGameData, AthenaGameData, B_Weapon_GrappleParent.
static const struct {
    float reel, reel_len, gravity, down_extra, h_max, input_air, input_full, input_min;
    float attach_speed, jump_len, jump_max, jump_first, jump_ground;
    float range, range1, r1, r2, range_high, cam_offset, walkable;
    float max_web, near, near_aim, slow, slow_tick;
    float car_reel, car_max, car_friction;
    float again, skid_end, skid_friction, hit_up;
    float rot_max, rot_ramp, rot_air, skid_jump, low_pose, low_enter, low_leave, roll_side;
} F = {
    .reel = 24.5f, .reel_len = 40, .gravity = 18, .down_extra = 0.5f, .h_max = 21, .input_air = 1.0f, .input_full = 12, .input_min = 0.1f,
    .attach_speed = 5, .jump_len = 60, .jump_max = 15, .jump_first = 6, .jump_ground = 2,
    .range = 48, .range1 = 35, .r1 = 3, .r2 = 6, .range_high = 1.8f, .cam_offset = 0.5f, .walkable = 0.7f,
    .max_web = 80, .near = 4, .near_aim = 6, .slow = 4, .slow_tick = 0.2f,
    .car_reel = 16, .car_max = 16, .car_friction = 0.2f, // the web on a vehicle
    .again = 0.2f, .skid_end = 6.4f, .skid_friction = 2.0f, .hit_up = 0.6f,
    .rot_max = 6, .rot_ramp = 0.75f, .rot_air = 2, .skid_jump = 5, .low_pose = 0.7f, .low_enter = 1.5f, .low_leave = 5, .roll_side = 22,
};
// The original author's estimates (Fortnite's movement component is native code).
static const struct {
    float accel, swing, swing_top; // steering in the air / on the web (m/s2), and the speed where it stops adding
    float clear, short_web, out;   // feet above the ground at the bottom of the arc, shortest web, swing point this far out from the wall
    float side, side_max;          // how much of the sideways distance to the web is taken out of the swing
    float tow, tow_pull, tow_over; // web length behind an actor, how hard it can pull (m/s2), how much faster than it he may go
    float pull, slack, climb;      // how hard the web can pull on a swing (m/s2), takes up slack, goes on pulling him up (m/s)
    float calm, calm_stick;        // how fast the swinging dies down without / with the stick (1/s)
    float tap, lift, wait;         // a tap is shorter than this (s), throws him up this fast (m/s); time from one shot to the next (s)
} T = {
    .accel = 8, .swing = 9, .swing_top = 26, .clear = 2.2f, .short_web = 5, .out = 2, .side = 0.65f, .side_max = 14,
    .tow = 7.5f, .tow_pull = 70, .tow_over = 6, .pull = 110, .slack = 5, .climb = 1.5f, .calm = 1.5f, .calm_stick = 0.5f,
    .tap = 0.3f, .lift = 13, .wait = 1.5f,
};
// The body, for the original's 1.8 m: the middle above the feet, probes above and below it, half widths.
static const struct { float height, middle, top, low, side, reach, wall, foot, foot_ray, hand, eye, head; } B = {
    .height = 1.8f, .middle = 1.0f, .top = 0.5f, .low = -0.6f, .side = 0.3f, .reach = 0.4f, .wall = 0.42f, .foot = 0.22f,
    .foot_ray = 1.2f, .hand = 0.5f, .eye = 0.6f, .head = 0.85f,
};
// Ours, not in the original.
static const struct { float fall_max, stuck_after, stuck_move, void_ray, void_after, moved, steps, hitch_max, child_h; } X = {
    .fall_max = 60, .stuck_after = 1.0f, .stuck_move = 0.3f, .void_ray = 1000, .void_after = 0.5f, .moved = 6, .steps = 4, .hitch_max = 4 / 30.0f,
    .child_h = 1.45f, // m; shorter than this he gets the original's second set of skid poses
};
static const float REEL_CURVE[][2] = { { 0, 0.75f }, { 0.1f, 0.75f }, { 0.4f, 0.7375f }, { 1.0f, 0.8125f }, { 2.5f, 0.842f } }; // WestSausage_Curve
static const float ZOOM_CURVE[][2] = { { 0, 0 }, { 0.1625f, 1 }, { 0.376f, 0.924f }, { 1, 0 } };                                // ReelInZoom
static const float PERF[2] = { 4.2f, 3.7f }; // length of the one / two hand performance (s)
#define STOREY 3.84f                         // the edge launch looks for more wall in steps of this

// What the settings page may change, all 1 = as the original. scale is the one value for a smaller world: every length, speed and
// acceleration of the mod is multiplied by it, times stay (0.5 = the same swing at half the size). Link's body keeps its real size.
// A new scale counts from the next time he is on his feet. (Declared here until web.h has it: see WEB_TUNE_IN_WEB_H.)
#ifndef WEB_TUNE_IN_WEB_H
typedef struct { float scale, range, strength, gravity, wait, camera; } WebTune;
extern WebTune web_tune;
#endif
WebTune web_tune = { 1, 1, 1, 1, 1, 1 };

static const float CLIP_LEN[WEB_CLIP_COUNT] = {
#define X(id, seconds, loops) [WEB_CLIP_##id] = seconds,
    WEB_CLIPS(X)
#undef X
};

// ---- state ----
static const V3 UP = { 0, 1, 0 }, FORWARD = { 0, 0, -1 };
typedef struct { V3 p, base, f, r, u; float base_fov; } Cam;
typedef struct {
    V3 p, n, c;    // where it sticks, the wall's normal, the point he swings around
    float r;       // its length
    double t;      // when it was shot
    int hand;
    uint64_t actor;
    V3 local, va;  // the place on the actor and its speed
    bool va_known, tow, gone, hit;
    bool calm; double calm_t; // the first swing is over
    bool dir_known; V3 dir;
} Web;
typedef struct { V3 p, n; uint64_t actor; bool ok; } Aim;
enum { WHY_NONE, WHY_LANDED, WHY_SKID_OVER, WHY_WALL };
enum { NO_CLIP = -1, SIDE_UNSET = 2 };

static struct {
    double now;
    float scale, k;    // metres per unit; the body against the original's
    float mid;         // from the feet to the middle
    bool on, held;
    WebMode mode;      // while held: WEB_SWING, WEB_AIR or WEB_SKID
    V3 p, v, fwd, up;  // p = the middle of the body
    bool web_on; Web web;
    bool loose_on; struct { V3 a, b, v, n; double t; int hand; } loose;
    Aim aim; int aim_n;
    int hand;
    float cap, ground, floor, rot_t, deg, roll, lean;
    bool drag, low, jump, second_skid;
    int slow; double slow_t;
    double cast_until, wall_until, hit_t, last_detach, shot_t, safe_until;
    bool wall_on, hit_known, detach_known, shot_known, safe;
    bool fire_was, used, equipping;
    int arc, side;      // the arc clip he is in
    int skid; double skid_t;
    // robustness
    V3 still_p; double still_t, void_t; bool in_void; int moved; V3 last_out;
    bool cam_known; Cam cam_last;
    bool late_jump, late_toggle, late_camera;
    // clip
    int id, shown; double clip_t; float clip_from, clip_blend; bool clip_loop;
    // camera
    bool cam_wanted, cam_on, cam_new, rel_known, boost; float cam_w, cam_fov; V3 cam_v, cam_off, cam_him, cam_rel, cam_rest; double boost_t; float boost_len, boost_far;
    // events of this step
    uint32_t events; V3 ev_pos, ev_normal; int ev_rank;
    uint32_t seed;
} W;
static bool started;

static float since(double t) { return (float)(W.now - t); }

// ---- units: inside, everything is in the original's metres ----
static V3 to_core(V3 a) { return v_mul(a, 1 / W.scale); }
static V3 to_game(V3 a) { return v_mul(a, W.scale); }

static void event(uint32_t what, int rank, V3 pos, V3 normal) { // several in one step: the place of the most telling one is given
    W.events |= what;
    if (rank >= W.ev_rank) { W.ev_rank = rank; W.ev_pos = pos; W.ev_normal = normal; }
}
static float chance(void) { W.seed = W.seed * 1664525u + 1013904223u; return (float)(W.seed >> 8) * (1.0f / 16777216.0f); }

typedef struct { V3 p, n; float d; uint64_t actor; } Hit;
static bool ray(V3 a, V3 b, int kind, Hit *out) {
    WebHit h = { 0 };
    if (!v_finite(a) || !v_finite(b) || !web_ray(to_game(a), to_game(b), kind, &h) || !v_finite(h.pos) || !v_finite(h.normal)) return false;
    out->p = to_core(h.pos); out->n = v_unit(h.normal, UP); out->d = v_len(v_sub(out->p, a)); out->actor = h.actor;
    return true;
}
static float curve(const float (*c)[2], int n, float x) {
    for (int k = 1; k < n; k++)
        if (x <= c[k][0]) return c[k - 1][1] + (c[k][1] - c[k - 1][1]) * (wm_max(x, c[0][0]) - c[k - 1][0]) / (c[k][0] - c[k - 1][0]);
    return c[n - 1][1];
}
static float reel_curve(float len) { return curve(REEL_CURVE, 5, len / F.reel_len); }
static float mix(float a, float b, float k) { return a + (b - a) * k; }
static float remap(float x, float a, float b, float c, float d) { return c + (d - c) * wm_01((x - a) / (b - a)); }

// ---- clips ----
static void play(int id, float blend, bool loop, float phase) {
    if (W.id == id) return;
    W.id = W.shown = id; W.clip_t = W.now; W.clip_from = phase; W.clip_blend = blend; W.clip_loop = loop;
}
static bool clip_done(float early) { return W.shown < 0 || (!W.clip_loop && since(W.clip_t) >= CLIP_LEN[W.shown] - early); }
static void stop_clip(void) { W.id = W.shown = NO_CLIP; W.clip_blend = 0.25f; }

// ---- taking Link and giving him back ----
static void set_body(float body_h) {
    float h = body_h > 0.7f && body_h < 3.0f ? body_h : 1.5f; // nonsense: something between child and adult
    float k = h / W.scale / B.height;
    if (W.held) W.p.y += (k - W.k) * B.middle; // the feet stay
    W.k = k; W.mid = k * B.middle; W.second_skid = h < X.child_h;
}
static void take(const WebIn *in) {
    if (W.held) return;
    W.p = to_core(in->pos); W.p.y += W.mid;
    W.v = v_finite(in->vel) ? to_core(in->vel) : v3(0, 0, 0);
    W.fwd = v_finite(in->fwd) ? v_unit(v_flat(in->fwd), FORWARD) : FORWARD;
    W.up = UP; W.held = true; W.rot_t = 0; W.safe = false; W.cap = 0; W.ground = 0;
    W.still_p = W.p; W.still_t = W.now; W.in_void = false; W.moved = 0; W.last_out = in->pos;
    web_log("flying, speed %.1f", (double)v_len(W.v));
}
static void give_back(const char *why) {
    if (!W.held) return;
    W.held = false; W.web_on = false; W.drag = false; W.jump = false; W.wall_on = false; W.mode = W.on ? WEB_READY : WEB_OFF;
    stop_clip();
    W.v.y = wm_min(W.v.y, 0); W.up = UP;
    W.safe = true; W.safe_until = W.now + 1.5; // a moment without fall damage
    web_log("back on foot (%s), speed %.1f", why, (double)v_len(W.v));
}

// ---- aiming: a straight line first, then a 3 m and a 6 m wide sweep around it ----
static bool aim_ok(const Hit *h, V3 me, float far) {
    float l = v_len(v_sub(h->p, me));
    return (h->actor || h->n.y < F.walkable) && l > (h->actor ? F.near : F.near_aim) && l < far;
}
static float web_max(void) { return F.max_web * wm_max(1, web_tune.range); }
static Aim target(const Cam *cam, V3 me, float high) {
    float range = F.range * web_tune.range, far = wm_min(range * (1 + (F.range_high - 1) * wm_01(high / 30)), web_max() - 1);
    V3 from = v_mad(cam->p, cam->f, wm_max(F.cam_offset, v_dot(v_sub(me, cam->p), cam->f))); // not behind the player
    Hit h; bool any = ray(from, v_mad(from, cam->f, far), WEB_RAY_TARGET, &h);
    if (any && aim_ok(&h, me, far)) return (Aim){ h.p, h.n, h.actor, true };
    float stop = any ? h.d : far;
    for (int s = 0; s < 2; s++) {
        float r = s ? F.r2 : F.r1, reach = wm_min((s ? F.range : F.range1) * far / F.range, stop + r), best = 1e9f;
        Aim found = { .ok = false };
        for (int k = 0; k < 8; k++) {
            float sn, cs; wm_sincos((float)k * WM_PI / 4, &sn, &cs);
            V3 dir = v_unit(v_mad(v_mad(v_mul(cam->f, reach), cam->r, cs * r), cam->u, sn * r), cam->f); // full width at the end of the sweep
            Hit q;
            if (!ray(from, v_mad(from, dir, reach), WEB_RAY_TARGET, &q) || !aim_ok(&q, me, far) || v_dot(v_sub(q.p, me), cam->f) <= 0) continue;
            V3 o = v_sub(q.p, from); float side = v_len(v_mad(o, cam->f, -v_dot(o, cam->f)));
            if (side < best) { best = side; found = (Aim){ q.p, q.n, q.actor, true }; }
        }
        if (found.ok) return found;
    }
    return (Aim){ .ok = false };
}

// ---- web on / off ----
static float ground_below(V3 p, V3 *normal) { // distance from the feet to what is under them, its normal; 99 = nothing
    static const float FEET[8][2] = { { 1, 1 }, { -1, -1 }, { -1, 0.5f }, { 1, -0.5f }, { 0.5f, -1 }, { -0.5f, 1 }, { 0.5f, 0 }, { -0.5f, 0 } };
    Hit h; float g = 99; V3 n = UP;
    if (ray(p, v3(p.x, p.y - 70, p.z), WEB_RAY_SOLID, &h)) { g = p.y - W.mid - h.p.y; n = h.n; }
    if (g > 0.15f && W.held && W.mode != WEB_SWING && W.v.y < 2) // nothing close under the middle: the feet are wider than that (beams, edges)
        for (int k = 0; k < 8; k++) {
            V3 a = v3(p.x + FEET[k][0] * B.foot * W.k, p.y, p.z - FEET[k][1] * B.foot * W.k);
            if (ray(a, v3(a.x, a.y - W.mid - B.foot_ray, a.z), WEB_RAY_SOLID, &h) && h.n.y > 0.5f && p.y - W.mid - h.p.y < g) { g = p.y - W.mid - h.p.y; n = h.n; }
        }
    if (normal) *normal = n;
    return g;
}
static bool towing(void) { // the web leads to an actor about level with him: dragged over the ground instead of swinging
    if (!W.web_on || !W.web.actor) return false;
    V3 to = v_sub(W.web.p, W.p);
    return to.y < 5 || to.y < 0.35f * v_len(to);
}
static void boost(float len, float far) { W.boost = true; W.boost_t = W.now; W.boost_len = len; W.boost_far = far; }

static void attach(const WebIn *in, const Cam *cam, Aim at) {
    bool swinging = W.held && (W.mode == WEB_AIR || W.mode == WEB_SKID);
    take(in);
    W.web = (Web){ .p = at.p, .n = at.n, .t = W.now, .hand = W.hand }; W.web_on = true; W.hand = 1 - W.hand;
    if (at.actor) { // remember the spot on it
        V3 local;
        if (web_actor_to_local(at.actor, to_game(at.p), &local) && v_finite(local)) { W.web.actor = at.actor; W.web.local = local; }
        else web_log("no place on that actor, taken as a wall");
    }
    bool tow = W.web.tow = towing(); if (tow) W.web.hand = 0;
    W.mode = WEB_SWING; W.slow = 0; W.slow_t = W.now; W.rot_t = 0; W.cast_until = W.now + 0.45; W.arc = 0; W.jump = false; W.loose_on = false;
    event(WEB_EV_FIRE | WEB_EV_SWING_START, 1, at.p, at.n);
    // Fortnite's first jump: the longer and flatter the web, the higher
    V3 to = v_sub(at.p, W.p); float g = W.ground = ground_below(W.p, 0);
    if (!tow && (!swinging || g < 1)) {
        float jump = wm_01((v_len(to) - to.y - F.jump_ground * wm_min(g, 10)) / F.jump_len) * F.jump_max;
        if (jump > W.v.y) W.v.y = swinging ? jump : wm_max(jump, F.jump_first);
    }
    V3 o = v_flat(at.n); float out = v_len(o) > 0.3f ? T.out : 0;
    W.web.c = v_mad(at.p, v_unit(o, UP), out);
    V3 run = v_len(v_flat(W.v)) > 6 ? v_unit(v_flat(W.v), W.fwd) : v_unit(v_flat(cam->f), W.fwd), beside = v_right(run);
    W.web.c = v_mad(W.web.c, beside, -wm_clamp(v_dot(v_sub(W.web.c, W.p), beside) * T.side, -T.side_max, T.side_max));
    if (W.web.actor) W.web.c = at.p;
    W.web.r = v_len(v_sub(W.web.c, W.p)); W.floor = W.p.y - W.mid - wm_min(g, 60);
    V3 d = v_unit(to, UP); float s = v_dot(W.v, d);
    if (s < F.attach_speed && !tow) W.v = v_mad(W.v, d, F.attach_speed - wm_max(s, 0));
    W.id = NO_CLIP; W.low = g < 1; W.wall_on = false;
    if ((tow && g < 1) || (swinging && g < 0.3f && v_len(v_flat(W.v)) > F.skid_end)) play(WEB_CLIP_castskid, 0.2f, false, 0);
    else if (to.y > 0) play(W.web.hand ? WEB_CLIP_up2 : WEB_CLIP_up1, 0.2f, false, 0);
    else play(W.web.hand ? WEB_CLIP_down2 : WEB_CLIP_down1, 0.2f, false, 0);
    boost(1.6f, -1.8f);
    web_log("web: %.0f m away, %.0f m up, ground %.1f m below, speed %.1f%s", (double)v_len(to), (double)to.y, (double)g, (double)v_len(W.v),
            W.web.actor ? (tow ? ", pulled by an actor" : ", on an actor above") : "");
}

// a wall right in front when letting go: up and over its edge (B_Weapon_GrappleParent.CheckIfShouldLaunch)
static bool edge_launch(const Cam *cam, V3 *way) {
    V3 dir = v_unit(v_flat(W.v), v_unit(v_flat(cam->f), W.fwd)), from = v3(W.p.x, W.p.y + 0.2f * W.k, W.p.z);
    Hit h;
    if (!ray(v_mad(from, dir, -1), v_mad(from, dir, 14), WEB_RAY_SOLID, &h) || -v_dot(v_unit(v_flat(h.n), dir), dir) < 0.6f) return false; // only a wall he flies at
    V3 best = h.p, out = v_unit(v_flat(h.n), v_mul(dir, -1)); float seen = -9;
    for (int k = 1; k <= 2; k++) { // still wall one and two storeys higher?
        V3 a = v_mad(h.p, out, 2.5f); a.y += (float)k * STOREY - wm_mod(h.p.y - W.floor, STOREY);
        Hit q;
        if (ray(a, v_mad(a, out, -6), WEB_RAY_SOLID, &q)) { V3 e = v_unit(v_sub(q.p, W.p), UP); if (e.y > seen) { seen = e.y; best = q.p; } }
    }
    V3 to = v_sub(best, W.p); to.y = to.y * 2.5f + 3;
    if (h.d < 1.5f) to = v_mad(to, out, to.y * 0.15f + 3);
    *way = to; return true;
}
static void release(const Cam *cam, const char *why, bool plain) {
    if (W.mode != WEB_SWING || !W.web_on) return;
    float arc = W.deg; bool over = false; // where on the arc: -90 start, 0 bottom, 90 end
    V3 to = v_sub(W.web.p, W.p); float len = wm_max(v_len(to), 0.01f); V3 d = v_mul(to, 1 / len);
    if (!plain) { // CalculateDetachmentForce, there in cm
        float g = wm_min(ground_below(W.p, 0), 99), k = 0.5f + 0.1f * wm_01((g - 1) / 5);
        float s = v_dot(d, W.v) * wm_max(len, 2.5f); s = (s < 0 ? -100 : 100) * wm_sqrt(wm_abs(s));
        V3 o = v_mad(v3(W.v.x, W.v.y + 2, W.v.z), d, wm_clamp(len, 3, 4.5f) * k * 1.8f * wm_01((s + 200) / 1100));
        o.y = wm_max(o.y, k * 11.5f);
        V3 e;
        if (!W.web.actor && edge_launch(cam, &e)) { e = v_mul(v_unit(e, UP), 20); if (e.y > o.y) { o = e; over = true; } }
        W.v = o;
    }
    W.loose_on = true; W.loose.a = W.web.p; W.loose.b = v_mad(W.p, W.up, B.hand * W.k); W.loose.v = W.v; W.loose.n = W.web.n; W.loose.t = W.now; W.loose.hand = W.web.hand;
    W.web_on = false; W.mode = WEB_AIR; W.last_detach = W.now; W.detach_known = true; W.rot_t = 0; W.id = NO_CLIP;
    float pick = chance(), g = ground_below(W.p, 0); int id; // the trick belongs to the place on the arc, not to the speed
    if (g < 1) id = WEB_CLIP_rground;
    else if (over || arc > 67) id = pick < 0.5f ? WEB_CLIP_r90 : WEB_CLIP_r90b;
    else if (arc > 22) id = pick >= 0.5f ? WEB_CLIP_r45c : g < 5 ? WEB_CLIP_r45 : WEB_CLIP_r45b;
    else if (arc > -22) id = WEB_CLIP_r0;
    else if (arc > -67) id = WEB_CLIP_rm45;
    else id = pick < 0.5f ? WEB_CLIP_rm90 : WEB_CLIP_rm45;
    boost(2.4f, -2.2f);
    if (!(plain && W.wall_on)) play(id, 0.2f, false, 0);
    event(WEB_EV_RELEASE, 0, W.loose.b, W.up);
    web_log("release (%s): speed %.1f, at %.0f degrees of the arc%s", why, (double)v_len(W.v), (double)arc, over ? ", over the edge" : "");
}

// ---- movement ----
static void cap_speed(void) {
    float h = v_len(v_flat(W.v)), m = W.cap > 0 ? W.cap : F.h_max;
    if (h > m) { W.v.x *= m / h; W.v.z *= m / h; }
    W.v.y = wm_max(W.v.y, -X.fall_max);
}
static void stop_into(V3 n) { W.v = v_mad(W.v, n, -wm_min(0, v_dot(W.v, n))); }
// the body is five points; it moves by dp and slides along what it hits
static bool sweep(V3 dp, V3 *hit_n) {
    bool hit = false; float reach = B.reach * W.k;
    for (int turn = 0; turn < 3; turn++) {
        float l = v_len(dp); if (l < 1e-4f) break;
        V3 d = v_mul(dp, 1 / l), side = v_unit(v_cross(d, wm_abs(d.y) > 0.9f ? v3(1, 0, 0) : UP), v3(1, 0, 0)), bn = UP; float best = 1e9f;
        for (int k = 0; k < 5; k++) {
            V3 a = k == 0 ? v3(W.p.x, W.p.y + B.top * W.k, W.p.z) : k == 1 ? W.p : k == 2 ? v3(W.p.x, W.p.y + B.low * W.k, W.p.z)
                 : v_mad(W.p, side, (k == 3 ? B.side : -B.side) * W.k);
            Hit h;
            if (ray(a, v_mad(a, d, l + reach), WEB_RAY_SOLID, &h) && v_dot(h.n, d) < 0 && h.d < best) { best = h.d; bn = h.n; }
        }
        if (best > 1e8f) { W.p = v_add(W.p, dp); break; }
        float go = wm_clamp(best - reach, 0, l); W.p = v_mad(W.p, d, go); hit = true; *hit_n = bn;
        V3 rest = v_mul(d, l - go); dp = v_mad(rest, bn, -v_dot(rest, bn) + 0.002f);
        stop_into(bn);
    }
    // keep the body's width away from walls beside it (corners slip between the rays above)
    V3 f = v_unit(v_flat(W.v), W.fwd), r = v_right(f); float wide = B.wall * W.k;
    for (int k = 0; k < 4; k++) {
        V3 d = k == 0 ? r : k == 1 ? v_mul(r, -1) : k == 2 ? f : v_mul(f, -1);
        Hit h;
        if (ray(W.p, v_mad(W.p, d, wide), WEB_RAY_SOLID, &h) && v_dot(h.n, d) < -0.2f) { W.p = v_mad(W.p, d, h.d - wide); stop_into(h.n); }
    }
    Hit h; float head = B.head * W.k; // and the head under a ceiling he flies along
    if (ray(W.p, v3(W.p.x, W.p.y + head, W.p.z), WEB_RAY_SOLID, &h) && h.n.y < -0.2f) { W.p.y += h.d - head; stop_into(h.n); }
    return hit;
}
static V3 steering(const WebIn *in, const Cam *cam) {
    float x = wm_clamp(in->stick_x, -1, 1), y = wm_clamp(in->stick_y, -1, 1), l2 = x * x + y * y;
    if (!wm_finite(in->stick_x) || !wm_finite(in->stick_y) || l2 < 0.04f) return v3(0, 0, 0);
    if (l2 > 1) { float l = wm_sqrt(l2); x /= l; y /= l; }
    return v_mad(v_mul(cam->r, x), v_unit(v_flat(cam->f), W.fwd), y);
}
static V3 air_accel(V3 a, V3 ip, float k) {
    return v_mad(a, ip, T.accel * web_tune.strength * k * (F.input_min + (1 - F.input_min) * wm_01(v_len(v_flat(W.v)) / F.input_full)));
}
static bool wall_hit(float into, V3 n, const char *what) { // the bump: clip, dust and sound, not more often than every 0.4 s
    if (W.hit_known && since(W.hit_t) <= 0.4f) return false;
    W.hit_known = true; W.hit_t = W.now; W.wall_on = true; W.wall_until = W.now + 0.35; W.id = NO_CLIP; play(WEB_CLIP_wall, 0.1f, false, 0);
    event(WEB_EV_HIT, 3, v_mad(W.p, n, -0.45f * W.k), n);
    web_log("%s at %.1f m/s", what, (double)into);
    return true;
}
static void to_ground(float *g) { W.p.y -= *g - 0.02f; *g = 0.02f; }

// pulled behind an actor: the web drags him along, he slides on his feet and can steer out to the sides
static int step_tow(float dt, V3 ip) {
    Web *b = &W.web; V3 va = b->va, to = v_sub(b->c, W.p); float len = wm_max(v_len(to), 0.01f); V3 d = v_mul(to, 1 / len);
    W.v.y -= F.gravity * web_tune.gravity * dt;
    V3 side = v_unit(v_right(v_flat(d)), v3(1, 0, 0)), rel = v_sub(W.v, va); float out = v_dot(v_flat(rel), side);
    float push = wm_clamp(v_dot(ip, side), -1, 1) * T.accel * 1.5f;
    W.v = v_mad(W.v, side, push * dt + out * (wm_exp(-(wm_abs(push) > 1 ? 0.4f : 1.4f) * dt) - 1));
    float k = wm_exp(-F.car_friction * dt); W.v.x *= k; W.v.z *= k;
    V3 hd = v_unit(v_flat(d), W.fwd); float rate = 0;
    if (v_len(v_flat(va)) > 3 && wm_abs(push) < 1) W.v = v_mad(W.v, side, v_dot(v_unit(v_flat(va), hd), side) * -7 * dt); // trails back behind it
    float close = v_dot(v_flat(rel), hd), room = len - 4.5f; // the web is slack and he runs up on it: heels in
    if (close > 0 && len < b->r + 0.5f) W.v = v_mad(W.v, hd, -wm_min(close, (room < close * 0.8f ? 30.0f : 12.0f) * dt));
    if (b->r > T.tow) rate = wm_max(F.car_reel * reel_curve(b->r) - wm_max(v_dot(va, hd), 0), T.tow_over * 0.8f) * wm_01((b->r - T.tow) / 3);
    b->r = wm_max(b->r - rate * dt, wm_min(b->r, T.tow));
    if (b->r < T.tow) b->r = wm_min(T.tow, b->r + 5 * dt); // caught from close by: lets him fall back
    if (len > b->r) {
        float need = v_dot(va, d) + rate + wm_min((len - b->r) * 2.5f, 8) - v_dot(W.v, d); // keep up with it, win back what it stretched
        if (need > 0) W.v = v_mad(W.v, d, wm_min(need, T.tow_pull * dt));
    }
    W.cap = wm_max(F.car_max, v_len(v_flat(va)) + T.tow_over + wm_clamp(len - b->r, 0, 10)); cap_speed();
    V3 before = W.v, n;
    if (sweep(v_mul(W.v, dt), &n) && n.y < F.hit_up) {
        float into = -v_dot(len < 6 ? v_sub(before, va) : before, n);
        if (into > 5 && wall_hit(into, n, "dragged into something") && into > 14) return WHY_WALL;
    }
    float g = ground_below(W.p, 0);
    if (g < 0.1f || (W.drag && g < 0.45f && W.v.y < 1)) {
        if (!W.drag) event(WEB_EV_LAND, 2, v3(W.p.x, W.p.y - W.mid - g, W.p.z), UP);
        to_ground(&g); W.v.y = wm_max(W.v.y, 0) * 0.5f; W.drag = true;
    } else W.drag = false;
    W.ground = g; W.floor = W.p.y - W.mid - g;
    return WHY_NONE;
}
static int step(float dt, V3 ip) {
    if (W.mode == WEB_SWING && W.web.tow) return step_tow(dt, ip);
    W.drag = false;
    Web *rope = W.mode == WEB_SWING ? &W.web : 0;
    if (rope && rope->actor) W.cap = wm_max(F.h_max, v_len(v_flat(rope->va)) + 8); else W.cap = wm_max(F.h_max, W.cap - 12 * dt);
    float gravity = F.gravity * web_tune.gravity; V3 a = v3(0, -gravity, 0);
    if (rope) { // a web of a certain length: gravity + steering along the arc, the web itself only holds and shortens
        V3 d = v_unit(v_sub(rope->c, W.p), UP); a.y -= F.down_extra;
        if (!rope->calm) { // the first swing is over: he stays on the web and comes to rest under it
            V3 f = v_flat(W.v); if (!rope->dir_known && v_len(f) > 5) { rope->dir = v_unit(f, W.fwd); rope->dir_known = true; }
            float age = since(rope->t);
            if (age > 3.5f || (age > 0.7f && ((rope->dir_known && v_dot(f, rope->dir) < 2 && v_dot(v_sub(W.p, rope->c), rope->dir) > 0) || (W.deg > 80 && W.v.y > 0)))) {
                rope->calm = true; rope->calm_t = W.now; web_log("staying on the web");
            }
        }
        V3 dir = v_len(ip) > 0.1f ? ip : v_mul(v_unit(v_flat(W.v), W.fwd), rope->calm ? 0 : 0.35f); // swings on by itself (DefaultForwardInputAccel)
        V3 along = v_mad(dir, d, -v_dot(dir, d)), u = v_unit(along, dir);
        a = v_mad(a, along, T.swing * web_tune.strength * wm_01(1 - wm_max(v_dot(W.v, u), 0) / T.swing_top));
    } else if (W.mode == WEB_SKID) {
        float k = wm_exp(-F.skid_friction * dt); W.v = v3(W.v.x * k, 0, W.v.z * k); a = air_accel(v3(0, 0, 0), ip, 0.5f);
    } else a = air_accel(a, ip, F.input_air);
    W.v = v_mad(W.v, a, dt); cap_speed();
    if (rope && rope->calm) {
        // for a swing the middle of the arc lies out from the wall and to the side; at rest he hangs right under the place where the web sticks
        float calm = since(rope->calm_t); V3 o = v_flat(rope->n), home = v_mad(rope->p, v_unit(o, UP), !rope->actor && v_len(o) > 0.3f ? 0.6f : 0);
        V3 way = v_sub(home, rope->c); float far = v_len(way);
        if (far > 0.01f) rope->c = v_mad(rope->c, way, wm_min(1, 3.5f * wm_01((10 - v_len(W.v)) / 6) * wm_01(calm) * dt / far));
        if (far > 0.3f) rope->r = wm_max(rope->r, wm_min(v_len(v_sub(rope->c, W.p)), rope->r + 2 * dt));
        bool stick = v_len(ip) > 0.1f;
        if (!stick) { o = v_flat(v_sub(rope->c, W.p)); W.v = v_mad(W.v, o, wm_min(2.5f, 6 / wm_max(v_len(o), 0.1f)) * dt); } // a short web close to the ground hangs loose
        float k = wm_exp(-(stick ? T.calm_stick : T.calm) * (W.deg > 75 ? 2.5f : 1) * wm_01(calm / 0.6f) * dt);
        W.v = v_mad(rope->va, v_sub(W.v, rope->va), k);
    }
    V3 before = W.v, n = UP; bool hit = sweep(v_mul(W.v, dt), &n);
    if (rope) {
        // shorten it (ReelingSpeed) until the bottom of the arc clears the ground
        float age = since(rope->t), want = wm_max(T.short_web, rope->c.y - W.floor - W.mid - T.clear);
        float rate = F.reel * web_tune.strength * reel_curve(rope->r) * wm_01((rope->r - want) / 4) * wm_01(age / 0.15f);
        rate = wm_max(rate, (rope->calm ? 0 : T.climb) * wm_01((rope->r - T.short_web) / 3) * wm_01(age / 0.5f));
        rope->r = wm_max(wm_min(T.short_web, rope->r), rope->r - rate * dt);
        V3 to = v_sub(rope->c, W.p); float len = wm_max(v_len(to), 0.01f); V3 d = v_mul(to, 1 / len);
        if (len < rope->r) rope->r = wm_max(wm_max(len, rope->r - T.slack * dt), T.short_web); // takes up slack, so it never snaps tight
        rope->r = wm_max(rope->r, len - 2.5f); // something in the way: the web gives
        if (len > rope->r - 0.05f) {
            float need = rate + wm_clamp((len - rope->r) * 8, -0.4f, 8) - v_dot(W.v, d) + v_dot(rope->va, d);
            if (need > 0) { W.v = v_mad(W.v, d, wm_min(need, T.pull * dt)); cap_speed(); }
        }
    }
    if (hit && n.y < F.hit_up) {
        float into = -v_dot(before, n);
        if (into > 3 && wall_hit(into, n, "wall hit") && rope && !rope->calm) { rope->calm = true; rope->calm_t = W.now; }
    }
    // the ground
    V3 gn; float g = ground_below(W.p, &gn);
    if (W.mode == WEB_SWING) {
        if (g < 30) W.floor = W.p.y - W.mid - g;
        if (g < T.clear && W.v.y < (T.clear - g) * 3) W.v.y = wm_min(W.v.y + 45 * dt, (T.clear - g) * 3); // pulled clear of the ground, no dragging
        if (g < 0.02f) { to_ground(&g); W.v.y = wm_max(W.v.y, 0); }
    } else if (W.mode == WEB_AIR) {
        if (g < 0 && W.v.y > 0) { W.p.y -= g; g = 0; } // a slope that climbs faster than he does
        if (g < 0.1f && W.v.y <= 0) {
            to_ground(&g); W.v.y = 0;
            if (gn.y < F.walkable) { W.v = v_mad(W.v, v_flat(gn), 3); W.ground = 0; return WHY_NONE; }
            event(WEB_EV_LAND, 2, v3(W.p.x, W.p.y - W.mid - g, W.p.z), gn);
            if (v_len(W.v) <= F.skid_end) { W.ground = g; return WHY_LANDED; }
            W.mode = WEB_SKID; W.id = NO_CLIP; web_log("skid at %.1f m/s", (double)v_len(W.v));
        }
    } else if (W.mode == WEB_SKID) {
        if (g > 0.8f) W.mode = WEB_AIR; else to_ground(&g);
        if (W.jump) { W.jump = false; W.mode = WEB_AIR; W.v.y = F.skid_jump; W.p.y += 0.12f; W.id = NO_CLIP; web_log("jump off the skid"); }
        if (v_len(W.v) < F.skid_end) { W.ground = g; return WHY_SKID_OVER; }
    }
    W.ground = g;
    return WHY_NONE;
}

// the body lines up with the web in the air, upright otherwise
static void turn(float dt, const Cam *cam) {
    V3 up = UP; float speed = F.rot_air; W.rot_t += dt; bool swing = W.mode == WEB_SWING;
    if (swing && W.ground > 1 && !W.web.tow) {
        up = v_unit(v_sub(W.web.p, W.p), UP);
        if (W.web.calm) up = v_unit(v_mad(up, UP, 3 * wm_01(since(W.web.calm_t) / 1.2f) * wm_01((5 - v_len(W.v)) / 3)), UP); // and hangs straight
        if (up.y < -0.2f) { up.y = -0.2f; up = v_unit(up, UP); }
        speed = F.rot_max * wm_01(W.rot_t / F.rot_ramp);
    } else if (W.mode != WEB_AIR) speed = 5;
    float ang = wm_acos(v_dot(W.up, up)), sn = wm_sin(ang);
    if (ang > 1e-3f && sn > 1e-4f) {
        float s = wm_min(wm_min(ang, speed * dt), ang * wm_min(1, 9 * dt)); // eases in, no stop
        W.up = v_unit(v_mad(v_mul(W.up, wm_sin(ang - s) / sn), up, wm_sin(s) / sn), up);
    }
    V3 want = v_flat(W.v); if (v_len(want) < (swing ? 5 : 2)) want = W.fwd;
    if (W.mode == WEB_SKID) want = v_flat(cam->f); else if (swing && W.web.tow) want = v_flat(v_sub(W.web.p, W.p));
    W.fwd = v_unit(v_mad(W.fwd, v_unit(want, W.fwd), wm_min(1, 8 * dt)), W.fwd);
}

static void arc_angle(void) { // before the bottom of the arc < 0, past it > 0; side lean of the web (right > 0); from straight up
    V3 to = v_sub(W.web.c, W.p), f = v_len(v_flat(W.v)) > 5 ? v_unit(v_flat(W.v), W.fwd) : v_unit(v_flat(W.fwd), FORWARD), r = v_right(f);
    W.deg = WM_DEG * wm_atan2(-v_dot(to, f), to.y);
    W.roll = WM_DEG * wm_atan2(v_dot(to, r), wm_max(wm_abs(to.y), 0.1f));
    W.lean = WM_DEG * wm_acos(to.y / wm_max(v_len(to), 0.01f));
}
static void swing_pose(void) {
    static const int ARC[2][3][5] = { // hand, side (left, none, right), place
        { { WEB_CLIP_a1l, WEB_CLIP_a2l, WEB_CLIP_a3l, WEB_CLIP_a4l, WEB_CLIP_a5l }, { WEB_CLIP_a1, WEB_CLIP_a2, WEB_CLIP_a3, WEB_CLIP_a4, WEB_CLIP_a5 },
          { WEB_CLIP_a1r, WEB_CLIP_a2r, WEB_CLIP_a3r, WEB_CLIP_a4r, WEB_CLIP_a5r } },
        { { WEB_CLIP_b1l, WEB_CLIP_b2l, WEB_CLIP_b3l, WEB_CLIP_b4l, WEB_CLIP_b5l }, { WEB_CLIP_b1, WEB_CLIP_b2, WEB_CLIP_b3, WEB_CLIP_b4, WEB_CLIP_b5 },
          { WEB_CLIP_b1r, WEB_CLIP_b2r, WEB_CLIP_b3r, WEB_CLIP_b4r, WEB_CLIP_b5r } } };
    static const int LOW[2][4] = { { WEB_CLIP_gl1, WEB_CLIP_gl2, WEB_CLIP_gl3, WEB_CLIP_gl4 }, { WEB_CLIP_gr1, WEB_CLIP_gr2, WEB_CLIP_gr3, WEB_CLIP_gr4 } };
    float deg = W.deg, roll = W.roll, age = since(W.web.t); int hand = W.web.hand;
    if (W.web.calm && W.ground > 0.5f && v_len(v_sub(W.v, W.web.va)) < (W.id == WEB_CLIP_hang ? 4 : 2.5f)) { play(WEB_CLIP_hang, 0.5f, true, 0); return; }
    // close to the ground: the ground arcs under 70 cm, the flat pose above, until 5 m (Swing state machine)
    W.low = W.ground < (W.low ? F.low_leave : F.low_enter);
    if (W.low) {
        if (W.ground < F.low_pose) play(LOW[roll >= 5][deg < -67 ? 0 : deg < -22 ? 1 : deg < 34 ? 2 : 3], 0.35f, true, 0);
        else play(WEB_CLIP_low, 0.4f, true, wm_mod(age, PERF[0]) / PERF[0]);
        return;
    }
    if (v_len(W.v) < 3 && wm_abs(deg) < 25) { play(WEB_CLIP_hang, 0.5f, true, 0); return; }
    float width = hand ? 45 : 60; // WestSausage_Swing_Arc_2Hand_BS / 1Hand_BS
    int k = (int)wm_clamp(wm_floor(deg / width + 0.5f) + 3, 1, 5);
    if (W.arc && wm_abs(deg - (float)(W.arc - 3) * width) < width * 0.62f) k = W.arc; // no flicker on the borders
    int side = roll > F.roll_side ? 1 : roll < -F.roll_side ? -1 : 0;
    if (side != W.side && W.side != SIDE_UNSET && wm_abs(wm_abs(roll) - F.roll_side) < 6) side = W.side;
    W.arc = k; W.side = side;
    play(ARC[hand][side + 1][k - 1], 0.35f, true, wm_mod(age, PERF[hand]) / PERF[hand]);
}
static void skid_pose(V3 ip) { // WestSausage_Skid_Arc_BS, _Moving_BS and their second set
    static const int POSE[2][6] = { { WEB_CLIP_m_fast, WEB_CLIP_m_back, WEB_CLIP_m_left, WEB_CLIP_m_right, WEB_CLIP_m_leftt, WEB_CLIP_m_rightt },
                                    { WEB_CLIP_f_fast, WEB_CLIP_f_back, WEB_CLIP_f_left, WEB_CLIP_f_right, WEB_CLIP_f_leftt, WEB_CLIP_f_rightt } };
    V3 f = v_unit(v_flat(W.fwd), FORWARD), v = v_unit(v_flat(W.v), W.fwd); float a = WM_DEG * wm_atan2(v_dot(v, v_right(f)), v_dot(v, f)); // right > 0
    int k = wm_abs(a) < 45 ? 0 : wm_abs(a) > 135 ? 1 : (a > 0 ? 3 : 2) + (v_len(ip) > 0.1f ? 0 : 2);
    if (W.skid >= 0 && since(W.skid_t) < 0.3f) k = W.skid;
    if (k != W.skid) { W.skid = k; W.skid_t = W.now; }
    play(POSE[W.second_skid][k], 0.3f, false, 0);
}
static void choose_clip(V3 ip) {
    if (W.mode != WEB_SKID) W.skid = -1;
    if (W.wall_on && W.now < W.wall_until) return;
    W.wall_on = false;
    if (W.mode == WEB_SWING) {
        if (W.now <= W.cast_until) return;
        if (W.web.tow && W.ground < 1) play(W.second_skid ? WEB_CLIP_f_fast : WEB_CLIP_m_fast, 0.3f, true, 0); else swing_pose();
    } else if (W.mode == WEB_SKID) skid_pose(ip);
    else if (W.v.y < -30) play(WEB_CLIP_freefall, 0.5f, true, 0);
    else if (W.id == WEB_CLIP_fallinto) { if (clip_done(0.5f)) play(WEB_CLIP_fallloop, 0.8f, true, 0); }
    else if (W.id != WEB_CLIP_fallloop && W.id != WEB_CLIP_freefall && (W.id < 0 || clip_done(0.4f))) play(WEB_CLIP_fallinto, 0.6f, false, 0);
}

// ---- the swing camera: falls back with speed, leans against side and up speed, wider view, a kick when a web catches / lets go ----
static void camera_off(void) { W.cam_on = W.rel_known = W.boost = false; W.cam_w = 0; W.cam_v = W.cam_rest = v3(0, 0, 0); }
static void camera(float dt, const Cam *cam, V3 pos) { // pos = his middle as the game's camera saw him
    float strength = web_tune.camera; bool want = W.held && W.cam_wanted && strength > 0;
    W.cam_w = wm_01(W.cam_w + (want ? dt / 0.3f : -dt));
    if (W.cam_w <= 0) { if (W.cam_on) camera_off(); return; }
    if (!W.cam_on) { W.cam_on = true; W.cam_fov = cam->base_fov; W.rel_known = false; W.cam_rest = v3(0, 0, 0); }
    V3 dv = v_sub(W.held ? W.v : v3(0, 0, 0), W.cam_v); float l = v_len(dv); if (l > 0) W.cam_v = v_mad(W.cam_v, dv, wm_min(1, 20 * dt / l));
    V3 v = W.cam_v; float speed = v_len(v), side = remap(v_dot(v, cam->r), -8, 8, -1, 1), rise = remap(v.y, -24, 16, -2.5f, 0.5f);
    float back = -0.5f * remap(speed, 4, 13, 0.4f, 1) * remap(wm_abs(side), 0, 1, 0.8f, 4) * (rise > 0 ? remap(rise, 0, 0.5f, 0.8f, 6.5f) : remap(-rise, 0, 2.5f, 0.8f, 2));
    back = wm_clamp(back, -3.5f, 0);
    if (W.boost) { float k = since(W.boost_t) / W.boost_len; if (k > 1) W.boost = false; else back += curve(ZOOM_CURVE, 4, k) * W.boost_far; }
    float k = W.cam_w * W.cam_w * (3 - 2 * W.cam_w) * strength;
    // Frames of uneven length would shake the picture, so: the camera's place relative to him, evened out. All of this is about the frame
    // the game's camera was last in, with `pos` where he was then: the result is an offset on the newest camera, and that has moved on
    // with him by itself. (From where he is now, as in 0.1.0, it ran ahead of him by two frames of his way)
    V3 base;
    if (W.held) {
        V3 o = v_sub(cam->base, pos), q = v3(v_dot(o, cam->f), v_dot(o, cam->r), v_dot(o, cam->u));
        if (!W.rel_known || v_len(v_sub(q, W.cam_rel)) > 3) W.cam_rel = q;
        W.rel_known = true; W.cam_rel = v_mad(W.cam_rel, v_sub(q, W.cam_rel), 1 - wm_exp(-10 * dt));
        base = v_mad(v_mad(v_mad(pos, cam->f, W.cam_rel.x), cam->r, W.cam_rel.y), cam->u, W.cam_rel.z);
        W.cam_rest = v_sub(base, cam->base);
    } else { W.rel_known = false; W.cam_rest = v_mul(W.cam_rest, wm_exp(-10 * dt)); base = v_add(cam->base, W.cam_rest); } // no jump when he is given back
    V3 p = v_mad(v_mad(v_mad(base, cam->f, back * k), cam->r, -0.7f * side * k), cam->u, (-0.3f - 0.6f * rise) * k);
    V3 me = pos; me.y += B.eye * W.k;
    V3 d = v_sub(p, me); float far = v_len(d); Hit h; // not through walls
    if (far > 0.01f && ray(me, v_mad(p, d, 0.25f / far), WEB_RAY_SOLID, &h) && h.d < far + 0.25f) p = v_mad(me, d, wm_max(wm_min(0.3f, h.d * 0.5f), h.d - 0.25f) / far);
    float wide = 2 * wm_atan(wm_tan(remap(speed, 0, 21, 80, 106) / WM_DEG / 2) * 9 / 16), normal = 2 * wm_atan(wm_tan(80 / WM_DEG / 2) * 9 / 16); // Fortnite counts the width
    float fov = want ? cam->base_fov * mix(1, wide / normal, strength) : cam->base_fov;
    W.cam_fov += (fov - W.cam_fov) * (1 - wm_exp(-2.5f * dt)); W.cam_off = v_sub(p, cam->base); W.cam_him = v_sub(p, pos);
}

// ---- a frame ----
static void web_checks(const Cam *cam, bool fire, int why) { // when the web comes off by itself
    float len = v_len(v_sub(W.web.p, W.p)), max = web_max();
    if (!fire) {
        if (since(W.web.t) < T.tap && !W.web.tow) { W.v.y = wm_max(W.v.y, T.lift); W.deg = 0; release(cam, "tap", true); } // just a tap: up he goes
        else release(cam, "let go", false);
    } else if (W.web.gone) release(cam, "the actor is gone", true);
    else if (W.web.tow && why == WHY_WALL) release(cam, "wall", true);
    else if (len > max) release(cam, "web too long", true);
    else if (!W.web.tow && since(W.slow_t) > F.slow_tick) { // standing on the ground with a web: that's no hanging
        W.slow_t = W.now; W.slow = v_len(W.v) < F.slow && W.ground < 0.3f ? W.slow + 1 : 0;
        if (W.slow >= 3 && since(W.web.t) > 0.6f) release(cam, "on the ground", true);
    }
}
static void fly(const Cam *cam, V3 ip, float dt, bool fire) {
    // 60 steps a second, but never more than four a frame: a slow frame must not make the next one slower. Below 30 frames a second
    // the steps get longer (up to 1/30 s), below 7.5 he flies slower than the clock
    int n = (int)wm_clamp(-wm_floor(-(dt * 60 - 0.001f)), 1, X.steps), why = WHY_NONE; Web *b = &W.web; V3 move = v3(0, 0, 0);
    if (W.web_on && b->actor) { // the web stays on the actor
        V3 at;
        if (!b->gone && web_actor_to_world(b->actor, b->local, &at) && v_finite(at)) {
            V3 way = v_sub(to_core(at), b->p);
            if (v_len(way) > 25) b->gone = true;
            else {
                move = v_mul(way, 1 / (float)n);
                if (W.now > b->t && dt > 0.001f) { // the speed, evened out a little: the game may move it on every second frame only
                    V3 va = v_mul(way, 1 / dt);
                    b->va = b->va_known ? v_mad(b->va, v_sub(va, b->va), 1 - wm_exp(-20 * dt)) : va; b->va_known = true;
                }
            }
        } else b->gone = true;
        bool tow = towing();
        if (tow != b->tow) { b->tow = tow; b->r = v_len(v_sub(b->p, W.p)); b->c = b->p; web_log("%s", tow ? "dragged behind it" : "lifted off the ground"); }
    }
    for (int i = 0; i < n && !why; i++) {
        if (W.web_on) { b->p = v_add(b->p, move); b->c = v_add(b->c, move); }
        V3 was = W.p; Hit h;
        why = step(dt / (float)n, ip);
        if (!v_finite(W.p) || !v_finite(W.v)) { W.p = was; W.v = v3(0, 0, 0); web_log("bad numbers"); give_back("bad numbers"); return; }
        if (ray(was, W.p, WEB_RAY_SOLID, &h)) { W.p = was; stop_into(h.n); } // whatever put him through a wall: back
    }
    if (W.mode == WEB_SWING) { arc_angle(); web_checks(cam, fire, why); }
    else if (why) { give_back(why == WHY_LANDED ? "landed" : "skid over"); return; }
    // ways out that need no landing
    if (W.mode != WEB_AIR || v_len(v_sub(W.p, W.still_p)) > X.stuck_move) { W.still_p = W.p; W.still_t = W.now; }
    if (since(W.still_t) > X.stuck_after) { give_back("stuck"); return; }
    Hit h;
    if (W.mode == WEB_AIR && W.ground > 90 && !ray(W.p, v3(W.p.x, W.p.y - X.void_ray, W.p.z), WEB_RAY_SOLID, &h)) {
        if (!W.in_void) { W.in_void = true; W.void_t = W.now; }
        if (since(W.void_t) > X.void_after) { give_back("nothing below"); W.safe = false; return; } // the game's own fall into the void
    } else W.in_void = false;
    turn(dt, cam); choose_clip(ip);
}

static bool read_camera(const WebIn *in, Cam *cam) {
    bool ok = v_finite(in->cam_pos) && v_finite(in->cam_f) && v_finite(in->cam_r) && v_finite(in->cam_u) && v_len(in->cam_f) > 0.5f && v_len(in->cam_r) > 0.5f && v_len(in->cam_u) > 0.5f;
    if (ok) {
        W.cam_last.base = to_core(in->cam_pos); W.cam_last.f = v_unit(in->cam_f, FORWARD); W.cam_last.r = v_unit(in->cam_r, v3(1, 0, 0)); W.cam_last.u = v_unit(in->cam_u, UP);
        W.cam_last.base_fov = in->cam_fov > 0.05f && in->cam_fov < 3 ? in->cam_fov : 50 / WM_DEG;
        W.cam_known = true;
    }
    *cam = W.cam_last; cam->p = W.cam_on ? v_add(v_add(to_core(in->pos), v3(0, W.mid, 0)), W.cam_him) : cam->base; // where the picture is taken from, as the player sees it
    return W.cam_known;
}
static void toggle(void) {
    W.on = !W.on;
    if (!W.on) {
        W.aim.ok = false; event(WEB_EV_UNEQUIP, 0, W.p, UP);
        if (W.held) { if (W.mode == WEB_SWING) { W.web_on = false; W.mode = WEB_AIR; W.id = NO_CLIP; } }
        else { W.mode = WEB_OFF; if (W.equipping) { W.equipping = false; stop_clip(); } }
    } else {
        if (!W.held) { W.mode = WEB_READY; W.id = NO_CLIP; play(WEB_CLIP_equip, 0.2f, false, 0); W.equipping = true; }
        event(WEB_EV_EQUIP, 0, W.p, UP);
    }
    web_log("web shooters %s", W.on ? "on" : "off");
}
static void frame(const WebIn *in, float dt) {
    bool fire = in->fire_held && W.on, press = fire && !W.fire_was; Cam cam;
    W.now += (double)dt;
    if (W.safe && W.now > W.safe_until) W.safe = false;
    if (in->toggle_pressed && (in->allowed || W.on)) { toggle(); fire = in->fire_held && W.on; press = fire && !W.fire_was; }
    if (in->camera_toggle_pressed) { W.cam_wanted = !W.cam_wanted; web_log("swing camera %s", W.cam_wanted ? "on" : "off"); }
    bool allowed = in->allowed && v_finite(in->pos);
    if (allowed && W.held) { // the game put him somewhere else (a door, a fall into the void): it's right
        W.moved = v_len(v_sub(in->pos, W.last_out)) > (X.moved + 0.25f * v_len(W.v)) * wm_max(W.scale, 1) ? W.moved + 1 : 0;
        if (W.moved >= 3) { give_back("moved by the game"); W.used = true; }
    }
    if (!allowed || !read_camera(in, &cam)) {
        if (W.held) give_back("not allowed");
        if (W.equipping) { W.equipping = false; stop_clip(); }
        camera_off(); W.aim.ok = false; W.loose_on = false;
        if (fire) W.used = true; // a button still held afterwards doesn't shoot
        W.fire_was = fire; return;
    }
    V3 pos = to_core(in->pos); pos.y += W.mid;
    if (W.equipping && (W.held || clip_done(0.25f))) { W.equipping = false; if (!W.held) stop_clip(); }
    W.jump = in->jump_pressed && W.held && W.mode == WEB_SKID;

    if (press) W.used = false;
    bool cool = W.shot_known && since(W.shot_t) < T.wait * web_tune.wait;
    if (W.on && W.mode != WEB_SWING) {
        if (++W.aim_n % 3 == 0 || press) W.aim = target(&cam, W.held ? W.p : pos, W.held ? W.ground : 0);
        if (fire && !W.used && !cool && (!W.detach_known || since(W.last_detach) > F.again)) {
            if (W.aim.ok) { W.used = true; W.shot_known = true; W.shot_t = W.now; attach(in, &cam, W.aim); W.aim.ok = false; }
            else if (press) { event(WEB_EV_CANNOT, 0, W.held ? W.p : pos, UP); web_log("nothing to swing from there"); }
        }
    } else W.aim.ok = false;
    W.fire_was = fire;

    if (W.held) fly(&cam, steering(in, &cam), dt, fire);
    camera(dt, &cam, pos);
    if (W.web_on && !W.web.hit && since(W.web.t) >= 0.09f) { W.web.hit = true; event(WEB_EV_ATTACH_WALL, 1, W.web.p, W.web.n); }
    if (W.loose_on && since(W.loose.t) >= 0.55f) W.loose_on = false;
}

// WestSausage_InAir_Swing_Loop_Cue: every layer by speed (0..20 m/s), web angle (20..75 degrees from straight up), web length (10..50 m)
static float loop_volume(float v) { return v > 0.02f ? wm_min(v, 1) : 0; }
static void loops(WebOut *o) {
    float s = wm_01(v_len(W.v) / 20), a = wm_01((W.lean - 20) / 55), l = wm_01(((W.web_on ? v_len(v_sub(W.web.p, W.p)) : 0) - 10) / 40), m = 0.5f * mix(0.1f, 1, s);
    bool attached = W.mode == WEB_SWING && !W.drag; float on = attached ? 1 : 0;
    o->loop_vertical = loop_volume(m * on * mix(1, 0.7f, l) * mix(1, 0.5f, a) * (1 - a));
    o->loop_horizontal = loop_volume(m * on * mix(1, 0.7f, l) * mix(1, 0.5f, a) * a);
    o->loop_rope = loop_volume(m * on * 2 * mix(0.75f, 1.5f, l) * mix(1, 0.5f, a));
    o->loop_speed = loop_volume(m * (attached ? 1.5f * mix(0.5f, 1, a) : 0.8f) * mix(0.2f, 1, s));
    o->loop_lowest = loop_volume(m * on * mix(1, 0.5f, a) * mix(0.01f, 1, wm_01((s - 0.7f) / 0.3f)));
    o->loop_skid = loop_volume(W.mode == WEB_SKID || W.drag ? s * 0.55f : 0);
}
static void write_out(const WebIn *in, WebOut *o) {
    *o = (WebOut){ .mode = W.mode, .holds_link = W.held, .safe_fall = W.held || W.safe, .clip = W.shown, .events = W.events };
    if (W.held) {
        o->pos = to_game(v3(W.p.x, W.p.y - W.mid, W.p.z)); o->vel = to_game(W.v); o->up = W.up;
        V3 level = v_unit(v_cross(UP, v_right(W.fwd)), W.fwd); o->fwd = v_unit(v_mad(W.fwd, W.up, -v_dot(W.fwd, W.up)), level);
        W.last_out = o->pos; loops(o);
    } else { // his own; on the frame he is given back, vel is what he leaves with
        o->pos = v_finite(in->pos) ? in->pos : W.last_out; o->up = UP;
        o->vel = W.safe && W.safe_until - W.now > 1.4999 ? to_game(W.v) : v_finite(in->vel) ? in->vel : v3(0, 0, 0);
        o->fwd = v_finite(in->fwd) ? v_unit(in->fwd, FORWARD) : FORWARD;
    }
    if (W.shown >= 0) {
        float age = since(W.clip_t), ph = W.clip_from + age / CLIP_LEN[W.shown];
        o->clip_time = age; o->clip_blend = W.clip_blend; o->clip_loop = W.clip_loop; o->clip_phase = W.clip_loop ? wm_mod(ph, 1) : wm_01(ph);
    }
    if (W.web_on) o->strand[0] = (WebStrand){ .on = true, .from = to_game(v_mad(W.p, W.up, B.hand * W.k)), .to = to_game(W.web.p), .normal = W.web.n, .hand = W.web.hand, .age = since(W.web.t) };
    if (W.loose_on) { // the free end drops and the strand runs back to the wall
        float t = since(W.loose.t), k = t / 0.55f; V3 e = v_mad(W.loose.b, W.loose.v, 0.25f * k * (1 - 0.5f * k)); e.y -= 8 * t * t;
        o->strand[1] = (WebStrand){ .on = true, .from = to_game(v_mad(W.loose.a, v_sub(e, W.loose.a), 1 - k * k)), .to = to_game(W.loose.a), .normal = W.loose.n, .hand = W.loose.hand, .age = t, .loose = true };
    }
    bool cool = W.shot_known && since(W.shot_t) < T.wait * web_tune.wait; // no marker until the next web is ready
    o->aim_ok = W.on && W.aim.ok && !cool; if (o->aim_ok) o->aim = to_game(W.aim.p);
    if (W.events) { o->event_pos = to_game(W.ev_pos); o->event_normal = W.ev_normal; }
    o->cam_on = W.cam_on;
    if (W.cam_on) { o->cam_offset = to_game(W.cam_off); o->cam_fov = W.cam_fov - W.cam_last.base_fov; }
}

void web_core_reset(void) {
    uint32_t seed = W.seed; bool wanted = started ? W.cam_wanted : true;
    W = (__typeof__(W)){ .scale = 1, .mode = WEB_OFF, .id = NO_CLIP, .shown = NO_CLIP, .side = SIDE_UNSET, .skid = -1, .cam_wanted = wanted, .up = { 0, 1, 0 }, .fwd = { 0, 0, -1 } };
    W.seed = seed ? seed : 0x5eb5eb; started = true;
}
static float tuned(float v, float lo, float hi) { return wm_finite(v) ? wm_clamp(v, lo, hi) : 1; }
void web_core_step(const WebIn *in, WebOut *out) {
    if (!started) web_core_reset();
    web_tune = (WebTune){ tuned(web_tune.scale, 0.2f, 3), tuned(web_tune.range, 0.25f, 3), tuned(web_tune.strength, 0.25f, 3), tuned(web_tune.gravity, 0.25f, 3),
                          tuned(web_tune.wait, 0, 3), tuned(web_tune.camera, 0, 2) };
    if (!W.held && W.scale != web_tune.scale) { W.scale = web_tune.scale; camera_off(); W.loose_on = false; W.aim.ok = false; W.cam_known = false; }
    set_body(in->body_h);
    W.events = 0; W.ev_rank = -1;
    float dt = wm_finite(in->dt) ? wm_clamp(in->dt, 0, X.hitch_max) : 0;
    WebIn now = *in; // presses on a frame without time (the game stands still) count on the next one that has some
    now.jump_pressed |= W.late_jump; now.toggle_pressed |= W.late_toggle; now.camera_toggle_pressed |= W.late_camera;
    bool wait = dt <= 0 && in->allowed;
    W.late_jump = wait && now.jump_pressed; W.late_toggle = wait && now.toggle_pressed; W.late_camera = wait && now.camera_toggle_pressed;
    if (!wait) frame(&now, dt);
    write_out(in, out);
}
