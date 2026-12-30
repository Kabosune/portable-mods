// SPDX-License-Identifier: GPL-3.0-only
/*
 * web_swing.c - Web swinging solver. See web_swing.h for origin, licence and the coordinate contract.
 *
 * Changed from Web Shooters 0.1.1's swing.c (none of it alters a step on good input, see README.md):
 *   - one ws_state_t per player instead of a single global state, host callbacks instead of linked functions
 *   - Z-up at the boundary (ws_from_host / ws_to_host)
 *   - no clips, sound volumes, loose-strand drawing or log lines
 *   - finite but absurd host numbers (WS_COORD_LIMIT) count as unusable, like NaN
 *
 * The order of the arithmetic is the original's on purpose: test_web_swing.c compares every bit.
 */

#include "web_swing.h"
#include "ws_math.h"

/* ---- the numbers ---- */

/* Fortnite's own, as dreddsy's script has them (meters, seconds). */
#define F_REEL          24.5f
#define F_REEL_LEN      40.0f
#define F_GRAVITY       18.0f
#define F_DOWN_EXTRA    0.5f
#define F_H_MAX         21.0f
#define F_INPUT_AIR     1.0f
#define F_INPUT_FULL    12.0f
#define F_INPUT_MIN     0.1f
#define F_ATTACH_SPEED  5.0f
#define F_JUMP_LEN      60.0f
#define F_JUMP_MAX      15.0f
#define F_JUMP_FIRST    6.0f
#define F_JUMP_GROUND   2.0f
#define F_RANGE         48.0f
#define F_RANGE1        35.0f
#define F_R1            3.0f
#define F_R2            6.0f
#define F_RANGE_HIGH    1.8f
#define F_CAM_OFFSET    0.5f
#define F_WALKABLE      0.7f
#define F_MAX_WEB       80.0f
#define F_NEAR          4.0f
#define F_NEAR_AIM      6.0f
#define F_SLOW          4.0f
#define F_SLOW_TICK     0.2f
#define F_CAR_REEL      16.0f
#define F_CAR_MAX       16.0f
#define F_CAR_FRICTION  0.2f
#define F_AGAIN         0.2f
#define F_SKID_END      6.4f
#define F_SKID_FRICTION 2.0f
#define F_HIT_UP        0.6f
#define F_ROT_MAX       6.0f
#define F_ROT_RAMP      0.75f
#define F_ROT_AIR       2.0f
#define F_SKID_JUMP     5.0f

/* dreddsy's estimates. */
#define T_ACCEL      8.0f   /* steering in the air (m/s2) */
#define T_SWING      9.0f   /* steering on the web (m/s2) */
#define T_SWING_TOP  26.0f  /* the speed where it stops adding */
#define T_CLEAR      2.2f   /* feet above the ground at the bottom of the arc */
#define T_SHORT_WEB  5.0f
#define T_OUT        2.0f   /* swing point this far out from the wall */
#define T_SIDE       0.65f  /* share of the sideways distance taken out of the swing */
#define T_SIDE_MAX   14.0f
#define T_TOW        7.5f   /* web length behind an actor */
#define T_TOW_PULL   70.0f
#define T_TOW_OVER   6.0f
#define T_PULL       110.0f /* how hard the web can pull (m/s2) */
#define T_SLACK      5.0f
#define T_CLIMB      1.5f
#define T_CALM       1.5f   /* how fast swinging dies down without the stick (1/s) */
#define T_CALM_STICK 0.5f   /* ... and with it */
#define T_TAP        0.3f
#define T_LIFT       13.0f
#define T_WAIT       1.5f

/* The body, for the original's 1.8 m. */
#define B_HEIGHT   1.8f
#define B_MIDDLE   1.0f
#define B_TOP      0.5f
#define B_LOW      (-0.6f)
#define B_SIDE     0.3f
#define B_REACH    0.4f
#define B_WALL     0.42f
#define B_FOOT     0.22f
#define B_FOOT_RAY 1.2f
#define B_HAND     0.5f
#define B_EYE      0.6f
#define B_HEAD     0.85f

/* Web Shooters' own safety limits. */
#define X_FALL_MAX    60.0f
#define X_STUCK_AFTER 1.0f
#define X_STUCK_MOVE  0.3f
#define X_VOID_RAY    1000.0f
#define X_VOID_AFTER  0.5f
#define X_MOVED       6.0f
#define X_STEPS       4.0f
#define X_HITCH_MAX   (4 / 30.0f)

/* Only with the speed settings, never in 0.1.1's. */
#define S_REACH      2.0f    /* webs reach up to this much farther at speed */
#define S_WIDE       12.0f   /* degrees the picture widens on top, from 21 to 84 m/s */

#define STOREY 3.84f /* the edge launch looks for more wall in steps of this */

static const float REEL_CURVE[5][2] = { { 0, 0.75f }, { 0.1f, 0.75f }, { 0.4f, 0.7375f }, { 1.0f, 0.8125f }, { 2.5f, 0.842f } };
static const float ZOOM_CURVE[4][2] = { { 0, 0 }, { 0.1625f, 1 }, { 0.376f, 0.924f }, { 1, 0 } };

static const ws_vec3_t UP = { 0, 1, 0 };
static const ws_vec3_t FORWARD = { 0, 0, -1 };
static const ws_vec3_t ZERO = { 0, 0, 0 };

enum { WHY_NONE, WHY_LANDED, WHY_SKID_OVER, WHY_WALL };

typedef struct ws_cam {
    ws_vec3_t p, base, f, r, u;
    float     base_fov;
} ws_cam_t;

typedef struct ws_aim {
    ws_vec3_t p, n;
    uint64_t  actor;
    int       ok;
} ws_aim_t;

typedef struct ws_hit {
    ws_vec3_t p, n;
    float     d;
    uint64_t  actor;
} ws_hit_t;

/* The host's input in the solver's axes, still in the host's meters. */
typedef struct ws_frame_in {
    ws_vec3_t pos, vel, fwd;
    ws_vec3_t cam_pos, cam_f, cam_r, cam_u;
    float     cam_fov, stick_x, stick_y;
    int       fire_held, jump, toggle, cam_toggle, allowed;
} ws_frame_in_t;

typedef struct ws_ctx {
    ws_state_t*       s;
    const ws_input_t* host;
    ws_params_t       tune;
    int               fast; /* one of the speed settings is on: else every number below is 0.1.1's */
    ws_frame_in_t     in;
} ws_ctx_t;

/* ---- helpers ---- */

static float since(const ws_state_t* s, double t) { return (float)(s->now - t); }
static void cue(ws_state_t* s, ws_cue_t what) {
    if (s->show.cues < WS_MAX_CUES) {
        s->show.cue[s->show.cues++] = (uint8_t)what;
    }
}
static ws_vec3_t to_core(const ws_state_t* s, ws_vec3_t a) { return ws_mul(a, 1 / s->scale); }
static ws_vec3_t to_game(const ws_state_t* s, ws_vec3_t a) { return ws_mul(a, s->scale); }

/* Several in one step: the place of the most telling one is given. */
static void event(ws_state_t* s, uint32_t what, int rank, ws_vec3_t pos, ws_vec3_t normal) {
    s->events |= what;
    if (rank >= s->ev_rank) {
        s->ev_rank = rank;
        s->ev_pos = pos;
        s->ev_normal = normal;
    }
}

static int ray(const ws_ctx_t* c, ws_vec3_t a, ws_vec3_t b, ws_ray_kind_t kind, ws_hit_t* out) {
    const ws_state_t* s = c->s;
    if (!c->host->raycast || !ws_finite3(a) || !ws_finite3(b)) {
        return 0;
    }
    float from[3], to[3];
    ws_to_host(from, to_game(s, a));
    ws_to_host(to, to_game(s, b));
    ws_raycast_hit_t h;
    memset(&h, 0, sizeof h);
    if (!c->host->raycast(from, to, kind, &h, c->host->host_ctx)) {
        return 0;
    }
    ws_vec3_t point = ws_from_host(h.point), normal = ws_from_host(h.normal);
    if (!ws_usable(point) || !ws_usable(normal)) {
        return 0;
    }
    out->p = to_core(s, point);
    out->n = ws_unit(normal, UP);
    out->d = ws_len(ws_sub(out->p, a));
    out->actor = h.actor;
    return 1;
}

static int actor_point(const ws_ctx_t* c, ws_actor_point_fn_t fn, uint64_t actor, ws_vec3_t in, ws_vec3_t* out) {
    float a[3], b[3] = { 0, 0, 0 };
    ws_to_host(a, in);
    if (!fn || !fn(actor, a, b, c->host->host_ctx)) {
        return 0;
    }
    *out = ws_from_host(b);
    return ws_usable(*out);
}

static float curve(const float (*c)[2], int n, float x) {
    for (int k = 1; k < n; k++) {
        if (x <= c[k][0]) {
            return c[k - 1][1] + (c[k][1] - c[k - 1][1]) * (ws_max(x, c[0][0]) - c[k - 1][0]) / (c[k][0] - c[k - 1][0]);
        }
    }
    return c[n - 1][1];
}
static float reel_curve(float len) { return curve(REEL_CURVE, 5, len / F_REEL_LEN); }
static float mix(float a, float b, float k) { return a + (b - a) * k; }
static float remap(float x, float a, float b, float c, float d) { return c + (d - c) * ws_01((x - a) / (b - a)); }

/* ---- taking the player and giving them back ---- */

static void set_body(ws_state_t* s, float body_h) {
    float h = body_h > 0.7f && body_h < 3.0f ? body_h : 1.5f; /* nonsense, NaN included: a medium body */
    float k = h / s->scale / B_HEIGHT;
    if (s->held) {
        s->p.y += (k - s->body_k) * B_MIDDLE; /* the feet stay */
    }
    s->body_k = k;
    s->mid = k * B_MIDDLE;
}

static void take(ws_ctx_t* c) {
    ws_state_t* s = c->s;
    if (s->held) {
        return;
    }
    s->p = to_core(s, c->in.pos);
    s->p.y += s->mid;
    s->v = ws_usable(c->in.vel) ? to_core(s, c->in.vel) : ZERO;
    s->fwd = ws_usable(c->in.fwd) ? ws_unit(ws_flat(c->in.fwd), FORWARD) : FORWARD;
    s->up = UP;
    s->held = 1;
    s->rot_t = 0;
    s->safe = 0;
    s->cap = 0;
    s->ground = 0;
    s->still_p = s->p;
    s->still_t = s->now;
    s->in_void = 0;
    s->moved = 0;
    s->last_out = c->in.pos;
}

static void give_back(ws_state_t* s, ws_return_reason_t why) {
    if (!s->held) {
        return;
    }
    s->held = 0;
    s->web_on = 0;
    s->drag = 0;
    s->jump = 0;
    s->mode = s->on ? WS_READY : WS_OFF;
    s->v.y = ws_min(s->v.y, 0);
    s->up = UP;
    s->safe = 1;
    s->safe_until = s->now + 1.5; /* a moment without fall damage */
    s->last_return = why;
    cue(s, WS_CUE_BACK);
}

/* ---- aiming: a straight line first, then a 3 m and a 6 m wide sweep around it ---- */

static int aim_fits(const ws_hit_t* h, ws_vec3_t me, float far_m) {
    float l = ws_len(ws_sub(h->p, me));
    return (h->actor || h->n.y < F_WALKABLE) && l > (h->actor ? F_NEAR : F_NEAR_AIM) && l < far_m;
}

static float web_max(const ws_ctx_t* c) { return F_MAX_WEB * ws_max(1, c->tune.range) * (c->fast ? S_REACH : 1); }

static ws_aim_t aim_from_hit(const ws_hit_t* h) {
    ws_aim_t a = { h->p, h->n, h->actor, 1 };
    return a;
}

static ws_aim_t target(const ws_ctx_t* c, const ws_cam_t* cam, ws_vec3_t me, float high) {
    ws_aim_t none;
    memset(&none, 0, sizeof none);
    float range = F_RANGE * c->tune.range;
    if (c->fast && c->s->held) { /* the next wall comes closer that much sooner */
        range *= ws_clamp(ws_len(ws_flat(c->s->v)) / F_H_MAX, 1, S_REACH);
    }
    float far_m = ws_min(range * (1 + (F_RANGE_HIGH - 1) * ws_01(high / 30)), web_max(c) - 1);
    ws_vec3_t from = ws_mad(cam->p, cam->f, ws_max(F_CAM_OFFSET, ws_dot(ws_sub(me, cam->p), cam->f))); /* not behind the player */
    ws_hit_t h;
    int any = ray(c, from, ws_mad(from, cam->f, far_m), WS_RAY_TARGET, &h);
    if (any && aim_fits(&h, me, far_m)) {
        return aim_from_hit(&h);
    }
    float stop = any ? h.d : far_m;
    for (int sweep_i = 0; sweep_i < 2; sweep_i++) {
        float r = sweep_i ? F_R2 : F_R1;
        float reach = ws_min((sweep_i ? F_RANGE : F_RANGE1) * far_m / F_RANGE, stop + r), best = 1e9f;
        ws_aim_t found = none;
        for (int k = 0; k < 8; k++) {
            float sn, cs;
            ws_sincos((float)k * WS_PI / 4, &sn, &cs);
            /* full width at the end of the sweep */
            ws_vec3_t dir = ws_unit(ws_mad(ws_mad(ws_mul(cam->f, reach), cam->r, cs * r), cam->u, sn * r), cam->f);
            ws_hit_t q;
            if (!ray(c, from, ws_mad(from, dir, reach), WS_RAY_TARGET, &q) || !aim_fits(&q, me, far_m) ||
                ws_dot(ws_sub(q.p, me), cam->f) <= 0) {
                continue;
            }
            ws_vec3_t o = ws_sub(q.p, from);
            float side = ws_len(ws_mad(o, cam->f, -ws_dot(o, cam->f)));
            if (side < best) {
                best = side;
                found = aim_from_hit(&q);
            }
        }
        if (found.ok) {
            return found;
        }
    }
    return none;
}

/* ---- web on / off ---- */

/* Distance from the feet to what is under them, and its normal; 99 = nothing. */
static float ground_below(const ws_ctx_t* c, ws_vec3_t p, ws_vec3_t* normal) {
    static const float FEET[8][2] = { { 1, 1 }, { -1, -1 }, { -1, 0.5f }, { 1, -0.5f }, { 0.5f, -1 }, { -0.5f, 1 }, { 0.5f, 0 }, { -0.5f, 0 } };
    const ws_state_t* s = c->s;
    ws_hit_t h;
    float g = 99;
    ws_vec3_t n = UP;
    if (ray(c, p, ws_v3(p.x, p.y - 70, p.z), WS_RAY_SOLID, &h)) {
        g = p.y - s->mid - h.p.y;
        n = h.n;
    }
    /* nothing close under the middle: the feet are wider than that (beams, edges) */
    if (g > 0.15f && s->held && s->mode != WS_SWING && s->v.y < 2) {
        for (int k = 0; k < 8; k++) {
            ws_vec3_t a = ws_v3(p.x + FEET[k][0] * B_FOOT * s->body_k, p.y, p.z - FEET[k][1] * B_FOOT * s->body_k);
            if (ray(c, a, ws_v3(a.x, a.y - s->mid - B_FOOT_RAY, a.z), WS_RAY_SOLID, &h) && h.n.y > 0.5f &&
                p.y - s->mid - h.p.y < g) {
                g = p.y - s->mid - h.p.y;
                n = h.n;
            }
        }
    }
    if (normal) {
        *normal = n;
    }
    return g;
}

/* The web leads to an actor about level with the player: dragged over the ground instead of swinging. */
static int towing(const ws_state_t* s) {
    if (!s->web_on || !s->web.actor) {
        return 0;
    }
    ws_vec3_t to = ws_sub(s->web.p, s->p);
    return to.y < 5 || to.y < 0.35f * ws_len(to);
}

static void boost(ws_state_t* s, float len, float far_m) {
    s->boost = 1;
    s->boost_t = s->now;
    s->boost_len = len;
    s->boost_far = far_m;
}

static void attach(ws_ctx_t* c, const ws_cam_t* cam, ws_aim_t at) {
    ws_state_t* s = c->s;
    int swinging = s->held && (s->mode == WS_AIR || s->mode == WS_SKID);
    take(c);
    memset(&s->web, 0, sizeof s->web);
    s->web.p = at.p;
    s->web.n = at.n;
    s->web.t = s->now;
    s->web.hand = s->hand;
    s->web_on = 1;
    s->hand = 1 - s->hand;
    if (at.actor) { /* remember the spot on it; without one it is taken as a wall */
        ws_vec3_t local;
        if (actor_point(c, c->host->actor_to_local, at.actor, to_game(s, at.p), &local)) {
            s->web.actor = at.actor;
            s->web.local = local;
        }
    }
    int tow = s->web.tow = towing(s);
    if (tow) {
        s->web.hand = 0;
    }
    s->mode = WS_SWING;
    s->slow = 0;
    s->slow_t = s->now;
    s->rot_t = 0;
    s->jump = 0;
    event(s, WS_EV_FIRE | WS_EV_SWING_START, 1, at.p, at.n);

    /* the first jump: the longer and flatter the web, the higher */
    ws_vec3_t to = ws_sub(at.p, s->p);
    float g = s->ground = ground_below(c, s->p, 0);
    s->show.throw_rise = to.y;
    s->show.throw_ground = g;
    s->show.throw_flying = swinging;
    if (!tow && (!swinging || g < 1)) {
        float jump = ws_01((ws_len(to) - to.y - F_JUMP_GROUND * ws_min(g, 10)) / F_JUMP_LEN) * F_JUMP_MAX;
        if (jump > s->v.y) {
            s->v.y = swinging ? jump : ws_max(jump, F_JUMP_FIRST);
        }
    }

    /* the swing center: out from the wall, and not as far to the side as the anchor */
    ws_vec3_t o = ws_flat(at.n);
    float out = ws_len(o) > 0.3f ? T_OUT : 0;
    s->web.c = ws_mad(at.p, ws_unit(o, UP), out);
    ws_vec3_t run = ws_len(ws_flat(s->v)) > 6 ? ws_unit(ws_flat(s->v), s->fwd) : ws_unit(ws_flat(cam->f), s->fwd);
    ws_vec3_t beside = ws_right(run);
    s->web.c = ws_mad(s->web.c, beside, -ws_clamp(ws_dot(ws_sub(s->web.c, s->p), beside) * T_SIDE, -T_SIDE_MAX, T_SIDE_MAX));
    if (s->web.actor) {
        s->web.c = at.p;
    }
    s->web.r = ws_len(ws_sub(s->web.c, s->p));
    s->floor = s->p.y - s->mid - ws_min(g, 60);
    ws_vec3_t d = ws_unit(to, UP);
    float speed = ws_dot(s->v, d);
    if (speed < F_ATTACH_SPEED && !tow) {
        s->v = ws_mad(s->v, d, F_ATTACH_SPEED - ws_max(speed, 0));
    }
    boost(s, 1.6f, -1.8f);
    s->show.throw_speed = ws_len(ws_flat(s->v));
    cue(s, WS_CUE_THROW);
}

/* A wall right in front when letting go: up and over its edge. */
static int edge_launch(const ws_ctx_t* c, const ws_cam_t* cam, ws_vec3_t* way) {
    const ws_state_t* s = c->s;
    ws_vec3_t dir = ws_unit(ws_flat(s->v), ws_unit(ws_flat(cam->f), s->fwd));
    ws_vec3_t from = ws_v3(s->p.x, s->p.y + 0.2f * s->body_k, s->p.z);
    ws_hit_t h;
    if (!ray(c, ws_mad(from, dir, -1), ws_mad(from, dir, 14), WS_RAY_SOLID, &h) ||
        -ws_dot(ws_unit(ws_flat(h.n), dir), dir) < 0.6f) {
        return 0; /* only a wall the player flies at */
    }
    ws_vec3_t best = h.p, out = ws_unit(ws_flat(h.n), ws_mul(dir, -1));
    float seen = -9;
    for (int k = 1; k <= 2; k++) { /* still wall one and two storeys higher? */
        ws_vec3_t a = ws_mad(h.p, out, 2.5f);
        a.y += (float)k * STOREY - ws_mod(h.p.y - s->floor, STOREY);
        ws_hit_t q;
        if (ray(c, a, ws_mad(a, out, -6), WS_RAY_SOLID, &q)) {
            ws_vec3_t e = ws_unit(ws_sub(q.p, s->p), UP);
            if (e.y > seen) {
                seen = e.y;
                best = q.p;
            }
        }
    }
    ws_vec3_t to = ws_sub(best, s->p);
    to.y = to.y * 2.5f + 3;
    if (h.d < 1.5f) {
        to = ws_mad(to, out, to.y * 0.15f + 3);
    }
    *way = to;
    return 1;
}

static void release(ws_ctx_t* c, const ws_cam_t* cam, ws_release_reason_t why, int plain) {
    ws_state_t* s = c->s;
    if (s->mode != WS_SWING || !s->web_on) {
        return;
    }
    ws_vec3_t to = ws_sub(s->web.p, s->p);
    float len = ws_max(ws_len(to), 0.01f);
    ws_vec3_t d = ws_mul(to, 1 / len);
    s->show.over_edge = 0;
    if (!plain) {
        float g = ws_min(ground_below(c, s->p, 0), 99), k = 0.5f + 0.1f * ws_01((g - 1) / 5);
        float along = ws_dot(d, s->v) * ws_max(len, 2.5f);
        along = (along < 0 ? -100 : 100) * ws_sqrt(ws_abs(along));
        ws_vec3_t o = ws_mad(ws_v3(s->v.x, s->v.y + 2, s->v.z), d, ws_clamp(len, 3, 4.5f) * k * 1.8f * ws_01((along + 200) / 1100));
        o.y = ws_max(o.y, k * 11.5f);
        ws_vec3_t e;
        if (!s->web.actor && edge_launch(c, cam, &e)) {
            e = ws_mul(ws_unit(e, UP), c->fast ? ws_max(20, 0.7f * ws_len(s->v)) : 20);
            if (e.y > o.y) {
                o = e;
                s->show.over_edge = 1;
            }
        }
        s->v = o;
    }
    s->web_on = 0;
    s->mode = WS_AIR;
    s->last_detach = s->now;
    s->detach_known = 1;
    s->rot_t = 0;
    s->last_release = why;
    boost(s, 2.4f, -2.2f);
    s->show.arc = s->deg;
    s->show.plain = plain;
    s->show.hand = s->web.hand;
    s->show.from = ws_mad(s->p, s->up, B_HAND * s->body_k);
    s->show.to = s->web.p;
    s->show.vel = s->v;
    s->show.normal = s->web.n;
    s->show.released = s->now;
    cue(s, WS_CUE_RELEASE);
    event(s, WS_EV_RELEASE, 0, ws_mad(s->p, s->up, B_HAND * s->body_k), s->up);
}

/* ---- movement ---- */

static void cap_speed(ws_state_t* s, float over) { /* over: how much more than the limit is let through */
    float h = ws_len(ws_flat(s->v)), m = (s->cap > 0 ? s->cap : F_H_MAX) + over;
    if (over > 0) {
        m = ws_max(ws_min(m, WS_MAX_SPEED), m - over);
    }
    if (h > m) {
        s->v.x *= m / h;
        s->v.z *= m / h;
    }
    s->v.y = ws_max(s->v.y, -X_FALL_MAX);
}

/* With the speed settings on: air resistance, and what stays of the speed above the limit. */
static float over_limit(const ws_ctx_t* c, float before, float dt) { /* before: the level speed without this step's steering */
    ws_state_t* s = c->s;
    if (!(c->tune.carry > 0)) {
        return 0;
    }
    float over = ws_max(ws_min(before, ws_len(ws_flat(s->v))) - s->cap, 0);
    return over * ws_exp(-4 * (1 - c->tune.carry) / c->tune.carry * dt);
}
static void drag(const ws_ctx_t* c, float dt) {
    ws_state_t* s = c->s;
    s->v = ws_mul(s->v, 1 / (1 + c->tune.drag * ws_len(s->v) / F_H_MAX * dt)); /* exact for v' = -k v|v|, so the same at every frame rate */
    s->v.y = ws_clamp(s->v.y, -WS_MAX_SPEED, WS_MAX_SPEED);
}

static void stop_into(ws_state_t* s, ws_vec3_t n) { s->v = ws_mad(s->v, n, -ws_min(0, ws_dot(s->v, n))); }

/* The body is five points; it moves by dp and slides along what it hits. */
static int sweep(ws_ctx_t* c, ws_vec3_t dp, ws_vec3_t* hit_n) {
    ws_state_t* s = c->s;
    int hit = 0;
    float reach = B_REACH * s->body_k;
    for (int turn_i = 0; turn_i < 3; turn_i++) {
        float l = ws_len(dp);
        if (l < 1e-4f) {
            break;
        }
        ws_vec3_t d = ws_mul(dp, 1 / l);
        ws_vec3_t side = ws_unit(ws_cross(d, ws_abs(d.y) > 0.9f ? ws_v3(1, 0, 0) : UP), ws_v3(1, 0, 0));
        ws_vec3_t bn = UP;
        float best = 1e9f;
        for (int k = 0; k < 5; k++) {
            ws_vec3_t a = k == 0 ? ws_v3(s->p.x, s->p.y + B_TOP * s->body_k, s->p.z)
                        : k == 1 ? s->p
                        : k == 2 ? ws_v3(s->p.x, s->p.y + B_LOW * s->body_k, s->p.z)
                                 : ws_mad(s->p, side, (k == 3 ? B_SIDE : -B_SIDE) * s->body_k);
            ws_hit_t h;
            if (ray(c, a, ws_mad(a, d, l + reach), WS_RAY_SOLID, &h) && ws_dot(h.n, d) < 0 && h.d < best) {
                best = h.d;
                bn = h.n;
            }
        }
        if (best > 1e8f) {
            s->p = ws_add(s->p, dp);
            break;
        }
        float go = ws_clamp(best - reach, 0, l);
        s->p = ws_mad(s->p, d, go);
        hit = 1;
        *hit_n = bn;
        ws_vec3_t rest = ws_mul(d, l - go);
        dp = ws_mad(rest, bn, -ws_dot(rest, bn) + 0.002f);
        stop_into(s, bn);
    }

    /* keep the body's width away from walls beside it (corners slip between the rays above) */
    ws_vec3_t f = ws_unit(ws_flat(s->v), s->fwd), r = ws_right(f);
    float wide = B_WALL * s->body_k;
    ws_hit_t h;
    for (int k = 0; k < 4; k++) {
        ws_vec3_t d = k == 0 ? r : k == 1 ? ws_mul(r, -1) : k == 2 ? f : ws_mul(f, -1);
        if (ray(c, s->p, ws_mad(s->p, d, wide), WS_RAY_SOLID, &h) && ws_dot(h.n, d) < -0.2f) {
            s->p = ws_mad(s->p, d, h.d - wide);
            stop_into(s, h.n);
        }
    }
    float head = B_HEAD * s->body_k; /* and the head under a ceiling */
    if (ray(c, s->p, ws_v3(s->p.x, s->p.y + head, s->p.z), WS_RAY_SOLID, &h) && h.n.y < -0.2f) {
        s->p.y += h.d - head;
        stop_into(s, h.n);
    }
    return hit;
}

static ws_vec3_t steering(const ws_ctx_t* c, const ws_cam_t* cam) {
    float x = ws_clamp(c->in.stick_x, -1, 1), y = ws_clamp(c->in.stick_y, -1, 1), l2 = x * x + y * y;
    if (!ws_finite(c->in.stick_x) || !ws_finite(c->in.stick_y) || l2 < 0.04f) {
        return ZERO;
    }
    if (l2 > 1) {
        float l = ws_sqrt(l2);
        x /= l;
        y /= l;
    }
    return ws_mad(ws_mul(cam->r, x), ws_unit(ws_flat(cam->f), c->s->fwd), y);
}

static ws_vec3_t air_accel(const ws_ctx_t* c, ws_vec3_t a, ws_vec3_t ip, float k) {
    return ws_mad(a, ip, T_ACCEL * c->tune.strength * c->tune.accel * k * (F_INPUT_MIN + (1 - F_INPUT_MIN) * ws_01(ws_len(ws_flat(c->s->v)) / F_INPUT_FULL)));
}

/* A bump, reported not more often than every 0.4 s. */
static int wall_hit(ws_state_t* s, ws_vec3_t n) {
    if (s->hit_known && since(s, s->hit_t) <= 0.4f) {
        return 0;
    }
    s->hit_known = 1;
    s->hit_t = s->now;
    cue(s, WS_CUE_WALL);
    event(s, WS_EV_HIT, 3, ws_mad(s->p, n, -0.45f * s->body_k), n);
    return 1;
}

static void to_ground(ws_state_t* s, float* g) {
    s->p.y -= *g - 0.02f;
    *g = 0.02f;
}

static ws_vec3_t foot_point(const ws_state_t* s, float g) { return ws_v3(s->p.x, s->p.y - s->mid - g, s->p.z); }

/* Pulled behind an actor: slides on the feet and can steer out to the sides. */
static int step_tow(ws_ctx_t* c, float dt, ws_vec3_t ip) {
    ws_state_t* s = c->s;
    ws_vec3_t va = s->web.va, to = ws_sub(s->web.c, s->p);
    float len = ws_max(ws_len(to), 0.01f);
    ws_vec3_t d = ws_mul(to, 1 / len);
    s->v.y -= F_GRAVITY * c->tune.gravity * dt;
    ws_vec3_t side = ws_unit(ws_right(ws_flat(d)), ws_v3(1, 0, 0)), rel = ws_sub(s->v, va);
    float out = ws_dot(ws_flat(rel), side);
    float push = ws_clamp(ws_dot(ip, side), -1, 1) * T_ACCEL * 1.5f;
    s->v = ws_mad(s->v, side, push * dt + out * (ws_exp(-(ws_abs(push) > 1 ? 0.4f : 1.4f) * dt) - 1));
    float k = ws_exp(-F_CAR_FRICTION * dt);
    s->v.x *= k;
    s->v.z *= k;
    ws_vec3_t hd = ws_unit(ws_flat(d), s->fwd);
    float rate = 0;
    if (ws_len(ws_flat(va)) > 3 && ws_abs(push) < 1) { /* trails back behind it */
        s->v = ws_mad(s->v, side, ws_dot(ws_unit(ws_flat(va), hd), side) * -7 * dt);
    }
    float close = ws_dot(ws_flat(rel), hd), room = len - 4.5f; /* slack and running up on it: heels in */
    if (close > 0 && len < s->web.r + 0.5f) {
        s->v = ws_mad(s->v, hd, -ws_min(close, (room < close * 0.8f ? 30.0f : 12.0f) * dt));
    }
    if (s->web.r > T_TOW) {
        rate = ws_max(F_CAR_REEL * reel_curve(s->web.r) - ws_max(ws_dot(va, hd), 0), T_TOW_OVER * 0.8f) * ws_01((s->web.r - T_TOW) / 3);
    }
    s->web.r = ws_max(s->web.r - rate * dt, ws_min(s->web.r, T_TOW));
    if (s->web.r < T_TOW) {
        s->web.r = ws_min(T_TOW, s->web.r + 5 * dt); /* caught from close by: falls back */
    }
    if (len > s->web.r) { /* keep up with it, win back what it stretched */
        float need = ws_dot(va, d) + rate + ws_min((len - s->web.r) * 2.5f, 8) - ws_dot(s->v, d);
        if (need > 0) {
            s->v = ws_mad(s->v, d, ws_min(need, T_TOW_PULL * dt));
        }
    }
    s->cap = ws_max(F_CAR_MAX, ws_len(ws_flat(va)) + T_TOW_OVER + ws_clamp(len - s->web.r, 0, 10));
    cap_speed(s, 0);
    ws_vec3_t before = s->v, n = UP;
    if (sweep(c, ws_mul(s->v, dt), &n) && n.y < F_HIT_UP) {
        float into = -ws_dot(len < 6 ? ws_sub(before, va) : before, n);
        if (into > 5 && wall_hit(s, n) && into > 14) {
            return WHY_WALL;
        }
    }
    float g = ground_below(c, s->p, 0);
    if (g < 0.1f || (s->drag && g < 0.45f && s->v.y < 1)) {
        if (!s->drag) {
            event(s, WS_EV_LAND, 2, foot_point(s, g), UP);
        }
        to_ground(s, &g);
        s->v.y = ws_max(s->v.y, 0) * 0.5f;
        s->drag = 1;
    } else {
        s->drag = 0;
    }
    s->ground = g;
    s->floor = s->p.y - s->mid - g;
    return WHY_NONE;
}

static int step(ws_ctx_t* c, float dt, ws_vec3_t ip) {
    ws_state_t* s = c->s;
    if (s->mode == WS_SWING && s->web.tow) {
        return step_tow(c, dt, ip);
    }
    s->drag = 0;
    int rope = s->mode == WS_SWING;
    float top = F_H_MAX * c->tune.top_speed;
    if (rope && s->web.actor) {
        s->cap = ws_max(top, ws_len(ws_flat(s->web.va)) + 8);
    } else {
        s->cap = ws_max(top, s->cap - 12 * dt);
    }
    float gravity = F_GRAVITY * c->tune.gravity;
    ws_vec3_t a = ws_v3(0, -gravity, 0);
    if (rope) { /* gravity + steering along the arc; the web itself only holds and shortens */
        ws_vec3_t d = ws_unit(ws_sub(s->web.c, s->p), UP);
        a.y -= F_DOWN_EXTRA;
        if (!s->web.calm) { /* the first swing is over: stay on the web and come to rest under it */
            ws_vec3_t f = ws_flat(s->v);
            if (!s->web.dir_known && ws_len(f) > 5) {
                s->web.dir = ws_unit(f, s->fwd);
                s->web.dir_known = 1;
            }
            float age = since(s, s->web.t);
            if (age > 3.5f ||
                (age > 0.7f && ((s->web.dir_known && ws_dot(f, s->web.dir) < 2 && ws_dot(ws_sub(s->p, s->web.c), s->web.dir) > 0) ||
                                (s->deg > 80 && s->v.y > 0)))) {
                s->web.calm = 1;
                s->web.calm_t = s->now;
            }
        }
        ws_vec3_t dir = ws_len(ip) > 0.1f ? ip : ws_mul(ws_unit(ws_flat(s->v), s->fwd), s->web.calm ? 0 : 0.35f); /* swings on by itself */
        ws_vec3_t along = ws_mad(dir, d, -ws_dot(dir, d)), u = ws_unit(along, dir);
        a = ws_mad(a, along, T_SWING * c->tune.strength * c->tune.accel * ws_01(1 - ws_max(ws_dot(s->v, u), 0) / (T_SWING_TOP * c->tune.top_speed)));
    } else if (s->mode == WS_SKID) {
        float k = ws_exp(-F_SKID_FRICTION * dt);
        s->v = ws_v3(s->v.x * k, 0, s->v.z * k);
        a = air_accel(c, ZERO, ip, 0.5f);
    } else {
        a = air_accel(c, a, ip, F_INPUT_AIR);
    }
    float level = c->fast ? ws_len(ws_flat(s->v)) : 0, over = 0;
    s->v = ws_mad(s->v, a, dt);
    if (c->fast) {
        drag(c, dt);
        over = over_limit(c, level, dt);
    }
    cap_speed(s, over);
    if (rope && s->web.calm) { /* at rest the player hangs right under the place where the web sticks */
        float calm = since(s, s->web.calm_t);
        ws_vec3_t o = ws_flat(s->web.n), home = ws_mad(s->web.p, ws_unit(o, UP), !s->web.actor && ws_len(o) > 0.3f ? 0.6f : 0);
        ws_vec3_t way = ws_sub(home, s->web.c);
        float far_m = ws_len(way);
        if (far_m > 0.01f) {
            s->web.c = ws_mad(s->web.c, way, ws_min(1, 3.5f * ws_01((10 - ws_len(s->v)) / 6) * ws_01(calm) * dt / far_m));
        }
        if (far_m > 0.3f) {
            s->web.r = ws_max(s->web.r, ws_min(ws_len(ws_sub(s->web.c, s->p)), s->web.r + 2 * dt));
        }
        int stick = ws_len(ip) > 0.1f;
        if (!stick) { /* a short web close to the ground hangs loose */
            o = ws_flat(ws_sub(s->web.c, s->p));
            s->v = ws_mad(s->v, o, ws_min(2.5f, 6 / ws_max(ws_len(o), 0.1f)) * dt);
        }
        float k = ws_exp(-(stick ? T_CALM_STICK : T_CALM) * (s->deg > 75 ? 2.5f : 1) * ws_01(calm / 0.6f) * dt);
        s->v = ws_mad(s->web.va, ws_sub(s->v, s->web.va), k);
    }
    ws_vec3_t before = s->v, n = UP;
    int hit = sweep(c, ws_mul(s->v, dt), &n);
    if (rope) { /* shorten it until the bottom of the arc clears the ground */
        float age = since(s, s->web.t), want = ws_max(T_SHORT_WEB, s->web.c.y - s->floor - s->mid - T_CLEAR);
        float rate = F_REEL * c->tune.strength * reel_curve(s->web.r) * ws_01((s->web.r - want) / 4) * ws_01(age / 0.15f);
        rate = ws_max(rate, (s->web.calm ? 0 : T_CLIMB) * ws_01((s->web.r - T_SHORT_WEB) / 3) * ws_01(age / 0.5f));
        s->web.r = ws_max(ws_min(T_SHORT_WEB, s->web.r), s->web.r - rate * dt);
        ws_vec3_t to = ws_sub(s->web.c, s->p);
        float len = ws_max(ws_len(to), 0.01f);
        ws_vec3_t d = ws_mul(to, 1 / len);
        if (len < s->web.r) { /* takes up slack, so it never snaps tight */
            s->web.r = ws_max(ws_max(len, s->web.r - T_SLACK * dt), T_SHORT_WEB);
        }
        s->web.r = ws_max(s->web.r, len - 2.5f); /* something in the way: the web gives */
        if (len > s->web.r - 0.05f) {
            float need = rate + ws_clamp((len - s->web.r) * 8, -0.4f, 8) - ws_dot(s->v, d) + ws_dot(s->web.va, d);
            if (need > 0) {
                s->v = ws_mad(s->v, d, ws_min(need, T_PULL * dt));
                cap_speed(s, c->tune.carry > 0 ? WS_MAX_SPEED : 0);
            }
        }
    }
    if (hit && n.y < F_HIT_UP) {
        float into = -ws_dot(before, n);
        if (into > 3 && wall_hit(s, n) && rope && !s->web.calm) {
            s->web.calm = 1;
            s->web.calm_t = s->now;
        }
    }

    /* the ground */
    ws_vec3_t gn;
    float g = ground_below(c, s->p, &gn);
    if (s->mode == WS_SWING) {
        if (g < 30) {
            s->floor = s->p.y - s->mid - g;
        }
        if (g < T_CLEAR && s->v.y < (T_CLEAR - g) * 3) { /* pulled clear of the ground, no dragging */
            s->v.y = ws_min(s->v.y + 45 * dt, (T_CLEAR - g) * 3);
        }
        if (g < 0.02f) {
            to_ground(s, &g);
            s->v.y = ws_max(s->v.y, 0);
        }
    } else if (s->mode == WS_AIR) {
        if (g < 0 && s->v.y > 0) { /* a slope that climbs faster than the player does */
            s->p.y -= g;
            g = 0;
        }
        if (g < 0.1f && s->v.y <= 0) {
            to_ground(s, &g);
            s->v.y = 0;
            if (gn.y < F_WALKABLE) { /* too steep to stand on: slides off */
                s->v = ws_mad(s->v, ws_flat(gn), 3);
                s->ground = 0;
                return WHY_NONE;
            }
            event(s, WS_EV_LAND, 2, foot_point(s, g), gn);
            if (ws_len(s->v) <= F_SKID_END) {
                s->ground = g;
                return WHY_LANDED;
            }
            s->mode = WS_SKID;
            cue(s, WS_CUE_SKID);
        }
    } else if (s->mode == WS_SKID) {
        if (g > 0.8f) {
            s->mode = WS_AIR;
        } else {
            to_ground(s, &g);
        }
        if (s->jump) {
            s->jump = 0;
            s->mode = WS_AIR;
            s->v.y = F_SKID_JUMP;
            s->p.y += 0.12f;
            cue(s, WS_CUE_JUMP);
        }
        if (ws_len(s->v) < F_SKID_END) {
            s->ground = g;
            return WHY_SKID_OVER;
        }
    }
    s->ground = g;
    return WHY_NONE;
}

/* The body lines up with the web in the air, upright otherwise. */
static void turn(ws_state_t* s, float dt, const ws_cam_t* cam) {
    ws_vec3_t up = UP;
    float speed = F_ROT_AIR;
    s->rot_t += dt;
    int swing = s->mode == WS_SWING;
    if (swing && s->ground > 1 && !s->web.tow) {
        up = ws_unit(ws_sub(s->web.p, s->p), UP);
        if (s->web.calm) { /* and hangs straight */
            up = ws_unit(ws_mad(up, UP, 3 * ws_01(since(s, s->web.calm_t) / 1.2f) * ws_01((5 - ws_len(s->v)) / 3)), UP);
        }
        if (up.y < -0.2f) {
            up.y = -0.2f;
            up = ws_unit(up, UP);
        }
        speed = F_ROT_MAX * ws_01(s->rot_t / F_ROT_RAMP);
    } else if (s->mode != WS_AIR) {
        speed = 5;
    }
    float ang = ws_acos(ws_dot(s->up, up)), sn = ws_sin(ang);
    if (ang > 1e-3f && sn > 1e-4f) {
        float by = ws_min(ws_min(ang, speed * dt), ang * ws_min(1, 9 * dt)); /* eases in, no stop */
        s->up = ws_unit(ws_mad(ws_mul(s->up, ws_sin(ang - by) / sn), up, ws_sin(by) / sn), up);
    }
    ws_vec3_t want = ws_flat(s->v);
    if (ws_len(want) < (swing ? 5 : 2)) {
        want = s->fwd;
    }
    if (s->mode == WS_SKID) {
        want = ws_flat(cam->f);
    } else if (swing && s->web.tow) {
        want = ws_flat(ws_sub(s->web.p, s->p));
    }
    s->fwd = ws_unit(ws_mad(s->fwd, ws_unit(want, s->fwd), ws_min(1, 8 * dt)), s->fwd);
}

/* Before the bottom of the arc < 0, past it > 0. */
static void arc_angle(ws_state_t* s) {
    ws_vec3_t to = ws_sub(s->web.c, s->p);
    ws_vec3_t f = ws_len(ws_flat(s->v)) > 5 ? ws_unit(ws_flat(s->v), s->fwd) : ws_unit(ws_flat(s->fwd), FORWARD);
    s->deg = WS_DEG * ws_atan2(-ws_dot(to, f), to.y);
    s->show.roll = WS_DEG * ws_atan2(ws_dot(to, ws_right(f)), ws_max(ws_abs(to.y), 0.1f));
    s->show.lean = WS_DEG * ws_acos(to.y / ws_max(ws_len(to), 0.01f));
}

/* ---- the swing camera. It also moves the place aiming starts from, so it is part of the feel ---- */

static void camera_off(ws_state_t* s) {
    s->cam_on = s->cam_rel_known = s->boost = 0;
    s->cam_w = 0;
    s->cam_v = s->cam_rest = ZERO;
}

static void camera(ws_ctx_t* c, float dt, const ws_cam_t* cam, ws_vec3_t pos) { /* pos = the middle of the body as the host's camera saw it */
    ws_state_t* s = c->s;
    float strength = c->tune.camera;
    int want = s->held && s->cam_wanted && strength > 0;
    s->cam_w = ws_01(s->cam_w + (want ? dt / 0.3f : -dt));
    if (s->cam_w <= 0) {
        if (s->cam_on) {
            camera_off(s);
        }
        return;
    }
    if (!s->cam_on) {
        s->cam_on = 1;
        s->cam_fov = cam->base_fov;
        s->cam_rel_known = 0;
        s->cam_rest = ZERO;
    }
    ws_vec3_t dv = ws_sub(s->held ? s->v : ZERO, s->cam_v);
    float l = ws_len(dv);
    if (l > 0) {
        s->cam_v = ws_mad(s->cam_v, dv, ws_min(1, 20 * dt / l));
    }
    /* back with speed, against side and up speed, and a kick when a web catches or lets go */
    ws_vec3_t v = s->cam_v;
    float speed = ws_len(v), side = remap(ws_dot(v, cam->r), -8, 8, -1, 1), rise = remap(v.y, -24, 16, -2.5f, 0.5f);
    float back = -0.5f * remap(speed, 4, 13, 0.4f, 1) * remap(ws_abs(side), 0, 1, 0.8f, 4) *
                 (rise > 0 ? remap(rise, 0, 0.5f, 0.8f, 6.5f) : remap(-rise, 0, 2.5f, 0.8f, 2));
    back = ws_clamp(back, -3.5f, 0);
    if (s->boost) {
        float age = since(s, s->boost_t) / s->boost_len;
        if (age > 1) {
            s->boost = 0;
        } else {
            back += curve(ZOOM_CURVE, 4, age) * s->boost_far;
        }
    }
    float k = s->cam_w * s->cam_w * (3 - 2 * s->cam_w) * strength;
    /* the camera's place relative to the player, evened out: frames of uneven length would shake the picture */
    ws_vec3_t base;
    if (s->held) {
        ws_vec3_t o = ws_sub(cam->base, pos), q = ws_v3(ws_dot(o, cam->f), ws_dot(o, cam->r), ws_dot(o, cam->u));
        if (!s->cam_rel_known || ws_len(ws_sub(q, s->cam_rel)) > 3) {
            s->cam_rel = q;
        }
        s->cam_rel_known = 1;
        s->cam_rel = ws_mad(s->cam_rel, ws_sub(q, s->cam_rel), 1 - ws_exp(-10 * dt));
        base = ws_mad(ws_mad(ws_mad(pos, cam->f, s->cam_rel.x), cam->r, s->cam_rel.y), cam->u, s->cam_rel.z);
        s->cam_rest = ws_sub(base, cam->base);
    } else { /* no jump when the player is given back */
        s->cam_rel_known = 0;
        s->cam_rest = ws_mul(s->cam_rest, ws_exp(-10 * dt));
        base = ws_add(cam->base, s->cam_rest);
    }
    ws_vec3_t p = ws_mad(ws_mad(ws_mad(base, cam->f, back * k), cam->r, -0.7f * side * k), cam->u, (-0.3f - 0.6f * rise) * k);
    ws_vec3_t me = pos;
    me.y += B_EYE * s->body_k;
    ws_vec3_t d = ws_sub(p, me);
    float far_m = ws_len(d);
    ws_hit_t h; /* not through walls */
    if (far_m > 0.01f && ray(c, me, ws_mad(p, d, 0.25f / far_m), WS_RAY_SOLID, &h) && h.d < far_m + 0.25f) {
        p = ws_mad(me, d, ws_max(ws_min(0.3f, h.d * 0.5f), h.d - 0.25f) / far_m);
    }
    float angle = remap(speed, 0, 21, 80, 106);
    if (c->fast) {
        angle += remap(speed, 21, 84, 0, S_WIDE);
    }
    float wide = 2 * ws_atan(ws_tan(angle / WS_DEG / 2) * 9 / 16);
    float normal = 2 * ws_atan(ws_tan(80 / WS_DEG / 2) * 9 / 16);
    float fov = want ? cam->base_fov * mix(1, wide / normal, strength) : cam->base_fov;
    s->cam_fov += (fov - s->cam_fov) * (1 - ws_exp(-2.5f * dt));
    s->cam_off = ws_sub(p, cam->base);
    s->cam_him = ws_sub(p, pos);
}

/* ---- a frame ---- */

/* When the web comes off. */
static void web_checks(ws_ctx_t* c, const ws_cam_t* cam, int fire, int why) {
    ws_state_t* s = c->s;
    float len = ws_len(ws_sub(s->web.p, s->p)), max = web_max(c);
    if (!fire) {
        if (since(s, s->web.t) < T_TAP && !s->web.tow) { /* just a tap: up */
            s->v.y = ws_max(s->v.y, T_LIFT);
            s->deg = 0;
            release(c, cam, WS_RELEASE_TAP, 1);
        } else {
            release(c, cam, WS_RELEASE_LET_GO, 0);
        }
    } else if (s->web.gone) {
        release(c, cam, WS_RELEASE_ACTOR_GONE, 1);
    } else if (s->web.tow && why == WHY_WALL) {
        release(c, cam, WS_RELEASE_WALL, 1);
    } else if (len > max) {
        release(c, cam, WS_RELEASE_TOO_LONG, 1);
    } else if (!s->web.tow && since(s, s->slow_t) > F_SLOW_TICK) { /* standing on the ground with a web is no hanging */
        s->slow_t = s->now;
        s->slow = ws_len(s->v) < F_SLOW && s->ground < 0.3f ? s->slow + 1 : 0;
        if (s->slow >= 3 && since(s, s->web.t) > 0.6f) {
            release(c, cam, WS_RELEASE_ON_GROUND, 1);
        }
    }
}

static void fly(ws_ctx_t* c, const ws_cam_t* cam, ws_vec3_t ip, float dt, int fire) {
    ws_state_t* s = c->s;
    /* 60 steps a second but at most four a frame. Below 30 fps the steps get longer (up to 1/30 s),
     * below 7.5 fps the player flies slower than the clock. */
    int n = (int)ws_clamp(-ws_floor(-(dt * 60 - 0.001f)), 1, X_STEPS), why = WHY_NONE;
    ws_vec3_t move = ZERO;
    if (s->web_on && s->web.actor) { /* the web stays on the actor */
        ws_vec3_t at;
        if (!s->web.gone && actor_point(c, c->host->actor_to_world, s->web.actor, s->web.local, &at)) {
            ws_vec3_t way = ws_sub(to_core(s, at), s->web.p);
            if (ws_len(way) > 25) {
                s->web.gone = 1;
            } else {
                move = ws_mul(way, 1 / (float)n);
                if (s->now > s->web.t && dt > 0.001f) { /* its speed, evened out a little */
                    ws_vec3_t va = ws_mul(way, 1 / dt);
                    s->web.va = s->web.va_known ? ws_mad(s->web.va, ws_sub(va, s->web.va), 1 - ws_exp(-20 * dt)) : va;
                    s->web.va_known = 1;
                }
            }
        } else {
            s->web.gone = 1;
        }
        int tow = towing(s);
        if (tow != s->web.tow) {
            s->web.tow = tow;
            s->web.r = ws_len(ws_sub(s->web.p, s->p));
            s->web.c = s->web.p;
        }
    }
    ws_hit_t h;
    for (int i = 0; i < n && !why; i++) {
        if (s->web_on) {
            s->web.p = ws_add(s->web.p, move);
            s->web.c = ws_add(s->web.c, move);
        }
        ws_vec3_t was = s->p;
        why = step(c, dt / (float)n, ip);
        if (!ws_finite3(s->p) || !ws_finite3(s->v)) {
            s->p = was;
            s->v = ZERO;
            give_back(s, WS_RETURN_BAD_NUMBERS);
            return;
        }
        if (ray(c, was, s->p, WS_RAY_SOLID, &h)) { /* whatever put the player through a wall: back */
            s->p = was;
            stop_into(s, h.n);
        }
    }
    if (s->mode == WS_SWING) {
        arc_angle(s);
        web_checks(c, cam, fire, why);
    } else if (why) {
        give_back(s, why == WHY_LANDED ? WS_RETURN_LANDED : WS_RETURN_SKID_OVER);
        return;
    }
    /* ways out that need no landing */
    if (s->mode != WS_AIR || ws_len(ws_sub(s->p, s->still_p)) > X_STUCK_MOVE) {
        s->still_p = s->p;
        s->still_t = s->now;
    }
    if (since(s, s->still_t) > X_STUCK_AFTER) {
        give_back(s, WS_RETURN_STUCK);
        return;
    }
    if (s->mode == WS_AIR && s->ground > 90 && !ray(c, s->p, ws_v3(s->p.x, s->p.y - X_VOID_RAY, s->p.z), WS_RAY_SOLID, &h)) {
        if (!s->in_void) {
            s->in_void = 1;
            s->void_t = s->now;
        }
        if (since(s, s->void_t) > X_VOID_AFTER) { /* the host's own fall into the void */
            give_back(s, WS_RETURN_NOTHING_BELOW);
            s->safe = 0;
            return;
        }
    } else {
        s->in_void = 0;
    }
    turn(s, dt, cam);
}

static int read_camera(ws_ctx_t* c, ws_cam_t* cam) {
    ws_state_t* s = c->s;
    const ws_frame_in_t* in = &c->in;
    int ok = ws_usable(in->cam_pos) && ws_usable(in->cam_f) && ws_usable(in->cam_r) && ws_usable(in->cam_u) &&
             ws_len(in->cam_f) > 0.5f && ws_len(in->cam_r) > 0.5f && ws_len(in->cam_u) > 0.5f;
    if (ok) { /* otherwise the last good one goes on */
        s->cam_base = to_core(s, in->cam_pos);
        s->cam_f = ws_unit(in->cam_f, FORWARD);
        s->cam_r = ws_unit(in->cam_r, ws_v3(1, 0, 0));
        s->cam_u = ws_unit(in->cam_u, UP);
        s->cam_base_fov = in->cam_fov > 0.05f && in->cam_fov < 3 ? in->cam_fov : 50 / WS_DEG;
        s->cam_known = 1;
    }
    cam->base = s->cam_base;
    cam->f = s->cam_f;
    cam->r = s->cam_r;
    cam->u = s->cam_u;
    cam->base_fov = s->cam_base_fov;
    /* where the picture is taken from, as the player sees it */
    cam->p = s->cam_on ? ws_add(ws_add(to_core(s, in->pos), ws_v3(0, s->mid, 0)), s->cam_him) : cam->base;
    return s->cam_known;
}

static void toggle(ws_state_t* s) {
    s->on = !s->on;
    if (!s->on) {
        s->aim_ok = 0;
        event(s, WS_EV_UNEQUIP, 0, s->p, UP);
        if (!s->held) {
            s->mode = WS_OFF;
            cue(s, WS_CUE_HOLSTER);
        } else if (s->mode == WS_SWING) {
            s->web_on = 0;
            s->mode = WS_AIR;
            cue(s, WS_CUE_DROP);
        }
    } else {
        if (!s->held) {
            s->mode = WS_READY;
            cue(s, WS_CUE_EQUIP);
        }
        event(s, WS_EV_EQUIP, 0, s->p, UP);
    }
}

static int cooling(const ws_ctx_t* c) { return c->s->shot_known && since(c->s, c->s->shot_t) < T_WAIT * c->tune.wait; }

static void frame(ws_ctx_t* c, float dt) {
    ws_state_t* s = c->s;
    const ws_frame_in_t* in = &c->in;
    int fire = in->fire_held && s->on, press = fire && !s->fire_was;
    ws_cam_t cam;
    s->show.ran = 1;
    s->now += (double)dt;
    if (s->safe && s->now > s->safe_until) {
        s->safe = 0;
    }
    if (in->toggle && (in->allowed || s->on)) {
        toggle(s);
        fire = in->fire_held && s->on;
        press = fire && !s->fire_was;
    }
    if (in->cam_toggle) {
        s->cam_wanted = !s->cam_wanted;
    }
    int allowed = in->allowed && ws_usable(in->pos);
    if (allowed && s->held) { /* the host put the player somewhere else (a door, a respawn): the host is right */
        s->moved = ws_len(ws_sub(in->pos, s->last_out)) > (X_MOVED + 0.25f * ws_len(s->v)) * ws_max(s->scale, 1) ? s->moved + 1 : 0;
        if (s->moved >= 3) {
            give_back(s, WS_RETURN_MOVED_BY_HOST);
            s->used = 1;
        }
    }
    if (!allowed || !read_camera(c, &cam)) {
        if (s->held) {
            give_back(s, WS_RETURN_NOT_ALLOWED);
        }
        s->show.blocked = 1;
        camera_off(s);
        s->aim_ok = 0;
        if (fire) {
            s->used = 1; /* a button still held afterwards doesn't shoot */
        }
        s->fire_was = fire;
        return;
    }
    ws_vec3_t pos = to_core(s, in->pos);
    pos.y += s->mid;
    s->jump = in->jump && s->held && s->mode == WS_SKID;

    if (press) {
        s->used = 0;
    }
    int cool = cooling(c);
    if (s->on && s->mode != WS_SWING) {
        s->aim_n = (s->aim_n + 1) % 3; /* looks for an anchor on every third frame, and on the press */
        if (s->aim_n == 0 || press) {
            ws_aim_t at = target(c, &cam, s->held ? s->p : pos, s->held ? s->ground : 0);
            s->aim_ok = at.ok;
            s->aim_p = at.p;
            s->aim_nrm = at.n;
            s->aim_actor = at.actor;
        }
        if (fire && !s->used && !cool && (!s->detach_known || since(s, s->last_detach) > F_AGAIN)) {
            if (s->aim_ok) {
                ws_aim_t at = { s->aim_p, s->aim_nrm, s->aim_actor, 1 };
                s->used = 1;
                s->shot_known = 1;
                s->shot_t = s->now;
                attach(c, &cam, at);
                s->aim_ok = 0;
            } else if (press) {
                event(s, WS_EV_CANNOT, 0, s->held ? s->p : pos, UP);
            }
        }
    } else {
        s->aim_ok = 0;
    }
    s->fire_was = fire;

    if (s->held) {
        ws_vec3_t ip = steering(c, &cam);
        s->show.steer = ws_len(ip);
        fly(c, &cam, ip, dt, fire);
    }
    camera(c, dt, &cam, pos);
    if (s->web_on && !s->web.hit && since(s, s->web.t) >= 0.09f) {
        s->web.hit = 1;
        event(s, WS_EV_ATTACH, 1, s->web.p, s->web.n);
    }
}

static void write_out(ws_ctx_t* c, ws_output_t* o) {
    ws_state_t* s = c->s;
    const ws_frame_in_t* in = &c->in;
    memset(o, 0, sizeof *o);
    o->mode = s->mode;
    o->holds_player = s->held;
    o->safe_fall = s->held || s->safe;
    o->events = s->events;
    o->last_release = s->last_release;
    o->last_return = s->last_return;
    if (s->held) {
        ws_vec3_t pos = to_game(s, ws_v3(s->p.x, s->p.y - s->mid, s->p.z));
        ws_vec3_t level = ws_unit(ws_cross(UP, ws_right(s->fwd)), s->fwd);
        ws_to_host(o->pos, pos);
        ws_to_host(o->vel, to_game(s, s->v));
        ws_to_host(o->up, s->up);
        ws_to_host(o->fwd, ws_unit(ws_mad(s->fwd, s->up, -ws_dot(s->fwd, s->up)), level));
        o->ground_m = s->ground * s->scale;
        s->last_out = pos;
    } else { /* the host's own; on the frame the player is given back, vel is what they leave with */
        ws_to_host(o->pos, ws_usable(in->pos) ? in->pos : s->last_out);
        ws_to_host(o->up, UP);
        ws_to_host(o->vel, s->safe && s->safe_until - s->now > 1.4999 ? to_game(s, s->v) : ws_usable(in->vel) ? in->vel : ZERO);
        ws_to_host(o->fwd, ws_usable(in->fwd) ? ws_unit(in->fwd, FORWARD) : FORWARD);
    }
    if (s->web_on) {
        o->web_on = 1;
        ws_to_host(o->web_from, to_game(s, ws_mad(s->p, s->up, B_HAND * s->body_k)));
        ws_to_host(o->web_anchor, to_game(s, s->web.p));
        ws_to_host(o->web_normal, s->web.n);
        ws_to_host(o->web_center, to_game(s, s->web.c));
        o->web_length_m = s->web.r * s->scale;
        o->web_age_sec = since(s, s->web.t);
        o->web_hand = s->web.hand;
        o->web_towing = s->web.tow;
        o->arc_deg = s->deg;
    }
    o->aim_ok = s->on && s->aim_ok && !cooling(c); /* no marker until the next web is ready */
    if (o->aim_ok) {
        ws_to_host(o->aim, to_game(s, s->aim_p));
    }
    if (s->events) {
        ws_to_host(o->event_pos, to_game(s, s->ev_pos));
        ws_to_host(o->event_normal, s->ev_normal);
    }
    o->cam_on = s->cam_on;
    if (s->cam_on) {
        ws_to_host(o->cam_offset, to_game(s, s->cam_off));
        o->cam_fov_offset_rad = s->cam_fov - s->cam_base_fov;
    }
}

/* ---- public ---- */

void ws_params_defaults(ws_params_t* out_params) {
    if (out_params) {
        ws_params_t p = { 1, 1, 1, 1, 1, 1, 1, 1, 0, 0 };
        *out_params = p;
    }
}

void ws_state_init(ws_state_t* s) {
    if (!s) {
        return;
    }
    memset(s, 0, sizeof *s);
    s->scale = 1;
    s->mode = WS_OFF;
    s->cam_wanted = 1;
    s->up = UP;
    s->fwd = FORWARD;
}

static float tuned(float v, float lo, float hi) { return ws_finite(v) ? ws_clamp(v, lo, hi) : 1; }

void ws_step(const ws_params_t* params, const ws_input_t* input, ws_state_t* s, ws_output_t* out) {
    if (!input || !s || !out) {
        return;
    }
    ws_ctx_t c;
    memset(&c, 0, sizeof c);
    c.s = s;
    c.host = input;
    ws_params_defaults(&c.tune);
    if (params) {
        c.tune.scale = tuned(params->scale, 0.2f, 3);
        c.tune.range = tuned(params->range, 0.25f, 3);
        c.tune.strength = tuned(params->strength, 0.25f, 3);
        c.tune.gravity = tuned(params->gravity, 0.25f, 3);
        c.tune.wait = tuned(params->wait, 0, 3);
        c.tune.camera = tuned(params->camera, 0, 2);
        c.tune.top_speed = params->top_speed > 0 ? tuned(params->top_speed, 0.25f, WS_NO_TOP_SPEED) : 1; /* 0: not filled in */
        c.tune.accel = params->accel > 0 ? tuned(params->accel, 0.25f, 5) : 1;
        c.tune.drag = ws_finite(params->drag) ? ws_clamp(params->drag, 0, 1) : 0;
        c.tune.carry = ws_finite(params->carry) ? ws_clamp(params->carry, 0, 1) : 0;
        c.fast = c.tune.top_speed != 1 || c.tune.accel != 1 || c.tune.drag > 0 || c.tune.carry > 0;
    }
    if (!(s->scale > 0)) {
        ws_state_init(s); /* a zeroed state */
    }
    if (!s->held && s->scale != c.tune.scale) {
        s->scale = c.tune.scale;
        camera_off(s);
        s->aim_ok = 0;
        s->cam_known = 0;
    }
    set_body(s, input->body_height_m);
    s->events = 0;
    s->ev_rank = -1;
    s->show.cues = 0;
    s->show.ran = s->show.blocked = 0;

    ws_frame_in_t* in = &c.in;
    in->pos = ws_from_host(input->pos);
    in->vel = ws_from_host(input->vel);
    in->fwd = ws_from_host(input->fwd);
    in->cam_pos = ws_from_host(input->cam_pos);
    in->cam_f = ws_from_host(input->cam_fwd);
    in->cam_r = ws_from_host(input->cam_right);
    in->cam_u = ws_from_host(input->cam_up);
    in->cam_fov = input->cam_fov_y_rad;
    in->stick_x = input->stick_right;
    in->stick_y = input->stick_forward;
    in->fire_held = input->fire_held != 0;
    in->allowed = input->allowed != 0;

    /* presses on a frame without time (the game stands still) count on the next one that has some */
    float dt = ws_finite(input->dt_sec) ? ws_clamp(input->dt_sec, 0, X_HITCH_MAX) : 0;
    in->jump = input->jump_pressed || s->late_jump;
    in->toggle = input->toggle_pressed || s->late_toggle;
    in->cam_toggle = input->cam_toggle_pressed || s->late_camera;
    int wait = dt <= 0 && in->allowed;
    s->late_jump = wait && in->jump;
    s->late_toggle = wait && in->toggle;
    s->late_camera = wait && in->cam_toggle;
    if (!wait) {
        frame(&c, dt);
    }
    write_out(&c, out);
}

const char* ws_mode_name(ws_mode_t mode) {
    static const char* const NAMES[] = { "off", "ready", "swing", "air", "skid" };
    return (unsigned)mode < sizeof NAMES / sizeof *NAMES ? NAMES[mode] : "?";
}

const char* ws_release_reason_name(ws_release_reason_t reason) {
    static const char* const NAMES[] = { "none", "let go", "tap", "the actor is gone", "wall", "web too long", "on the ground" };
    return (unsigned)reason < sizeof NAMES / sizeof *NAMES ? NAMES[reason] : "?";
}

const char* ws_return_reason_name(ws_return_reason_t reason) {
    static const char* const NAMES[] = { "none", "landed", "skid over", "stuck", "nothing below", "moved by the game", "not allowed", "bad numbers" };
    return (unsigned)reason < sizeof NAMES / sizeof *NAMES ? NAMES[reason] : "?";
}
