// SPDX-License-Identifier: MIT
/*
 * gear_moves.c - Tap boost, rush, edge launch, tow, wall kick and cinematic camera on top of maneuver_gear.c.
 *
 * Ported from Web Swing (MIT, Copyright (c) 2026 Web Swing contributors): the tap boost, the skid and
 * the jump out of it, the launch over an edge, the tow behind a vehicle, and the swing camera with its zoom curve. What had to change for two hooks at the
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
#define GM_PUSH_SLOW 0.5f   /* m/s: below this the stick says which way you are going, */
#define GM_PUSH_MOVE 1.5f   /* and from here on only the movement does */

#define GM_EDGE_FAR    14.0f /* m: a wall this close ahead is one to go over */
#define GM_EDGE_NEAR   6.0f  /* The same for one that only the stick points at */
#define GM_EDGE_FACING 0.6f  /* Only a wall flown at, not one flown past */
#define GM_EDGE_OVER   0.6f  /* m the feet rise above the edge: low, so that the landing on top comes soon */
#define GM_EDGE_STEP   0.5f  /* m between the rays that look for the top */
#define GM_EDGE_CLEAR  4     /* So many free ones in a row are room for the body */
#define GM_EDGE_DEEP   8.0f  /* m of free way wanted behind the edge */
#define GM_EDGE_LONG   2.5f  /* s until it is given up */

#define GM_TOW_NEAR     40.0f /* m: vehicles count this far when you look level. Looking down, as far as the cable reaches */
#define GM_TOW_AIM      0.055f /* rad beside a vehicle that still aim at it */
#define GM_TOW_STEER    12.0f /* m/s2 to the sides */
#define GM_TOW_FRICTION 0.2f  /* 1/s */
#define GM_TOW_REEL     20.0f /* m/s the cable shortens at most */
#define GM_TOW_PULL     70.0f /* m/s2 it can pull */
#define GM_TOW_JUMP     25.0f /* m: a vehicle that moves this far at once was put somewhere else */
#define GM_TOW_BLOCKED  0.35f /* s a building may be in between */
#define GM_SEEK_FAR     70.0f /* m: machines further off are only something to look at */
#define GM_SEEK_NEAR    0.09f /* rad beside a machine that still aim at it, close by */
#define GM_SEEK_THIN    0.05f /* and at the far end */
#define GM_SEEK_KEEP    0.02f /* rad more for the one that has the marks already */
#define GM_SEEK_BODY    1.2f  /* m that count as part of it: the camera sits higher than the hooks */
#define GM_SEEK_FRONT   4.0f  /* m a building has to stand before it to be what the crosshair is on */
#define GM_SEEK_ROUND   1.45f /* rad the hook reaches round it toward its back. Less than half way: from dead ahead only to its side */
#define GM_SEEK_BESIDE  2.0f  /* m off its skin the reel pulls to at its side: past it, not into it, */
#define GM_SEEK_BEHIND  3.5f  /* and behind it, where the plate has to come into reach */
#define GM_SEEK_OVER    0.8f  /* Times the radius above its middle, */
#define GM_SEEK_SAG     0.2f  /* and more for every m away: a cable sags */
#define GM_SEEK_HEAVY   0.34f /* Gravity to reel power from which it sags like that. A stronger winch hauls flat, and would lift you over the plate */
#define GM_TOW_CRASH    14.0f /* m/s into a wall that end it */

#define GM_KICK_MORE   0.03f /* s: reach that speed adds, */
#define GM_KICK_FAST   50.0f /* m/s: up to this speed */
#define GM_KICK_EARLY  0.3f  /* s a press waits for a wall to come: the gear slows down in front of one */
#define GM_KICK_LATE   0.15f /* s a wall counts after it was in reach */
#define GM_KICK_TAP    0.22f /* s: with a hook out, a press of jump no longer than this is a kick. Longer reels */
#define GM_KICK_LEFT   8.0f  /* m/s: a wall left behind this fast is none any more */
#define GM_KICK_LOOK   (1.0f / 60.0f)
#define GM_KICK_EDGE   2.0f  /* m under the edge of a launch where jump is for the landing again */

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
    GM_T(tap_on, "Tap boost", GM_GROUP_TAP, "Tap a hook and let go at once: it catches and throws you upward, and forward too if you move toward where you look."),
    GM_F(tap_time, "Tap length", "s", GM_GROUP_TAP, 0.1f, 0.6f, "Letting go within this time counts as a tap. Longer is a normal swing."),
    GM_F(tap_lift, "Tap lift", "m/s", GM_GROUP_TAP, 4.0f, 30.0f, "Upward speed of a boost."),
    GM_F(tap_wait, "Tap wait", "s", GM_GROUP_TAP, 0.5f, 5.0f, "Time from one boost to the next, so that taps alone give no endless height. Normal hooking never waits."),
    GM_F(tap_push, "Tap push", "m/s", GM_GROUP_TAP, 0.0f, 20.0f, "Speed a boost adds toward where you look, if you are moving that way. Less at an angle, none sideways or looking back. It never takes you past the top speed. 0: only upward."),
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
    GM_T(tow_on, "Hook vehicles", GM_GROUP_TOW, "Hooks catch moving vehicles and they tow you in a skid. Steer to swing out to the side; jump or hook a building to leave with the speed. Off: no traffic in the town."),
    GM_F(tow_length, "Tow length", "m", GM_GROUP_TOW, 5.0f, 20.0f, "How far behind the vehicle you slide."),
    GM_T(kick_on, "Easy wall kick", GM_GROUP_KICK, "Press jump close to a wall and you kick off it, without having to touch it. With a hook out, tap jump: holding it reels. Off: only while you touch the wall, with no hook out."),
    GM_F(kick_reach, "Kick distance", "m", GM_GROUP_KICK, 0.0f, 4.0f, "How close the wall must be. High speed adds up to 1.5 m."),
    GM_T(seek_on, "Machine aim", GM_GROUP_SEEK, "With the crosshair on or close to a training machine, hooks go to it before any wall. They hold on the side of its plate as far as they reach, so reeling in carries you past it. From straight ahead you still have to come round. Automatic hooks do not use it. Best times with and without it are kept apart."),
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
        1, 0.3f, 13.0f, 1.5f, 6.0f,
        1, 0.15f, 0.20f, 7.0f, 2.0f, 1,
        1, 12.0f, 18.0f, 1,
        1, 7.5f,
        1, 1.5f,
        1,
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
    s->skid_time = s->hook_age[0] = s->hook_age[1] = s->kick_seen = s->kick_age = GM_NEVER;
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

/* 1 = straight toward it, 0 = across or away, without a step or a kink */
static float gm_toward(float along) {
    along = gm_clamp(along, 0.0f, 1.0f);
    return along * along * (3.0f - 2.0f * along);
}

/* The part of a boost along the floor. How far you look up or down does not matter. It only ever adds speed */
static void gm_tap_push(const gm_params_t* p, const mg_params_t* gp, const mg_input_t* in, mg_state_t* g) {
    const float yaw = isfinite(in->cam_yaw_rad) ? in->cam_yaw_rad : 0.0f;
    const float look[2] = {-sinf(yaw), cosf(yaw)};
    const float speed = gm_flat(g->vel), ahead = g->vel[0] * look[0] + g->vel[1] * look[1];
    const float stick = hypotf(in->wish_forward, in->wish_right);
    const float moves = gm_clamp((speed - GM_PUSH_SLOW) / (GM_PUSH_MOVE - GM_PUSH_SLOW), 0.0f, 1.0f);
    const float room = gp->top_speed * gp->top_speed - speed * speed;
    float push = 0.0f;
    if (moves > 0.0f) push = moves * gm_toward(ahead / speed);
    if (moves < 1.0f && isfinite(stick)) push += (1.0f - moves) * gm_toward(in->wish_forward / fmaxf(stick, 1.0f));
    push *= p->tap_push;
    if (!(push > 0.0f) || room <= 0.0f) return;
    push = fminf(push, sqrtf(ahead * ahead + room) - ahead); /* So much makes it the top speed */
    g->vel[0] += push * look[0];
    g->vel[1] += push * look[1];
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
            gm_tap_push(p, gp, in, g);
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

/* ---- Tow ---- */

static const gm_vehicle_t* gm_vehicle(const gm_traffic_t* t, int id) {
    int i;
    for (i = 0; t && id && i < t->count; ++i) if (t->vehicle[i].id == id) return &t->vehicle[i];
    return NULL;
}

/* A place on it, `later` seconds after the start of this frame. Local: right, forward, up from the middle of its floor */
static void gm_on_vehicle(const gm_vehicle_t* v, const float local[3], float later, float out[3]) {
    const float c = cosf(v->yaw), s = sinf(v->yaw);
    out[0] = v->pos[0] + v->vel[0] * later + c * local[0] - s * local[1];
    out[1] = v->pos[1] + v->vel[1] * later + s * local[0] + c * local[1];
    out[2] = v->pos[2] + v->vel[2] * later + local[2];
}

/* Where a hook holds on a machine: its upper hoop, from the player's side as far round to the back as it reaches */
static void gm_seek_spot(const gm_vehicle_t* v, const float from[3], const float was[3], int keeps, float local[3]) {
    float a = atan2f(from[0], -from[1]), side = a < 0.0f ? -1.0f : 1.0f; /* 0 = right behind it */
    if (keeps && fabsf(a) > 2.6f && fabsf(was[0]) > 0.1f) side = was[0] < 0.0f ? -1.0f : 1.0f; /* Dead ahead: no flicker from side to side */
    a = side * fmaxf(0.0f, fabsf(a) - GM_SEEK_ROUND);
    local[0] = sinf(a) * v->round;
    local[1] = -cosf(a) * v->round;
    local[2] = v->half[2] + 0.85f * v->half[2];
}

/* And where the reel pulls to: level with its middle, a body's width off its skin */
static void gm_seek_past(const mg_params_t* gp, const gm_vehicle_t* v, const float local[3], const float body[3], float later, float out[3]) {
    const float back = gm_clamp(-local[1] / v->round, 0.0f, 1.0f); /* 1 = right behind it */
    const float wide = (v->round + GM_SEEK_BESIDE + (GM_SEEK_BEHIND - GM_SEEK_BESIDE) * back) / v->round;
    const float heavy = fminf(1.0f, gp->gravity / fmaxf(GM_SEEK_HEAVY * gp->reel_power, 0.1f)), lift = heavy * heavy;
    const float at[3] = {local[0] * wide, local[1] * wide, v->half[2] + GM_SEEK_OVER * lift * v->round};
    gm_on_vehicle(v, at, later, out);
    out[2] += GM_SEEK_SAG * lift * hypotf(out[0] - body[0], out[1] - body[1]);
}

int gm_under(const gm_traffic_t* t, const float eye[3], const float dir[3]) {
    float best = 1e9f;
    int i, k, id = 0;
    for (i = 0; t && eye && dir && i < t->count; ++i) {
        const gm_vehicle_t* v = &t->vehicle[i];
        const float c = cosf(v->yaw), s = sinf(v->yaw), x = eye[0] - v->pos[0], y = eye[1] - v->pos[1];
        const float from[3] = {x * c + y * s, -x * s + y * c, eye[2] - v->pos[2] - v->half[2]}, way[3] = {dir[0] * c + dir[1] * s, -dir[0] * s + dir[1] * c, dir[2]};
        float in = 0.0f, out = best;
        for (k = 0; k < 3; ++k) {
            const float half = k < 2 && v->round > 0.0f ? v->round : v->half[k];
            float a, b;
            if (fabsf(way[k]) < 1e-6f) {
                if (fabsf(from[k]) > half) out = -1.0f;
                continue;
            }
            a = (-half - from[k]) / way[k];
            b = (half - from[k]) / way[k];
            in = fmaxf(in, fminf(a, b));
            out = fminf(out, fmaxf(a, b));
        }
        if (!v->id || !(in < out)) continue;
        best = in;
        id = v->id;
    }
    return id;
}

/* The vehicle in the crosshair, if there is one. Its spot is on the side that faces the player */
static void gm_aim_vehicle(const gm_params_t* p, const mg_params_t* gp, const mg_input_t* in, const gm_traffic_t* t, gm_state_t* s) {
    const float cp = cosf(in->cam_pitch_rad), body[3] = {in->pos[0], in->pos[1], in->pos[2] + MG_BODY_HEIGHT};
    const float look[3] = {-sinf(in->cam_yaw_rad) * cp, cosf(in->cam_yaw_rad) * cp, sinf(in->cam_pitch_rad)};
    /* Looking level down a street the hooks are for the buildings, so there only near ones count */
    const float usual = gm_remap(-in->cam_pitch_rad, 0.10f, 0.35f, fminf(GM_TOW_NEAR, gp->cable_reach), gp->cable_reach);
    float best = 1e9f;
    const int was = s->aim_vehicle;
    const float old[3] = {s->aim_local[0], s->aim_local[1], s->aim_local[2]};
    int i;
    s->aim_vehicle = 0;
    if (in->auto_hooks || !isfinite(look[0] + look[1] + look[2] + body[0] + body[1] + body[2])) return;
    for (i = 0; t && i < t->count; ++i) {
        const gm_vehicle_t* v = &t->vehicle[i];
        const float c = cosf(v->yaw), sn = sinf(v->yaw);
        const int seek = p->seek_on && v->round > 0.0f;
        const float reach = seek ? fminf(GM_SEEK_FAR, gp->cable_reach) : usual;
        float to[3], from[3], way[3], d, off, enter = 0.0f;
        int k;
        mg_ray_hit_t hit;
        if (!v->id || (!seek && (v->id == s->vehicle[0] || v->id == s->vehicle[1]))) continue; /* That one holds already: the other hook is the way out */
        for (k = 0; k < 3; ++k) to[k] = v->pos[k] + (k == 2 ? v->half[2] : 0.0f) - body[k];
        d = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        if (!(d > 2.0f) || d > reach) continue;
        off = acosf(gm_clamp((to[0] * look[0] + to[1] * look[1] + to[2] * look[2]) / d, -1.0f, 1.0f));
        if (seek) {
            const float edge = atanf(v->round / d);
            const int beside = off > edge;
            off -= atanf((v->round + GM_SEEK_BODY) / d);
            if ((off >= best && v->id != s->under) || off >= gm_remap(d, 20.0f, GM_SEEK_FAR, GM_SEEK_NEAR, GM_SEEK_THIN) + (v->id == was ? GM_SEEK_KEEP : 0.0f)) continue;
            if (beside && gm_ray(in, body, look[0], look[1], look[2], d, &hit) && hit.distance_m < d - v->round - GM_SEEK_FRONT) continue; /* A building before it */
        } else {
            off -= atanf(hypotf(v->half[0], v->half[1]) / d);
            if ((off >= best && v->id != s->under) || off >= GM_TOW_AIM) continue;
        }
        if (v->id == s->under) off = -4.0f; /* The crosshair is right on it */
        if (gm_ray(in, body, to[0] / d, to[1] / d, to[2] / d, d, &hit) && hit.distance_m < d - v->half[1] - 1.0f) continue;
        /* Where the line to its middle enters the box */
        from[0] = -(to[0] * c + to[1] * sn);
        from[1] = -(-to[0] * sn + to[1] * c);
        from[2] = -to[2];
        for (k = 0; k < 3; ++k) {
            way[k] = -from[k];
            if (fabsf(way[k]) > 1e-4f) enter = fmaxf(enter, (fabsf(from[k]) - v->half[k]) / fabsf(way[k]));
        }
        enter = gm_clamp(enter, 0.0f, 1.0f);
        if (seek) gm_seek_spot(v, from, old, v->id == was, s->aim_local);
        else for (k = 0; k < 3; ++k) s->aim_local[k] = from[k] + way[k] * enter + (k == 2 ? v->half[2] : 0.0f);
        s->aim_vehicle = v->id;
        best = off;
    }
}

static void gm_fire_at_vehicle(mg_state_t* g, gm_state_t* s, int i) {
    mg_hook_t* h = &g->hook[i];
    if (h->phase == MG_HOOK_READY) { /* The gear found nothing to hook there */
        h->events = (h->events & ~(uint32_t)MG_HOOK_MISSED) | MG_HOOK_FIRED;
        h->ahead = h->passed = h->pulled = h->aim_valid = h->aim_shared = h->solo_valid = 0;
        h->blocked = h->rate = h->tension = h->load = h->slips = h->around = 0.0f;
    }
    h->events &= ~(uint32_t)MG_HOOK_CAUGHT;
    h->phase = MG_HOOK_FLYING;
    h->time = 0.0f;
    h->missed = 0;
    memcpy(h->tip, g->pos, sizeof(h->tip));
    h->tip[2] += MG_BODY_HEIGHT;
    memcpy(h->anchor, s->aim_spot, sizeof(h->anchor));
    memcpy(s->local[i], s->aim_local, sizeof(s->local[i]));
    s->vehicle[i] = s->aim_vehicle;
    s->blocked = 0.0f;
}

/* Like a cable that ends by itself: the button has to be pressed anew */
static uint32_t gm_drop(mg_state_t* g, gm_state_t* s, int i, mg_release_t why) {
    mg_hook_t* h = &g->hook[i];
    const int was = h->phase != MG_HOOK_READY;
    h->phase = MG_HOOK_READY;
    h->release = why;
    h->time = h->wait = h->search = h->rate = h->load = h->around = h->slips = h->tension = 0.0f;
    h->taut = h->reeling = h->through = h->aim_valid = h->solo_valid = h->wants = h->latched = 0;
    g->both_on = 0;
    s->vehicle[i] = 0;
    return was ? MG_HOOK_RELEASED : 0u;
}

/* The hooks go along with their vehicles. One that is gone, or suddenly somewhere else, lets go */
static void gm_ride(const gm_traffic_t* t, mg_state_t* g, gm_state_t* s, float later, float h_sec, uint32_t lost[2]) {
    int i;
    for (i = 0; i < 2; ++i) {
        mg_hook_t* h = &g->hook[i];
        const gm_vehicle_t* v;
        float spot[3], moved;
        if (!s->vehicle[i]) continue;
        v = gm_vehicle(t, s->vehicle[i]);
        if (v) gm_on_vehicle(v, s->local[i], later, spot);
        moved = v ? sqrtf((spot[0] - h->anchor[0]) * (spot[0] - h->anchor[0]) + (spot[1] - h->anchor[1]) * (spot[1] - h->anchor[1]) + (spot[2] - h->anchor[2]) * (spot[2] - h->anchor[2])) : 0.0f;
        if (!v || !(moved < GM_TOW_JUMP + gm_flat(v->vel) * h_sec)) {
            lost[i] |= gm_drop(g, s, i, MG_RELEASE_GONE);
            continue;
        }
        memcpy(h->anchor, spot, sizeof(spot));
        if (h->phase == MG_HOOK_ATTACHED) memcpy(h->tip, spot, sizeof(spot));
        h->normal[0] = -sinf(v->yaw) * (s->local[i][1] < 0.0f ? -1.0f : 1.0f);
        h->normal[1] = cosf(v->yaw) * (s->local[i][1] < 0.0f ? -1.0f : 1.0f);
        h->normal[2] = 0.0f;
        h->check = 1.0f; /* The gear would look for a wall there */
    }
}

/* Which hook tows: one in a vehicle that is about level or below. One above, or in one that only holds, is like any other hook. -1 = none */
static int gm_towing(const gm_traffic_t* t, const mg_state_t* g, const gm_state_t* s, float to[3], float* dist) {
    int i, k;
    for (i = 0; i < 2; ++i) {
        const mg_hook_t* h = &g->hook[i];
        const gm_vehicle_t* v = h->phase == MG_HOOK_ATTACHED ? gm_vehicle(t, s->vehicle[i]) : NULL;
        if (!v || v->hold || s->tapped[i]) continue; /* A tap is on its way off again: it boosts, and never tows */
        for (k = 0; k < 3; ++k) to[k] = h->anchor[k] - g->pos[k] - (k == 2 ? MG_BODY_HEIGHT : 0.0f);
        *dist = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        if (to[2] < 5.0f || to[2] < 0.35f * *dist) return i;
    }
    return -1;
}

/* Dragged behind it over the ground: the cable pulls and shortens, the stick swings you out to the sides. Changes vel only */
static void gm_tow(const gm_params_t* p, const mg_input_t* in, const float va[3], const float to[3], float dist, gm_state_t* s, float vel[3], float h_sec) {
    const float L = fmaxf(dist, 0.01f), d[3] = {to[0] / L, to[1] / L, to[2] / L}, size = hypotf(d[0], d[1]), fast = gm_flat(va);
    const float hd[2] = {size > 0.05f ? d[0] / size : 0.0f, size > 0.05f ? d[1] / size : 1.0f}, side[2] = {hd[1], -hd[0]};
    const float wish[2] = {-sinf(in->cam_yaw_rad) * in->wish_forward + cosf(in->cam_yaw_rad) * in->wish_right, cosf(in->cam_yaw_rad) * in->wish_forward + sinf(in->cam_yaw_rad) * in->wish_right};
    const float push = gm_clamp(wish[0] * side[0] + wish[1] * side[1], -1.0f, 1.0f) * GM_TOW_STEER;
    const float out = (vel[0] - va[0]) * side[0] + (vel[1] - va[1]) * side[1];
    const float drag = expf(-GM_TOW_FRICTION * h_sec);
    float across = push * h_sec + out * (expf(-(fabsf(push) > 1.0f ? 0.4f : 1.4f) * h_sec) - 1.0f), rate = 0.0f, close, most, now;
    const int comes = fast > 3.0f && va[0] * hd[0] + va[1] * hd[1] < -0.3f * fast;
    int k;
    if (fast > 3.0f && fabsf(push) < 1.0f) across -= (va[0] * side[0] + va[1] * side[1]) / fast * 7.0f * h_sec; /* Trails back behind it */
    vel[0] = (vel[0] + side[0] * across) * drag;
    vel[1] = (vel[1] + side[1] * across) * drag;
    close = (vel[0] - va[0]) * hd[0] + (vel[1] - va[1]) * hd[1];
    if (comes) { /* It drives up from behind or ahead: the cable goes loose until it is past */
        s->tow_length = fmaxf(p->tow_length, fminf(s->tow_length, L));
    } else if (close > 0.0f && L < s->tow_length + 0.5f) { /* Loose cable, running up on it: heels in */
        const float brake = fminf(close, (L - 4.5f < 0.8f * close ? 30.0f : 12.0f) * h_sec);
        vel[0] -= hd[0] * brake;
        vel[1] -= hd[1] * brake;
    }
    if (s->tow_length > p->tow_length && !comes) rate = gm_clamp(0.8f * (s->tow_length - p->tow_length), 4.8f, GM_TOW_REEL) * gm_clamp((s->tow_length - p->tow_length) / 3.0f, 0.0f, 1.0f);
    s->tow_length = s->tow_length > p->tow_length ? fmaxf(p->tow_length, s->tow_length - rate * h_sec) : fminf(p->tow_length, s->tow_length + 5.0f * h_sec); /* Caught from close by: falls back */
    if (L > s->tow_length) { /* Keep up, and win back what it stretched */
        const float need = va[0] * d[0] + va[1] * d[1] + va[2] * d[2] + rate + fminf((L - s->tow_length) * 2.5f, 8.0f) - (vel[0] * d[0] + vel[1] * d[1] + vel[2] * d[2]);
        if (need > 0.0f) for (k = 0; k < 3; ++k) vel[k] += d[k] * fminf(need, GM_TOW_PULL * h_sec);
    }
    most = fmaxf(16.0f, fast + 6.0f + rate + gm_clamp(L - s->tow_length, 0.0f, 10.0f));
    now = gm_flat(vel);
    if (now > most) { /* Came in faster than it drives: that runs out */
        const float keep = (most + (now - most) * expf(-3.0f * h_sec)) / now;
        vel[0] *= keep;
        vel[1] *= keep;
    }
}

/* The gear holds you to a spot that stands still. In a vehicle overhead it moves: what the cable then pulls more */
static void gm_hang(const gm_traffic_t* t, mg_state_t* g, const gm_state_t* s, float h_sec) {
    int i, k;
    for (i = 0; i < 2; ++i) {
        const mg_hook_t* h = &g->hook[i];
        const gm_vehicle_t* v = h->phase == MG_HOOK_ATTACHED ? gm_vehicle(t, s->vehicle[i]) : NULL;
        float n[3], d = 0.0f, out = 0.0f;
        if (!v) continue;
        for (k = 0; k < 3; ++k) n[k] = g->pos[k] + (k == 2 ? MG_BODY_HEIGHT : 0.0f) - h->anchor[k];
        d = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (d < 0.5f || d < h->length - 0.1f) continue;
        for (k = 0; k < 3; ++k) out += (g->vel[k] - v->vel[k]) * n[k] / d;
        for (k = 0; k < 3 && out > 0.0f; ++k) g->vel[k] -= n[k] / d * fminf(out, 2.0f * GM_TOW_PULL * h_sec);
    }
}

/* ---- Wall kick ---- */

/* The nearest wall around the body; one flown at counts as nearer. Looks 60 times a second, and in between only works out how far off it is */
static void gm_look_wall(const gm_params_t* p, const mg_input_t* in, const mg_state_t* g, gm_state_t* s, float h_sec) {
    const float body[3] = {g->pos[0], g->pos[1], g->pos[2] + MG_BODY_HEIGHT}, level = gm_flat(g->vel);
    const float speed = sqrtf(level * level + g->vel[2] * g->vel[2]);
    const float reach = MG_BODY_RADIUS + p->kick_reach + GM_KICK_MORE * fminf(speed, GM_KICK_FAST) + (s->edge_time > 0.0f ? 1.5f : 0.0f); /* A launch goes up that wall, a little off it */
    mg_ray_hit_t hit;
    int i;
    s->kick_seen = fminf(GM_NEVER, s->kick_seen + h_sec);
    s->kick_look -= h_sec;
    if (s->kick_look <= 0.0f) {
        const float had[2] = {s->kick_normal[0], s->kick_normal[1]}, old = s->kick_level;
        float best = 1e9f, near_ = 1e9f;
        s->kick_look = fmaxf(0.0f, s->kick_look + GM_KICK_LOOK);
        s->kick_normal[0] = s->kick_normal[1] = 0.0f;
        for (i = level > 3.0f ? -1 : 0; i < 8; ++i) {
            const float a = 0.25f * GM_PI * (float)i;
            const float x = i < 0 ? g->vel[0] / level : cosf(a), y = i < 0 ? g->vel[1] / level : sinf(a);
            float n[2], size, off, score;
            if (!gm_ray(in, body, x, y, 0.0f, (reach + 1.0f) / 0.92f, &hit) || fabsf(hit.normal[2]) > 0.5f) continue;
            size = hypotf(hit.normal[0], hit.normal[1]);
            n[0] = hit.normal[0] / size;
            n[1] = hit.normal[1] / size;
            off = -hit.distance_m * (x * n[0] + y * n[1]);
            if (off < 0.0f || g->vel[0] * n[0] + g->vel[1] * n[1] > GM_KICK_LEFT) continue;
            score = off + 0.05f * (g->vel[0] * n[0] + g->vel[1] * n[1]);
            if (score >= best) continue;
            best = score;
            near_ = off;
            memcpy(s->kick_normal, n, sizeof(n));
            s->kick_level = body[0] * n[0] + body[1] * n[1] - off;
        }
        if (near_ > reach && s->kick_seen <= GM_KICK_LATE) { /* Lost. Not still kicked if the way led over its top: a jump there is for the roof */
            const float off = body[0] * had[0] + body[1] * had[1] - old, from[3] = {body[0] - had[0] * (off + 0.6f), body[1] - had[1] * (off + 0.6f), body[2]};
            if (gm_ray(in, from, 0.0f, 0.0f, -1.0f, 3.0f, &hit) && hit.normal[2] > 0.5f) s->kick_seen = GM_NEVER;
            memcpy(s->kick_normal, had, sizeof(had));
            s->kick_level = -1e9f; /* Out of reach until it is seen again */
        }
    }
    if ((s->kick_normal[0] != 0.0f || s->kick_normal[1] != 0.0f) && body[0] * s->kick_normal[0] + body[1] * s->kick_normal[1] - s->kick_level <= reach) {
        s->kick_seen = 0.0f;
    } else if (g->wall_near > 0.0f && fabsf(g->wall_normal[2]) < 0.5f) { /* Touched without a ray having seen it */
        const float size = hypotf(g->wall_normal[0], g->wall_normal[1]);
        s->kick_normal[0] = g->wall_normal[0] / size;
        s->kick_normal[1] = g->wall_normal[1] / size;
        s->kick_level = -1e9f;
        s->kick_seen = 0.0f;
    }
}

/* Before the gear's step: what a press of jump is for. 1 = not for the gear */
static int gm_kick_press(const mg_input_t* in, gm_state_t* s, int hooked) {
    s->kick_tap = 0;
    s->kick_left = 0.0f;
    s->kick_age = GM_NEVER;
    if (!hooked) {
        s->kick_left = GM_KICK_EARLY;
    } else if (!in->auto_hooks) {
        s->kick_tap = 1;
        s->kick_age = 0.0f;
        memcpy(s->kick_came, in->vel, sizeof(s->kick_came));
    } else if (s->kick_ready) { /* Elsewhere automatic hooks let go with a hop */
        s->kick_left = GM_KICK_EARLY;
        return 1;
    }
    return 0;
}

/* After it. 1 = kicked */
static int gm_wall_kick(const gm_params_t* p, const mg_params_t* gp, const mg_input_t* in, int jump_held, mg_state_t* g, gm_state_t* s, float h_sec) {
    const int out = g->hook[0].phase != MG_HOOK_READY || g->hook[1].phase != MG_HOOK_READY;
    const float* n = s->kick_normal;
    float away, push, up;
    int i;
    s->kick_left = fmaxf(0.0f, s->kick_left - h_sec);
    s->kick_age = fminf(GM_NEVER, s->kick_age + h_sec);
    if (g->on_ground || ((g->hook[0].events | g->hook[1].events) & MG_HOOK_CAUGHT)) s->kick_count = 0;
    if (g->on_ground || (g->events & MG_EVENT_JUMPED)) s->kick_left = 0.0f, s->kick_tap = 0;
    if (s->kick_tap && (!out || !jump_held || s->kick_age > GM_KICK_TAP)) { /* Let go of in time, or the hook is gone: it was no reeling */
        if (s->kick_age <= GM_KICK_TAP) s->kick_left = 0.1f;
        else s->kick_age = GM_NEVER;
        s->kick_tap = 0;
    }
    if (s->edge_time > 0.0f && s->edge_top - g->pos[2] < GM_KICK_EDGE) s->kick_left = 0.0f, s->kick_seen = GM_NEVER; /* As good as up there */
    s->kick_ready = s->kick_seen <= GM_KICK_LATE && !g->on_ground && g->coyote <= 0.0f && g->kick_wait <= 0.0f && !s->towed_by &&
                    /* Just above the floor a press is for the next jump along it */
                    !(p->rush_on && !out && g->vel[2] < 0.0f && g->ground_gap < -g->vel[2] * p->rush_buffer);
    if (!s->kick_ready || s->kick_left <= 0.0f) return 0;

    for (i = 0; i < 2; ++i) if (g->hook[i].phase != MG_HOOK_READY) g->hook[i].events |= gm_drop(g, s, i, MG_RELEASE_PASSED);
    /* Off the same wall again without anything in between gives less height, then none: no way up a single wall */
    s->kick_count = s->kick_count && n[0] * s->kick_last[0] + n[1] * s->kick_last[1] > -0.3f ? s->kick_count + 1 : 1;
    memcpy(s->kick_last, n, sizeof(s->kick_last));
    away = g->vel[0] * n[0] + g->vel[1] * n[1];
    if (s->kick_age <= GM_KICK_TAP + 0.1f) { /* The cable pulled while it was not clear yet that this is a kick. What that took of the speed along the wall comes back */
        const float now = g->vel[1] * n[0] - g->vel[0] * n[1], came = s->kick_came[1] * n[0] - s->kick_came[0] * n[1];
        const float more = came * now >= 0.0f && fabsf(came) > fabsf(now) ? came - now : 0.0f;
        g->vel[0] -= n[1] * more;
        g->vel[1] += n[0] * more;
    }
    push = fmaxf(gp->wall_kick, fminf(-0.5f * away, 1.5f * gp->wall_kick)); /* Hard into it comes back harder */
    if (away < push) {
        g->vel[0] += n[0] * (push - away);
        g->vel[1] += n[1] * (push - away);
    }
    up = 0.9f * gp->wall_kick * (s->kick_count == 1 ? 1.0f : 0.5f);
    if (s->kick_count <= 2) g->vel[2] = fmaxf(g->vel[2], up);
    memcpy(g->wall_normal, n, sizeof(g->wall_normal));
    g->events |= MG_EVENT_WALL_KICK;
    g->kick_wait = 0.3f;
    g->ground_lock = 0.12f;
    g->coyote = g->jump_buffer = g->wall_near = 0.0f;
    g->auto_started = 1;
    if (in->auto_hooks) g->auto_wait = 0.45f; /* As after the gear's own hop off the cables */
    s->kick_left = 0.0f;
    s->kick_seen = s->kick_age = GM_NEVER;
    s->kick_ready = 0;
    return 1;
}

void gm_step(const gm_params_t* params, const mg_params_t* gear_params, const mg_input_t* input, int jump_held,
             const gm_traffic_t* traffic, gm_state_t* state, const mg_state_t* gear_in, mg_state_t* gear_out) {
    gm_params_t p;
    mg_params_t gp;
    mg_state_t g;
    gm_state_t s;
    uint32_t events = 0, hook_events[2] = {0, 0};
    float moved[3] = {0.0f, 0.0f, 0.0f}, yaw = 0.0f, dt, h_sec, fast;
    int i, k, steps;
    if (state) state->events = 0;
    if (!gear_out) return;
    if (!params || !gear_params || !input || !state || !isfinite(input->dt_sec) || input->dt_sec <= 0.0f || input->safety_abort || (!params->tap_on && !params->rush_on && !params->edge_on && !params->tow_on && !params->kick_on)) {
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
    if (!p.tow_on) traffic = NULL;

    /* The gear's own steps, one at a time, so that nothing depends on the frame rate */
    dt = fminf(input->dt_sec, 0.1f);
    steps = (int)ceilf(dt / GM_SUB_DT - 0.01f);
    if (steps < 1) steps = 1;
    h_sec = dt / (float)steps;
    for (k = 0; k < steps; ++k) {
        mg_input_t in = *input;
        mg_params_t now = gp;
        int hooked, attached, stands, brakes, skids, let_go = 0, tow, held, kicks;
        uint32_t lost[2] = {0, 0};
        int past[2];
        float spot[2][3];
        float had, to[3] = {0.0f, 0.0f, 0.0f}, dist = 0.0f, after = h_sec * (float)(k + 1);
        const gm_vehicle_t* by;
        in.dt_sec = h_sec;
        if (k > 0) {
            memcpy(in.pos, g.pos, sizeof(in.pos));
            memcpy(in.vel, g.vel, sizeof(in.vel));
            in.hook_pressed[0] = in.hook_pressed[1] = in.both_pressed = in.gas_pressed = in.jump_pressed = 0;
            in.wall_speed = 0.0f;
            if (in.on_ground >= 0) in.on_ground = g.on_ground;
        }
        if (isfinite(in.pos[0] + in.pos[1] + in.pos[2])) memcpy(g.pos, in.pos, sizeof(g.pos));
        if (k == 0) gm_aim_vehicle(&p, &gp, &in, traffic, &s);
        by = gm_vehicle(traffic, s.aim_vehicle);
        if (by) gm_on_vehicle(by, s.aim_local, after, s.aim_spot);
        gm_ride(traffic, &g, &s, after, h_sec, lost);
        tow = gm_towing(traffic, &g, &s, to, &dist);
        by = tow >= 0 ? gm_vehicle(traffic, s.vehicle[tow]) : NULL;
        if (by) {
            mg_ray_hit_t hit;
            if (s.towed_by != by->id) {
                s.events |= GM_EVENT_TOW;
                s.tow_length = dist;
            }
            s.towed_by = by->id;
            s.blocked = dist > 1.5f && gm_ray(&in, (const float[3]){in.pos[0], in.pos[1], in.pos[2] + MG_BODY_HEIGHT}, to[0] / dist, to[1] / dist, to[2] / dist, dist, &hit) && hit.distance_m < dist - 1.0f ? s.blocked + h_sec : 0.0f;
            if (s.blocked > GM_TOW_BLOCKED || dist > 1.2f * gp.cable_reach) {
                const mg_release_t why = s.blocked > GM_TOW_BLOCKED ? MG_RELEASE_BLOCKED : MG_RELEASE_GONE;
                for (i = 0; i < 2; ++i) if (s.vehicle[i]) lost[i] |= gm_drop(&g, &s, i, why);
                by = NULL;
            } else if (in.jump_pressed && (g.on_ground || in.on_ground > 0 || g.ground_gap < 1.5f)) { /* Off it. The jump itself is the usual one */
                for (i = 0; i < 2; ++i) if (s.vehicle[i]) lost[i] |= gm_drop(&g, &s, i, MG_RELEASE_PASSED);
                s.events |= GM_EVENT_TOW_OUT;
                by = NULL;
            }
        }
        if (!by) {
            if (s.towed_by) s.skid_time = 0.0f; /* However it ended: a moment to jump with the whole speed */
            s.towed_by = 0;
        }
        had = isfinite(in.vel[0]) && isfinite(in.vel[1]) ? gm_flat(in.vel) : gm_flat(g.vel);
        hooked   = g.hook[0].phase != MG_HOOK_READY || g.hook[1].phase != MG_HOOK_READY;
        attached = g.hook[0].phase == MG_HOOK_ATTACHED || g.hook[1].phase == MG_HOOK_ATTACHED;
        stands   = in.on_ground >= 0 ? in.on_ground && g.ground_lock <= 0.0f : g.on_ground;
        /* Automatic hooks have brakes of their own: stick released or pulled back */
        brakes   = in.auto_hooks && (hypotf(in.wish_forward, in.wish_right) < 0.25f || in.wish_forward < -0.3f);
        skids    = p.rush_on && !attached && !brakes && had > fast;

        gm_hold_taps(&p, &gp, &g, &s, &in);

        kicks = p.kick_on && gp.wall_kick > 0.0f;
        if (kicks) {
            now.wall_kick = 0.0f; /* One of the two is enough */
            if (in.jump_pressed && !stands && gm_kick_press(&in, &s, hooked)) in.jump_pressed = 0;
        } else {
            s.kick_ready = 0;
        }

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

        held = 0;
        for (i = 0; i < 2; ++i) if (g.hook[i].phase == MG_HOOK_ATTACHED) held |= 1 << i;
        let_go = held;

        if (by) { /* The tow decides the speed; the gear moves the body by it, stops it at walls and lets it fall */
            float speed;
            gm_tow(&p, &in, by->vel, to, dist, &s, in.vel, h_sec);
            speed = gm_flat(in.vel);
            now.run_speed = 3.0f; /* The least there is: the gear slides, and does not brake */
            now.slide_friction = 0.0f;
            now.auto_reel = 0;
            in.wish_forward = speed > 0.01f ? (-sinf(in.cam_yaw_rad) * in.vel[0] + cosf(in.cam_yaw_rad) * in.vel[1]) / fmaxf(speed, 3.0f) : 0.0f;
            in.wish_right = speed > 0.01f ? (cosf(in.cam_yaw_rad) * in.vel[0] + sinf(in.cam_yaw_rad) * in.vel[1]) / fmaxf(speed, 3.0f) : 0.0f;
            in.reel_held = in.gas_held = in.gas_pressed = in.crouch_held = in.auto_release = in.jump_pressed = 0;
            for (i = 0; i < 2; ++i) if (s.vehicle[i]) g.hook[i].length = fmaxf(g.hook[i].length, dist + 3.0f);
        }

        for (i = 0; i < 2; ++i) { /* The gear pulls past a machine; the hook itself is on it */
            const gm_vehicle_t* v = p.seek_on ? gm_vehicle(traffic, s.vehicle[i]) : NULL;
            past[i] = v && v->round > 0.0f && g.hook[i].phase != MG_HOOK_READY;
            if (!past[i]) continue;
            memcpy(spot[i], g.hook[i].anchor, sizeof(spot[i]));
            gm_seek_past(&gp, v, s.local[i], g.pos, after, g.hook[i].anchor);
            memset(g.hook[i].normal, 0, sizeof(g.hook[i].normal)); /* Its own way of pulling past a wall would come on top */
        }

        mg_step(&now, &in, &g, &g);

        for (i = 0; i < 2; ++i) { /* Vehicles: fire at them, hold on to them, leave them */
            mg_hook_t* h = &g.hook[i];
            h->events |= lost[i];
            if (s.vehicle[i] && h->phase == MG_HOOK_READY) let_go &= ~(1 << i);
            if (s.aim_vehicle && !s.vehicle[i] && ((h->events & MG_HOOK_FIRED) || (h->phase == MG_HOOK_READY && h->wants && h->missed))) gm_fire_at_vehicle(&g, &s, i);
        }
        if (by) {
            const mg_hook_t* other = &g.hook[!tow];
            if (g.on_ground) {
                g.phase = MG_SLIDE;
                if (gm_flat(g.vel) > gm_flat(in.vel) - 0.4f) memcpy(g.vel, in.vel, 2 * sizeof(float)); /* Small losses are the gear's. A wall takes more */
            }
            g.hook[tow].length = dist; /* For whoever draws it */
            g.hook[tow].taut = dist > s.tow_length - 0.3f;
            g.hook[tow].tension = g.hook[tow].taut ? 0.4f * gp.reel_power : 0.0f;
            if ((other->events & MG_HOOK_CAUGHT) && s.vehicle[!tow] != by->id) { /* Out of it by the other hook, or over to another vehicle */
                g.hook[tow].events |= gm_drop(&g, &s, tow, MG_RELEASE_PASSED);
                if (!s.vehicle[!tow]) {
                    gm_lift_off(&g, GM_HOOK_HOP);
                    s.events |= GM_EVENT_TOW_OUT;
                }
            } else if ((g.events & MG_EVENT_WALL_HIT) && g.wall_speed > GM_TOW_CRASH) {
                for (i = 0; i < 2; ++i) if (s.vehicle[i]) g.hook[i].events |= gm_drop(&g, &s, i, MG_RELEASE_BLOCKED);
            }
        } else {
            gm_hang(traffic, &g, &s, h_sec);
        }
        for (i = 0; i < 2; ++i) {
            if (!past[i] || !s.vehicle[i] || g.hook[i].phase == MG_HOOK_READY || (g.hook[i].events & MG_HOOK_FIRED)) continue;
            memcpy(g.hook[i].anchor, spot[i], sizeof(spot[i]));
            if (g.hook[i].phase == MG_HOOK_ATTACHED) memcpy(g.hook[i].tip, spot[i], sizeof(spot[i]));
        }

        for (i = 0; i < 2; ++i) { /* Hooks that held and were let go by the player, not just tapped */
            const mg_hook_t* h = &g.hook[i];
            if (!(h->events & MG_HOOK_RELEASED) || h->release != MG_RELEASE_BUTTON || in.auto_hooks || gm_tapped(&p, &gp, &s, i)) let_go &= ~(1 << i);
        }

        if (kicks) {
            gm_look_wall(&p, &in, &g, &s, h_sec);
            if (gm_wall_kick(&p, &gp, &in, jump_held, &g, &s, h_sec)) let_go = 0; /* Jump comes before the way over the top */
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
        for (i = 0; i < 2; ++i) if (g.hook[i].phase == MG_HOOK_READY) s.vehicle[i] = 0;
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
