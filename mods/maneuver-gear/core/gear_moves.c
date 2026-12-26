// SPDX-License-Identifier: MIT
/*
 * gear_moves.c - Tap boost, rush, edge launch and cinematic camera on top of maneuver_gear.c.
 *
 * Ported from Web Swing (MIT, Copyright (c) 2026 Web Swing contributors): the tap boost, the skid and
 * the jump out of it, the launch over an edge, and the swing camera with its zoom curve. What had to change for two hooks at the
 * gear's speeds, and why: ../README.md
 */

#include "gear_moves.h"

#include <math.h>
#include <string.h>

#define GM_PI        3.14159265358979323846f
#define GM_SUB_DT    (1.0f / 240.0f) /* The gear's own step */
#define GM_FAST      1.2f   /* Times the run speed: the gear slides above this and runs below it */
#define GM_LOCK      0.15f  /* s without ground after being lifted off it, as when the gear's winch lifts */
#define GM_HOOK_HOP  5.0f   /* m/s up for a hook that catches during a skid: the gear's own hop */
#define GM_CARRY     2.0f   /* s after a fast jump without air resistance */
#define GM_NEVER     9.0f
#define GM_DOUBLE    1.5f   /* Times tap_time: a hook that stays out by itself takes two taps, fire and let go */
#define GM_NO_CLIMB  2.1f   /* tap_wait is at least this times lift / gravity. At 2 the boosts end at the same height */

#define GM_EDGE_FAR    14.0f /* m: a wall this close ahead is one to go over */
#define GM_EDGE_NEAR   6.0f  /* The same for one that only the stick points at */
#define GM_EDGE_FACING 0.6f  /* Only a wall flown at, not one flown past */
#define GM_EDGE_OVER   0.6f  /* m the feet rise above the edge: low, so that the landing on top comes soon */
#define GM_EDGE_STEP   0.5f  /* m between the rays that look for the top */
#define GM_EDGE_CLEAR  4     /* So many free ones in a row are room for the body */
#define GM_EDGE_DEEP   8.0f  /* m of free way wanted behind the edge */
#define GM_EDGE_LONG   2.5f  /* s until it is given up */

#define GM_REF_SPEED 21.0f  /* m/s: the top speed the camera numbers were made for */
#define GM_CATCH_FAR  1.8f
#define GM_CATCH_LONG 1.6f
#define GM_LEAVE_FAR  GM_KICK_MAX
#define GM_LEAVE_LONG 2.4f
#define GM_KICK_RISE  0.1625f /* Where the zoom curve peaks */

static float gm_clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float gm_flat(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1]); }
static float gm_remap(float x, float a, float b, float c, float d) { return c + (d - c) * gm_clamp((x - a) / (b - a), 0.0f, 1.0f); }

/* ---- Settings -------------------------------------------------------------------------- */

#define GM_F(field, label, unit, group, lo, hi, help) {#field, label, unit, help, 0, group, offsetof(gm_params_t, field), lo, hi}
#define GM_T(field, label, group, help) {#field, label, "", help, 1, group, offsetof(gm_params_t, field), 0.0f, 1.0f}

static const gm_setting_t k_settings[] = {
    GM_T(tap_on, "Tap boost", GM_GROUP_TAP, "Tap a hook and let go at once: it catches and throws you upward."),
    GM_F(tap_time, "Tap length", "s", GM_GROUP_TAP, 0.1f, 0.6f, "Letting go within this time counts as a tap. Longer is a normal swing."),
    GM_F(tap_lift, "Tap lift", "m/s", GM_GROUP_TAP, 4.0f, 30.0f, "Upward speed of a boost."),
    GM_F(tap_wait, "Tap wait", "s", GM_GROUP_TAP, 0.5f, 5.0f, "Time from one boost to the next, so that taps alone give no endless height. Normal hooking never waits."),
    GM_T(rush_on, "Rush", GM_GROUP_RUSH, "A fast landing keeps your speed, and jumping again carries it on. Stop jumping and you skid down to a run."),
    GM_F(rush_grace, "Landing grace", "s", GM_GROUP_RUSH, 0.0f, 0.5f, "How long a fast landing keeps all of its speed. Jump within it and nothing is lost."),
    GM_F(rush_buffer, "Early jump", "s", GM_GROUP_RUSH, 0.0f, 0.5f, "A jump pressed this long before touchdown still counts."),
    GM_F(rush_jump, "Rush jump", "m/s", GM_GROUP_RUSH, 3.0f, 20.0f, "Upward speed of a jump out of a fast landing. Lower keeps you closer to the floor."),
    GM_F(skid_friction, "Skid braking", "/s", GM_GROUP_RUSH, 0.1f, 6.0f, "How quickly the skid slows you when you stop jumping."),
    GM_T(rush_hold, "Hold to keep hopping", GM_GROUP_RUSH, "Holding jump jumps again at every fast landing. Off: press for each one."),
    GM_T(edge_on, "Edge launch", GM_GROUP_RELEASE, "Let go of a hook in front of a wall and you fly over its top edge. Pull the stick back to drop instead."),
    GM_F(edge_height, "Edge height", "m", GM_GROUP_RELEASE, 2.0f, 25.0f, "How far above you the top edge may be."),
    GM_F(edge_speed, "Edge speed", "m/s", GM_GROUP_RELEASE, 5.0f, 40.0f, "Speed over the edge. If you came in faster, you keep that."),
    GM_T(trick_on, "Release tricks", GM_GROUP_RELEASE, "Letting go shows a trick that depends on where in the arc you were. It never changes the flight. Off: a flip now and then. Needs Animation: Full."),
    GM_T(camera_on, "Cinematic camera", GM_GROUP_CAMERA, "Falls back with speed, leans into turns, climbs and dives, and widens the view. Off: a plain camera behind you."),
    GM_F(camera_move, "Camera movement", "", GM_GROUP_CAMERA, 0.0f, 1.5f, "How far the camera falls back, leans and rises."),
    GM_F(camera_wide, "Speed view", "", GM_GROUP_CAMERA, 0.0f, 1.5f, "How much the view widens with speed."),
    GM_F(camera_kick, "Hook kick", "", GM_GROUP_CAMERA, 0.0f, 1.5f, "How far the camera pulls back when a hook catches or lets go."),
};

const gm_setting_t* gm_settings(int* out_count) {
    if (out_count) *out_count = (int)(sizeof(k_settings) / sizeof(k_settings[0]));
    return k_settings;
}

float gm_setting_get(const gm_params_t* params, const gm_setting_t* s) {
    if (!params || !s) return 0.0f;
    if (!s->toggle) return *(const float*)((const char*)params + s->offset);
    return (float)*(const int*)((const char*)params + s->offset);
}

void gm_setting_set(gm_params_t* params, const gm_setting_t* s, float value) {
    if (!params || !s || !isfinite(value)) return;
    value = gm_clamp(value, s->min_value, s->max_value);
    if (!s->toggle) *(float*)((char*)params + s->offset) = value;
    else *(int*)((char*)params + s->offset) = value >= 0.5f;
}

void gm_params_defaults(gm_params_t* out) {
    static const gm_params_t k = {
        1, 0.3f, 13.0f, 1.5f,
        1, 0.15f, 0.20f, 7.0f, 2.0f, 1,
        1, 12.0f, 18.0f, 1,
        1, 1.0f, 1.0f, 1.0f,
    };
    if (out) *out = k;
}

void gm_params_sanitize(gm_params_t* params) {
    gm_params_t usual;
    int i, n;
    const gm_setting_t* all = gm_settings(&n);
    if (!params) return;
    gm_params_defaults(&usual);
    for (i = 0; i < n; ++i) {
        const float v = gm_setting_get(params, &all[i]);
        gm_setting_set(params, &all[i], isfinite(v) ? v : gm_setting_get(&usual, &all[i]));
    }
}

/* ---- Movement -------------------------------------------------------------------------- */

void gm_state_init(gm_state_t* s) {
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->skid_time = s->hook_age[0] = s->hook_age[1] = GM_NEVER;
}

static float gm_tap_pause(const gm_params_t* p, const mg_params_t* gp) {
    return fmaxf(p->tap_wait, GM_NO_CLIMB * p->tap_lift / fmaxf(gp->gravity, 1.0f));
}

float gm_tap_ready(const gm_params_t* params, const mg_params_t* gp, const gm_state_t* s) {
    gm_params_t p;
    if (!params || !gp || !s) return 0.0f;
    p = *params;
    gm_params_sanitize(&p);
    if (!p.tap_on) return 0.0f;
    return 1.0f - gm_clamp(s->tap_wait / gm_tap_pause(&p, gp), 0.0f, 1.0f);
}

static void gm_lift_off(mg_state_t* s, float up) {
    s->vel[2] = fmaxf(s->vel[2], up);
    if (!s->on_ground) return;
    s->on_ground = 0;
    s->ground_lock = GM_LOCK;
}

/* A hook needs a moment to get there. One that is tapped still flies on and catches, although the button is up. */
static void gm_hold_taps(const gm_params_t* p, const mg_params_t* gp, const mg_state_t* g, gm_state_t* s, mg_input_t* in) {
    int i;
    for (i = 0; i < 2; ++i) {
        const mg_hook_t* h = &g->hook[i];
        if (in->hook_held[i] || in->both_held || h->phase == MG_HOOK_READY) {
            s->tapped[i] = 0;
        } else if (h->phase == MG_HOOK_FLYING) {
            s->tapped[i] = p->tap_on && !in->auto_hooks && gp->hook_mode == MG_HOOKS_HOLD && h->wants && s->tap_wait <= 0.0f && s->hook_age[i] <= p->tap_time;
            if (s->tapped[i]) in->hook_held[i] = 1;
        }
    }
}

static int gm_tapped(const gm_params_t* p, const mg_params_t* gp, const gm_state_t* s, int i) {
    return p->tap_on && (s->tapped[i] || s->hook_age[i] <= p->tap_time * (gp->hook_mode == MG_HOOKS_HOLD ? 1.0f : GM_DOUBLE));
}

static void gm_tap_boost(const gm_params_t* p, const mg_params_t* gp, const mg_input_t* in, mg_state_t* g, gm_state_t* s, float h_sec) {
    int i;
    s->tap_wait = fmaxf(0.0f, s->tap_wait - h_sec);
    for (i = 0; i < 2; ++i) {
        const mg_hook_t* h = &g->hook[i];
        const int let_go = (h->events & MG_HOOK_RELEASED) && h->release == MG_RELEASE_BUTTON;
        /* Two hooks tapped together are one boost: after the first there is a wait. One that would add nothing costs nothing */
        if (let_go && !in->auto_hooks && s->tap_wait <= 0.0f && gm_tapped(p, gp, s, i) && g->vel[2] < p->tap_lift) {
            gm_lift_off(g, p->tap_lift);
            s->tap_wait = gm_tap_pause(p, gp);
            s->events |= GM_EVENT_TAP_BOOST;
        }
        s->hook_age[i] = (h->events & MG_HOOK_FIRED) ? 0.0f : fminf(GM_NEVER, s->hook_age[i] + h_sec);
        if (h->phase == MG_HOOK_READY) s->tapped[i] = 0;
    }
}

/* ---- Edge launch ---- */

static int gm_ray(const mg_input_t* in, const float from[3], float x, float y, float z, float dist, mg_ray_hit_t* hit) {
    const float dir[3] = {x, y, z};
    memset(hit, 0, sizeof(*hit));
    return in->raycast && in->raycast(from, dir, dist, hit, in->raycast_ctx) && isfinite(hit->distance_m) && isfinite(hit->normal[0] + hit->normal[1] + hit->normal[2]);
}

/* Rays straight ahead, higher and higher, until the way is free for a whole body. Gives the height of the last thing in the way
   and the least distance to any of it (roofs stick out). 0 = no top within reach. */
static int gm_find_top(const mg_input_t* in, const float low[3], const float d[2], float reach, float height, float* top, float* room) {
    const int n = (int)(height / GM_EDGE_STEP) + GM_EDGE_CLEAR + 1;
    int i, open = 0, any = 0;
    for (i = 0; i < n; ++i) {
        const float from[3] = {low[0], low[1], low[2] + GM_EDGE_STEP * (float)i};
        mg_ray_hit_t hit;
        if (gm_ray(in, from, d[0], d[1], 0.0f, reach, &hit)) {
            *room = any ? fminf(*room, hit.distance_m) : hit.distance_m;
            *top = from[2];
            any = 1;
            open = 0;
        } else if (any && ++open >= GM_EDGE_CLEAR) {
            return 1;
        }
    }
    return 0;
}

static void gm_edge_launch(const gm_params_t* p, const mg_params_t* gp, const mg_input_t* in, mg_state_t* g, gm_state_t* s) {
    const float ahead[2] = {-sinf(in->cam_yaw_rad), cosf(in->cam_yaw_rad)};
    float wish[2] = {ahead[0] * in->wish_forward + ahead[1] * in->wish_right, ahead[1] * in->wish_forward - ahead[0] * in->wish_right};
    const float asked = hypotf(wish[0], wish[1]), level = gm_flat(g->vel);
    const float body[3] = {g->pos[0], g->pos[1], g->pos[2] + MG_BODY_HEIGHT};
    float d[2] = {0.0f, 0.0f}, n[2] = {0.0f, 0.0f}, low[3], size, back, top, room, rise, up, cross, over, spare;
    int k, found = 0;
    mg_ray_hit_t hit;
    memcpy(low, g->pos, sizeof(low));
    low[2] += 0.3f; /* From the shins: with the hands over the edge it still counts */
    for (k = 0; k < 2 && !found; ++k) { /* A wall in the way of the flight, or one close by that the stick points at */
        const int flight = k == 0;
        if (flight ? level < 6.0f : asked < 0.3f && level >= 6.0f && g->wall_near <= 0.0f) continue;
        d[0] = flight ? g->vel[0] / level : asked > 0.3f ? wish[0] / asked : ahead[0];
        d[1] = flight ? g->vel[1] / level : asked > 0.3f ? wish[1] / asked : ahead[1];
        if (!gm_ray(in, low, d[0], d[1], 0.0f, flight ? GM_EDGE_FAR : GM_EDGE_NEAR, &hit) || fabsf(hit.normal[2]) > 0.5f) continue;
        size = hypotf(hit.normal[0], hit.normal[1]);
        n[0] = -hit.normal[0] / size;
        n[1] = -hit.normal[1] / size;
        found = n[0] * d[0] + n[1] * d[1] >= GM_EDGE_FACING;
    }
    if (!found || (asked > 0.3f && wish[0] * n[0] + wish[1] * n[1] < -0.3f * asked)) return; /* Pulled back: drop */
    room = hit.distance_m * (n[0] * d[0] + n[1] * d[1]);
    back = gm_ray(in, body, -n[0], -n[1], 0.0f, 1.8f, &hit) ? fmaxf(0.0f, hit.distance_m - 0.3f) : 1.5f; /* Looks from a step back: a roof may stick out over the head */
    low[0] -= n[0] * back;
    low[1] -= n[1] * back;
    room += back;
    /* Best is a top with a way beyond it. A ledge with more wall behind it will do */
    if (!gm_find_top(in, low, n, room + GM_EDGE_DEEP, p->edge_height, &top, &room) && !gm_find_top(in, low, n, room + 1.5f, p->edge_height, &top, &room)) return;
    room -= back;
    { /* Its exact height, from above */
        const float from[3] = {body[0] + n[0] * (room + 0.3f), body[1] + n[1] * (room + 0.3f), top + 1.5f * GM_EDGE_STEP};
        top = gm_ray(in, from, 0.0f, 0.0f, -1.0f, 2.0f * GM_EDGE_STEP, &hit) && hit.normal[2] > 0.5f ? hit.point[2] : top + GM_EDGE_STEP;
    }
    rise = fmaxf(0.0f, top - g->pos[2]) + GM_EDGE_OVER;
    over = room - MG_BODY_RADIUS - 0.15f;
    {
        const float from[3] = {body[0] + n[0] * fminf(over, 0.0f), body[1] + n[1] * fminf(over, 0.0f), body[2]};
        if (gm_ray(in, from, 0.0f, 0.0f, 1.0f, rise + 1.0f, &hit)) return; /* A roof overhead */
    }
    up = sqrtf(2.0f * gp->gravity * rise);

    cross = g->vel[0] * n[1] - g->vel[1] * n[0]; /* Along the wall: that stays */
    s->edge_dir[0] = n[0];
    s->edge_dir[1] = n[1];
    { /* Drifting along the wall, but not so far that the corner comes before the edge */
        const float there = (up - sqrtf(2.0f * gp->gravity * (GM_EDGE_OVER - 0.1f))) / gp->gravity + 0.1f;
        float side = cross;
        for (k = 0; k < 4; ++k) {
            const float off = side * there, from[3] = {body[0] + n[1] * off + n[0] * fminf(over, 0.0f), body[1] - n[0] * off + n[1] * fminf(over, 0.0f), top - 0.3f};
            if (gm_ray(in, from, n[0], n[1], 0.0f, room + 1.5f, &hit)) break;
            side = k < 2 ? 0.5f * side : 0.0f;
        }
        s->edge_side[0] = n[1] * side;
        s->edge_side[1] = -n[0] * side;
    }
    /* A wall turns speed upward. What the climb over the edge does not need of it goes on ahead */
    spare = g->vel[0] * g->vel[0] + g->vel[1] * g->vel[1] + g->vel[2] * g->vel[2] - cross * cross - up * up;
    s->edge_go = fmaxf(p->edge_speed, sqrtf(fmaxf(0.0f, spare)));
    { /* Another wall close behind the edge: no faster than fits on the ledge */
        const float from[3] = {body[0], body[1], top + MG_BODY_HEIGHT};
        if (gm_ray(in, from, n[0], n[1], 0.0f, room + 10.0f, &hit)) s->edge_go = fminf(s->edge_go, fmaxf(4.0f, 1.5f * (hit.distance_m - room)));
    }
    s->edge_top = top;
    s->edge_at = body[0] * n[0] + body[1] * n[1] + over;
    s->edge_time = GM_EDGE_LONG;
    g->vel[2] = up;
    gm_lift_off(g, up);
    s->events |= GM_EVENT_EDGE;
}

/* Up in front of the wall without touching it, and with the whole speed ahead once the feet are over the edge */
static void gm_edge_flight(const mg_params_t* gp, const mg_input_t* in, mg_state_t* g, gm_state_t* s, float h_sec) {
    float ahead, left, up = 0.0f, there;
    if (s->edge_time <= 0.0f) return;
    s->edge_time = fmaxf(0.0f, s->edge_time - h_sec);
    left = s->edge_top + 0.1f - g->pos[2];
    if (left > 0.0f) up = sqrtf(2.0f * gp->gravity * (left + GM_EDGE_OVER - 0.1f)); /* What the rest of the climb needs, whatever air and walls took */
    if (g->on_ground || g->hook[0].phase == MG_HOOK_ATTACHED || g->hook[1].phase == MG_HOOK_ATTACHED || in->gas_held || in->crouch_held || (g->events & (MG_EVENT_JUMPED | MG_EVENT_WALL_KICK)) ||
        (left > 0.0f && g->vel[2] < 0.5f * up)) {
        s->edge_time = 0.0f; /* The player does something else, or something was in the way */
        return;
    }
    if (left <= 0.0f) {
        ahead = s->edge_go;
        s->edge_time = 0.0f;
        s->carry = GM_CARRY;
    } else {
        g->vel[2] = up;
        there = (up - sqrtf(fmaxf(0.0f, up * up - 2.0f * gp->gravity * left))) / gp->gravity; /* s until the feet are up there */
        ahead = s->edge_at - g->pos[0] * s->edge_dir[0] - g->pos[1] * s->edge_dir[1];
        ahead = ahead < 0.0f ? fmaxf(ahead / 0.05f, -9.0f) : fminf(ahead / fmaxf(there, h_sec), s->edge_go);
    }
    g->vel[0] = s->edge_dir[0] * ahead + s->edge_side[0];
    g->vel[1] = s->edge_dir[1] * ahead + s->edge_side[1];
}

void gm_step(const gm_params_t* params, const mg_params_t* gear_params, const mg_input_t* input, int jump_held,
             gm_state_t* state, const mg_state_t* gear_in, mg_state_t* gear_out) {
    gm_params_t p;
    mg_params_t gp;
    mg_state_t g;
    gm_state_t s;
    uint32_t events = 0, hook_events[2] = {0, 0};
    float moved[3] = {0.0f, 0.0f, 0.0f}, yaw = 0.0f, dt, h_sec, fast;
    int i, k, steps;
    if (state) state->events = 0;
    if (!gear_out) return;
    if (!params || !gear_params || !input || !state || !isfinite(input->dt_sec) || input->dt_sec <= 0.0f || input->safety_abort || (!params->tap_on && !params->rush_on && !params->edge_on)) {
        mg_step(gear_params, input, gear_in, gear_out);
        if (state && input && input->safety_abort) gm_state_init(state);
        return;
    }
    p = *params;
    gm_params_sanitize(&p);
    gp = *gear_params;
    mg_params_sanitize(&gp);
    s = *state;
    if (gear_in) g = *gear_in;
    else mg_state_init(&g);
    fast = GM_FAST * gp.run_speed;

    /* The gear's own steps, one at a time, so that nothing depends on the frame rate */
    dt = fminf(input->dt_sec, 0.1f);
    steps = (int)ceilf(dt / GM_SUB_DT - 0.01f);
    if (steps < 1) steps = 1;
    h_sec = dt / (float)steps;
    for (k = 0; k < steps; ++k) {
        mg_input_t in = *input;
        mg_params_t now = gp;
        int hooked, attached, stands, brakes, skids, let_go = 0;
        float had;
        in.dt_sec = h_sec;
        if (k > 0) {
            memcpy(in.pos, g.pos, sizeof(in.pos));
            memcpy(in.vel, g.vel, sizeof(in.vel));
            in.hook_pressed[0] = in.hook_pressed[1] = in.both_pressed = in.gas_pressed = in.jump_pressed = 0;
            in.wall_speed = 0.0f;
            if (in.on_ground >= 0) in.on_ground = g.on_ground;
        }
        had = isfinite(in.vel[0]) && isfinite(in.vel[1]) ? gm_flat(in.vel) : gm_flat(g.vel);
        hooked   = g.hook[0].phase != MG_HOOK_READY || g.hook[1].phase != MG_HOOK_READY;
        attached = g.hook[0].phase == MG_HOOK_ATTACHED || g.hook[1].phase == MG_HOOK_ATTACHED;
        stands   = in.on_ground >= 0 ? in.on_ground && g.ground_lock <= 0.0f : g.on_ground;
        /* Automatic hooks have brakes of their own: stick released or pulled back */
        brakes   = in.auto_hooks && (hypotf(in.wish_forward, in.wish_right) < 0.25f || in.wish_forward < -0.3f);
        skids    = p.rush_on && !attached && !brakes && had > fast;

        gm_hold_taps(&p, &gp, &g, &s, &in);

        if (p.rush_on) {
            /* A jump pressed with a hook out reels, and holding on to that is no jump either */
            if (in.jump_pressed) {
                s.jump_mine = !hooked;
                s.jump_buffer = p.rush_buffer;
            }
            if (!jump_held) s.jump_mine = 0;
            if (hooked) s.jump_buffer = 0.0f;
            if (stands && !hooked && (s.jump_buffer > 0.0f || (p.rush_hold && s.jump_mine && had > fast))) in.jump_pressed = 1;
            if (skids) {
                if (!hooked && (stands || g.coyote > 0.0f)) now.jump_speed = p.rush_jump;
                now.slide_friction = 0.0f; /* Becomes the least the gear knows. The skid below decides */
            }
            if (s.carry > 0.0f && !stands && !hooked) now.air_resistance = 0.0f; /* A chain of jumps does not wear out in the air */
        }

        for (i = 0; i < 2; ++i) if (g.hook[i].phase == MG_HOOK_ATTACHED) let_go |= 1 << i;

        mg_step(&now, &in, &g, &g);

        for (i = 0; i < 2; ++i) { /* Hooks that held and were let go by the player, not just tapped */
            const mg_hook_t* h = &g.hook[i];
            if (!(h->events & MG_HOOK_RELEASED) || h->release != MG_RELEASE_BUTTON || in.auto_hooks || gm_tapped(&p, &gp, &s, i)) let_go &= ~(1 << i);
        }

        if (p.rush_on) {
            const int caught = ((g.hook[0].events | g.hook[1].events) & MG_HOOK_CAUGHT) != 0;
            if (g.events & MG_EVENT_LANDED) {
                s.skid_time = 0.0f;
                if (had > fast) s.events |= GM_EVENT_SKID;
                else s.chain = 0;
            }
            if (g.events & (MG_EVENT_JUMPED | MG_EVENT_WALL_KICK)) s.jump_buffer = 0.0f;
            if (g.events & MG_EVENT_JUMPED) {
                if (skids) {
                    ++s.chain;
                    s.carry = GM_CARRY;
                    s.events |= GM_EVENT_RUSH_JUMP;
                } else {
                    s.chain = 0;
                    s.carry = 0.0f;
                }
            }
            if (caught) {
                s.chain = 0;
                s.carry = 0.0f;
            }
            if (g.on_ground && skids) {
                const float has = gm_flat(g.vel);
                const int free_ = s.skid_time < p.rush_grace || hooked || caught; /* On the way out of it by hook as well */
                /* The gear took a hundredth at most. Anything more was a wall, and stays gone */
                const float left = (has > had - 0.02f ? had : has) * (free_ ? 1.0f : expf(-p.skid_friction * h_sec));
                if (has > 0.01f) {
                    g.vel[0] *= left / has;
                    g.vel[1] *= left / has;
                }
                if (caught) {
                    gm_lift_off(&g, GM_HOOK_HOP);
                    s.events |= GM_EVENT_HOOK_OUT;
                }
            }
            if (g.on_ground && gm_flat(g.vel) <= fast) s.chain = 0;
            if (g.on_ground) s.carry = 0.0f;
            s.skid_time = g.on_ground ? fminf(GM_NEVER, s.skid_time + h_sec) : GM_NEVER;
            s.jump_buffer = fmaxf(0.0f, s.jump_buffer - h_sec);
            s.carry = fmaxf(0.0f, s.carry - h_sec);
        } else {
            s.chain = 0;
        }
        gm_tap_boost(&p, &gp, &in, &g, &s, h_sec);
        gm_edge_flight(&gp, &in, &g, &s, h_sec);
        if (p.edge_on && let_go && g.hook[0].phase != MG_HOOK_ATTACHED && g.hook[1].phase != MG_HOOK_ATTACHED) gm_edge_launch(&p, &gp, &in, &g, &s);

        events |= g.events;
        for (i = 0; i < 2; ++i) hook_events[i] |= g.hook[i].events;
        for (i = 0; i < 3; ++i) moved[i] += g.move_delta[i];
        yaw += g.camera_yaw_delta_rad;
    }
    g.speed = sqrtf(g.vel[0] * g.vel[0] + g.vel[1] * g.vel[1] + g.vel[2] * g.vel[2]);
    g.events = events;
    g.camera_yaw_delta_rad = yaw;
    for (i = 0; i < 2; ++i) g.hook[i].events = hook_events[i];
    memcpy(g.move_delta, moved, sizeof(moved));
    *gear_out = g;
    *state = s;
}

/* ---- Camera ---------------------------------------------------------------------------- */

void gm_camera_init(gm_camera_t* c) {
    if (!c) return;
    memset(c, 0, sizeof(*c));
    c->fov_scale = 1.0f;
}

static float gm_zoom_curve(float x) { /* Out quickly, held, and slowly back */
    static const float at[4] = {0.0f, GM_KICK_RISE, 0.376f, 1.0f}, value[4] = {0.0f, 1.0f, 0.924f, 0.0f};
    int i;
    for (i = 1; i < 4; ++i) if (x <= at[i]) return gm_remap(x, at[i - 1], at[i], value[i - 1], value[i]);
    return 0.0f;
}

/* Kicks never add up. A new one goes on from where the last one has the camera, up to the larger of the two. */
static void gm_kick(gm_camera_t* c, float size, float seconds) {
    c->kick_size = fmaxf(size, c->kick);
    c->kick_long = seconds;
    c->kick_time = GM_KICK_RISE * seconds * c->kick / c->kick_size;
}

static float gm_wide(float level_deg) { /* The camera numbers are for the width of a 16:9 picture */
    return 2.0f * atanf(tanf(0.5f * level_deg * GM_PI / 180.0f) * 9.0f / 16.0f);
}

void gm_camera_step(const gm_params_t* params, const mg_params_t* gp, const mg_state_t* g, uint32_t hook_events, float cam_yaw_rad, float dt, gm_camera_t* c) {
    gm_params_t p;
    float d[3], size, speed, across, side, rise, back, scale, lean[3], blend, ease;
    int i, was_hooked, flying;
    if (!params || !gp || !g || !c || !isfinite(dt) || dt <= 0.0f || !isfinite(cam_yaw_rad)) return;
    p = *params;
    gm_params_sanitize(&p);
    dt = fminf(dt, 0.1f);
    scale = gm_clamp(0.7f * gp->top_speed / GM_REF_SPEED, 1.0f, 3.0f); /* The gear is faster: the same looks at higher speeds */

    flying = g->phase != MG_GROUND; /* A skid still counts: the rush should be seen */
    c->blend = gm_clamp(c->blend + (flying ? dt / 0.3f : -dt), 0.0f, 1.0f);
    blend = c->blend * c->blend * (3.0f - 2.0f * c->blend);

    /* It follows the speed at a limited rate, so a hard catch does not throw it */
    size = 0.0f;
    for (i = 0; i < 3; ++i) {
        d[i] = (flying && isfinite(g->vel[i]) ? g->vel[i] : 0.0f) - c->vel[i];
        size += d[i] * d[i];
    }
    size = sqrtf(size);
    for (i = 0; i < 3 && size > 1e-5f; ++i) c->vel[i] += d[i] * fminf(1.0f, GM_REF_SPEED * scale * dt / size);
    speed  = sqrtf(c->vel[0] * c->vel[0] + c->vel[1] * c->vel[1] + c->vel[2] * c->vel[2]) / scale;
    across = (c->vel[0] * cosf(cam_yaw_rad) + c->vel[1] * sinf(cam_yaw_rad)) / scale;

    side = gm_remap(across, -8.0f, 8.0f, -1.0f, 1.0f);
    rise = gm_remap(c->vel[2] / scale, -24.0f, 16.0f, -2.5f, 0.5f);
    back = -0.5f * gm_remap(speed, 4.0f, 13.0f, 0.4f, 1.0f) * gm_remap(fabsf(side), 0.0f, 1.0f, 0.8f, 4.0f) *
           (rise > 0.0f ? gm_remap(rise, 0.0f, 0.5f, 0.8f, 6.5f) : gm_remap(-rise, 0.0f, 2.5f, 0.8f, 2.0f));
    lean[0] = gm_clamp(back, -3.5f, 0.0f);
    lean[1] = -0.7f * side;
    lean[2] = -0.3f - 0.6f * rise;
    ease = 1.0f - expf(-8.0f * dt); /* Turning the view quickly swaps ahead for sideways at once */
    for (i = 0; i < 3; ++i) c->lean[i] += (lean[i] - c->lean[i]) * ease;

    was_hooked = c->hooked[0] || c->hooked[1];
    for (i = 0; i < 2; ++i) c->hooked[i] = g->hook[i].phase == MG_HOOK_ATTACHED;
    c->kick_time += dt;
    c->kick = c->kick_long > 0.0f ? c->kick_size * gm_zoom_curve(c->kick_time / c->kick_long) : 0.0f;
    if (hook_events & MG_HOOK_CAUGHT) gm_kick(c, GM_CATCH_FAR, GM_CATCH_LONG);
    if ((hook_events & MG_HOOK_RELEASED) && (was_hooked || (hook_events & MG_HOOK_CAUGHT))) gm_kick(c, GM_LEAVE_FAR, GM_LEAVE_LONG); /* Not for one that never caught */

    c->back = blend * (p.camera_move * c->lean[0] - p.camera_kick * c->kick);
    c->side = blend * p.camera_move * c->lean[1];
    c->up   = blend * p.camera_move * c->lean[2];
    {
        const float wide = gm_wide(gm_remap(speed, 0.0f, GM_REF_SPEED, 80.0f, 106.0f)) / gm_wide(80.0f);
        const float goal = flying ? 1.0f + p.camera_wide * (wide - 1.0f) : 1.0f;
        c->fov_scale += (goal - c->fov_scale) * (1.0f - expf(-2.5f * dt));
    }
}
