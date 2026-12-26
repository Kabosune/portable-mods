// SPDX-License-Identifier: MIT
/*
 * maneuver_gear.c - Two hooks on cables, a winch and gas.
 *
 * Reasoning behind the shape of this file and the numbers in it: ../DESIGN.md
 */

#include "maneuver_gear.h"

#include <ctype.h>
#include <math.h>
#include <string.h>

#define MG_PI          3.14159265358979323846f
#define MG_DEG         (MG_PI / 180.0f)
#define MG_SUB_DT      (1.0f / 240.0f)
#define MG_COORD_LIMIT 1.0e6f
#define MG_FAR         1000.0f
#define MG_FLOOR_NZ    0.65f   /* Surfaces steeper than this are walls */
#define MG_HEAD_ROOM   0.8f    /* Body point to top of head (m) */

#define MG_MIN_CABLE   3.0f
#define MG_MIN_ANCHOR  6.0f    /* Nothing closer is worth hooking (m) */
#define MG_SLOP        0.01f
#define MG_AIM_PERIOD  (1.0f / 15.0f)
#define MG_CHECK_TIME  (1.0f / 60.0f)
#define MG_GRACE       0.35f   /* Blocked cables are forgiven this long (s) */
#define MG_CONTROL_SHARE 0.25f /* cable_control_extra: times this, the share of what the cable takes from the stick that comes back */
#define MG_ACROSS     0.65f /* ... and cosines of the angle to the hook between which the extra control fades out */
#define MG_ACROSS_END 0.15f
#define MG_LEAN 0.75f /* How much of its pull a cable gives up while the stick asks for the other one */
#define MG_TWO_SPEED 0.975f /* Of the reel speed, on two cables: places far apart waste less of the pull, which must not make two hooks faster */
#define MG_LEDGE 1.9f /* m above the feet: as high as a ledge may be to hop onto it */
enum { MG_SLIP_NONE = 0, MG_SLIP_UP, MG_SLIP_OUT, MG_SLIP_OVER }; /* Up a wall, out from under a roof, up past its edge */
#define MG_PRESSED     0.15f   /* Held against a wall by a cable through it for this long, the winch pulls along the wall (s) */
#define MG_AROUND      6.28f   /* Once all the way round a hook is having passed it (rad) */
#define MG_ROUND       2.6f    /* Without auto_release: how fast a cable reeled past its hook swings you round it (rad/s). Beyond that it slips */
#define MG_ROUND_HOLD  3.0f    /* ... but it always holds this many times your weight */
#define MG_ROUND_CALM  1.6f    /* ... and after a while, close to the hook or between two, it takes your speed out (1/s): holding on ends in hanging there */
#define MG_STRETCH     0.12f   /* cable_bounce at 1: this share of a long cable is what your weight stretches it by, a little more of a short one */
#define MG_BOB         0.20f   /* ... and how quickly the bouncing dies down: share of critical damping at 1 */
#define MG_EARNED_DRAG 0.7f    /* earned_speed: share of air_resistance that slow flight feels as well */
#define MG_EARNED_RUB  0.15f   /* ... and the last bit that brings a swing to rest (m/s^2) */
#define MG_REHOOK      0.10f   /* Before a held button hooks again (s) */
#define MG_LATCH_WAIT  1.5f    /* A latched hook gives up after this long with nothing in range (s) */
#define MG_AUTO_HOP    0.45f   /* Automatic hooks wait this long after a jump off the cables (s) */
#define MG_BRAKE_TIME  0.15f /* fall_brake: s it takes */
#define MG_BRAKE_FALL  3.0f  /* m/s: a slower fall is left alone */
#define MG_BRAKE_REST  1.5f  /* s until it has its full strength again */
#define MG_BRAKE_NONE  0.3f  /* s of that without any */
#define MG_STEER_TURN  (50.0f * MG_DEG) /* hook_steer: the most one hook turns the flight, at full strength */
#define MG_STEER_EASE  18.0f   /* How quickly (1/s): in and out again within about 0.3 s */
#define MG_STEER_REST  (60.0f * MG_DEG) /* Allowance regained per second: two hooks at once or many in a row share it */
#define MG_TAP_TIME    0.28f   /* MG_HOOKS_EITHER: shorter presses latch (s) */
#define MG_PAY_OUT     16.0f   /* Crouch lets cable out (m/s) */
#define MG_TAKE_IN     14.0f   /* Shortens a swing that would touch the ground (m/s) */
#define MG_BURST_COST  0.35f   /* s of gas */
#define MG_BURST_WAIT  0.30f   /* The shortest wait between bursts (s). At this value a press during it still pushes */
#define MG_CATCH_GAS   0.25f   /* s of gas given back by every caught hook */
#define MG_COYOTE      0.12f
#define MG_JUMP_BUFFER 0.12f
#define MG_WALL_GRACE  0.18f

/* ---- Small helpers ----------------------------------------------------------------------- */

static float mg_clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static float mg_smooth(float a, float b, float x) {
    const float t = mg_clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static float mg_dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float mg_len(const float v[3]) { return sqrtf(mg_dot(v, v)); }
static void  mg_set(float v[3], float x, float y, float z) { v[0] = x; v[1] = y; v[2] = z; }
static void  mg_copy(float d[3], const float s[3]) { mg_set(d, s[0], s[1], s[2]); }
static void  mg_add(float v[3], const float d[3], float s) { v[0] += d[0] * s; v[1] += d[1] * s; v[2] += d[2] * s; }

static float mg_unit(float v[3]) {
    const float len = mg_len(v);
    if (len < 1e-6f) {
        mg_set(v, 0.0f, 0.0f, 0.0f);
        return 0.0f;
    }
    mg_set(v, v[0] / len, v[1] / len, v[2] / len);
    return len;
}

/* Unit vector from a to b; returns the distance. */
static float mg_toward(const float a[3], const float b[3], float out[3]) {
    mg_set(out, b[0] - a[0], b[1] - a[1], b[2] - a[2]);
    return mg_unit(out);
}

static int mg_usable(const float v[3]) {
    int i;
    for (i = 0; i < 3; ++i) {
        if (!isfinite(v[i]) || fabsf(v[i]) > MG_COORD_LIMIT) return 0;
    }
    return 1;
}

static void mg_look(float yaw, float pitch, float out[3]) {
    mg_set(out, -sinf(yaw) * cosf(pitch), cosf(yaw) * cosf(pitch), sinf(pitch));
}

/* Turn v toward unit vector `to` by at most `angle`, length unchanged. */
static void mg_turn(float v[3], const float to[3], float angle) {
    float d[3], side[3], now;
    const float len = mg_len(v);
    if (len < 0.1f || angle <= 0.0f) return;
    mg_copy(d, v);
    mg_unit(d);
    now = acosf(mg_clamp(mg_dot(d, to), -1.0f, 1.0f));
    if (now < 1e-4f) return;
    angle = fminf(angle, now);
    mg_copy(side, to);
    mg_add(side, d, -mg_dot(d, to));
    if (mg_unit(side) <= 0.0f) return; /* Straight behind: no way round is better */
    mg_set(v, 0.0f, 0.0f, 0.0f);
    mg_add(v, d, len * cosf(angle));
    mg_add(v, side, len * sinf(angle));
}

/* How far the view is from the usual one, a little below level: 0 for small looks, then smoothly 1 = far up, -1 = far down */
static float mg_look_share(const mg_input_t* in, float full_deg) {
    const float pitch = in->cam_pitch_rad / MG_DEG + 3.0f;
    return (pitch > 0.0f ? 1.0f : -1.0f) * mg_smooth(8.0f, full_deg, fabsf(pitch));
}

static void mg_wish(const mg_input_t* in, float out[3], float* amount) {
    const float c = cosf(in->cam_yaw_rad), n = sinf(in->cam_yaw_rad);
    mg_set(out, c * in->wish_right - n * in->wish_forward, n * in->wish_right + c * in->wish_forward, 0.0f);
    *amount = fminf(1.0f, mg_unit(out));
}

/* ---- Settings ---------------------------------------------------------------------------- */

#define MG_F(field, label, unit, group, lo, hi, help) \
    { #field, label, unit, help, MG_SETTING_FLOAT, group, offsetof(mg_params_t, field), lo, hi, NULL }
#define MG_T(field, label, group, help) \
    { #field, label, "", help, MG_SETTING_TOGGLE, group, offsetof(mg_params_t, field), 0.0f, 1.0f, NULL }

static const mg_setting_t k_settings[] = {
    MG_F(top_speed, "Top speed", "m/s", MG_GROUP_MAIN, 15.0f, 120.0f, "Speed that gas can reach. Dives and good reeling may pass it and ease back."),
    MG_F(reel_power, "Reel power", "m/s2", MG_GROUP_MAIN, 0.0f, 120.0f, "How hard the winch pulls you toward your hooks."),
    MG_F(reel_speed, "Reel speed", "m/s", MG_GROUP_MAIN, 5.0f, 110.0f, "Speed the winch can pull you to. Faster than that it only holds on."),
    MG_F(gas_power, "Gas power", "m/s2", MG_GROUP_MAIN, 0.0f, 120.0f, "Push while you hold gas, toward your move direction or where you look."),
    MG_F(gas_burst, "Gas burst", "m/s", MG_GROUP_MAIN, 0.0f, 30.0f, "Speed added at once each time you press gas."),
    MG_F(gas_tank, "Gas tank", "s", MG_GROUP_MAIN, 0.5f, 20.0f, "How long a full tank lasts."),
    MG_F(gas_refill, "Gas refill", "x", MG_GROUP_MAIN, 0.0f, 5.0f, "Seconds of gas regained per second in the air. Four times that on the ground."),
    MG_T(gas_unlimited, "Unlimited gas", MG_GROUP_MAIN, "The tank never empties."),
    MG_F(gravity, "Gravity", "m/s2", MG_GROUP_MAIN, 4.0f, 40.0f, "Higher feels heavier, lower gives more hang time."),
    MG_F(cable_reach, "Cable reach", "m", MG_GROUP_MAIN, 20.0f, 160.0f, "Farthest surface a hook can catch."),
    MG_F(aim_assist, "Aim assist", "", MG_GROUP_MAIN, 0.0f, 1.0f, "0 hooks exactly where you point. Higher searches more of each side for a good spot."),
    {"hook_mode", "Hook buttons", "", "Hold: hooked while pressed. Press: again to let go. Tap or hold: a tap stays hooked, a longer press lets go with the button.",
     MG_SETTING_CHOICE, MG_GROUP_MAIN, offsetof(mg_params_t, hook_mode), 0.0f, 2.0f, "Hold|Press|Tap or hold"},
    MG_T(auto_reel, "Reel by itself", MG_GROUP_MAIN, "Cables reel in as soon as they catch, without the reel button."),

    MG_F(hook_speed, "Hook speed", "m/s", MG_GROUP_CABLE, 60.0f, 1000.0f, "How fast a hook flies out."),
    MG_F(catch_time, "Catch softness", "s", MG_GROUP_CABLE, 0.02f, 0.5f, "How gently a cable pulls tight."),
    MG_F(momentum_kept, "Momentum kept", "", MG_GROUP_CABLE, 0.0f, 1.0f, "Share of your speed that survives when a cable pulls tight."),
    MG_F(pass_width, "Passing distance", "m", MG_GROUP_CABLE, 0.0f, 12.0f, "Reeling flies past a hook this far from its wall. 0 pulls straight at it."),
    MG_F(search_width, "Search width", "deg", MG_GROUP_CABLE, 10.0f, 85.0f, "How far to its own side each hook looks at full aim assist."),
    MG_F(reel_bite, "Reel bite", "", MG_GROUP_CABLE, 0.0f, 2.0f, "Extra pull at the moment the reel takes the load. Gone after about half a second."),
    MG_F(reel_grip, "Pull to the hook", "", MG_GROUP_CABLE, 0.0f, 1.0f, "How much the reel pulls you round toward the hook when you are already fast."),
    MG_F(cable_steering, "Steering on a cable", "", MG_GROUP_CABLE, 0.0f, 1.0f, "Share of air steering and air push that is left while hooked. Air control while hooked multiplies the result, with any preset."),
    MG_F(long_pulls, "Long pulls", "", MG_GROUP_CABLE, 0.0f, 1.0f, "Hooks look further ahead. Automatic hooks stay with one until you get there, then let you fly."),
    MG_T(rehook, "Re-hook while held", MG_GROUP_CABLE, "Off: one press, one hook. On: a held button hooks the next spot after a cable ended by itself."),

    MG_F(air_steering, "Air steering", "deg/s", MG_GROUP_BODY, 0.0f, 240.0f, "How fast flight turns toward the direction you hold. Costs no speed. The two Air control sliders multiply it, with any preset."),
    MG_F(air_push, "Air push", "m/s2", MG_GROUP_BODY, 0.0f, 40.0f, "How hard holding a direction pushes you in the air. The two Air control sliders multiply it, but add no speed."),
    MG_F(air_resistance, "Air resistance", "/s", MG_GROUP_BODY, 0.0f, 0.6f, "Share of your speed lost every second at top speed."),
    MG_F(run_speed, "Run speed", "m/s", MG_GROUP_BODY, 3.0f, 20.0f, "Speed on foot."),
    MG_F(jump_speed, "Jump speed", "m/s", MG_GROUP_BODY, 3.0f, 20.0f, "Upward speed of a jump."),
    MG_F(wall_kick, "Wall kick", "m/s", MG_GROUP_BODY, 0.0f, 20.0f, "Push off a wall when you jump against it. 0 turns it off."),
    MG_F(wall_help, "Wall and ground help", "", MG_GROUP_BODY, 0.0f, 1.0f, "How much flight bends along walls and the ground instead of crashing."),
    MG_F(slide_friction, "Slide braking", "m/s2", MG_GROUP_BODY, 1.0f, 40.0f, "How quickly you slow down after a fast landing."),
    MG_F(camera_help, "Camera help", "", MG_GROUP_BODY, 0.0f, 1.0f, "How strongly the view drifts toward your travel direction."),
    MG_F(precision, "Precision", "", MG_GROUP_BODY, 0.0f, 1.0f, "For tight courses: hooks take near spots right where you aim, cables get shorter, and you stop quickly when you let go of the stick."),
    MG_F(hook_spread, "Hook spread", "deg", MG_GROUP_MAIN, 0.0f, 60.0f, "How far apart the two hooks look for their places. In tight spots they may come closer, but never share one. 0: each hook looks for itself."),
    MG_F(burst_wait, "Burst wait", "s", MG_GROUP_MAIN, 0.3f, 6.0f, "Time from one burst of gas to the next. A press before that does nothing, but a push you hold goes on. At 0.3 every press pushes."),
    MG_T(earned_speed, "Speed is earned", MG_GROUP_BODY, "Without gas or reel, speed and height together never rise in flight and slowly run down. The stick steers and brakes, but does not push."),
};

typedef struct mg_preset { const char* name; const char* help; mg_params_t p; } mg_preset_t;

#define MG_FLOW_VALUES \
    46.0f, 56.0f, 48.0f, 34.0f, 7.0f, 8.0f, 1.0f, 0, 20.0f, 95.0f, 0.75f, MG_HOOKS_HOLD, 0, \
    340.0f, 0.12f, 0.95f, 4.0f, 55.0f, 1.2f, 0.8f, 0.35f, 1.0f, 0, \
    65.0f, 9.0f, 0.10f, 9.0f, 9.0f, 10.0f, 0.85f, 7.0f, 0.3f, 0.0f, 26.0f, 0.3f, 0

static const mg_preset_t k_presets[MG_PRESET_COUNT] = {
    {"Flow", "Hooks bite and haul you to them, then you fly on your own speed. Bends around walls.", {MG_FLOW_VALUES}},
    {"Heavy", "Physical. Gas is short, gravity heavy, and swings and timing make the speed.",
     {44.0f, 34.0f, 31.0f, 22.0f, 5.0f, 4.5f, 0.5f, 0, 25.0f, 70.0f, 0.45f, MG_HOOKS_HOLD, 0,
      200.0f, 0.10f, 0.80f, 1.5f, 50.0f, 1.2f, 0.8f, 0.3f, 1.0f, 0,
      40.0f, 7.0f, 0.07f, 8.0f, 8.5f, 8.0f, 0.35f, 9.0f, 0.2f, 0.0f, 26.0f, 0.3f, 0}},
    {"Storm", "Long cables, a violent winch and plenty of gas.",
     {78.0f, 84.0f, 76.0f, 60.0f, 12.0f, 10.0f, 1.7f, 0, 20.0f, 120.0f, 0.85f, MG_HOOKS_HOLD, 0,
      600.0f, 0.10f, 0.97f, 5.5f, 55.0f, 1.2f, 0.8f, 0.35f, 1.0f, 0,
      95.0f, 14.0f, 0.09f, 11.0f, 11.0f, 14.0f, 0.95f, 6.0f, 0.3f, 0.0f, 26.0f, 0.3f, 0}},
    {"Custom", "Your own values.", {MG_FLOW_VALUES}},
    {"Glide", "Light and even, steered mostly by the stick, with many short hooks. The Flow of earlier versions.",
     {46.0f, 44.0f, 42.0f, 34.0f, 7.0f, 8.0f, 1.0f, 0, 17.0f, 80.0f, 0.75f, MG_HOOKS_HOLD, 0,
      340.0f, 0.14f, 0.95f, 5.0f, 60.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0,
      80.0f, 11.0f, 0.05f, 9.0f, 9.0f, 10.0f, 0.85f, 7.0f, 0.3f, 0.0f, 28.0f, 0.3f, 0}},
    {"Nimble", "For tight courses: short, exact hooks, quick tugs, strong brakes, and good legs.",
     {26.0f, 62.0f, 22.0f, 8.0f, 4.0f, 1.5f, 0.35f, 0, 22.0f, 34.0f, 0.25f, MG_HOOKS_HOLD, 0,
      400.0f, 0.06f, 0.90f, 1.2f, 35.0f, 1.0f, 0.8f, 0.7f, 0.0f, 0,
      170.0f, 26.0f, 0.15f, 10.0f, 10.0f, 10.0f, 0.25f, 22.0f, 0.1f, 1.0f, 18.0f, 0.3f, 0}},
    {"Pulse", "Flow, but gas is one strong burst every few seconds. Time it well and let the hooks make the speed.",
     {46.0f, 56.0f, 48.0f, 34.0f, 14.0f, 8.0f, 1.0f, 0, 20.0f, 95.0f, 0.75f, MG_HOOKS_HOLD, 0,
      340.0f, 0.12f, 0.95f, 4.0f, 55.0f, 1.2f, 0.8f, 0.35f, 1.0f, 0,
      65.0f, 9.0f, 0.10f, 9.0f, 9.0f, 10.0f, 0.85f, 7.0f, 0.3f, 0.0f, 26.0f, 3.0f, 0}},
    {"Pendulum", "Speed is earned. Without gas or reel every swing gets a little lower: drop to get fast, and let go in time.",
     {46.0f, 56.0f, 48.0f, 34.0f, 7.0f, 8.0f, 1.0f, 0, 20.0f, 95.0f, 0.75f, MG_HOOKS_HOLD, 0,
      340.0f, 0.12f, 0.95f, 4.0f, 55.0f, 1.2f, 0.8f, 0.35f, 1.0f, 0,
      65.0f, 9.0f, 0.03f, 9.0f, 9.0f, 10.0f, 0.85f, 7.0f, 0.3f, 0.0f, 26.0f, 0.3f, 1}},
};

const mg_setting_t* mg_settings(int* out_count) {
    if (out_count) *out_count = (int)(sizeof(k_settings) / sizeof(k_settings[0]));
    return k_settings;
}

float mg_setting_get(const mg_params_t* params, const mg_setting_t* s) {
    if (!params || !s) return 0.0f;
    if (s->kind == MG_SETTING_FLOAT) return *(const float*)((const char*)params + s->offset);
    return (float)*(const int*)((const char*)params + s->offset);
}

void mg_setting_set(mg_params_t* params, const mg_setting_t* s, float value) {
    if (!params || !s || !isfinite(value)) return;
    value = mg_clamp(value, s->min_value, s->max_value);
    if (s->kind == MG_SETTING_FLOAT) *(float*)((char*)params + s->offset) = value;
    else *(int*)((char*)params + s->offset) = (int)(value + 0.5f);
}

void mg_params_defaults(mg_preset_id_t preset, mg_params_t* out) {
    if (out) *out = k_presets[preset >= 0 && preset < MG_PRESET_COUNT ? preset : MG_PRESET_FLOW].p;
}

void mg_params_sanitize(mg_params_t* params) {
    int i, n;
    const mg_setting_t* all = mg_settings(&n);
    if (!params) return;
    for (i = 0; i < n; ++i) {
        const float v = mg_setting_get(params, &all[i]);
        mg_setting_set(params, &all[i], isfinite(v) ? v : mg_setting_get(&k_presets[0].p, &all[i]));
    }
}

const char* mg_preset_name(mg_preset_id_t p) { return p >= 0 && p < MG_PRESET_COUNT ? k_presets[p].name : "?"; }
const char* mg_preset_help(mg_preset_id_t p) { return p >= 0 && p < MG_PRESET_COUNT ? k_presets[p].help : ""; }

int mg_preset_from_name(const char* name, mg_preset_id_t* out) {
    int i, k;
    if (!name || !out) return 0;
    for (i = 0; i < MG_PRESET_COUNT; ++i) {
        const char* n = k_presets[i].name;
        for (k = 0; n[k] && tolower((unsigned char)name[k]) == tolower((unsigned char)n[k]); ++k) {}
        if (!n[k] && !name[k]) {
            *out = (mg_preset_id_t)i;
            return 1;
        }
    }
    return 0;
}

float mg_burst_ready(const mg_params_t* p, const mg_state_t* s) {
    if (!p || !s || s->gas < MG_BURST_COST) return 0.0f;
    return 1.0f - mg_clamp(s->gas_wait / fmaxf(p->burst_wait, 0.01f), 0.0f, 1.0f);
}

const char* mg_phase_name(mg_phase_t phase) {
    static const char* const names[] = {"On foot", "Sliding", "Flying", "Hooked"};
    return phase >= MG_GROUND && phase <= MG_CABLE ? names[phase] : "?";
}

const char* mg_release_name(mg_release_t r) {
    static const char* const names[] = {"", "Let go", "Past the hook", "Cable blocked", "Hook lost", "Stopped"};
    return r >= MG_RELEASE_NONE && r <= MG_RELEASE_ABORT ? names[r] : "?";
}

/* ---- World ------------------------------------------------------------------------------- */

static int mg_ray(const mg_input_t* in, const float from[3], const float dir[3], float dist, mg_ray_hit_t* hit) {
    memset(hit, 0, sizeof(*hit));
    if (!in->raycast || !(dist > 0.0f) || !in->raycast(from, dir, dist, hit, in->raycast_ctx)) return 0;
    if (!mg_usable(hit->point) || !mg_usable(hit->normal) || !isfinite(hit->distance_m)) return 0;
    if (mg_unit(hit->normal) < 0.1f) mg_set(hit->normal, -dir[0], -dir[1], -dir[2]);
    if (mg_dot(hit->normal, dir) > 0.0f) mg_set(hit->normal, -hit->normal[0], -hit->normal[1], -hit->normal[2]);
    return 1;
}

static void mg_body(const mg_state_t* s, float out[3]) { mg_set(out, s->pos[0], s->pos[1], s->pos[2] + MG_BODY_HEIGHT); }

/* Rate a surface for one hook, or return 0 for "never". off_yaw and off_pitch are degrees from the look
   direction, off_yaw positive toward the hook's own side. target: off_yaw it should have, or < 0 for the usual one. */
static int mg_rate(const mg_params_t* p, const mg_state_t* s, const float body[3], const mg_ray_hit_t* hit,
                   float off_yaw, float off_pitch, float width, float target, float* out) {
    const float dist = hit->distance_m;
    const float rise = hit->point[2] - body[2];
    const float near_ = mg_clamp(20.0f + 0.7f * s->speed, 22.0f, 0.7f * p->cable_reach); /* Room to fly toward */
    const float want = near_ + (0.78f * p->cable_reach - near_) * p->long_pulls;
    const float ideal = target >= 0.0f ? target : (0.3f - 0.14f * p->long_pulls) * width; /* A long pull goes ahead, not to the side */
    float score = 0.0f, k;
    if (dist < MG_MIN_ANCHOR - (s->auto_flying ? 1.5f : 3.5f) * p->precision) return 0;
    if (p->aim_assist > 0.05f && hit->normal[2] > MG_FLOOR_NZ && rise < 2.0f) return 0; /* The floor is no help */
    k = (off_yaw - ideal) / width;
    score -= (1.1f + 2.0f * p->long_pulls) * k * k;
    k = (off_pitch - 12.0f * p->aim_assist) / 32.0f;
    score -= 0.8f * k * k;
    score += 1.0f * mg_smooth(-4.0f, 14.0f, rise);
    k = dist < want ? (want - dist) / want : 0.7f * (dist - want) / fmaxf(1.0f, p->cable_reach - want);
    score -= 1.3f * k * k;
    if (p->long_pulls > 0.0f && fabsf(hit->normal[2]) < MG_FLOOR_NZ) { /* Rather a wall to fly past than one to fly into */
        const float into = -((hit->point[0] - body[0]) * hit->normal[0] + (hit->point[1] - body[1]) * hit->normal[1]) / dist;
        score -= 0.6f * p->long_pulls * mg_smooth(0.35f, 0.95f, into) * (1.0f - mg_smooth(10.0f, 30.0f, rise));
    }
    if (p->precision > 0.0f) { /* The spot aimed at, and of two alike the nearer one */
        float exact;
        k = (off_yaw - fmaxf(target, 0.0f)) / width;
        exact = -2.5f * k * k;
        k = off_pitch / 15.0f;
        exact -= 1.2f * k * k + 1.0f * dist / p->cable_reach;
        score += (exact - score) * p->precision;
    }
    *out = score;
    return 1;
}

/* Close to a wall every ray of the fan ends right in front of the face. Look up the wall instead. */
static int mg_search_up(const mg_params_t* p, const mg_input_t* in, const float body[3], float way, float half, float point[3], float normal[3]) {
    static const float heights[4] = {26.0f, 18.0f, 12.0f, 7.0f};
    float ahead[3], side[3], back[3];
    mg_ray_hit_t wall, hit;
    int i;
    mg_look(in->cam_yaw_rad, 0.0f, ahead);
    mg_set(side, -ahead[1] * way, ahead[0] * way, 0.0f);
    if (p->aim_assist < 0.2f || !mg_ray(in, body, ahead, 12.0f, &wall) || fabsf(wall.normal[2]) > 0.5f) return 0;
    mg_set(back, -wall.normal[0], -wall.normal[1], 0.0f);
    if (mg_unit(back) < 0.1f) return 0;
    for (i = 0; i < 4; ++i) {
        float from[3], see[3], dir[3], d;
        if (heights[i] > (0.9f - 0.45f * p->precision) * p->cable_reach) continue;
        mg_copy(from, wall.point);
        mg_add(from, back, -1.0f);
        mg_add(from, side, fmaxf(3.0f, heights[i] * half));
        from[2] += heights[i];
        if (!mg_ray(in, from, back, 2.5f, &hit) || fabsf(hit.normal[2]) > 0.5f) continue;
        mg_copy(see, hit.point);
        mg_add(see, back, -0.3f);
        d = mg_toward(body, see, dir);
        {
            mg_ray_hit_t block;
            if (mg_ray(in, body, dir, d, &block)) continue;
        }
        mg_copy(point, hit.point);
        mg_copy(normal, hit.normal);
        return 1;
    }
    return 0;
}

/* The best surface on one side: a fan of rays, the spot under the crosshair, and the last answer again. */
static int mg_search(const mg_params_t* p, const mg_input_t* in, const mg_state_t* s, int side, float point[3], float normal[3]) {
    enum { YAWS = 8, PITCHES = 7 };
    const mg_hook_t* h = &s->hook[side];
    const float way = side ? -1.0f : 1.0f; /* Positive yaw is left */
    const float width = 4.0f + (p->search_width - 4.0f) * p->aim_assist;
    const float down = 14.0f * p->aim_assist, up = 3.0f + 52.0f * p->aim_assist;
    float body[3], best = -1e9f, score;
    int i, k, found = 0;
    mg_ray_hit_t hit;
    mg_body(s, body);
    for (i = 0; i < YAWS; ++i) {
        const float a = (float)i / (float)(YAWS - 1);
        const float off_yaw = width * a * (0.35f + 0.65f * a);
        for (k = 0; k < PITCHES; ++k) {
            const float off_pitch = -down + (up + down) * (float)k / (float)(PITCHES - 1);
            float dir[3];
            mg_look(in->cam_yaw_rad + way * off_yaw * MG_DEG, mg_clamp(in->cam_pitch_rad + off_pitch * MG_DEG, -1.5f, 1.5f), dir);
            if (!mg_ray(in, body, dir, p->cable_reach, &hit) || !mg_rate(p, s, body, &hit, off_yaw, off_pitch, width, -1.0f, &score)) continue;
            if (score > best) {
                best = score;
                found = 1;
                mg_copy(point, hit.point);
                mg_copy(normal, hit.normal);
            }
        }
    }
    if (p->hook_spread > 0.0f ? h->solo_valid : h->aim_valid) { /* Stay on the spot already shown unless something is clearly better */
        float dir[3];
        const float d = mg_toward(body, p->hook_spread > 0.0f ? h->solo_point : h->aim_point, dir);
        const float yaw = atan2f(-dir[0], dir[1]) - in->cam_yaw_rad;
        const float off_yaw = way * atan2f(sinf(yaw), cosf(yaw)) / MG_DEG;
        const float off_pitch = (asinf(mg_clamp(dir[2], -1.0f, 1.0f)) - in->cam_pitch_rad) / MG_DEG;
        if (off_yaw > -3.0f && off_yaw < width + 3.0f && off_pitch > -down - 3.0f && off_pitch < up + 3.0f && d < p->cable_reach &&
            mg_ray(in, body, dir, d + 1.0f, &hit) && fabsf(hit.distance_m - d) < 0.5f &&
            mg_rate(p, s, body, &hit, off_yaw, off_pitch, width, -1.0f, &score) && score + 0.25f * p->aim_assist > best) {
            found = 1;
            mg_copy(point, hit.point);
            mg_copy(normal, hit.normal);
        }
    }
    return found || mg_search_up(p, in, body, way, 0.0f, point, normal);
}

/* ---- Two hooks, two places --------------------------------------------------------------- */

/* With hook_spread the two sides are looked at together: every spot the fan of a side finds is kept, and the best two that
   are far enough apart win. Once one hook is out, the other looks for a place away from it. */

enum { MG_SPOT_YAWS = 9, MG_SPOT_PITCHES = 7, MG_SPOTS = 2 * MG_SPOT_YAWS * MG_SPOT_PITCHES + 2 };
typedef struct mg_spot { float score, dir[3], point[3], normal[3]; int kept; } mg_spot_t;

#define MG_SPREAD_LEAST 0.6f  /* of hook_spread: when room is short */
#define MG_SPREAD_KEEP  0.85f /* of that, for places already shown: no flicker at the limit */
#define MG_SPREAD_M     1.5f  /* m apart at the very least */

/* Angle between two directions as it counts for the spread, in deg: one above the other counts half. *order > 0: a is left of b */
static float mg_apart(const float a[3], const float b[3], float* order) {
    float mid[3] = {a[0] + b[0], a[1] + b[1], 0.0f}, d[3], left, rest;
    if (mg_unit(mid) < 0.05f) mg_set(mid, a[1], -a[0], 0.0f);
    mg_unit(mid);
    mg_set(d, a[0] - b[0], a[1] - b[1], a[2] - b[2]);
    left = -mid[1] * d[0] + mid[0] * d[1];
    rest = sqrtf(fmaxf(mg_dot(d, d) - left * left, 0.0f));
    *order = left;
    return 2.0f * asinf(fminf(1.0f, 0.5f * hypotf(left, 0.5f * rest))) / MG_DEG;
}

static int mg_far_apart(const mg_spot_t* a, const float dir[3], const float point[3], float least, float* order) {
    const float dx = a->point[0] - point[0], dy = a->point[1] - point[1], dz = a->point[2] - point[2];
    return mg_apart(a->dir, dir, order) >= least && dx * dx + dy * dy + dz * dz >= MG_SPREAD_M * MG_SPREAD_M;
}

static float mg_search_wide(const mg_params_t* p, float target) {
    return mg_clamp(fmaxf(4.0f + (p->search_width - 4.0f) * p->aim_assist, 1.5f * target), 4.0f, 85.0f);
}

/* One hook pressed alone goes where the crosshair is, not to its side of it */
static int mg_exact(const mg_params_t* p) { return p->precision > 0.5f || p->aim_assist < 0.3f; }

/* off_yaw one hook of a pair should have */
static float mg_pair_yaw(const mg_params_t* p) {
    const float usual = (0.3f - 0.14f * p->long_pulls) * mg_search_wide(p, 0.0f);
    return fmaxf(mg_exact(p) ? 0.0f : usual, 0.55f * p->hook_spread);
}

/* Everything one side could hook. around: look to the other side of the view as well */
static int mg_spots(const mg_params_t* p, const mg_input_t* in, const mg_state_t* s, int side, float target, int around, mg_spot_t* out) {
    const mg_hook_t* h = &s->hook[side];
    const float way = side ? -1.0f : 1.0f;
    const float width = mg_search_wide(p, target);
    const float down = 14.0f * p->aim_assist, up = 3.0f + 52.0f * p->aim_assist;
    float body[3], point[3], normal[3];
    int i, k, n = 0;
    mg_ray_hit_t hit;
    mg_body(s, body);
    for (i = around ? 1 - MG_SPOT_YAWS : 0; i < MG_SPOT_YAWS; ++i) {
        const float a = (float)(i < 0 ? -i : i) / (float)(MG_SPOT_YAWS - 2);
        const float off_yaw = i == MG_SPOT_YAWS - 1 ? target : (i < 0 ? -1.0f : 1.0f) * width * a * (0.35f + 0.65f * a);
        if (i == 1 - MG_SPOT_YAWS) continue;
        for (k = 0; k < MG_SPOT_PITCHES; ++k) {
            const float off_pitch = -down + (up + down) * (float)k / (float)(MG_SPOT_PITCHES - 1);
            mg_spot_t* o = &out[n];
            mg_look(in->cam_yaw_rad + way * off_yaw * MG_DEG, mg_clamp(in->cam_pitch_rad + off_pitch * MG_DEG, -1.5f, 1.5f), o->dir);
            if (!mg_ray(in, body, o->dir, p->cable_reach, &hit) || !mg_rate(p, s, body, &hit, off_yaw, off_pitch, width, target, &o->score)) continue;
            mg_copy(o->point, hit.point);
            mg_copy(o->normal, hit.normal);
            o->kept = 0;
            ++n;
        }
    }
    if (h->aim_valid) {
        mg_spot_t* o = &out[n];
        const float d = mg_toward(body, h->aim_point, o->dir);
        const float yaw = atan2f(-o->dir[0], o->dir[1]) - in->cam_yaw_rad;
        const float off_yaw = way * atan2f(sinf(yaw), cosf(yaw)) / MG_DEG;
        const float off_pitch = (asinf(mg_clamp(o->dir[2], -1.0f, 1.0f)) - in->cam_pitch_rad) / MG_DEG;
        if (off_yaw > (around ? -width : 0.0f) - 3.0f && off_yaw < width + 3.0f && off_pitch > -down - 3.0f && off_pitch < up + 3.0f && d < p->cable_reach &&
            mg_ray(in, body, o->dir, d + 1.0f, &hit) && fabsf(hit.distance_m - d) < 0.5f && mg_rate(p, s, body, &hit, off_yaw, off_pitch, width, target, &o->score)) {
            mg_copy(o->point, hit.point);
            mg_copy(o->normal, hit.normal);
            o->score += 0.25f * fmaxf(p->aim_assist, 0.6f);
            o->kept = 1;
            ++n;
        }
    }
    if (!n && mg_search_up(p, in, body, way, tanf(target * MG_DEG), point, normal)) {
        mg_copy(out[0].point, point);
        mg_copy(out[0].normal, normal);
        mg_toward(body, point, out[0].dir);
        out[0].score = -5.0f;
        out[0].kept = 0;
        n = 1;
    }
    if (in->auto_hooks) { /* Not back to where one of them has just been */
        for (k = 0; k < 2; ++k) {
            float dir[3], order;
            if (s->hook[k].phase != MG_HOOK_READY || s->hook[k].time > 1.5f || s->hook[k].release == MG_RELEASE_NONE) continue;
            mg_toward(body, s->hook[k].anchor, dir);
            for (i = 0; i < n; ++i) if (!mg_far_apart(&out[i], dir, s->hook[k].anchor, p->hook_spread, &order)) out[i].score -= 0.8f;
        }
    }
    return n;
}

static const mg_spot_t* mg_best_spot(const mg_spot_t* spots, int n) {
    const mg_spot_t* best = NULL;
    int i;
    for (i = 0; i < n; ++i) if (!best || spots[i].score > best->score) best = &spots[i];
    return best;
}

static void mg_show_spot(mg_hook_t* h, const mg_spot_t* spot) {
    h->aim_valid = spot != NULL;
    h->aim_shared = 0;
    if (!spot) return;
    mg_copy(h->aim_point, spot->point);
    mg_copy(h->aim_normal, spot->normal);
}

/* Both are ready: a place for each, the left one on the left. When there is only one place, both get it and one says so. */
static void mg_aim_pair(const mg_params_t* p, const mg_input_t* in, mg_state_t* s) {
    mg_spot_t spots[2][MG_SPOTS];
    const mg_spot_t* best[2] = {NULL, NULL};
    const float target = mg_pair_yaw(p);
    float score = -1e9f, order;
    int n[2], i, k, pass;
    for (i = 0; i < 2; ++i) n[i] = mg_spots(p, in, s, i, target, 0, spots[i]);
    for (pass = 0; pass < 2 && !best[0]; ++pass) {
        const float least = p->hook_spread * (pass ? MG_SPREAD_LEAST : 1.0f);
        for (i = 0; i < n[0]; ++i) for (k = 0; k < n[1]; ++k) {
            const mg_spot_t *a = &spots[0][i], *b = &spots[1][k];
            if (a->score + b->score <= score || !mg_far_apart(a, b->dir, b->point, a->kept && b->kept ? MG_SPREAD_KEEP * least : least, &order) || order <= 0.0f) continue;
            score = a->score + b->score;
            best[0] = a;
            best[1] = b;
        }
    }
    if (best[0]) {
        for (i = 0; i < 2; ++i) mg_show_spot(&s->hook[i], best[i]);
        return;
    }
    for (i = 0; i < 2; ++i) best[i] = mg_best_spot(spots[i], n[i]);
    for (i = 0; i < 2; ++i) mg_show_spot(&s->hook[i], best[i]);
    if (best[0] && best[1]) s->hook[best[0]->score < best[1]->score ? 0 : 1].aim_shared = 1;
}

/* The other hook is out: a place away from it, on this hook's own side if there is one */
static void mg_aim_beside(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, int side) {
    const mg_hook_t* other = &s->hook[!side];
    const float way = side ? -1.0f : 1.0f;
    const mg_spot_t* best = NULL;
    mg_spot_t spots[MG_SPOTS];
    float body[3], dir[3], yaw, there, target = mg_exact(p) ? 0.0f : mg_pair_yaw(p);
    int pass;
    mg_body(s, body);
    mg_toward(body, other->anchor, dir);
    yaw = atan2f(-dir[0], dir[1]) - in->cam_yaw_rad;
    there = way * atan2f(sinf(yaw), cosf(yaw)) / MG_DEG; /* The other anchor, positive toward this side */
    if (there < 40.0f) target = fmaxf(target, there + 1.1f * p->hook_spread);
    for (pass = 0; pass < 2 && !best; ++pass) {
        const float least = p->hook_spread * (pass ? MG_SPREAD_LEAST : 1.0f);
        const int n = mg_spots(p, in, s, side, target, pass, spots);
        int i;
        for (i = 0; i < n; ++i) {
            float order;
            if (!mg_far_apart(&spots[i], dir, other->anchor, spots[i].kept ? MG_SPREAD_KEEP * least : least, &order)) continue;
            if (way * order < 0.0f && (there < 40.0f || in->auto_hooks)) { /* The cables would cross */
                if (!pass || in->auto_hooks) continue;
                spots[i].score -= 2.0f;
            }
            if (!best || spots[i].score > best->score) best = &spots[i];
        }
    }
    mg_show_spot(&s->hook[side], best);
}

/* Where each ready hook would go. */
static void mg_aim_spread(const mg_params_t* p, const mg_input_t* in, mg_state_t* s) {
    const int ready[2] = {s->hook[0].phase == MG_HOOK_READY, s->hook[1].phase == MG_HOOK_READY};
    int i;
    if (ready[0] && ready[1]) {
        mg_aim_pair(p, in, s);
    } else {
        for (i = 0; i < 2; ++i) if (ready[i]) mg_aim_beside(p, in, s, i);
    }
}

/* ---- Hooks ------------------------------------------------------------------------------- */

static void mg_let_go(mg_hook_t* h, mg_release_t why, float wait) {
    if (h->phase == MG_HOOK_READY) return;
    h->phase = MG_HOOK_READY;
    h->events |= MG_HOOK_RELEASED;
    h->release = why;
    h->time = 0.0f;
    h->wait = wait;
    h->taut = h->reeling = h->through = 0;
    h->rate = h->load = h->around = h->slips = 0.0f;
    h->search = 0.0f;
    h->aim_valid = h->solo_valid = 0;
}

/* A cable that ended without the player. One press is one hook, so the button has to be pressed anew, unless `rehook`. */
static void mg_end_cable(const mg_params_t* p, mg_state_t* s, mg_hook_t* h, mg_release_t why) {
    mg_let_go(h, why, MG_REHOOK);
    if (p->rehook) return;
    h->wants = h->latched = 0;
    s->both_on = 0; /* The next press of the shared button adds this one again instead of taking the other in */
}

/* Each hook has its own button and shares the one for both. Held, a hook stays out while either button is down.
   Latched, the shared button adds what is missing, and the next press takes both back in, also when one side never
   found anything: no hook is left behind. */
static void mg_hook_buttons(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, float dt) {
    const int both_held = in->both_held != 0;
    const int both = (both_held && !s->both_was) || in->both_pressed;
    int i, off;
    if (!s->hook[0].wants && !s->hook[1].wants) s->both_on = 0;
    off = s->both_on || (s->hook[0].wants && s->hook[1].wants);
    if (both) s->both_on = p->hook_mode != MG_HOOKS_HOLD && !off;
    s->both_was = both_held;
    for (i = 0; i < 2; ++i) {
        mg_hook_t* h = &s->hook[i];
        const int own = in->hook_held[i] != 0, held = own || both_held;
        const int pressed = (own && !h->was_held) || in->hook_pressed[i];
        if (pressed || both) h->missed = 0;
        if (p->hook_mode == MG_HOOKS_HOLD) {
            if (pressed || both) h->wants = 1;
            else if (!held) h->wants = 0;
        } else if (both) {
            if (off) h->wants = 0;
            else if (!h->wants) {
                h->wants = 1;
                h->latched = 0;
                h->held_time = 0.0f;
            }
        } else if (pressed) {
            h->wants = !h->wants;
            h->latched = 0;
            h->held_time = 0.0f;
        } else if (p->hook_mode == MG_HOOKS_EITHER && h->wants && !h->latched) {
            if (held) h->held_time += dt;
            else if (h->held_time > MG_TAP_TIME) h->wants = 0;
            else h->latched = 1;
        }
        if ((pressed || both) && h->wants) h->wait = 0.0f;
        h->was_held = own;
    }
}

static void mg_fire_at(mg_state_t* s, int side, const float point[3], const float normal[3]) {
    mg_hook_t* h = &s->hook[side];
    h->phase = MG_HOOK_FLYING;
    h->events |= MG_HOOK_FIRED;
    h->time = 0.0f;
    h->missed = 0;
    h->aim_valid = h->aim_shared = h->solo_valid = 0;
    mg_copy(h->anchor, point);
    mg_copy(h->normal, normal);
    mg_body(s, h->tip);
    h->ahead = h->passed = h->pulled = 0;
    h->blocked = h->check = h->rate = h->tension = h->load = h->slips = 0.0f;
}

static void mg_fire_none(const mg_input_t* in, const mg_params_t* p, mg_hook_t* h, int side) {
    if (!h->missed) h->events |= MG_HOOK_MISSED;
    h->missed = 1;
    h->wait = MG_AIM_PERIOD;
    /* A held button waits for something to hook, a tap into nothing is over. With rehook a latched hook between two
       anchors looks for the next a little longer */
    if (p->hook_mode != MG_HOOKS_HOLD &&
        (p->rehook ? h->latched && h->time > MG_LATCH_WAIT : !in->hook_held[side] && !in->both_held)) h->wants = 0;
}

static void mg_fire(const mg_input_t* in, const mg_params_t* p, mg_state_t* s, int side) {
    float point[3], normal[3];
    if (mg_search(p, in, s, side, point, normal)) mg_fire_at(s, side, point, normal);
    else mg_fire_none(in, p, &s->hook[side], side);
}

/* The same with hook_spread, for both hooks at once: pressed together they share out the places */
static void mg_fire_spread(const mg_input_t* in, const mg_params_t* p, mg_state_t* s) {
    int want[2], together, i, first;
    for (i = 0; i < 2; ++i) {
        const mg_hook_t* h = &s->hook[i];
        want[i] = h->phase == MG_HOOK_READY && h->wants && h->wait <= 0.0f;
    }
    if (!want[0] && !want[1]) return;
    together = want[0] && want[1];
    mg_aim_spread(p, in, s);
    first = together && s->hook[0].aim_shared ? 1 : 0; /* The one place goes to the hook that likes it better */
    for (i = 0; i < 2; ++i) {
        const int side = i ? !first : first;
        mg_hook_t* h = &s->hook[side];
        float point[3], normal[3];
        if (!want[side]) continue;
        if ((!together || h->aim_shared || s->hook[!side].aim_shared) && mg_exact(p) && !in->auto_hooks && s->hook[!side].phase == MG_HOOK_READY) {
            if (mg_search(p, in, s, side, point, normal)) mg_fire_at(s, side, point, normal);
            else mg_fire_none(in, p, h, side);
        } else if (h->aim_valid && !(together && h->aim_shared && s->hook[!side].phase != MG_HOOK_READY)) {
            mg_copy(point, h->aim_point);
            mg_copy(normal, h->aim_normal);
            mg_fire_at(s, side, point, normal);
        } else {
            if (together && s->hook[!side].phase != MG_HOOK_READY) h->missed = 1; /* One of the two is enough */
            h->aim_valid = 0;
            mg_fire_none(in, p, h, side);
        }
    }
}

/* Is the cable still free, and is the hook still in something? */
static void mg_check_cable(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, mg_hook_t* h, const float body[3], float h_sec) {
    float dir[3], d;
    mg_ray_hit_t hit;
    h->check -= h_sec;
    if (h->check > 0.0f) return;
    h->check += MG_CHECK_TIME;
    d = mg_toward(body, h->anchor, dir);
    if (d < 0.8f) return;
    if (!in->cable_blocking) { /* Only the surface the hook sits in counts, looked at from close by */
        const int seen = mg_ray(in, body, dir, d + 0.7f, &hit);
        h->through = seen && hit.distance_m < d - 0.7f;
        if (seen && !h->through) {
            h->blocked = 0.0f;
        } else {
            const float back[3] = {-h->normal[0], -h->normal[1], -h->normal[2]};
            float from[3];
            int there;
            mg_copy(from, h->anchor);
            mg_add(from, h->normal, 0.5f);
            there = mg_ray(in, from, back, 1.2f, &hit);
            if (!there) {
                mg_copy(from, h->anchor);
                mg_add(from, dir, -0.7f);
                there = mg_ray(in, from, dir, 1.4f, &hit);
            }
            h->blocked = there ? 0.0f : h->blocked + MG_CHECK_TIME;
            if (h->blocked > MG_GRACE) mg_end_cable(p, s, h, MG_RELEASE_GONE);
        }
        return;
    }
    h->through = 0;
    if (!mg_ray(in, body, dir, d + 0.7f, &hit)) {
        h->blocked += MG_CHECK_TIME;
        if (h->blocked > MG_GRACE) mg_end_cable(p, s, h, MG_RELEASE_GONE);
    } else if (hit.distance_m < d - 0.7f) {
        h->blocked += MG_CHECK_TIME;
        if (h->blocked > MG_GRACE) mg_end_cable(p, s, h, MG_RELEASE_BLOCKED);
    } else {
        h->blocked = 0.0f;
    }
}

/* ---- Automatic hooks --------------------------------------------------------------------- */

/* A spot worth hooking: known, and not a way down */
static int mg_auto_likes(const mg_state_t* s, int side, const float body[3]) {
    const mg_hook_t* h = &s->hook[side];
    return h->phase == MG_HOOK_READY && h->aim_valid && h->aim_point[2] > body[2] - 3.0f + (s->auto_climb < 0.0f ? 18.0f : 6.0f) * s->auto_climb;
}

#define MG_AUTO_AHEAD 14.0f     /* m, how far ahead automatic flight looks for walls */
#define MG_AUTO_PASSED 0.12f    /* cosine of the angle to the anchor at which it lets go, looking level */
#define MG_AUTO_REEL 1.2f       /* of gravity: the least it reels with */
#define MG_AUTO_CLOSE 0.32f     /* s of flight before the anchor at which a long pull lets go */
#define MG_AUTO_FALL 0.24f      /* of the top speed: falling this fast it hooks at once */
#define MG_AUTO_FLY 0.9f        /* s of free flight between long pulls, less when it is needed */
#define MG_AUTO_DRIVE 1.6f      /* extra winch through the bottom of a swing, looking up */
#define MG_AUTO_EASE 0.05f      /* less winch, looking down */
#define MG_AUTO_FLAT 1.4f       /* less of its lift, looking down */
#define MG_AUTO_SINK 0.3f       /* of the top speed: how fast it falls before the next hook, looking down */
#define MG_AUTO_BRAKE 0.6f      /* of the top speed per second, in the air without hooks */
#define MG_AUTO_LOST 0.3f       /* s without anything to hook before it looks around */
#define MG_AUTO_AHEAD_SEC 0.8f  /* s of flight on top */

/* What automatic flight needs of the settings, whatever the preset leaves to the player */
static void mg_auto_params(mg_params_t* p) {
    p->hook_mode = MG_HOOKS_HOLD;
    p->auto_reel = p->rehook = 1;
    if (p->precision > 0.5f) { /* The rest is for travelling */
        p->aim_assist = fmaxf(p->aim_assist, 0.75f);
        p->search_width = fmaxf(p->search_width, 40.0f);
        p->reel_power = fmaxf(p->reel_power, MG_AUTO_REEL * p->gravity);
        return;
    }
    p->aim_assist = fmaxf(p->aim_assist, 0.75f);
    p->search_width = fmaxf(p->search_width, 55.0f);
    p->pass_width = fmaxf(p->pass_width, 4.0f);
    p->wall_help = fmaxf(p->wall_help, 0.7f);
    p->reel_power = fmaxf(p->reel_power, MG_AUTO_REEL * p->gravity); /* Enough to climb without swinging for it */
}

/* A wall across the way: the smallest turn that leads round it, 0 when the way is free or nothing helps. The way is the
   stick's, as high as the camera looks, so looking over a roof goes over it. */
static float mg_auto_detour(const mg_input_t* in, const mg_state_t* s, const float body[3], float pitch, float* wall) {
    const float reach = MG_AUTO_AHEAD + MG_AUTO_AHEAD_SEC * s->speed;
    const float side = s->auto_detour < 0.0f ? -1.0f : 1.0f;
    mg_ray_hit_t hit;
    float dir[3];
    int i;
    mg_look(s->auto_yaw, pitch, dir);
    *wall = MG_FAR;
    if (!mg_ray(in, body, dir, reach, &hit) || hit.normal[2] > MG_FLOOR_NZ) return 0.0f;
    *wall = hit.distance_m;
    for (i = 0; i < 6; ++i) {
        const float turn = (i & 1 ? -side : side) * 30.0f * MG_DEG * (float)(1 + i / 2);
        mg_look(s->auto_yaw + turn, 0.0f, dir);
        if (!mg_ray(in, body, dir, reach, &hit)) return turn;
    }
    return 0.0f;
}

/* Where this flight comes down if no hook helps it: 1 and the height, or 0 for a wall or nothing within about a second */
static int mg_auto_lands(const mg_params_t* p, const mg_input_t* in, const mg_state_t* s, const float body[3], const float wish[3], float amount, float* height) {
    static const float down[3] = {0.0f, 0.0f, -1.0f};
    const float t = 0.06f;
    float at[3], v[3], next[3], dir[3], d;
    mg_ray_hit_t hit;
    int i;
    mg_copy(at, body);
    mg_copy(v, s->vel);
    for (i = 0; i < 19; ++i) {
        const float along = mg_dot(v, wish);
        mg_add(v, wish, mg_clamp(p->run_speed - along, 0.0f, 0.6f * p->air_push * amount * t * (1.0f + in->air_control_extra)));
        v[0] *= 0.98f; /* The air */
        v[1] *= 0.98f;
        v[2] -= p->gravity * t;
        mg_copy(next, at);
        mg_add(next, v, t);
        next[2] += 0.5f * p->gravity * t * t;
        d = mg_toward(at, next, dir);
        if (mg_ray(in, at, dir, d + 0.2f, &hit)) return 0;
        if (v[2] < 0.0f && mg_ray(in, next, down, MG_BODY_HEIGHT + 0.2f, &hit) && hit.normal[2] > MG_FLOOR_NZ) {
            const float level = fmaxf(hypotf(v[0], v[1]), 1.0f);
            const float edge[3] = {next[0] - 0.5f * v[0] / level, next[1] - 0.5f * v[1] / level, next[2]};
            *height = hit.point[2];
            return mg_ray(in, edge, down, MG_BODY_HEIGHT + 0.4f, &hit); /* Not on the last few centimetres of it */
        }
        mg_copy(at, next);
    }
    return 0;
}

/* Automatic hooks with `precision`: legs first. A jump that lands where it should gets no hook at all; one that falls short
   or has to get higher gets a short pull the way the stick points, which ends as soon as the flight would land. */
static void mg_auto_close(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, mg_input_t* aim, float h_sec) {
    float wish[3], amount, body[3], off, up;
    int i, out = 0;
    mg_wish(in, wish, &amount);
    mg_body(s, body);
    *aim = *in;
    up = s->auto_climb = s->look_climb * in->auto_look;
    s->auto_wait = fmaxf(0.0f, s->auto_wait - h_sec);
    s->close_wait = fmaxf(0.0f, s->close_wait - h_sec);
    s->auto_idle = amount > 0.25f ? 0.0f : s->auto_idle + h_sec;
    s->auto_pull = 1.0f;
    s->auto_glide = 0;
    if (s->on_ground) {
        s->auto_started = 0;
        s->auto_air = s->close_probe = 0.0f;
        s->foot_z = s->pos[2];
        s->close_tries = 0;
        mg_copy(s->close_best, s->pos);
    } else {
        s->auto_air += h_sec;
        if (s->gas_on || s->ground_gap > 1.5f) s->auto_started = 1;
    }
    s->auto_flying = s->auto_started && s->auto_idle < 0.12f && s->auto_air > 0.15f && !in->crouch_held;
    if (!s->auto_flying) {
        for (i = 0; i < 2; ++i) {
            s->hook[i].wants = s->hook[i].aim_valid = 0;
            s->hook[i].search = MG_AIM_PERIOD;
        }
        return;
    }
    if (amount <= 0.25f) mg_look(s->auto_yaw, 0.0f, wish);
    s->auto_yaw = atan2f(-wish[0], wish[1]);
    off = atan2f(sinf(in->cam_yaw_rad - s->auto_yaw), cosf(in->cam_yaw_rad - s->auto_yaw));
    aim->cam_yaw_rad = s->auto_yaw + 0.5f * off * (1.0f - mg_smooth(0.7f, 1.2f, fabsf(off)));
    aim->cam_pitch_rad = mg_clamp(in->cam_pitch_rad + 0.4f, 0.3f, 1.3f);
    if (s->close_tries > 1) { /* Under a ledge or in a corner: out of it first, backward and to a side in turns */
        static const float round[3] = {180.0f, 100.0f, -100.0f};
        aim->cam_yaw_rad = s->auto_yaw + round[s->close_tries % 3] * MG_DEG;
        aim->cam_pitch_rad = 0.7f;
    }

    s->close_probe -= h_sec;
    if (s->close_probe <= 0.0f) {
        const float flat = fmaxf(hypotf(s->vel[0], s->vel[1]), 0.1f);
        const float back[3] = {-s->vel[0] / flat, -s->vel[1] / flat, 0.0f};
        float height = 0.0f;
        s->close_probe = 1.0f / 30.0f;
        s->close_lands = 0;
        for (i = 0; i < 3 && !s->close_lands; ++i) /* With the stick as it is, let go, or braking */
            s->close_lands = mg_auto_lands(p, in, s, body, i == 2 ? back : wish, i == 1 ? 0.0f : i ? 1.0f : amount, &height) &&
                             height > s->foot_z + (up > 0.15f ? 1.0f : -4.5f + 12.0f * fminf(up, 0.0f));
        s->close_short = s->close_lands ? 0 : s->close_short + 1; /* One look alone can miss the edge of a small place */
    }
    for (i = 0; i < 2; ++i) {
        mg_hook_t* h = &s->hook[i];
        float to[3], d, level, wait = -1.0f;
        if (h->phase == MG_HOOK_READY) continue;
        ++out;
        if (h->phase != MG_HOOK_ATTACHED) {
            if (s->close_lands && h->phase == MG_HOOK_FLYING) { /* Not needed after all */
                mg_let_go(h, MG_RELEASE_PASSED, 0.0f);
                --out;
            }
            continue;
        }
        d = mg_toward(body, h->anchor, to);
        level = hypotf(to[0], to[1]);
        if (s->close_lands && h->time > 0.08f) wait = 0.12f;                              /* It lands: enough */
        else if (d < 2.4f || (h->time > 0.1f && h->anchor[2] < body[2] + 0.3f)) wait = 0.1f; /* Arrived */
        else if (h->time > 0.1f && level > 0.4f && s->close_tries < 2 && mg_dot(to, wish) < -0.1f * level) wait = 0.1f; /* Past it, or turned away */
        else if (h->time > 0.25f && s->wall_near > 0.0f && s->speed < 6.0f) wait = 0.35f;  /* Against a wall: once is enough */
        else if (h->time > 0.3f && h->through && s->pressed > MG_PRESSED) wait = 0.35f;
        else if (h->time > 2.0f || (h->time > 0.6f && s->speed < 4.0f)) wait = 0.35f;             /* Short pulls only */
        if (wait >= 0.0f) {
            mg_let_go(h, MG_RELEASE_PASSED, 0.0f);
            s->close_wait = wait;
            --out;
        }
    }
    for (i = 0; i < 2; ++i) {
        mg_hook_t* h = &s->hook[i];
        const int side = i != s->auto_side || !s->hook[!i].aim_valid; /* In turns, or the one that has something */
        if (h->phase != MG_HOOK_READY) {
            h->wants = 1;
            continue;
        }
        h->missed = 1;
        h->wants = !out && side && s->auto_wait <= 0.0f && s->close_wait <= 0.0f && s->close_short > 2 && s->vel[2] < 0.55f * p->jump_speed &&
                   (mg_dot(s->vel, wish) > -1.0f || s->close_tries > 1) && /* Against the flight the stick is a brake */
                   h->aim_valid && h->aim_point[2] > body[2] + (up < -0.1f ? -1.0f : 1.0f);
        if (h->wants) {
            const float gone = hypotf(s->pos[0] - s->close_best[0], s->pos[1] - s->close_best[1]);
            s->auto_side = i;
            out = 1;
            if (gone > 3.0f || s->pos[2] > s->close_best[2] + 1.5f) {
                s->close_tries = 0;
                mg_copy(s->close_best, s->pos);
            } else {
                ++s->close_tries;
            }
        }
    }
}

/* Decides for the player who only steers. The stick is the whole intent: held, it picks the side of the city to hook
   (also against the flight, which brakes and turns back); released, both hooks let go and nothing pulls any more.
   Fills `aim` with the view the hooks search in. */
static void mg_auto(mg_params_t* p, const mg_input_t* in, mg_state_t* s, mg_input_t* aim, float h_sec) {
    float wish[3], amount, body[3], flat, turn = 0.0f, climb, steep, up, off, low, passed, bottom = 0.0f;
    int i, out = 0, nearly = 0, first, sink;
    if (p->precision > 0.5f) {
        mg_auto_close(p, in, s, aim, h_sec);
        return;
    }
    mg_wish(in, wish, &amount);
    mg_body(s, body);
    *aim = *in;
    flat = hypotf(s->vel[0], s->vel[1]);
    s->auto_wait = fmaxf(0.0f, s->auto_wait - h_sec);
    up = s->auto_climb = s->look_climb * in->auto_look;
    s->auto_idle = amount > 0.25f ? 0.0f : s->auto_idle + h_sec;
    /* On foot it is only a walk. A jump, gas or a real drop starts the flight; touching down fast with the stick
       still held is part of it. */
    if (s->on_ground && !(s->auto_started && amount > 0.25f && flat > 1.3f * p->run_speed && mg_dot(wish, s->vel) > 0.3f * flat)) {
        s->auto_started = s->auto_hooked = 0;
        s->auto_air = 0.0f;
    } else {
        s->auto_air += h_sec;
        if (!s->on_ground && (s->gas_on || s->ground_gap > 4.0f)) s->auto_started = 1;
    }
    s->auto_flying = s->auto_started && s->auto_idle < 0.12f && s->auto_air > 0.15f && !in->crouch_held;
    if (!s->auto_flying) {
        for (i = 0; i < 2; ++i) {
            s->hook[i].wants = s->hook[i].aim_valid = 0;
            s->hook[i].search = MG_AIM_PERIOD; /* No marks for hooks that will not come */
        }
        return;
    }
    if (amount <= 0.25f) mg_look(s->auto_yaw, 0.0f, wish); /* The stick crosses the middle on its way round */
    s->auto_yaw = atan2f(-wish[0], wish[1]);
    if (flat > 6.0f) turn = atan2f(s->vel[0] * wish[1] - s->vel[1] * wish[0], mg_dot(s->vel, wish)); /* > 0: to the left */

    /* Search where the stick points, a little toward the view when that is another way, up or down with the camera,
       and never too low over the ground */
    off = atan2f(sinf(in->cam_yaw_rad - s->auto_yaw), cosf(in->cam_yaw_rad - s->auto_yaw));
    off *= 0.25f * in->auto_look * (1.0f - mg_smooth(1.6f, 2.2f, fabsf(off)));
    low = up < 0.0f ? 1.0f - mg_smooth(3.0f, 11.0f, s->ground_gap) : 1.0f - mg_smooth(8.0f, 26.0f, s->ground_gap);
    s->auto_probe -= h_sec;
    if (s->auto_probe <= 0.0f) {
        s->auto_probe = MG_AIM_PERIOD;
        s->auto_turn = mg_auto_detour(in, s, body, mg_clamp(in->cam_pitch_rad, -0.1f, 0.9f), &s->auto_wall);
    }
    s->auto_detour += (s->auto_turn - s->auto_detour) * (1.0f - expf(-8.0f * h_sec));
    aim->cam_yaw_rad = s->auto_yaw + off * (1.0f - mg_smooth(0.0f, 0.4f, fabsf(s->auto_detour))) + s->auto_detour;
    aim->cam_pitch_rad = (up > 0.0f ? 0.65f : 0.45f) * up + 0.22f * low;
    /* Nothing there, or face to face with a wall: look up it and round it, never behind */
    if (s->hook[0].phase != MG_HOOK_READY || s->hook[1].phase != MG_HOOK_READY) s->auto_lost = 0.0f;
    else if (!mg_auto_likes(s, 0, body) && !mg_auto_likes(s, 1, body)) s->auto_lost += h_sec;
    else if (s->auto_lost <= MG_AUTO_LOST || s->speed > 8.0f) s->auto_lost = 0.0f; /* Stuck, it keeps looking where it found something until the hook is out */
    if (s->auto_lost > MG_AUTO_LOST) {
        static const float around[5][2] = {{0.0f, 0.6f}, {40.0f, 0.2f}, {-40.0f, 0.2f}, {75.0f, 0.2f}, {-75.0f, 0.2f}};
        const float* view = around[(int)((s->auto_lost - MG_AUTO_LOST) / (2.0f * MG_AIM_PERIOD)) % 5];
        aim->cam_yaw_rad = s->auto_yaw + view[0] * MG_DEG;
        aim->cam_pitch_rad = view[1];
    }

    /* The climb it settles for. Above it the winch rests and cables let go; looking down it waits for the drop */
    steep = 0.60f + (up > 0.0f ? 0.75f : 0.60f) * up;
    climb = atan2f(s->vel[2], fmaxf(flat, 1.0f));
    sink = up < -0.05f && s->speed > 0.35f * p->top_speed && s->ground_gap > 9.0f && s->vel[2] > MG_AUTO_SINK * p->top_speed * up;
    if (p->long_pulls > 0.5f) /* Nearly still, at a start or under a ledge, it needs more to get going again */
        p->reel_power = fmaxf(p->reel_power, (MG_AUTO_REEL + 0.9f * (1.0f - mg_smooth(0.2f, 0.45f, s->speed / p->top_speed))) * p->gravity);
    p->auto_reel = !(up < -0.05f && climb > steep);
    passed = MG_AUTO_PASSED - (up > 0.0f ? 0.4f : 0.3f) * up;

    for (i = 0; i < 2; ++i) {
        mg_hook_t* h = &s->hook[i];
        float to[3], d, along, level;
        if (h->phase == MG_HOOK_READY) continue;
        ++out;
        if (h->phase != MG_HOOK_ATTACHED) continue;
        d = mg_toward(body, h->anchor, to);
        along = s->speed > 5.0f ? mg_dot(to, s->vel) / s->speed : 1.0f;
        level = hypotf(to[0], to[1]);
        bottom = fmaxf(bottom, mg_smooth(0.2f, 0.7f, to[2]) * (1.0f - mg_smooth(0.15f, 0.45f, fabsf(climb))));
        if (p->long_pulls > 0.5f && h->time > 0.25f && d < fmaxf(9.0f, MG_AUTO_CLOSE * s->speed)) { /* Arrived: fly on */
            mg_let_go(h, MG_RELEASE_PASSED, MG_REHOOK);
            --out;
        } else if (h->time > 0.1f && level > 0.3f && mg_dot(to, wish) < (fabsf(turn) > 0.7f ? 0.3f * p->long_pulls - 0.1f : -0.1f - 0.25f * p->long_pulls) * level) { /* The player has turned away from it */
            mg_let_go(h, MG_RELEASE_BUTTON, MG_REHOOK);
            --out;
        } else if (h->time > 0.15f && ((h->ahead && along < passed) || (climb > steep + 0.25f * p->long_pulls && s->speed > 0.4f * p->top_speed))) { /* All it can still do is pull back, or higher than asked */
            mg_let_go(h, MG_RELEASE_PASSED, MG_REHOOK);
            --out;
        } else if (h->through && s->pressed > MG_PRESSED && h->time > 0.3f) { /* Pulled against a wall in between: look for another way */
            mg_let_go(h, MG_RELEASE_PASSED, 0.2f);
            --out;
        } else if (h->time > 0.7f && s->speed < 7.0f) { /* Hanging still: try another one */
            mg_let_go(h, MG_RELEASE_PASSED, 0.4f);
            --out;
        } else if (along < 0.6f || d < 0.4f * s->speed) {
            nearly = 1;
        }
    }

    /* Looking up the winch works hardest through the bottom of the swing and rests a little on the rest of it, so the
       speed made there becomes height. Looking down it works less all along, and flatter. */
    s->auto_pull += (1.0f + (up > 0.0f ? up * (MG_AUTO_DRIVE * bottom - 0.15f) : MG_AUTO_EASE * up) - s->auto_pull) * (1.0f - expf(-12.0f * h_sec));

    /* A long pull ends in free flight, until gravity has been felt. Not when it turns, is slow, low, or has to stop for a wall */
    s->auto_free = out ? 0.0f : s->auto_free + h_sec;
    s->auto_glide = !out && s->auto_hooked && s->auto_free < MG_AUTO_FLY * (1.0f - 0.4f * fmaxf(up, 0.0f)) && s->vel[2] > -MG_AUTO_FALL * p->top_speed && s->speed > 0.5f * p->top_speed &&
                    fabsf(turn) < 0.6f && fabsf(s->auto_detour) < 0.3f && s->ground_gap > 8.0f;
    if (out) s->auto_hooked = 1;

    /* The next side: into a turn, otherwise left and right in turns. The second hook comes as the first runs out, or
       while there is speed to gain. */
    first = turn > 0.35f ? 0 : turn < -0.35f ? 1 : !s->auto_side;
    if (!out && s->auto_lost > MG_AUTO_LOST && s->speed < 8.0f && !mg_auto_likes(s, first, body)) first = !first; /* Then either hook will do */
    if (s->hook[first].phase != MG_HOOK_READY || !mg_auto_likes(s, first, body)) first = !first;
    for (i = 0; i < 2; ++i) {
        mg_hook_t* h = &s->hook[i];
        if (h->phase != MG_HOOK_READY) {
            h->wants = 1;
            continue;
        }
        h->missed = 1; /* Nobody pressed anything */
        h->wants = i == first && s->auto_wait <= 0.0f && !sink && mg_auto_likes(s, i, body) &&
                   (p->long_pulls > 0.5f && fabsf(turn) < 0.7f ? !out && !s->auto_glide : !out || nearly || up > 0.45f || s->speed < 0.5f * p->top_speed);
        if (h->wants) s->auto_side = i;
    }
    if (s->auto_wall < 30.0f) p->long_pulls = 0.0f; /* That wall is the place to go, or to get round: nothing beyond it */
}

static void mg_step_hooks(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, float h_sec) {
    float body[3];
    int i;
    mg_body(s, body);
    if (p->hook_spread > 0.0f) {
        int look = 0;
        for (i = 0; i < 2; ++i) {
            mg_hook_t* h = &s->hook[i];
            h->time += h_sec;
            h->wait = fmaxf(0.0f, h->wait - h_sec);
            if (h->phase != MG_HOOK_READY && !h->wants) mg_let_go(h, MG_RELEASE_BUTTON, 0.0f);
            if (h->phase == MG_HOOK_READY) h->tension = 0.0f;
        }
        mg_fire_spread(in, p, s);
        for (i = 0; i < 2; ++i) {
            mg_hook_t* h = &s->hook[i];
            if (h->phase != MG_HOOK_READY || (h->search -= h_sec) > 0.0f) continue;
            h->search += MG_AIM_PERIOD + (h->search < -MG_AIM_PERIOD ? -h->search : 0.0f);
            look = 1;
            if (mg_exact(p) && !in->auto_hooks) { /* Pressed alone it goes exactly where you aim */
                float point[3], normal[3];
                h->solo_valid = mg_search(p, in, s, i, point, normal);
                if (h->solo_valid) mg_copy(h->solo_point, point);
            } else {
                h->solo_valid = 0;
            }
        }
        if (look) mg_aim_spread(p, in, s);
    }
    for (i = 0; i < 2; ++i) {
        mg_hook_t* h = &s->hook[i];
        if (p->hook_spread <= 0.0f) {
            h->time += h_sec;
            h->wait = fmaxf(0.0f, h->wait - h_sec);
            if (h->phase != MG_HOOK_READY && !h->wants) mg_let_go(h, MG_RELEASE_BUTTON, 0.0f);
        }
        if (h->phase == MG_HOOK_READY && p->hook_spread <= 0.0f) {
            h->tension = 0.0f;
            if (h->wants && h->wait <= 0.0f) mg_fire(in, p, s, i);
            if (h->phase == MG_HOOK_READY) {
                h->search -= h_sec;
                if (h->search <= 0.0f) {
                    float point[3], normal[3];
                    h->search += MG_AIM_PERIOD + (h->search < -MG_AIM_PERIOD ? -h->search : 0.0f);
                    h->aim_valid = mg_search(p, in, s, i, point, normal);
                    if (h->aim_valid) {
                        mg_copy(h->aim_point, point);
                        mg_copy(h->aim_normal, normal);
                    }
                }
            }
        }
        if (h->phase == MG_HOOK_FLYING) {
            float dir[3];
            const float left = mg_toward(h->tip, h->anchor, dir);
            if (left > p->hook_speed * h_sec) {
                mg_add(h->tip, dir, p->hook_speed * h_sec);
            } else {
                float n[3];
                h->phase = MG_HOOK_ATTACHED;
                h->events |= MG_HOOK_CAUGHT;
                h->time = 0.0f;
                mg_copy(h->tip, h->anchor);
                h->length = fmaxf(mg_toward(h->anchor, body, n), MG_MIN_CABLE); /* At the distance it has: never a snap */
                s->gas = fminf(p->gas_tank, s->gas + MG_CATCH_GAS);
            }
        }
        if (h->phase == MG_HOOK_ATTACHED) mg_check_cable(p, in, s, h, body, h_sec);
    }
}

/* fall_brake: a hook that catches takes a share out of the fall. Only the downward speed gets smaller, by the same factor
   whatever adds to it meanwhile, so at the end exactly that share is gone and nothing has been turned into anything else.
   A second catch meanwhile changes nothing, and soon after it does little: tapping hooks does not hover. */
static float mg_brake_left(const mg_state_t* s) { /* What is left of the fall by now */
    return 1.0f - s->brake_share * mg_smooth(0.0f, 1.0f, 1.0f - s->brake_time / MG_BRAKE_TIME);
}

static void mg_break_fall(const mg_input_t* in, mg_state_t* s, float h_sec) {
    int i;
    s->brake_wait = fmaxf(0.0f, s->brake_wait - h_sec);
    if (s->on_ground) s->brake_wait = 0.0f;
    if (in->fall_brake <= 0.0f || in->crouch_held || s->on_ground) { /* A dive is on purpose */
        s->brake_time = 0.0f;
        return;
    }
    for (i = 0; i < 2 && s->brake_time <= 0.0f; ++i) {
        const float rested = 1.0f - s->brake_wait / (MG_BRAKE_REST - MG_BRAKE_NONE); /* Nothing for the first moment */
        if (s->hook[i].phase != MG_HOOK_ATTACHED || s->hook[i].time > 0.0f || s->vel[2] > -MG_BRAKE_FALL || rested <= 0.0f) continue;
        s->brake_share = in->fall_brake * rested;
        s->brake_time = MG_BRAKE_TIME;
        s->brake_wait = MG_BRAKE_REST;
    }
    if (s->brake_time > 0.0f) {
        const float was = mg_brake_left(s);
        s->brake_time -= h_sec;
        if (s->brake_time < 1e-5f) s->brake_time = 0.0f;
        if (s->vel[2] < 0.0f) s->vel[2] *= mg_brake_left(s) / was;
        s->speed = mg_len(s->vel);
    }
}

/* hook_steer: a hook that catches bends the flight toward where the camera looks, or halfway between that and the stick.
   It only turns: the speed stays what it was. The turn is a share of the way there, never more than MG_STEER_TURN. */
static void mg_steer_momentum(const mg_input_t* in, mg_state_t* s, float h_sec) {
    float body[3], dir[3], turn, v[3], speed = s->speed;
    int i;
    mg_copy(v, s->vel);
    if (s->brake_time > 0.0f && v[2] < 0.0f) { /* The fall is broken first; only what is left of the flight then turns */
        v[2] *= (1.0f - s->brake_share) / mg_brake_left(s);
        speed = mg_len(v);
    }
    s->steer_used = fmaxf(0.0f, s->steer_used - MG_STEER_REST * h_sec);
    if (in->hook_steer <= 0.0f || (s->hook[0].phase != MG_HOOK_ATTACHED && s->hook[1].phase != MG_HOOK_ATTACHED)) {
        s->steer_left = s->steer_rate = 0.0f;
        return;
    }
    mg_body(s, body);
    for (i = 0; i < 2; ++i) {
        const mg_hook_t* h = &s->hook[i];
        float goal[3], wish[3], amount, size, angle, pull, behind;
        mg_ray_hit_t hit;
        if (h->phase != MG_HOOK_ATTACHED || h->time > 0.0f) continue; /* Only at the catch */
        s->steer_left = 0.0f; /* The newest hook decides; a turn that is under way flows into it */
        if (speed < 3.0f) continue;
        mg_wish(in, wish, &amount);
        mg_look(in->cam_yaw_rad, in->cam_pitch_rad, goal);
        mg_set(goal, goal[0] * (1.0f - 0.5f * amount), goal[1] * (1.0f - 0.5f * amount), goal[2] * (1.0f - 0.5f * amount));
        mg_add(goal, wish, 0.5f * amount);
        size = mg_unit(goal); /* Small when look and stick disagree: then there is no clear way to go */
        behind = acosf(mg_clamp(mg_dot(goal, v) / speed, -1.0f, 1.0f)); /* No way round to there */
        /* Never into a wall or the ground, nor away from the cable that just caught */
        if (mg_ray(in, body, goal, 0.8f * speed + 2.0f, &hit)) mg_add(goal, hit.normal, -mg_dot(goal, hit.normal));
        mg_toward(body, h->anchor, dir);
        pull = mg_dot(goal, dir);
        if (pull < 0.0f) mg_add(goal, dir, -pull);
        if (mg_unit(goal) < 0.2f) continue;
        angle = acosf(mg_clamp(mg_dot(goal, v) / speed, -1.0f, 1.0f));
        angle = fminf(angle, MG_STEER_TURN) * (1.0f - mg_smooth(120.0f * MG_DEG, 170.0f * MG_DEG, behind));
        s->steer_left = fminf(in->hook_steer * angle * mg_smooth(0.1f, 0.6f, size), MG_STEER_TURN - s->steer_used);
        mg_copy(s->steer_dir, goal);
    }
    if (s->on_ground || s->brake_time > 0.0f) return;
    s->steer_rate += (s->steer_left * MG_STEER_EASE - 2.0f * s->steer_rate) * MG_STEER_EASE * h_sec;
    turn = mg_clamp(s->steer_rate * h_sec, 0.0f, fminf(s->steer_left, MG_STEER_TURN - s->steer_used));
    s->steer_left -= turn;
    s->steer_used += turn;
    mg_turn(s->vel, s->steer_dir, turn);
}

/* ---- Cables and speed -------------------------------------------------------------------- */

/* v has lost some speed to a cable or a wall; s0 is what it had. Give `keep` of that energy back along
   what is left of v, but only as far as v still goes somewhere: a dead stop is not turned into a launch. */
static void mg_give_back(float v[3], float s0, float keep) {
    const float s1 = mg_len(v);
    float want;
    if (s1 < 0.1f || s1 >= s0) return;
    keep *= mg_smooth(0.05f, 0.6f, s1 / s0);
    want = sqrtf(s1 * s1 + keep * (s0 * s0 - s1 * s1));
    mg_set(v, v[0] * want / s1, v[1] * want / s1, v[2] * want / s1);
}

/* Speed that a cable along n has taken out of v goes into the swing across it: s0 is what v had, `keep` the share of that energy.
   Straight along the cable there is no swing, and nothing comes back. */
static void mg_into_swing(float v[3], const float n[3], float s0, float keep) {
    const float s1 = mg_len(v), out = mg_dot(v, n);
    float across[3], swing;
    if (s1 >= s0) return;
    mg_copy(across, v);
    mg_add(across, n, -out);
    swing = mg_unit(across);
    keep *= mg_smooth(0.05f, 0.6f, swing / s0);
    mg_add(v, across, sqrtf(swing * swing + keep * (s0 * s0 - s1 * s1)) - swing);
}

static float mg_min_cable(const mg_params_t* p) { return MG_MIN_CABLE - 1.8f * p->precision; }

static int mg_reel_on(const mg_params_t* p, const mg_input_t* in) { return (in->reel_held || p->auto_reel) && !in->crouch_held; }

/* Reeling with one hook ahead and one behind is a tug of war: the one you are not heading for lets go. */
static void mg_drop_opposed(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, const float body[3]) {
    float to[2][3], heading[3], amount, a, b;
    if (s->hook[0].phase != MG_HOOK_ATTACHED || s->hook[1].phase != MG_HOOK_ATTACHED) return;
    if (fminf(s->hook[0].time, s->hook[1].time) < 0.15f) return;
    mg_toward(body, s->hook[0].anchor, to[0]);
    mg_toward(body, s->hook[1].anchor, to[1]);
    if (p->hook_spread > 0.0f) { /* The left hook now on the right, both still ahead: the cables cross, so the nearer one, nearly used up, goes */
        const float side = to[0][0] * to[1][1] - to[0][1] * to[1][0]; /* Below 0: the left one is on the left */
        mg_look(in->cam_yaw_rad, 0.0f, heading);
        if (side > 0.17f && mg_dot(to[0], heading) > 0.0f && mg_dot(to[1], heading) > 0.0f) {
            a = mg_toward(body, s->hook[0].anchor, to[0]);
            b = mg_toward(body, s->hook[1].anchor, to[1]);
            mg_end_cable(p, s, &s->hook[a < b ? 0 : 1], MG_RELEASE_PASSED);
            return;
        }
    }
    if (mg_dot(to[0], to[1]) > -0.25f) return;
    mg_wish(in, heading, &amount);
    if (amount < 0.2f) mg_look(in->cam_yaw_rad, 0.0f, heading);
    a = mg_dot(to[0], heading);
    b = mg_dot(to[1], heading);
    if (fminf(a, b) < -0.2f) mg_end_cable(p, s, &s->hook[a < b ? 0 : 1], MG_RELEASE_PASSED);
}

/* On two cables the stick chooses between them: pushed to one side, that side reels harder and the other gives way. The pull
   itself stays as strong as it was. */
static void mg_lean(const mg_input_t* in, const mg_state_t* s, const float body[3], float sum[3]) {
    float to[2][3], across[3], wish[3], amount, lean, share, was = mg_len(sum), now;
    mg_wish(in, wish, &amount);
    mg_toward(body, s->hook[0].anchor, to[0]);
    mg_toward(body, s->hook[1].anchor, to[1]);
    mg_set(across, to[0][0] - to[1][0], to[0][1] - to[1][1], 0.0f);
    if (amount < 0.1f || mg_unit(across) < 0.15f) return;
    lean = amount * mg_dot(wish, across);
    share = MG_LEAN * mg_smooth(0.25f, 0.9f, fabsf(lean)) * (1.0f + fminf(in->cable_control_extra, 0.0f));
    if (share <= 0.0f) return;
    mg_add(sum, to[lean > 0.0f ? 1 : 0], -share);
    now = mg_len(sum);
    if (now > 0.05f && now < fminf(was, 1.0f)) mg_set(sum, sum[0] * fminf(was, 1.0f) / now, sum[1] * fminf(was, 1.0f) / now, sum[2] * fminf(was, 1.0f) / now);
}

/* Winch: one push toward both hooks together, so two cables pull along the line between them and
   cancel smoothly instead of fighting. A push cannot demand the impossible, a shrinking length can. */
static void mg_winch(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, const float body[3], float acc[3], float h_sec) {
    float sum[3] = {0.0f, 0.0f, 0.0f};
    float dir[3], mag, bite = 0.0f;
    int i, pulling = 0;
    if (in->auto_release && mg_reel_on(p, in)) mg_drop_opposed(p, in, s, body);
    for (i = 0; i < 2; ++i) {
        mg_hook_t* h = &s->hook[i];
        float to[3], goal[3], u[3], d, along, weight;
        h->reeling = 0;
        h->winch = 0.0f;
        if (h->phase != MG_HOOK_ATTACHED) continue;
        d = mg_toward(body, h->anchor, to);
        along = s->speed > 5.0f ? mg_dot(to, s->vel) / s->speed : 1.0f;
        if (along > 0.35f) h->ahead = 1;
        if (!mg_reel_on(p, in)) {
            h->passed = 0;
            h->load = 0.0f;
            continue;
        }
        if (in->auto_release && h->ahead && along < 0.0f && !(p->precision > 0.5f && s->slipping != MG_SLIP_NONE)) h->passed = 1; /* Climbing over a wall is not passing */
        if (!in->auto_release && ((h->ahead && along < 0.0f) || (along < 0.35f && s->speed * sqrtf(1.0f - along * along) > MG_ROUND * d) ||
                                  (d < mg_min_cable(p) + 3.0f && mg_dot(to, s->vel) < 0.0f))) h->slips = fmaxf(h->slips, h_sec); /* Past it, whirling round it, or bobbing at it */
        if (!in->cable_blocking && in->auto_release) { /* Whirling round a hook never passes it, and no building cuts that short */
            h->around += s->speed * sqrtf(fmaxf(1.0f - along * along, 0.0f)) * h_sec / fmaxf(d, 1.0f);
            if (h->around > MG_AROUND) {
                mg_end_cable(p, s, h, MG_RELEASE_PASSED);
                continue;
            }
        }
        if (h->passed) {
            if (along > 0.2f) h->passed = 0;
            else if (along < -0.3f) mg_end_cable(p, s, h, MG_RELEASE_PASSED);
            continue; /* The winch slips: flying past a hook never brakes */
        }
        mg_copy(goal, h->anchor);
        goal[0] += h->normal[0] * p->pass_width;
        goal[1] += h->normal[1] * p->pass_width;
        if (h->normal[2] < -MG_FLOOR_NZ) goal[2] -= p->pass_width;
        mg_toward(body, goal, u);
        weight = mg_smooth(mg_min_cable(p) - 0.5f, mg_min_cable(p) + 5.0f - 3.0f * p->precision, d);
        mg_add(sum, u, weight);
        h->reeling = 1;
        pulling = 1;
        bite = fmaxf(bite, mg_smooth(0.0f, 0.06f, h->load) * expf(-h->load / 0.28f));
        h->load += h_sec;
    }
    if (p->hook_spread > 0.0f && s->hook[0].reeling && s->hook[1].reeling) mg_lean(in, s, body, sum);
    mag = mg_len(sum);
    if (pulling && mag > 1e-3f) {
        const float top = p->reel_speed * (p->hook_spread > 0.0f && s->hook[0].reeling && s->hook[1].reeling ? MG_TWO_SPEED : 1.0f);
        float fade, push;
        mg_copy(dir, sum);
        mg_unit(dir);
        fade = mg_clamp((top - mg_dot(s->vel, dir)) / (0.3f * top), 0.0f, 1.0f);
        push = p->reel_power * fminf(mag, 1.0f) * fade;
        if (in->auto_hooks) {
            push *= s->auto_pull;
            if (s->auto_climb < 0.0f && dir[2] > 0.0f) { /* On the way down the same pull goes along instead of up */
                dir[2] *= 1.0f + MG_AUTO_FLAT * s->auto_climb;
                mg_unit(dir);
            }
        }
        if (p->reel_grip > 0.0f) { /* Of the pull, what lies along the flight gives way to the speed limit, the rest brings you round to the hook */
            const float speed = mg_len(s->vel), full = p->reel_power * fminf(mag, 1.0f) * (in->auto_hooks ? s->auto_pull : 1.0f) * (1.0f + p->reel_bite * bite);
            const float limit = top * (1.0f + 0.15f * p->reel_bite * bite);
            const float along = speed > 1.0f ? mg_dot(dir, s->vel) / speed : 0.0f;
            const float room = mg_clamp((limit - speed) / (0.3f * limit), 0.0f, 1.0f);
            float way[3];
            mg_copy(way, s->vel);
            mg_unit(way);
            push = full * (fade + (1.0f - fade) * p->reel_grip);
            mg_add(acc, dir, push);
            if (along > 0.0f) mg_add(acc, way, along * (full * fminf(room, fade) - push));
        } else {
            mg_add(acc, dir, push * (1.0f + p->reel_bite * bite));
        }
        for (i = 0; i < 2; ++i) {
            float to[3];
            if (!s->hook[i].reeling) continue;
            s->hook[i].tension += (push - s->hook[i].tension) * 0.08f;
            if (in->cable_bounce <= 0.0f) continue;
            mg_toward(body, s->hook[i].anchor, to);
            s->hook[i].winch = fmaxf(0.0f, push * (p->reel_grip > 0.0f ? 1.0f : 1.0f + p->reel_bite * bite) * mg_dot(dir, to));
        }
    }
}

/* Lengths before the move: take in what the winch won, let out what crouch asks for, pay out while catching. */
/* A cable that goes through a building can hold the player against it. Then the winch works along the surface instead: up a
   wall, out from under a roof, and to the side the stick asks for, until the way is free. pull: what the winch did in this step. */
static void mg_slip_along(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, const float body[3], const float pull[3], float acc[3], float h_sec) {
    static const float up[3] = {0.0f, 0.0f, 1.0f};
    const float size = mg_len(pull);
    float to[3] = {0.0f, 0.0f, 0.0f}, wish[3], way[3], amount, rise;
    mg_ray_hit_t hit;
    int i, any = 0, wall, roof = 0;
    for (i = 0; i < 2; ++i) {
        float dir[3];
        if (s->hook[i].phase != MG_HOOK_ATTACHED || !s->hook[i].through) continue;
        mg_toward(body, s->hook[i].anchor, dir);
        mg_add(to, dir, 1.0f);
        any = 1;
    }
    if (!any || s->on_ground || size < 1.0f || (s->slipping == MG_SLIP_NONE && (mg_unit(to) < 0.05f || mg_dot(s->vel, to) > 4.0f))) {
        s->pressed = fmaxf(0.0f, s->pressed - 2.0f * h_sec);
        s->slipping = MG_SLIP_NONE;
        return;
    }
    wall = s->wall_near > 0.0f && fabsf(s->wall_normal[2]) < MG_FLOOR_NZ;
    if (s->slipping != MG_SLIP_NONE && !wall) { /* A little off it still counts */
        const float back[3] = {-s->slip_wall[0], -s->slip_wall[1], 0.0f};
        wall = mg_ray(in, body, back, 1.5f, &hit) && fabsf(hit.normal[2]) < MG_FLOOR_NZ;
        if (wall) mg_copy(s->slip_wall, hit.normal);
    } else if (wall) {
        mg_copy(s->slip_wall, s->wall_normal);
    }
    roof = mg_ray(in, body, up, s->slipping == MG_SLIP_OUT ? 4.0f : MG_HEAD_ROOM + 0.4f, &hit) && hit.normal[2] < -0.5f;
    s->slip_time += h_sec;
    if (s->slipping == MG_SLIP_NONE) {
        if ((wall && mg_dot(to, s->slip_wall) < -0.15f) || (roof && to[2] > 0.15f)) s->pressed += h_sec;
        else s->pressed = fmaxf(0.0f, s->pressed - 2.0f * h_sec);
        if (s->pressed < MG_PRESSED) return;
    }
    if (roof && s->slipping != MG_SLIP_OUT) { /* Away from the wall, or where the cable goes when there is none */
        mg_set(s->slip, to[0], to[1], 0.0f);
        if (wall) mg_set(s->slip, s->slip_wall[0], s->slip_wall[1], 0.0f);
        if (mg_unit(s->slip) < 0.05f) mg_look(in->cam_yaw_rad, 0.0f, s->slip);
        s->slipping = MG_SLIP_OUT;
    } else if (s->slipping == MG_SLIP_OUT && !roof) { /* Clear of it: up past its edge */
        mg_set(s->slip_wall, s->slip[0], s->slip[1], 0.0f);
        s->slipping = MG_SLIP_OVER;
        s->slip_time = 0.0f;
    } else if (!roof && wall && s->slipping != MG_SLIP_OUT && s->slipping != MG_SLIP_OVER) {
        s->slipping = MG_SLIP_UP;
    } else if (s->slipping == MG_SLIP_UP || (s->slipping == MG_SLIP_OVER && s->slip_time > 0.6f)) { /* The way is free */
        s->slipping = MG_SLIP_NONE;
        s->pressed = 0.0f;
        return;
    }
    if (s->slipping == MG_SLIP_NONE) return;
    if (s->slipping == MG_SLIP_OUT) {
        if (mg_ray(in, body, s->slip, 1.0f, &hit)) mg_set(s->slip, hit.normal[0], hit.normal[1], 0.0f);
        mg_unit(s->slip);
        mg_copy(way, s->slip);
    } else {
        mg_wish(in, wish, &amount);
        mg_add(wish, s->slip_wall, -mg_dot(wish, s->slip_wall));
        mg_copy(way, up);
        mg_add(way, s->slip_wall, -s->slip_wall[2]);
        mg_add(way, wish, 0.8f * amount);
        mg_unit(way);
    }
    rise = mg_clamp((0.4f * p->reel_speed - mg_dot(s->vel, way)) / 4.0f, 0.0f, 1.0f);
    mg_add(acc, pull, -1.0f);
    mg_add(acc, way, fmaxf(size, 1.8f * p->gravity) * rise + p->gravity * fmaxf(0.0f, way[2]) * (1.0f - rise));
    if (s->slipping == MG_SLIP_UP) mg_add(acc, s->slip_wall, -0.15f * size);
    if (s->slipping == MG_SLIP_OVER) mg_add(acc, s->slip_wall, -5.0f * fmaxf(0.0f, mg_dot(s->vel, s->slip_wall))); /* Close by its edge */
    if (s->slipping == MG_SLIP_OUT) acc[2] += p->gravity + mg_clamp(-6.0f * s->vel[2], -p->gravity, p->gravity); /* Keeps its height until it is out */
}

/* cable_bounce: a stretched cable pulls back harder the longer it gets, twice as hard at the stretch your weight makes and steeply
   beyond, so fast swings stretch it only a little further. Solved for the end of the step, which can lose energy but never
   make any. The winch pulls on that same cable: what it does already is not added again, or reeling in time with the bouncing
   would climb higher than reeling alone. What the damping takes goes into the swing, like the rest of a catch. */
static int mg_springs(const mg_input_t* in, const mg_hook_t* h) {
    return in->cable_bounce > 0.0f && h->phase == MG_HOOK_ATTACHED && !h->passed && h->slips <= 0.0f;
}

/* m your own weight stretches it by */
static float mg_spring_rest(const mg_input_t* in, const mg_hook_t* h) {
    const float soft = in->cable_bounce * sqrtf(in->cable_bounce);
    return fmaxf(MG_STRETCH * soft * (0.7f * h->length + 6.0f), 0.2f); /* Stiffer than that would catch harder than a cable that does not stretch */
}

static void mg_spring(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, const float body[3], float h_sec) {
    int i;
    for (i = 0; i < 2; ++i) {
        mg_hook_t* h = &s->hook[i];
        float n[3], x, rest, stiff, more, damp, out, now, force;
        if (!mg_springs(in, h) || s->on_ground) continue;
        x = mg_toward(h->anchor, body, n) - h->length;
        if (x <= 0.0f) continue;
        rest = mg_spring_rest(in, h);
        stiff = p->gravity / rest;
        more = x * x / (rest * rest);
        damp = 2.0f * sqrtf(stiff) * (MG_BOB + 0.5f * (1.0f - in->cable_bounce) * (1.0f - in->cable_bounce));
        out = mg_dot(s->vel, n);
        force = fmaxf(0.0f, stiff * x * (1.0f + more) - h->winch);
        now = (out - h_sec * force) / (1.0f + h_sec * damp + h_sec * h_sec * stiff * (1.0f + 3.0f * more));
        if (now >= out) continue; /* It never pushes */
        mg_add(s->vel, n, now - out);
        h->tension += (fminf((out - now) / h_sec, 400.0f) - h->tension) * 0.08f;
        { /* The share the damping took */
            const float lost = 2.0f * h_sec * damp * now * now;
            const float was = sqrtf(mg_dot(s->vel, s->vel) + lost);
            mg_into_swing(s->vel, n, was, p->momentum_kept);
        }
    }
}

static void mg_cable_lengths(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, const float body[3], float h_sec) {
    int i;
    for (i = 0; i < 2; ++i) {
        mg_hook_t* h = &s->hook[i];
        float n[3], d, out;
        if (h->phase != MG_HOOK_ATTACHED) continue;
        d = mg_toward(h->anchor, body, n);
        out = mg_dot(s->vel, n);
        if (h->through && s->slipping) {
            h->length = fmaxf(h->length, d + 1.0f); /* Loose enough to get out of there */
            h->rate = 0.0f;
        } else if (h->passed || s->on_ground) {
            h->length = fmaxf(h->length, d);
            h->rate = 0.0f;
            h->slips = 0.0f;
        } else if (h->slips > 0.0f && !h->reeling && out <= 0.0f) {
            h->slips = 0.0f; /* It has come round: from here it holds like any other */
        } else if (h->reeling) {
            h->length = fmaxf(mg_min_cable(p), fminf(h->length, d));
        }
        if (in->crouch_held && !s->on_ground) h->length = fminf(p->cable_reach, h->length + MG_PAY_OUT * h_sec);
        if (!h->reeling && !in->crouch_held && !s->on_ground && s->ground_gap < 25.0f && p->wall_help > 0.0f && !(p->earned_speed && s->speed < 8.0f)) {
            /* Take in enough to swing over the ground instead of into it */
            const float fit = fmaxf(MG_MIN_CABLE, h->anchor[2] - (s->pos[2] - s->ground_gap) - MG_BODY_HEIGHT - 1.5f);
            if (h->length > fit + 0.1f && h->anchor[2] > body[2]) {
                h->rate = -MG_TAKE_IN * p->wall_help * mg_clamp((h->length - fit) / 3.0f, 0.1f, 1.0f);
                h->length += h->rate * h_sec;
                if (d < h->length - MG_SLOP) h->rate = 0.0f;
                continue;
            }
        }
        if (d < h->length - MG_SLOP) {
            h->rate = 0.0f;
            h->pulled = 0;
        } else {
            if (in->cable_bounce > 0.0f) { /* The softer the cable, the more of the catch is left to its stretching */
                if (!h->pulled && out > 0.5f) h->rate = out * (1.0f - in->cable_bounce);
                h->pulled = 1;
            } else if (h->rate <= 0.0f && out > 0.5f) h->rate = out; /* Pulls tight: brake over catch_time */
            if (h->rate > 0.0f) {
                h->rate *= expf(-h_sec / p->catch_time);
                if (h->rate < 0.05f) h->rate = 0.0f;
                h->length += h->rate * h_sec;
            }
        }
    }
}

static void mg_cable_position(const mg_input_t* in, mg_state_t* s, float body[3]) {
    int i, k;
    for (i = 0; i < 2; ++i) s->hook[i].taut = 0;
    for (k = 0; k < 6; ++k) {
        for (i = 0; i < 2; ++i) {
            mg_hook_t* h = &s->hook[i];
            float n[3], d;
            if (h->phase != MG_HOOK_ATTACHED) continue;
            d = mg_toward(h->anchor, body, n);
            if (d <= h->length) continue;
            if (h->passed) { /* Runs out freely until it lets go */
                h->length = d;
                continue;
            }
            h->taut = 1;
            if (mg_springs(in, h)) { /* Stretches instead, unless something carried the player off */
                h->length = fmaxf(h->length, d - 0.5f * h->length - 5.0f);
                continue;
            }
            if (h->slips > 0.0f) {
                h->length = d;
                continue;
            }
            mg_add(body, n, h->length - d);
        }
    }
}

/* Reeled past its hook and still held, a cable swings you round it. Tied to a few metres of cable that would be a whirl nobody
   can follow, so the winch gives way instead of turning the flight faster than MG_ROUND, and the circle gets wider. */
static void mg_slip_round(const mg_params_t* p, mg_state_t* s, mg_hook_t* h, const float n[3], float h_sec) {
    const float s0 = mg_len(s->vel), out = mg_dot(s->vel, n);
    const float most = fmaxf(MG_ROUND * s0, MG_ROUND_HOLD * p->gravity) * h_sec;
    float rest = 1.0f - mg_smooth(mg_min_cable(p) + 2.0f, mg_min_cable(p) + 9.0f, h->length);
    const mg_hook_t* other = h == &s->hook[0] ? &s->hook[1] : &s->hook[0];
    if (other->phase == MG_HOOK_ATTACHED) {
        float body[3], to[3];
        mg_body(s, body);
        mg_toward(body, other->anchor, to);
        rest = fmaxf(rest, mg_smooth(0.25f, 0.8f, mg_dot(to, n))); /* n points away from this hook: the two pull against each other */
    }
    rest *= mg_smooth(0.3f, 1.2f, h->slips);
    h->slips += h_sec;
    if (h->taut && out > 0.0f) {
        const float cut = fminf(out, most);
        mg_add(s->vel, n, -cut);
        mg_into_swing(s->vel, n, s0, p->momentum_kept);
        h->tension += (cut / h_sec - h->tension) * 0.08f;
    }
    if (h->reeling && rest > 0.0f) {
        const float calm = expf(-MG_ROUND_CALM * rest * h_sec);
        mg_set(s->vel, s->vel[0] * calm, s->vel[1] * calm, s->vel[2] * calm);
    }
}

/* No speed away from a tight cable. The energy goes into the swing. */
static void mg_cable_velocity(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, const float body[3], float h_sec) {
    float s0 = mg_len(s->vel);
    float n[2][3] = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    int i, k, any = 0;
    for (i = 0; i < 2; ++i) {
        mg_hook_t* h = &s->hook[i];
        if (h->phase != MG_HOOK_ATTACHED || mg_springs(in, h)) continue;
        /* Rounding alone would let out a metre in a few minutes, and that height would keep a swing going for ever */
        if (mg_toward(h->anchor, body, n[i]) > h->length + (p->earned_speed ? 0.001f : 0.0f)) h->length = fminf(h->length + 0.5f, mg_toward(h->anchor, body, n[i]));
        if (h->slips > 0.0f) {
            mg_slip_round(p, s, h, n[i], h_sec);
            s0 = mg_len(s->vel);
        } else {
            any |= h->taut;
        }
    }
    if (!any) return;
    for (k = 0; k < 6; ++k) {
        for (i = 0; i < 2; ++i) {
            mg_hook_t* h = &s->hook[i];
            float out;
            if (h->phase != MG_HOOK_ATTACHED || !h->taut || h->slips > 0.0f || mg_springs(in, h)) continue;
            out = mg_dot(s->vel, n[i]) - h->rate;
            if (out <= 0.0f) continue;
            mg_add(s->vel, n[i], -out);
            if (k == 0) h->tension += (fminf(out / h_sec, 400.0f) - h->tension) * 0.08f;
        }
    }
    mg_give_back(s->vel, s0, p->momentum_kept);
    if (!in->cable_blocking && s->hook[0].taut && s->hook[1].taut && s->hook[0].phase == MG_HOOK_ATTACHED && s->hook[1].phase == MG_HOOK_ATTACHED) {
        /* Two short cables from opposite sides ask for the impossible, and a building between them no longer ends one:
           they may hold the player, but not fling them */
        const float now = mg_len(s->vel), most = fmaxf(s0 + 60.0f * h_sec, MG_TAKE_IN);
        if (now > most) mg_set(s->vel, s->vel[0] * most / now, s->vel[1] * most / now, s->vel[2] * most / now);
    }
}

/* ---- Earned speed ------------------------------------------------------------------------- */

/* What the air leaves of a speed. Slow swings run down too, and end */
static float mg_run_down(const mg_params_t* p, float speed, float h_sec) {
    speed *= expf(-p->air_resistance * (speed / p->top_speed + MG_EARNED_DRAG) * h_sec);
    return fmaxf(0.0f, speed - MG_EARNED_RUB * h_sec);
}

/* Speed, height above `level` and what stretched cables hold, in m^2/s^2 */
static float mg_energy(const mg_params_t* p, const mg_input_t* in, const mg_state_t* s, float level) {
    float body[3], n[3], sum = 0.5f * mg_dot(s->vel, s->vel) + p->gravity * (s->pos[2] - level);
    int i;
    if (in->cable_bounce <= 0.0f) return sum;
    mg_body(s, body);
    for (i = 0; i < 2; ++i) { /* The work of the force in mg_spring */
        const mg_hook_t* h = &s->hook[i];
        const float x = mg_toward(h->anchor, body, n) - h->length, rest = mg_spring_rest(in, h);
        if (mg_springs(in, h) && x > 0.0f) sum += p->gravity / rest * x * x * (0.5f + 0.25f * x * x / (rest * rest));
    }
    return sum;
}

/* earned_speed: a step that had nothing to add ends with no more than `most`. Whatever lifted the player is paid with speed. */
static void mg_no_more(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, float level, float most) {
    const float speed2 = mg_dot(s->vel, s->vel), over = 2.0f * (mg_energy(p, in, s, level) - most);
    if (over <= 0.0f || speed2 <= 0.0f) return;
    {
        const float keep = sqrtf(fmaxf(0.0f, speed2 - over) / speed2);
        mg_set(s->vel, s->vel[0] * keep, s->vel[1] * keep, s->vel[2] * keep);
    }
}

/* What the stick pushes, without the part that would make the flight faster: it may bend it and brake it */
static void mg_only_bend(const mg_state_t* s, float push[3]) {
    float way[3], ahead;
    mg_copy(way, s->vel);
    if (mg_unit(way) < 0.5f) { /* Hanging still: nothing to bend */
        mg_set(push, 0.0f, 0.0f, 0.0f);
        return;
    }
    ahead = mg_dot(push, way);
    if (ahead > 0.0f) mg_add(push, way, -ahead);
}

/* ---- Walls and ground -------------------------------------------------------------------- */

/* v has just lost speed into the surface n; s0 is what it had. Put most of that energy into speed along
   the surface: around a wall that is met at an angle, up a wall that is met head on, never down one. */
static void mg_bend(const mg_params_t* p, float v[3], const float n[3], float s0) {
    float dir[3], size, energy, head_on, b;
    if (p->wall_help <= 0.0f || s0 < 1.0f) return;
    energy = s0 * s0 - mg_dot(v, v);
    if (energy <= 0.0f) return;
    mg_copy(dir, v);
    if (fabsf(n[2]) < MG_FLOOR_NZ) dir[2] = fmaxf(0.0f, dir[2]);
    mg_add(dir, n, -mg_dot(dir, n));
    size = mg_len(dir);
    head_on = 1.0f - mg_smooth(0.25f, 0.8f, size / s0);
    if (fabsf(n[2]) < MG_FLOOR_NZ) {
        const float up[3] = {-n[0] * n[2], -n[1] * n[2], 1.0f - n[2] * n[2]};
        mg_add(dir, up, 0.3f * head_on * s0);
    }
    if (mg_unit(dir) <= 0.0f) return;
    energy *= p->wall_help * (0.96f - 0.5f * head_on);
    b = mg_dot(v, dir);
    mg_add(v, dir, energy / (fabsf(b) + sqrtf(b * b + energy))); /* Adds exactly this much energy when v goes that way */
}

static void mg_touch_wall(const mg_params_t* p, mg_state_t* s, const float n[3], float into, float s0) {
    mg_copy(s->wall_normal, n);
    s->wall_near = MG_WALL_GRACE;
    if (into > 3.0f && s->wall_event_wait <= 0.0f) {
        s->events |= MG_EVENT_WALL_HIT;
        s->wall_speed = into;
        s->wall_event_wait = 0.25f;
    }
    if (!s->on_ground) mg_bend(p, s->vel, n, s0);
}

/* Look ahead and ease off the speed into a surface in time, turning it into speed along it. */
static void mg_foresee(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, const float body[3]) {
    float dir[3];
    mg_ray_hit_t hit;
    const float s0 = mg_len(s->vel);
    int hooked = s->hook[0].phase == MG_HOOK_ATTACHED || s->hook[1].phase == MG_HOOK_ATTACHED;
    if (p->wall_help <= 0.0f || s0 < 7.0f) return;
    mg_copy(dir, s->vel);
    mg_unit(dir);
    if (mg_ray(in, body, dir, s0 * 0.55f + 1.0f, &hit)) {
        const float into = -mg_dot(s->vel, hit.normal);
        const int floor = hit.normal[2] > MG_FLOOR_NZ;
        const float room = floor ? MG_BODY_HEIGHT + 0.5f : MG_BODY_RADIUS + 0.6f;
        const float gap = hit.distance_m * -mg_dot(dir, hit.normal) - room;
        const float allowed = fmaxf(floor ? 0.0f : 1.0f, gap / (0.22f * p->wall_help + 0.02f));
        /* The ground only gives way to someone who is flying, not to someone who is landing */
        if (!floor && !hooked && p->precision > 0.5f) return; /* Then a wall is something to kick off */
        if (floor && (!(hooked || s->gas_on) || in->crouch_held || hypotf(s->vel[0], s->vel[1]) < 12.0f)) return;
        if (into > allowed) {
            mg_add(s->vel, hit.normal, into - allowed);
            mg_bend(p, s->vel, hit.normal, s0);
        }
    }
}

static void mg_land(mg_state_t* s) {
    s->on_ground = 1;
    s->events |= MG_EVENT_LANDED;
    s->impact_speed = fmaxf(0.0f, fmaxf(s->fall_speed, -s->vel[2]));
    s->vel[2] = 0.0f;
}

/* Move the body point, stopping at anything a ray along the way meets. */
static void mg_move(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, const float next_body[3]) {
    float body[3], next[3], dir[3], dist;
    mg_ray_hit_t hit;
    int k;
    mg_body(s, body);
    mg_copy(next, next_body);
    for (k = 0; k < 3; ++k) {
        dist = mg_toward(body, next, dir);
        if (dist < 1e-5f || !mg_ray(in, body, dir, dist + MG_BODY_RADIUS, &hit)) break;
        {
            float rel[3];
            const int floor = hit.normal[2] > MG_FLOOR_NZ;
            const float room = floor ? 0.2f : MG_BODY_RADIUS; /* The floor itself is handled below */
            const float s0 = mg_len(s->vel), into = -mg_dot(s->vel, hit.normal);
            float push;
            mg_set(rel, next[0] - hit.point[0], next[1] - hit.point[1], next[2] - hit.point[2]);
            push = room - mg_dot(rel, hit.normal);
            if (push <= 0.0f) break;
            mg_add(next, hit.normal, push);
            if (into > 0.0f && !floor) {
                mg_add(s->vel, hit.normal, into);
                mg_touch_wall(p, s, hit.normal, into, s0);
            }
            if (k == 2) mg_copy(next, body); /* Wedged in a corner: stay */
        }
    }
    /* Floor and ceiling */
    mg_set(dir, 0.0f, 0.0f, -1.0f);
    s->ground_gap = MG_FAR;
    if (mg_ray(in, next, dir, MG_BODY_HEIGHT + 30.0f, &hit)) {
        s->ground_gap = hit.distance_m - MG_BODY_HEIGHT;
        if (hit.normal[2] > MG_FLOOR_NZ && s->ground_gap < 0.0f && s->ground_lock <= 0.0f) {
            next[2] -= s->ground_gap;
            s->ground_gap = 0.0f;
            if (!s->on_ground && s->vel[2] <= 0.5f) mg_land(s);
        }
    }
    if (s->vel[2] > 0.0f) {
        mg_set(dir, 0.0f, 0.0f, 1.0f);
        if (mg_ray(in, next, dir, MG_HEAD_ROOM, &hit) && hit.normal[2] < -0.5f) {
            next[2] -= MG_HEAD_ROOM - hit.distance_m;
            s->vel[2] = 0.0f;
        }
    }
    mg_set(s->pos, next[0], next[1], next[2] - MG_BODY_HEIGHT);
}

/* ---- Movement ---------------------------------------------------------------------------- */

static void mg_gas(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, float acc[3], float h_sec, int first) {
    float fade;
    s->gas_wait = fmaxf(0.0f, fminf(s->gas_wait, p->burst_wait) - h_sec); /* A shorter wait counts at once when the preset changes */
    s->gas_idle += h_sec;
    if (p->gas_unlimited) s->gas = p->gas_tank;
    if (in->gas_held || (first && in->gas_pressed)) { /* Where you move, tilted up or down by where you look */
        const float tilt = in->cam_pitch_rad * fabsf(mg_look_share(in, 22.0f));
        float amount;
        mg_wish(in, s->gas_dir, &amount);
        if (amount <= 0.15f) mg_look(in->cam_yaw_rad, 0.0f, s->gas_dir);
        mg_set(s->gas_dir, s->gas_dir[0] * cosf(tilt), s->gas_dir[1] * cosf(tilt), sinf(tilt));
        if (s->on_ground) s->gas_dir[2] = fmaxf(s->gas_dir[2], 0.45f); /* Off the ground, not into it */
        mg_unit(s->gas_dir);
    }
    if (first && in->gas_pressed && s->gas_wait <= 0.0f && s->gas >= MG_BURST_COST) {
        const float room = p->top_speed - mg_dot(s->vel, s->gas_dir);
        mg_add(s->vel, s->gas_dir, mg_clamp(room, 0.0f, p->gas_burst));
        s->gas -= MG_BURST_COST;
        s->gas_wait = p->burst_wait;
        s->gas_idle = 0.0f;
        s->events |= MG_EVENT_GAS_BURST;
        s->on_ground = 0;
        s->ground_lock = 0.12f;
    }
    /* A push goes on for as long as the button stays down. A press during the wait does nothing until the wait is over */
    if (!in->gas_held) s->gas_push = 0;
    else if (p->burst_wait <= MG_BURST_WAIT || s->gas_wait <= 0.0f || (s->events & MG_EVENT_GAS_BURST)) s->gas_push = 1;
    s->gas_on = s->gas_push && s->gas > 0.0f;
    if (s->gas_on) {
        fade = mg_clamp((p->top_speed - mg_dot(s->vel, s->gas_dir)) / (0.25f * p->top_speed), 0.0f, 1.0f);
        mg_add(acc, s->gas_dir, p->gas_power * fade);
        mg_turn(s->vel, s->gas_dir, 0.8f * p->air_steering * MG_DEG * h_sec);
        s->gas -= h_sec;
        s->gas_idle = 0.0f;
        if (s->on_ground) {
            s->on_ground = 0;
            s->ground_lock = 0.12f;
        }
        if (s->gas <= 0.0f) {
            s->gas = 0.0f;
            s->events |= MG_EVENT_GAS_EMPTY;
        }
    } else if (s->gas_idle > 0.35f && !in->gas_held) {
        s->gas = fminf(p->gas_tank, s->gas + p->gas_refill * (s->on_ground ? 4.0f : 1.0f) * h_sec);
    }
}

static void mg_try_jump(const mg_params_t* p, const mg_input_t* in, mg_state_t* s) {
    if (s->jump_buffer <= 0.0f) return;
    if (in->auto_hooks && !s->on_ground && (s->hook[0].phase != MG_HOOK_READY || s->hook[1].phase != MG_HOOK_READY)) {
        int i; /* Off the cables with a hop: the speed stays, the hooks wait until the hop is over */
        for (i = 0; i < 2; ++i) {
            mg_let_go(&s->hook[i], MG_RELEASE_BUTTON, 0.0f);
            s->hook[i].wants = 0;
        }
        s->vel[2] = fmaxf(s->vel[2], fminf(fmaxf(s->vel[2], 0.0f) + p->jump_speed, 1.6f * p->jump_speed));
        s->events |= MG_EVENT_JUMPED;
        s->jump_buffer = 0.0f;
        s->auto_wait = MG_AUTO_HOP;
        return;
    }
    if (s->hook[0].phase != MG_HOOK_READY || s->hook[1].phase != MG_HOOK_READY) {
        s->jump_buffer = 0.0f; /* The button reels now */
        return;
    }
    if (s->on_ground || s->coyote > 0.0f) {
        s->vel[2] = fmaxf(s->vel[2], 0.0f) + p->jump_speed;
        s->events |= MG_EVENT_JUMPED;
    } else if (p->wall_kick > 0.0f && s->wall_near > 0.0f && s->kick_wait <= 0.0f) {
        const float out = mg_dot(s->vel, s->wall_normal);
        mg_add(s->vel, s->wall_normal, fmaxf(0.0f, p->wall_kick - out));
        s->vel[2] = fmaxf(s->vel[2], 0.9f * p->wall_kick);
        s->events |= MG_EVENT_WALL_KICK;
        s->kick_wait = 0.3f;
    } else {
        return;
    }
    s->on_ground = 0;
    s->auto_started = 1;
    s->coyote = s->jump_buffer = s->wall_near = 0.0f;
    s->ground_lock = 0.12f;
}

/* With `precision`: against a wall whose top is within reach of the hands, a hop carries the player onto it */
static void mg_ledge(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, float h_sec) {
    static const float down[3] = {0.0f, 0.0f, -1.0f}, up[3] = {0.0f, 0.0f, 1.0f};
    float wish[3], amount, body[3], from[3], height;
    mg_ray_hit_t top, hit;
    int i;
    s->ledge_wait = fmaxf(0.0f, s->ledge_wait - h_sec);
    if (p->precision < 0.5f || s->ledge_wait > 0.0f || s->kick_wait > 0.0f || in->crouch_held || s->vel[2] < -14.0f) return;
    if (s->on_ground && s->ground_gap < 0.4f) return;
    mg_wish(in, wish, &amount);
    if (amount < 0.4f) return;
    mg_body(s, body);
    mg_copy(from, body);
    from[2] = s->pos[2] + MG_LEDGE;
    mg_add(from, wish, MG_BODY_RADIUS + 0.45f);
    if (!mg_ray(in, from, down, MG_LEDGE - 0.15f, &top) || top.normal[2] < MG_FLOOR_NZ || top.distance_m < 0.1f) return;
    height = top.point[2] - s->pos[2];
    mg_copy(from, s->pos);
    from[2] = top.point[2] - 0.1f;
    if (!mg_ray(in, from, wish, MG_BODY_RADIUS + 0.4f, &hit) || fabsf(hit.normal[2]) > 0.5f) return; /* It is not a wall yet */
    if (mg_ray(in, body, up, height + 0.9f, &hit)) return;
    for (i = 0; i < 2; ++i)
        if (s->hook[i].phase == MG_HOOK_ATTACHED && s->hook[i].anchor[2] < top.point[2] + 1.5f) mg_let_go(&s->hook[i], MG_RELEASE_PASSED, 0.0f);
    s->vel[2] = fmaxf(s->vel[2], sqrtf(2.0f * p->gravity * (height + 0.25f)));
    s->on_ground = 0;
    s->ground_lock = 0.1f;
    s->ledge_wait = 0.4f;
}

static void mg_step_ground(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, float h_sec) {
    float wish[3], amount, body[3], flat[3], speed;
    mg_wish(in, wish, &amount);
    mg_set(flat, s->vel[0], s->vel[1], 0.0f);
    speed = mg_len(flat);
    if (speed > 1.2f * p->run_speed || (in->crouch_held && speed > 3.0f)) {
        /* Without hooks to brake with, automatic flight stops on its feet: stick released or pulled back */
        const int stop = in->auto_hooks && (amount < 0.25f || mg_dot(wish, flat) < -0.3f * speed);
        const float hard = amount < 0.25f || mg_dot(wish, flat) < 0.3f * speed ? 1.0f + 1.5f * p->precision : 1.0f;
        const float slower = fmaxf(0.0f, speed - p->slide_friction * (stop ? 3.5f : hard) * h_sec);
        s->phase = MG_SLIDE;
        if (amount > 0.1f) mg_turn(flat, wish, 90.0f * MG_DEG * amount * h_sec);
        mg_set(s->vel, flat[0] * slower / speed, flat[1] * slower / speed, 0.0f);
    } else {
        const float goal = amount * (in->crouch_held ? 0.45f : 1.0f) * p->run_speed;
        float change[3], size;
        s->phase = MG_GROUND;
        mg_set(change, wish[0] * goal - flat[0], wish[1] * goal - flat[1], 0.0f);
        size = mg_unit(change);
        mg_add(flat, change, fminf(size, 75.0f * h_sec));
        mg_set(s->vel, flat[0], flat[1], 0.0f);
    }
    mg_body(s, body);
    mg_cable_lengths(p, in, s, body, h_sec);
    mg_add(body, s->vel, h_sec);
    mg_move(p, in, s, body);
}

/* What air_control_extra or cable_control_extra add to the preset. On a pulling cable it fades as the flight comes to point across the
   way to the hook: it bends that way far out, but never flies sideways past it. */
static float mg_extra_control(const mg_state_t* s, const float wish[3], float extra) {
    float body[3], to[3], sum[3] = {0.0f, 0.0f, 0.0f}, way[3], now;
    int i, pulling = 0;
    if (extra <= 0.0f) return 0.0f;
    mg_body(s, body);
    for (i = 0; i < 2; ++i) {
        if (s->hook[i].phase != MG_HOOK_ATTACHED || !s->hook[i].reeling) continue;
        mg_toward(body, s->hook[i].anchor, to);
        mg_add(sum, to, 1.0f);
        pulling = 1;
    }
    mg_set(way, s->vel[0], s->vel[1], 0.0f);
    sum[2] = 0.0f;
    if (!pulling || mg_unit(sum) < 0.2f || mg_unit(way) < 3.0f) return extra;
    now = mg_dot(way, sum);
    if (mg_dot(wish, sum) >= now) return extra; /* Back toward the hook */
    return extra * mg_smooth(MG_ACROSS_END, MG_ACROSS, now);
}

static void mg_step_air(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, float acc[3], float h_sec) {
    float wish[3], amount, body[3], flat[3], speed;
    const int hooked = s->hook[0].phase == MG_HOOK_ATTACHED || s->hook[1].phase == MG_HOOK_ATTACHED;
    const float control = hooked ? in->cable_control_extra : in->air_control_extra;
    const float base = 1.0f + fminf(control, 0.0f); /* 1, or less for less than the preset */
    float hands = 1.0f, extra;
    s->phase = hooked ? MG_CABLE : MG_AIR;
    acc[2] -= p->gravity * (in->crouch_held && !hooked && !p->earned_speed ? 1.8f : 1.0f);

    /* Steering turns the flight and keeps its speed; pushing only helps slow flight along */
    mg_wish(in, wish, &amount);
    extra = mg_extra_control(s, wish, control);
    if (hooked) { /* The cable decides and the stick bends the way there, unless it asks for quite another way */
        const float level = hypotf(s->vel[0], s->vel[1]);
        const float same = level > 5.0f ? mg_dot(s->vel, wish) / level : 1.0f;
        const float share = p->cable_steering + (1.0f - p->cable_steering) * MG_CONTROL_SHARE * extra; /* More control also gives less of it up */
        hands = share + (1.0f - share) * (1.0f - mg_smooth(0.3f, 0.8f, same));
    }
    if (amount > 0.05f) {
        const float limit = hooked ? 0.6f * p->top_speed : fmaxf(14.0f, 1.3f * p->run_speed);
        const float along = mg_dot(s->vel, wish);
        mg_set(flat, s->vel[0], s->vel[1], 0.0f);
        speed = mg_len(flat);
        if (along > -0.6f * speed) {
            mg_turn(flat, wish, hands * p->air_steering * MG_DEG * amount * h_sec * (base + extra));
            s->vel[0] = flat[0];
            s->vel[1] = flat[1];
        }
        {
            const float push = hands * p->air_push * amount * mg_clamp((limit - along) / 4.0f, 0.0f, 1.0f);
            float stick[3] = {0.0f, 0.0f, 0.0f};
            mg_add(p->earned_speed ? stick : acc, wish, push * base);
            if (extra > 0.0f) { /* Only across the flight, where it turns and adds no speed; slow flight gets all of it */
                float way[3], more[3], ahead;
                mg_copy(way, s->vel);
                speed = mg_unit(way);
                mg_copy(more, wish);
                ahead = mg_dot(more, way);
                if (ahead > 0.0f) mg_add(more, way, -ahead * mg_smooth(0.5f * p->run_speed, p->run_speed, speed));
                mg_add(p->earned_speed ? stick : acc, more, push * extra);
            }
            if (p->earned_speed) {
                mg_only_bend(s, stick);
                mg_add(acc, stick, 1.0f);
            }
        }
    }

    if (p->precision > 0.0f && !hooked && !s->gas_on && !in->crouch_held) { /* The stick places you: released it stops you, across it takes the rest of the old way out */
        float brake[3];
        mg_set(brake, s->vel[0], s->vel[1], 0.0f);
        mg_add(brake, wish, -fmaxf(0.0f, mg_dot(brake, wish)) * mg_smooth(0.05f, 0.4f, amount));
        speed = mg_unit(brake);
        mg_add(acc, brake, -p->precision * 0.7f * p->air_push * mg_smooth(0.0f, 3.0f, speed) * (1.0f + (base - 1.0f) * mg_smooth(0.05f, 0.4f, amount)));
    }
    if (in->auto_hooks && !hooked) { /* Without hooks to let go of, the stick is the brake: released or pulled back */
        mg_set(flat, s->vel[0], s->vel[1], 0.0f);
        speed = mg_unit(flat);
        if (speed > 3.0f && (s->auto_idle > 0.2f || (amount > 0.25f && mg_dot(flat, wish) < -0.5f)))
            mg_add(acc, flat, -MG_AUTO_BRAKE * p->top_speed * mg_smooth(3.0f, 10.0f, speed));
    }

    mg_body(s, body);
    mg_cable_lengths(p, in, s, body, h_sec);
    mg_add(s->vel, acc, h_sec);
    speed = mg_len(s->vel);
    if (speed > 0.01f) {
        const float share = speed / p->top_speed;
        float slower = p->earned_speed ? mg_run_down(p, speed, h_sec) : speed * expf(-p->air_resistance * share * h_sec);
        if (slower > p->top_speed) slower = p->top_speed + (slower - p->top_speed) * expf(-1.2f * h_sec);
        mg_set(s->vel, s->vel[0] * slower / speed, s->vel[1] * slower / speed, s->vel[2] * slower / speed);
    }
    if (in->cable_bounce > 0.0f) mg_spring(p, in, s, body, h_sec);
    mg_foresee(p, in, s, body);
    s->fall_speed = fmaxf(0.0f, -s->vel[2]);
    mg_add(body, s->vel, h_sec);
    mg_cable_position(in, s, body);
    mg_move(p, in, s, body);
    mg_body(s, body);
    if (!s->on_ground) mg_cable_velocity(p, in, s, body, h_sec);
}

static void mg_help_camera(const mg_params_t* p, const mg_input_t* in, mg_state_t* s, float h_sec) {
    const float fast = hypotf(s->vel[0], s->vel[1]);
    float off;
    s->look_idle = in->looking ? 0.0f : s->look_idle + h_sec;
    if (p->camera_help <= 0.0f || s->look_idle < 0.5f || s->on_ground || in->wish_forward < -0.2f) return;
    off = atan2f(-s->vel[0], s->vel[1]) - in->cam_yaw_rad - s->camera_yaw_delta_rad;
    off = atan2f(sinf(off), cosf(off));
    if (fabsf(off) > 2.2f) return; /* Flying backward on purpose */
    s->camera_yaw_delta_rad += off * (1.0f - expf(-3.0f * p->camera_help * h_sec)) * mg_smooth(6.0f, 20.0f, fast) * mg_smooth(0.5f, 1.2f, s->look_idle);
}

void mg_state_init(mg_state_t* s) {
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->phase = MG_AIR;
    s->gas = 1000.0f; /* Full, whatever the tank holds */
    s->ground_gap = MG_FAR;
}

void mg_step(const mg_params_t* params, const mg_input_t* input, const mg_state_t* in_state, mg_state_t* out) {
    mg_params_t p;
    mg_input_t in;
    mg_state_t s;
    float from[3], dt, h_sec;
    int i, k, steps;
    if (!out) return;
    if (in_state) s = *in_state;
    else mg_state_init(&s);
    s.events = s.hook[0].events = s.hook[1].events = 0;
    s.camera_yaw_delta_rad = 0.0f;
    mg_set(s.move_delta, 0.0f, 0.0f, 0.0f);
    if (!params || !input || !isfinite(input->dt_sec) || input->dt_sec <= 0.0f) {
        *out = s;
        return;
    }
    p = *params;
    mg_params_sanitize(&p);
    in = *input;
    if (in.auto_hooks) {
        mg_auto_params(&p);
        in.reel_held = 0;
        in.auto_release = 1;
        in.auto_look = isfinite(in.auto_look) ? mg_clamp(in.auto_look, 0.0f, 1.0f) : MG_AUTO_LOOK;
    }
    if (mg_usable(in.pos)) mg_copy(s.pos, in.pos);
    if (mg_usable(in.vel)) mg_copy(s.vel, in.vel);
    if (!mg_usable(s.pos)) mg_set(s.pos, 0.0f, 0.0f, 0.0f);
    if (!mg_usable(s.vel)) mg_set(s.vel, 0.0f, 0.0f, 0.0f);
    in.wish_forward = isfinite(in.wish_forward) ? mg_clamp(in.wish_forward, -1.0f, 1.0f) : 0.0f;
    in.wish_right = isfinite(in.wish_right) ? mg_clamp(in.wish_right, -1.0f, 1.0f) : 0.0f;
    if (!isfinite(in.cam_yaw_rad)) in.cam_yaw_rad = 0.0f;
    in.cam_pitch_rad = isfinite(in.cam_pitch_rad) ? mg_clamp(in.cam_pitch_rad, -1.55f, 1.55f) : 0.0f;
    in.hook_steer = isfinite(in.hook_steer) ? mg_clamp(in.hook_steer, 0.0f, 1.0f) : 0.0f;
    in.air_control_extra = isfinite(in.air_control_extra) ? mg_clamp(in.air_control_extra, -1.0f, MG_CONTROL_MAX - 1.0f) : 0.0f;
    in.cable_control_extra = isfinite(in.cable_control_extra) ? mg_clamp(in.cable_control_extra, -1.0f, MG_CONTROL_MAX - 1.0f) : 0.0f;
    in.cable_bounce = isfinite(in.cable_bounce) ? mg_clamp(in.cable_bounce, 0.0f, 1.0f) : 0.0f;
    in.fall_brake = isfinite(in.fall_brake) ? mg_clamp(in.fall_brake, 0.0f, 1.0f) : 0.0f;
    mg_copy(from, s.pos);
    s.gas = isfinite(s.gas) ? mg_clamp(s.gas, 0.0f, p.gas_tank) : p.gas_tank;
    s.speed = mg_len(s.vel);
    dt = fminf(in.dt_sec, 0.1f);

    if (in.safety_abort) {
        for (i = 0; i < 2; ++i) {
            mg_let_go(&s.hook[i], MG_RELEASE_ABORT, 0.0f);
            s.hook[i].wants = s.hook[i].latched = s.hook[i].aim_valid = 0;
            s.hook[i].was_held = in.hook_held[i] != 0;
        }
        s.both_was = in.both_held != 0;
        s.both_on = s.auto_flying = 0;
        s.gas_on = 0;
        *out = s;
        return;
    }

    if (in.on_ground >= 0) {
        const int down = in.on_ground && s.ground_lock <= 0.0f;
        if (down && !s.on_ground && s.ready) mg_land(&s);
        if (!down && s.on_ground && s.ground_lock <= 0.0f) s.coyote = MG_COYOTE;
        s.on_ground = down;
    }
    s.ready = 1;
    if (in.wall_speed > 0.0f && isfinite(in.wall_speed) && mg_usable(in.wall_normal)) {
        float n[3];
        mg_copy(n, in.wall_normal);
        if (mg_unit(n) > 0.1f) mg_touch_wall(&p, &s, n, in.wall_speed, sqrtf(s.speed * s.speed + in.wall_speed * in.wall_speed));
    }
    if ((in.auto_hooks != 0) != s.auto_was) { /* Neither way of flying keeps the hooks of the other */
        s.auto_was = in.auto_hooks != 0;
        s.auto_flying = s.both_on = 0;
        s.auto_started = !s.on_ground;
        s.auto_idle = 1.0f;
        s.auto_pull = 1.0f;
        for (i = 0; i < 2; ++i) s.hook[i].wants = s.hook[i].latched = 0;
    }
    if (in.auto_hooks) { /* Buttons held through the switch must not count as pressed after it */
        for (i = 0; i < 2; ++i) s.hook[i].was_held = in.hook_held[i] != 0;
        s.both_was = in.both_held != 0;
    } else {
        mg_hook_buttons(&p, &in, &s, dt);
    }
    if (in.jump_pressed) s.jump_buffer = MG_JUMP_BUFFER;

    steps = (int)ceilf(dt / MG_SUB_DT - 0.01f);
    if (steps < 1) steps = 1;
    h_sec = dt / (float)steps;
    for (k = 0; k < steps; ++k) {
        float acc[3] = {0.0f, 0.0f, 0.0f};
        float body[3];
        mg_params_t now = p; /* Automatic flight adjusts it from step to step */
        const float level = s.pos[2], had = mg_len(s.vel), left = p.earned_speed ? mg_run_down(&p, had, h_sec) : had;
        const float most = p.earned_speed ? mg_energy(&p, &in, &s, level) - 0.5f * (had - left) * (had + left) : 0.0f; /* What the air takes stays gone */
        const float sank = s.vel[2];
        const int stood = s.on_ground;
        const uint32_t events = s.events;
        s.speed = mg_len(s.vel);
        s.look_climb += (mg_look_share(&in, 38.0f) - s.look_climb) * (1.0f - expf(-5.0f * h_sec));
        if (in.auto_hooks) {
            mg_input_t aim;
            mg_auto(&now, &in, &s, &aim, h_sec);
            mg_step_hooks(&now, &aim, &s, h_sec);
        } else {
            mg_step_hooks(&now, &in, &s, h_sec);
        }
        mg_break_fall(&in, &s, h_sec);
        mg_steer_momentum(&in, &s, h_sec);
        mg_try_jump(&now, &in, &s);
        mg_ledge(&now, &in, &s, h_sec);
        mg_gas(&now, &in, &s, acc, h_sec, k == 0);
        mg_body(&s, body);
        if (in.cable_blocking) {
            mg_winch(&now, &in, &s, body, acc, h_sec);
        } else {
            float pull[3] = {0.0f, 0.0f, 0.0f};
            mg_winch(&now, &in, &s, body, pull, h_sec);
            mg_add(acc, pull, 1.0f);
            mg_slip_along(&now, &in, &s, body, pull, acc, h_sec);
        }
        if (s.on_ground && (s.hook[0].reeling || s.hook[1].reeling) && (acc[2] > 0.0f || hypotf(acc[0], acc[1]) > 10.0f)) {
            s.on_ground = 0; /* The winch lifts off with a small hop, so feet never drag, also toward a hook lower down */
            s.vel[2] = fmaxf(s.vel[2], 5.0f);
            s.ground_lock = 0.15f;
        }
        if (s.on_ground) mg_step_ground(&now, &in, &s, h_sec);
        else mg_step_air(&now, &in, &s, acc, h_sec);
        if (p.earned_speed && !stood && !s.on_ground && !s.gas_on && !s.hook[0].reeling && !s.hook[1].reeling &&
            !(s.events & ~events & (MG_EVENT_JUMPED | MG_EVENT_WALL_KICK | MG_EVENT_GAS_BURST))) {
            /* Where a swing turns, one step drops it by less than a position can tell, and it would stick there. The speed can tell.
               What a stretching cable holds is as coarse, so there the most that rounding can hide goes for all of it */
            const float drop = -0.5f * (sank + s.vel[2]) * h_sec, seen = level - s.pos[2];
            float unseen = 0.0f;
            if (had < 0.5f && in.cable_bounce > 0.0f) unseen = 1e-4f;
            else if (had < 0.5f && drop > seen && drop - seen < 1e-4f) unseen = drop - seen;
            mg_no_more(&p, &in, &s, level, most + p.gravity * unseen);
        }
        if (in.on_ground < 0 && s.on_ground && s.ground_gap > 0.15f) {
            s.on_ground = 0;
            s.coyote = MG_COYOTE;
        }
        s.coyote = fmaxf(0.0f, s.coyote - h_sec);
        s.jump_buffer = fmaxf(0.0f, s.jump_buffer - h_sec);
        s.ground_lock = fmaxf(0.0f, s.ground_lock - h_sec);
        s.kick_wait = fmaxf(0.0f, s.kick_wait - h_sec);
        s.wall_near = fmaxf(0.0f, s.wall_near - h_sec);
        s.wall_event_wait = fmaxf(0.0f, s.wall_event_wait - h_sec);
        mg_help_camera(&now, &in, &s, h_sec);
        if (!mg_usable(s.vel) || !mg_usable(s.pos)) { /* A host ray gone wrong must not spread */
            mg_copy(s.pos, from);
            mg_set(s.vel, 0.0f, 0.0f, 0.0f);
        }
    }
    if ((in.both_held || in.both_pressed) && (s.hook[0].phase != MG_HOOK_READY || s.hook[1].phase != MG_HOOK_READY)) {
        s.hook[0].events &= ~(uint32_t)MG_HOOK_MISSED; /* One of the two is enough */
        s.hook[1].events &= ~(uint32_t)MG_HOOK_MISSED;
    }
    s.speed = mg_len(s.vel);
    for (i = 0; i < 3; ++i) s.move_delta[i] = s.pos[i] - from[i];
    *out = s;
}
