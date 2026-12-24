/*
 * rope_swing.c - Swing from buildings, walls and ledges on a line.
 *
 * Reasoning behind the shape of this file and the numbers in it: ../DESIGN.md
 */

#include "rope_swing.h"

#include <math.h>
#include <string.h>

#define RS_PI             3.14159265358979323846f
#define RS_DEG            (RS_PI / 180.0f)
#define RS_MAX_DT         0.1f
#define RS_SUB_DT         (1.0f / 240.0f)
#define RS_HEAD_ROOM      0.7f    /* Body point to top of head (m) */
#define RS_FLOOR_NZ       0.65f   /* Surfaces steeper than this are walls */
#define RS_COORD_LIMIT    1.0e6f

#define RS_SEARCH_PERIOD  (1.0f / 12.0f)
#define RS_REGRAB_DELAY   0.25f   /* After the line drops by itself with the button still held (s) */
#define RS_LINE_GRACE     0.20f   /* Blocked or missing anchor is forgiven this long (s) */
#define RS_MIN_RISE       3.0f    /* Anchor must be at least this far above the body (m) */
#define RS_MIN_LINE       3.5f
#define RS_MAX_TURN       4.0f    /* Automatic anchors never whip the body around faster than this (rad/s) */
#define RS_AIR_PUSH       0.45f   /* Share of `acceleration` available without a line */
#define RS_BOOST_TIME     0.12f   /* Release boost is spread over this long (s) */
#define RS_COYOTE         0.12f
#define RS_JUMP_BUFFER    0.15f
#define RS_DIVE_RATE      110.0f  /* Bend into the arc at swing_depth = 1 (deg/s) */
#define RS_LINE_JUMP_WAIT 0.45f   /* After jumping off with the button still held (s) */
#define RS_WALL_GRACE     0.15f   /* A wall still counts as touched this long, for late jumps (s) */
#define RS_WALL_KICK_WAIT 0.25f   /* Between two wall kicks (s) */
#define RS_SLIDE_FACTOR   1.25f   /* Landing faster than this times run speed slides */

/* ---- Small vector helpers --------------------------------------------------------------- */

static float rs_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static float rs_smooth(float edge0, float edge1, float x) {
    const float t = rs_clampf((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static float rs_dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static float rs_len(const float v[3]) {
    return sqrtf(rs_dot(v, v));
}

static void rs_copy(float dst[3], const float src[3]) {
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
}

static void rs_add_scaled(float v[3], const float d[3], float s) {
    v[0] += d[0] * s;
    v[1] += d[1] * s;
    v[2] += d[2] * s;
}

static float rs_normalize(float v[3]) {
    const float len = rs_len(v);
    if (len < 1e-6f) {
        v[0] = v[1] = v[2] = 0.0f;
        return 0.0f;
    }
    v[0] /= len;
    v[1] /= len;
    v[2] /= len;
    return len;
}

static int rs_usable3(const float v[3]) {
    int i;
    for (i = 0; i < 3; ++i) {
        if (!isfinite(v[i]) || fabsf(v[i]) > RS_COORD_LIMIT) {
            return 0;
        }
    }
    return 1;
}

static float rs_wrap_angle(float a) {
    a = fmodf(a + RS_PI, 2.0f * RS_PI);
    return a < 0.0f ? a + RS_PI : a - RS_PI;
}

/* Rotate unit-plane vector `v` toward unit vector `to` about unit `axis`, at most `max_rad`. */
static float rs_turn_toward(float v[3], const float to[3], const float axis[3], float max_rad) {
    float side[3];
    float angle, c, s, x, y;
    const float len = rs_len(v);
    int i;
    side[0] = axis[1] * v[2] - axis[2] * v[1];
    side[1] = axis[2] * v[0] - axis[0] * v[2];
    side[2] = axis[0] * v[1] - axis[1] * v[0];
    x = rs_dot(v, to);
    y = rs_dot(side, to);
    angle = rs_clampf(atan2f(y, x), -max_rad, max_rad);
    c = cosf(angle);
    s = sinf(angle);
    for (i = 0; i < 3; ++i) {
        v[i] = v[i] * c + side[i] * s;
    }
    {
        const float now = rs_len(v);
        if (now > 1e-6f) {
            for (i = 0; i < 3; ++i) {
                v[i] *= len / now;
            }
        }
    }
    return angle;
}

/* ---- Settings ---------------------------------------------------------------------------- */

#define RS_F(field, label, unit, group, lo, hi, help) \
    { #field, label, unit, help, RS_SETTING_FLOAT, group, offsetof(rs_params_t, field), lo, hi, NULL }

static const rs_setting_t k_settings[] = {
    RS_F(top_speed, "Top speed", "m/s", RS_GROUP_MAIN, 12.0f, 100.0f,
         "Speed that holding forward can reach. Steep dives may pass it and ease back."),
    RS_F(acceleration, "Acceleration", "m/s2", RS_GROUP_MAIN, 0.0f, 40.0f,
         "How hard holding a direction pushes you along the swing."),
    RS_F(air_resistance, "Air resistance", "/s", RS_GROUP_MAIN, 0.0f, 0.6f,
         "Share of your speed lost every second at top speed. Lower keeps momentum longer."),
    RS_F(gravity, "Gravity", "m/s2", RS_GROUP_MAIN, 6.0f, 40.0f,
         "Higher feels heavier and swings quicker. Lower gives more hang time."),
    RS_F(line_reach, "Line reach", "m", RS_GROUP_MAIN, 15.0f, 120.0f,
         "Farthest anchor the line can catch."),
    RS_F(steering, "Swing steering", "deg/s", RS_GROUP_MAIN, 0.0f, 240.0f,
         "How fast a swing turns toward the direction you hold. Costs no speed."),
    RS_F(swing_depth, "Swing depth", "", RS_GROUP_MAIN, 0.0f, 1.0f,
         "0 skims forward on a loose line. 1 dives into deep, weighty arcs."),
    RS_F(release_boost, "Release boost", "m/s", RS_GROUP_MAIN, 0.0f, 20.0f,
         "Extra throw for letting go on the way up. Look up for height, level for distance."),
    { "toggle_swing", "Press to swing, press to let go", "", "Off: hold the button to stay on the line.",
      RS_SETTING_TOGGLE, RS_GROUP_MAIN, offsetof(rs_params_t, toggle_swing), 0.0f, 1.0f, NULL },
    { "anchor_mode", "Anchors", "", "Automatic finds a good spot ahead. Aimed only uses what you point at.",
      RS_SETTING_CHOICE, RS_GROUP_MAIN, offsetof(rs_params_t, anchor_mode), 0.0f, 1.0f, "Automatic|Aimed" },

    RS_F(ground_clearance, "Ground clearance", "m", RS_GROUP_LINE, 0.0f, 12.0f,
         "Room kept under your feet at the bottom. The line reels in to make it."),
    RS_F(line_shorten, "Shorten line", "of length", RS_GROUP_LINE, 0.0f, 0.6f,
         "Share of the line pulled in during a swing. More gives tighter, quicker arcs."),
    RS_F(reel_speed, "Reel speed", "m/s", RS_GROUP_LINE, 0.0f, 30.0f,
         "How fast the line shortens. 0 keeps its length fixed, so low swings can touch the ground."),
    RS_F(momentum_kept, "Fall speed kept", "", RS_GROUP_LINE, 0.0f, 1.0f,
         "Share of falling speed the line turns into swing speed when it pulls tight."),
    RS_F(street_centering, "Straighten swings", "", RS_GROUP_LINE, 0.0f, 1.0f,
         "0 swings right under the anchor, into its wall. 1 keeps you going straight ahead."),
    RS_F(line_jump, "Jump off the line", "m/s", RS_GROUP_LINE, 0.0f, 20.0f,
         "Upward kick for pressing jump on the line. Weaker until you have fallen again."),
    RS_F(search_width, "Search width", "deg", RS_GROUP_LINE, 5.0f, 90.0f,
         "How far to each side Automatic looks for anchors."),
    { "auto_release", "Let go over the top", "", "Releases by itself when you rise above the anchor.",
      RS_SETTING_TOGGLE, RS_GROUP_LINE, offsetof(rs_params_t, auto_release), 0.0f, 1.0f, NULL },

    RS_F(air_steering, "Air steering", "deg/s", RS_GROUP_BODY, 0.0f, 240.0f,
         "How fast your flight turns toward the direction you hold. Costs no speed."),
    RS_F(run_speed, "Run speed", "m/s", RS_GROUP_BODY, 3.0f, 20.0f, "Top speed on foot."),
    RS_F(jump_speed, "Jump speed", "m/s", RS_GROUP_BODY, 3.0f, 20.0f, "Upward speed of a jump."),
    RS_F(wall_kick, "Wall kick", "m/s", RS_GROUP_BODY, 0.0f, 20.0f,
         "Push away from a wall for pressing jump against it. 0 turns wall kicks off."),
    RS_F(slide_friction, "Slide braking", "m/s2", RS_GROUP_BODY, 2.0f, 40.0f,
         "How quickly a slide after a fast landing slows down."),
    RS_F(camera_help, "Camera help", "", RS_GROUP_BODY, 0.0f, 1.0f,
         "Drifts the view toward where you are going while you are not looking around. 0 is off."),
};

#define RS_SETTING_COUNT ((int)(sizeof(k_settings) / sizeof(k_settings[0])))

typedef struct rs_preset {
    const char* name;
    const char* key;
    const char* help;
    rs_params_t params;
} rs_preset_t;

/* top accel drag grav reach steer depth boost toggle mode | clear shorten reel kept centre linejump width auto |
   air run jump wallkick slide camera */
static const rs_preset_t k_presets[RS_PRESET_COUNT] = {
    { "Relaxed", "relaxed", "Easy, floaty and forgiving. The default.",
      { 27.0f, 9.0f, 0.10f, 16.0f, 45.0f, 80.0f, 0.5f, 4.0f, 0, RS_ANCHOR_AUTO,
        3.0f, 0.0f, 9.0f, 0.90f, 0.80f, 7.0f, 55.0f, 1,
        75.0f, 8.0f, 8.0f, 7.5f, 11.0f, 0.35f } },
    { "Lively", "lively", "Quicker and springier, still easy to steer.",
      { 36.0f, 13.0f, 0.10f, 20.0f, 52.0f, 100.0f, 0.5f, 6.0f, 0, RS_ANCHOR_AUTO,
        2.5f, 0.0f, 12.0f, 0.90f, 0.80f, 8.5f, 55.0f, 1,
        90.0f, 9.0f, 9.5f, 9.0f, 13.0f, 0.40f } },
    { "Heavy", "heavy", "Strong gravity and little help. Speed comes from height and timing.",
      { 40.0f, 3.0f, 0.05f, 24.0f, 50.0f, 50.0f, 0.8f, 2.0f, 0, RS_ANCHOR_AUTO,
        2.0f, 0.0f, 10.0f, 1.0f, 0.65f, 6.0f, 50.0f, 1,
        35.0f, 7.0f, 8.5f, 7.5f, 9.0f, 0.25f } },
    { "Swift", "swift", "Long lines and high speed.",
      { 52.0f, 18.0f, 0.09f, 22.0f, 68.0f, 100.0f, 0.5f, 9.0f, 0, RS_ANCHOR_AUTO,
        3.0f, 0.05f, 16.0f, 0.95f, 0.85f, 10.0f, 50.0f, 1,
        90.0f, 10.0f, 11.0f, 11.0f, 14.0f, 0.45f } },
    { "Rocket", "rocket", "Very fast. Hold on.",
      { 78.0f, 28.0f, 0.08f, 26.0f, 95.0f, 110.0f, 0.5f, 14.0f, 0, RS_ANCHOR_AUTO,
        4.0f, 0.05f, 24.0f, 1.0f, 0.90f, 13.0f, 45.0f, 1,
        100.0f, 12.0f, 14.0f, 14.0f, 18.0f, 0.50f } },
    { "Custom", "custom", "Your own settings.",
      { 27.0f, 9.0f, 0.10f, 16.0f, 45.0f, 80.0f, 0.5f, 4.0f, 0, RS_ANCHOR_AUTO,
        3.0f, 0.0f, 9.0f, 0.90f, 0.80f, 7.0f, 55.0f, 1,
        75.0f, 8.0f, 8.0f, 7.5f, 11.0f, 0.35f } },
};

static const rs_preset_t* rs_preset_at(rs_preset_id_t preset) {
    const int i = (int)preset;
    return &k_presets[(i >= 0 && i < RS_PRESET_COUNT) ? i : RS_PRESET_RELAXED];
}

const rs_setting_t* rs_settings(int* out_count) {
    if (out_count) {
        *out_count = RS_SETTING_COUNT;
    }
    return k_settings;
}

float rs_setting_get(const rs_params_t* params, const rs_setting_t* s) {
    if (!params || !s) {
        return 0.0f;
    }
    if (s->kind == RS_SETTING_FLOAT) {
        return *(const float*)(const void*)((const char*)params + s->offset);
    }
    return (float)*(const int*)(const void*)((const char*)params + s->offset);
}

void rs_setting_set(rs_params_t* params, const rs_setting_t* s, float value) {
    if (!params || !s) {
        return;
    }
    if (!isfinite(value)) {
        value = rs_setting_get(&k_presets[RS_PRESET_RELAXED].params, s);
    }
    value = rs_clampf(value, s->min_value, s->max_value);
    if (s->kind == RS_SETTING_FLOAT) {
        *(float*)(void*)((char*)params + s->offset) = value;
    } else {
        *(int*)(void*)((char*)params + s->offset) = (int)(value + 0.5f);
    }
}

void rs_params_sanitize(rs_params_t* params) {
    int i;
    if (!params) {
        return;
    }
    for (i = 0; i < RS_SETTING_COUNT; ++i) {
        rs_setting_set(params, &k_settings[i], rs_setting_get(params, &k_settings[i]));
    }
}

const char* rs_preset_name(rs_preset_id_t preset) { return rs_preset_at(preset)->name; }
const char* rs_preset_key(rs_preset_id_t preset)  { return rs_preset_at(preset)->key; }
const char* rs_preset_help(rs_preset_id_t preset) { return rs_preset_at(preset)->help; }

int rs_preset_from_name(const char* name, rs_preset_id_t* out_preset) {
    int i;
    if (!name || !out_preset) {
        return 0;
    }
    for (i = 0; i < RS_PRESET_COUNT; ++i) {
        const char* a = name;
        const char* b = k_presets[i].key;
        while (*a && *b && ((*a >= 'A' && *a <= 'Z') ? *a + 32 : *a) == *b) {
            ++a;
            ++b;
        }
        if (*a == '\0' && *b == '\0') {
            *out_preset = (rs_preset_id_t)i;
            return 1;
        }
    }
    return 0;
}

void rs_params_defaults(rs_preset_id_t preset, rs_params_t* out_params) {
    if (out_params) {
        *out_params = rs_preset_at(preset)->params;
    }
}

const char* rs_phase_name(rs_phase_t phase) {
    switch (phase) {
    case RS_GROUND: return "GROUND";
    case RS_SLIDE:  return "SLIDE";
    case RS_AIR:    return "AIR";
    case RS_SWING:  return "SWING";
    default:        return "AIR";
    }
}

const char* rs_release_reason_name(rs_release_reason_t reason) {
    switch (reason) {
    case RS_RELEASE_BUTTON:    return "Let go";
    case RS_RELEASE_JUMP:      return "Jump";
    case RS_RELEASE_OVER_TOP:  return "Over the top";
    case RS_RELEASE_BLOCKED:   return "Line blocked";
    case RS_RELEASE_NO_ANCHOR: return "Anchor gone";
    case RS_RELEASE_ABORT:     return "Cancelled";
    default:                   return "None";
    }
}

/* ---- World queries ------------------------------------------------------------------------ */

static int rs_ray(const rs_input_t* in, const float origin[3], const float dir[3], float dist, rs_raycast_hit_t* hit) {
    memset(hit, 0, sizeof(*hit));
    if (!in->raycast || !(dist > 0.0f)) {
        return 0;
    }
    if (!in->raycast(origin, dir, dist, hit, in->raycast_ctx) || !hit->hit) {
        hit->hit = 0;
        return 0;
    }
    if (!rs_usable3(hit->point) || !rs_usable3(hit->normal) || !isfinite(hit->distance_m) ||
        hit->distance_m < 0.0f || hit->distance_m > dist + 0.01f || rs_normalize(hit->normal) < 1e-3f) {
        hit->hit = 0;
        return 0;
    }
    return 1;
}

static int rs_ray_clear(const rs_input_t* in, const float from[3], const float to[3]) {
    rs_raycast_hit_t hit;
    float d[3];
    float len;
    d[0] = to[0] - from[0];
    d[1] = to[1] - from[1];
    d[2] = to[2] - from[2];
    len = rs_normalize(d);
    return !rs_ray(in, from, d, len, &hit);
}

/* Height of the floor under a point, or `fallback` when nothing is below. */
static float rs_floor_below(const rs_input_t* in, const float from[3], float reach, float fallback) {
    static const float down[3] = { 0.0f, 0.0f, -1.0f };
    rs_raycast_hit_t hit;
    return rs_ray(in, from, down, reach, &hit) ? hit.point[2] : fallback;
}

static void rs_flat_dir(float yaw, float out[3]) {
    out[0] = -sinf(yaw);
    out[1] = cosf(yaw);
    out[2] = 0.0f;
}

/* Horizontal direction the player means to go: mostly the view, a little the current flight. */
static void rs_travel_dir(const rs_input_t* in, const float vel[3], float out[3]) {
    float flat[3];
    float speed;
    rs_flat_dir(in->cam_yaw_rad, out);
    flat[0] = vel[0];
    flat[1] = vel[1];
    flat[2] = 0.0f;
    speed = rs_normalize(flat);
    if (rs_dot(flat, out) > 0.0f) {
        rs_add_scaled(out, flat, 0.4f * rs_clampf(speed / 15.0f, 0.0f, 1.0f));
        rs_normalize(out);
    }
}

/* Move the swing center from the wall toward the line of travel. */
static void rs_place_pivot(rs_anchor_t* a, const float body[3], const float travel[3], float centering) {
    const float rx = a->point[0] - body[0];
    const float ry = a->point[1] - body[1];
    const float along = rx * travel[0] + ry * travel[1];
    a->pivot[0] = a->point[0] - (rx - along * travel[0]) * centering;
    a->pivot[1] = a->point[1] - (ry - along * travel[1]) * centering;
    a->pivot[2] = a->point[2];
}

/*
 * Fill pivot and score for a surface point. Returns 0 if it cannot carry a swing.
 * Each part of the score is about 0..1 so the weights below can be read directly.
 */
static int rs_rate_anchor(const rs_params_t* p, const rs_input_t* in, const float body[3], const float vel[3],
                          const float travel[3], float turn_share, rs_anchor_t* a) {
    float rel[3];
    float low[3], far_side[3];
    float rise, ahead, dist, angle, bottom, floor_z, ideal, facing, whip;
    rise = a->point[2] - body[2];
    if (rise < RS_MIN_RISE) {
        return 0;
    }
    rs_place_pivot(a, body, travel, p->street_centering);
    rel[0] = a->pivot[0] - body[0];
    rel[1] = a->pivot[1] - body[1];
    rel[2] = rise;
    dist = rs_len(rel);
    ahead = rel[0] * travel[0] + rel[1] * travel[1];
    if (dist < RS_MIN_LINE || ahead < -1.0f) {
        return 0;
    }
    whip = rs_len(vel) / dist;
    if (whip > RS_MAX_TURN && p->anchor_mode != RS_ANCHOR_AIMED) {
        return 0; /* Far too short for this speed; a better one comes up in a moment */
    }

    /* Lowest point of the swing, raised to the clearance the line will reel in for. */
    low[0] = a->pivot[0];
    low[1] = a->pivot[1];
    low[2] = a->pivot[2] - 0.5f;
    floor_z = rs_floor_below(in, low, dist + 40.0f, -RS_COORD_LIMIT);
    bottom = fmaxf(a->pivot[2] - dist, floor_z + RS_BODY_HEIGHT + p->ground_clearance);
    if (a->pivot[2] - bottom < RS_MIN_LINE) {
        return 0;
    }

    angle  = atan2f(fmaxf(ahead, 0.0f), rise) / RS_DEG;  /* 0 = straight overhead */
    ideal  = fminf(p->line_reach * 0.75f, 20.0f + 0.45f * rs_len(vel));
    facing = -(a->normal[0] * travel[0] + a->normal[1] * travel[1]); /* 1 = wall square in the way */

    a->score  = 1.5f * (1.0f - fminf(fabsf(angle - 50.0f) / 40.0f, 1.5f));
    a->score += 1.0f * (1.0f - fminf(fabsf(dist - ideal) / ideal, 1.5f));
    a->score += 0.8f * (1.0f - turn_share);
    a->score -= 1.6f * rs_smooth(0.4f, 0.9f, facing);
    a->score -= 1.2f * rs_smooth(1.6f, RS_MAX_TURN, whip);

    low[2] = bottom;
    far_side[0] = a->pivot[0] + travel[0] * (a->pivot[2] - bottom) * 0.7f;
    far_side[1] = a->pivot[1] + travel[1] * (a->pivot[2] - bottom) * 0.7f;
    far_side[2] = a->pivot[2] - (a->pivot[2] - bottom) * 0.7f;
    if (!rs_ray_clear(in, body, low)) {
        a->score -= 1.0f;
    } else if (!rs_ray_clear(in, low, far_side)) {
        a->score -= 0.6f;
    }
    return 1;
}

static int rs_pick_anchor(const rs_params_t* p, const rs_input_t* in, const float body[3], const float vel[3],
                          rs_anchor_t* best) {
    static const float k_side[9] = { 0.0f, 0.16f, -0.16f, 0.36f, -0.36f, 0.64f, -0.64f, 1.0f, -1.0f };
    static const float k_up[6]   = { 24.0f, 34.0f, 44.0f, 54.0f, 64.0f, 75.0f };
    static const float k_aim_ring[9][2] = {
        { 0.0f, 0.0f }, { 3.0f, 0.0f }, { -3.0f, 0.0f }, { 0.0f, 3.0f }, { 0.0f, -3.0f },
        { 6.0f, 4.0f }, { -6.0f, 4.0f }, { 6.0f, -4.0f }, { -6.0f, -4.0f } };
    float travel[3];
    int found = 0;
    int i, j;
    memset(best, 0, sizeof(*best));
    rs_travel_dir(in, vel, travel);

    if (in->anchor_hook) {
        rs_anchor_t own;
        int answer;
        memset(&own, 0, sizeof(own));
        own.normal[2] = -1.0f;
        own.pivot[0] = own.pivot[1] = own.pivot[2] = NAN;
        answer = in->anchor_hook(in, body, &own, in->anchor_ctx);
        if (answer < 0) {
            return 0;
        }
        if (answer > 0 && rs_usable3(own.point)) {
            if (!rs_usable3(own.pivot)) {
                rs_place_pivot(&own, body, travel, p->street_centering);
            }
            own.host_owned = 1;
            *best = own;
            return 1;
        }
    }

    /* What the player points at wins if it can carry a swing at all. */
    for (i = 0; i < 9 + 54; ++i) {
        rs_anchor_t a;
        rs_raycast_hit_t hit;
        float dir[3];
        float yaw, pitch, turn_share, bonus;
        const int aimed = i < 9;
        if (aimed) {
            yaw = in->cam_yaw_rad + k_aim_ring[i][0] * RS_DEG;
            pitch = in->cam_pitch_rad + k_aim_ring[i][1] * RS_DEG;
            turn_share = 0.0f;
            bonus = (p->anchor_mode == RS_ANCHOR_AIMED) ? 3.0f - 0.3f * (float)i : 0.5f - 0.05f * (float)i;
        } else {
            if (p->anchor_mode == RS_ANCHOR_AIMED) {
                break;
            }
            j = i - 9;
            turn_share = fabsf(k_side[j / 6]);
            yaw = in->cam_yaw_rad + k_side[j / 6] * p->search_width * RS_DEG;
            pitch = rs_clampf(k_up[j % 6] * RS_DEG + rs_clampf(in->cam_pitch_rad * 0.4f, -0.17f, 0.35f), 0.2f, 1.45f);
            bonus = 0.0f;
        }
        dir[0] = -sinf(yaw) * cosf(pitch);
        dir[1] = cosf(yaw) * cosf(pitch);
        dir[2] = sinf(pitch);
        if (!rs_ray(in, body, dir, p->line_reach, &hit)) {
            continue;
        }
        memset(&a, 0, sizeof(a));
        rs_copy(a.point, hit.point);
        rs_copy(a.normal, hit.normal);
        if (!rs_rate_anchor(p, in, body, vel, travel, turn_share, &a)) {
            continue;
        }
        a.score += bonus;
        if (in->score_hook) {
            a.score = in->score_hook(&a, in->score_ctx);
            if (!(a.score > -100.0f)) {
                continue;
            }
        }
        if (!found || a.score > best->score) {
            *best = a;
            found = 1;
        }
    }
    return found;
}

/* ---- State changes ------------------------------------------------------------------------ */

static void rs_emit(const rs_input_t* in, rs_state_t* s, rs_event_t event) {
    s->events |= (uint32_t)event;
    if (in->event_hook) {
        in->event_hook(event, s, in->event_ctx);
    }
}

static void rs_body_point(const rs_state_t* s, float out[3]) {
    rs_copy(out, s->pos);
    out[2] += RS_BODY_HEIGHT;
}

static void rs_attach(const rs_input_t* in, rs_state_t* s, const rs_anchor_t* a, const rs_params_t* p) {
    float body[3];
    rs_body_point(s, body);
    if (!rl_attach(&s->line, a->pivot, body)) {
        return;
    }
    s->anchor             = *a;
    s->base_length        = s->line.length;
    s->swing_time_sec     = 0.0f;
    s->blocked_timer      = 0.0f;
    s->lost_timer         = 0.0f;
    s->ground_probe_timer = 0.0f;
    s->boost_timer        = 0.0f;
    s->press_open         = 0;
    s->jump_buffer_timer  = 0.0f; /* A jump pressed before the catch must not undo it */
    if (s->on_ground) {
        /* Step off the ground into the swing instead of being dragged along it. */
        s->vel[2] = fmaxf(s->vel[2], p->jump_speed * 0.6f);
        s->on_ground = 0;
        s->ground_lock_timer = 0.15f;
    }
    s->phase = RS_SWING;
    rs_emit(in, s, RS_EVENT_ATTACHED);
}

static void rs_let_go(const rs_params_t* p, const rs_input_t* in, rs_state_t* s, rs_release_reason_t reason) {
    if (!s->line.active) {
        return;
    }
    rl_release(&s->line);
    s->phase          = RS_AIR;
    s->release_reason = reason;
    s->launch_quality = 0.0f;
    s->regrab_timer   = RS_REGRAB_DELAY;
    if (reason == RS_RELEASE_BUTTON || reason == RS_RELEASE_JUMP || reason == RS_RELEASE_OVER_TOP) {
        /* Best when already climbing: from just past the bottom until nearly vertical. */
        const float speed = rs_len(s->vel);
        const float flat  = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1]);
        const float climb = atan2f(s->vel[2], flat) / RS_DEG;
        float q = rs_smooth(-4.0f, 14.0f, climb) * (1.0f - rs_smooth(60.0f, 88.0f, climb));
        q *= rs_smooth(0.2f, 0.6f, s->swing_time_sec) * rs_smooth(3.0f, 9.0f, speed);
        s->launch_quality = q;
        if (q > 0.05f && p->release_boost > 0.0f) {
            /* Throw along the flight, bent up and toward the view, and fading out near top speed. */
            const float over = speed / (1.3f * p->top_speed);
            const float push = p->release_boost * q * fmaxf(0.0f, 1.0f - over * over);
            float dir[3], look[3];
            rs_copy(dir, s->vel);
            rs_normalize(dir);
            look[0] = -sinf(in->cam_yaw_rad) * cosf(in->cam_pitch_rad);
            look[1] = cosf(in->cam_yaw_rad) * cosf(in->cam_pitch_rad);
            look[2] = sinf(in->cam_pitch_rad);
            if (rs_dot(look, dir) > 0.0f) {
                rs_add_scaled(dir, look, 0.6f);
            }
            dir[2] += 0.3f;
            rs_normalize(dir);
            s->boost_timer = RS_BOOST_TIME;
            s->boost_accel[0] = dir[0] * push / RS_BOOST_TIME;
            s->boost_accel[1] = dir[1] * push / RS_BOOST_TIME;
            s->boost_accel[2] = dir[2] * push / RS_BOOST_TIME;
        }
    }
    rs_emit(in, s, RS_EVENT_RELEASED);
    if (s->launch_quality > 0.5f) {
        rs_emit(in, s, RS_EVENT_LAUNCHED);
    }
}

static void rs_land(const rs_params_t* p, const rs_input_t* in, rs_state_t* s, float down_speed) {
    const float flat = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1]);
    s->on_ground    = 1;
    s->boost_timer  = 0.0f;
    s->impact_speed = down_speed;
    s->land_strength = down_speed < RS_LAND_FIRM ? RS_STRENGTH_LIGHT : down_speed < RS_LAND_HARD ? RS_STRENGTH_FIRM : RS_STRENGTH_HARD;
    s->vel[2]       = 0.0f;
    s->phase        = flat > p->run_speed * RS_SLIDE_FACTOR ? RS_SLIDE : RS_GROUND;
    rs_emit(in, s, RS_EVENT_LANDED);
    if (s->phase == RS_SLIDE) {
        rs_emit(in, s, RS_EVENT_SLIDING);
    }
}

/* ---- Movement ------------------------------------------------------------------------------ */

/* How far the body surface is from the body point along -normal. */
static float rs_support(const float n[3]) {
    const float half = n[2] > 0.0f ? RS_BODY_HEIGHT : RS_HEAD_ROOM;
    return RS_BODY_RADIUS + (half - RS_BODY_RADIUS) * fabsf(n[2]);
}

/*
 * React to a wall. `speed_in` is the speed straight into it, so both speed and angle count, and it
 * has already been taken out of vel. `speed_before` caps the result: a wall never adds speed.
 *   light  keeps everything along the wall
 *   firm   turns part of the hit into a run up the wall, so it never stops you dead
 *   hard   does the same and also bounces off a little
 */
static void rs_hit_wall(const rs_input_t* in, rs_state_t* s, const float normal[3], float speed_in, float speed_before) {
    if (!s->on_ground && speed_in > 4.0f) {
        float after;
        s->vel[2] += 0.35f * speed_in;
        if (speed_in >= RS_WALL_HARD) {
            rs_add_scaled(s->vel, normal, fminf(0.12f * speed_in, 3.0f));
        }
        after = rs_len(s->vel);
        if (after > speed_before) {
            const float k = speed_before / after;
            s->vel[0] *= k;
            s->vel[1] *= k;
            s->vel[2] *= k;
        }
    }
    rs_copy(s->wall_normal, normal);
    s->wall_timer = RS_WALL_GRACE;
    if (speed_in > 3.0f && s->wall_event_timer <= 0.0f) {
        s->wall_event_timer = 0.3f;
        s->wall_speed = speed_in;
        s->wall_strength = speed_in < RS_WALL_FIRM ? RS_STRENGTH_LIGHT : speed_in < RS_WALL_HARD ? RS_STRENGTH_FIRM : RS_STRENGTH_HARD;
        rs_emit(in, s, RS_EVENT_WALL_HIT);
    }
}

/* Once a frame: take in walls only the host's shape touched, and notice when the wall ends. */
static void rs_track_wall(const rs_input_t* in, rs_state_t* s) {
    if (in->wall_speed > 0.0f) {
        const float speed = rs_len(s->vel);
        rs_hit_wall(in, s, in->wall_normal, in->wall_speed, sqrtf(speed * speed + in->wall_speed * in->wall_speed));
    } else if (s->wall_timer > 0.0f && rs_dot(s->vel, s->wall_normal) < 1.0f) {
        rs_raycast_hit_t hit;
        float body[3], dir[3];
        rs_body_point(s, body);
        dir[0] = -s->wall_normal[0];
        dir[1] = -s->wall_normal[1];
        dir[2] = -s->wall_normal[2];
        if (rs_ray(in, body, dir, RS_BODY_RADIUS + 0.15f, &hit) && fabsf(hit.normal[2]) < 0.5f) {
            rs_copy(s->wall_normal, hit.normal);
            s->wall_timer = RS_WALL_GRACE;
        }
    }
}

/*
 * Carry the body from pos to next without passing through anything the raycast can see: stop at
 * the surface, drop the speed into it, and slide the rest of the way (up to three surfaces).
 */
static void rs_move(const rs_params_t* p, const rs_input_t* in, rs_state_t* s, const float next[3]) {
    float body[3], left[3];
    int pass;
    rs_body_point(s, body);
    left[0] = next[0] - s->pos[0];
    left[1] = next[1] - s->pos[1];
    left[2] = next[2] - s->pos[2];
    for (pass = 0; pass < 3; ++pass) {
        rs_raycast_hit_t hit;
        float dir[3];
        float into, allowed, speed_in;
        const float dist = rs_len(left);
        if (dist < 1e-6f) {
            break;
        }
        rs_copy(dir, left);
        rs_normalize(dir);
        if (!rs_ray(in, body, dir, dist + 1.5f, &hit)) {
            rs_add_scaled(body, left, 1.0f);
            break;
        }
        into = -rs_dot(dir, hit.normal);
        if (into <= 1e-3f) { /* Back face or grazing */
            rs_add_scaled(body, dir, fminf(dist, fmaxf(0.0f, hit.distance_m - 0.02f)));
            break;
        }
        allowed = hit.distance_m - rs_support(hit.normal) / into;
        if (allowed >= dist) {
            rs_add_scaled(body, left, 1.0f);
            break;
        }
        allowed = fmaxf(allowed, 0.0f);
        rs_add_scaled(body, dir, allowed);

        speed_in = -rs_dot(s->vel, hit.normal);
        if (speed_in > 0.0f) {
            const float speed_before = rs_len(s->vel);
            rs_add_scaled(s->vel, hit.normal, speed_in);
            if (hit.normal[2] > RS_FLOOR_NZ) {
                if (!s->on_ground && !s->line.active && s->ground_lock_timer <= 0.0f && in->on_ground < 0) {
                    rs_land(p, in, s, speed_in);
                }
            } else if (hit.normal[2] > -0.5f) {
                rs_hit_wall(in, s, hit.normal, speed_in, speed_before);
            }
        }
        rs_add_scaled(left, dir, -allowed);
        rs_add_scaled(left, hit.normal, -rs_dot(left, hit.normal));
    }
    rs_copy(s->pos, body);
    s->pos[2] -= RS_BODY_HEIGHT;
}

/*
 * The movement ray runs through the middle of the body, so a ledge at shin height or a beam at head
 * height would slip past it and stop the host's character dead. Look a moment ahead for an edge the
 * body only just catches and bend the flight over or under it. The speed stays the same.
 */
static void rs_clear_edges(const rs_params_t* p, const rs_input_t* in, rs_state_t* s) {
    const float extra = 0.8f; /* How far past the middle of the body an edge may reach (m) */
    const float flat = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1]);
    const float speed = rs_len(s->vel);
    const float reach = speed * 0.25f + RS_BODY_RADIUS;
    float dir[3];
    float best = 0.0f; /* Smallest change of vertical speed that gets past */
    int side;
    if (s->on_ground || flat < 6.0f) {
        return;
    }
    rs_copy(dir, s->vel);
    rs_normalize(dir);
    for (side = 0; side < 2; ++side) {
        const float sign = side ? -1.0f : 1.0f; /* Over a ledge, then under a beam */
        const float edge = side ? RS_HEAD_ROOM : RS_BODY_HEIGHT;
        const float down[3] = { 0.0f, 0.0f, -sign };
        float from[3];
        float need, time, want, change;
        rs_raycast_hit_t hit, top;
        rs_body_point(s, from);
        from[2] -= sign * (edge - 0.05f);
        if (!rs_ray(in, from, dir, reach, &hit) || fabsf(hit.normal[2]) > RS_FLOOR_NZ) {
            from[2] += sign * (edge - 0.05f);
            if (!rs_ray(in, from, dir, reach, &hit) || fabsf(hit.normal[2]) > RS_FLOOR_NZ) {
                continue;
            }
        }
        /* The way past must be open, then measure the edge from there. */
        time = fmaxf((hit.distance_m - RS_BODY_RADIUS) / speed, 0.02f);
        rs_body_point(s, from);
        from[2] += sign * extra;
        {
            float level[3];
            level[0] = s->vel[0] / flat;
            level[1] = s->vel[1] / flat;
            level[2] = 0.0f;
            if (rs_ray(in, from, level, reach + 0.5f, &top)) {
                continue;
            }
        }
        from[0] = hit.point[0] - 0.1f * hit.normal[0];
        from[1] = hit.point[1] - 0.1f * hit.normal[1];
        if (!rs_ray(in, from, down, edge + extra, &top)) {
            continue;
        }
        need = edge + extra - top.distance_m + 0.15f;
        want = fminf(need / time + sign * 0.5f * p->gravity * time, 0.6f * speed);
        change = want - sign * s->vel[2];
        if (change <= 0.0f) {
            return; /* Already on the way past */
        }
        if (best == 0.0f || change < fabsf(best)) {
            best = sign * change;
        }
    }
    if (best != 0.0f) {
        const float rise = rs_clampf(s->vel[2] + best, -speed, speed);
        const float scale = sqrtf(fmaxf(speed * speed - rise * rise, 0.0f)) / flat;
        s->vel[2] = rise;
        s->vel[0] *= scale;
        s->vel[1] *= scale;
    }
}

/* Air resistance: gentle below top speed, then growing smoothly so there is no invisible wall. */
static void rs_apply_air(const rs_params_t* p, float vel[3], float h) {
    const float speed = rs_len(vel);
    const float over  = fmaxf(0.0f, speed - p->top_speed) / p->top_speed;
    const float loss  = p->air_resistance * speed / p->top_speed + 0.9f * over * fminf(over, 3.0f);
    const float keep  = 1.0f / (1.0f + loss * h);
    vel[0] *= keep;
    vel[1] *= keep;
    vel[2] *= keep;
}

/* Push along `dir`, fading to nothing as the speed in that direction nears top speed. */
static void rs_apply_push(const rs_params_t* p, float vel[3], const float dir[3], float accel, float h) {
    const float share = rs_clampf(rs_dot(vel, dir) / p->top_speed, 0.0f, 1.0f);
    rs_add_scaled(vel, dir, accel * (1.0f - share * share) * h);
}

static void rs_step_ground(const rs_params_t* p, const rs_input_t* in, rs_state_t* s, const float wish[3],
                           float wish_len, float h) {
    float flat[3];
    float speed;
    float next[3];
    flat[0] = s->vel[0];
    flat[1] = s->vel[1];
    flat[2] = 0.0f;
    speed = rs_len(flat);
    if (s->phase == RS_SLIDE && speed <= p->run_speed) {
        s->phase = RS_GROUND;
    }
    if (s->phase == RS_SLIDE) {
        static const float up[3] = { 0.0f, 0.0f, 1.0f };
        const float slower = fmaxf(0.0f, speed - p->slide_friction * h);
        if (wish_len > 0.05f && rs_dot(flat, wish) > -0.2f * speed) {
            rs_turn_toward(flat, wish, up, 90.0f * RS_DEG * wish_len * h);
        }
        {
            /* Pulling back brakes twice as hard. */
            const float brake = (wish_len > 0.05f && rs_dot(flat, wish) < -0.2f * speed) ? p->slide_friction * h : 0.0f;
            const float k = speed > 1e-4f ? fmaxf(0.0f, slower - brake) / speed : 0.0f;
            s->vel[0] = flat[0] * k;
            s->vel[1] = flat[1] * k;
        }
    } else {
        /* Running: head for the wished velocity at a fixed rate, so starts and stops are smooth. */
        float dx = wish[0] * wish_len * p->run_speed - s->vel[0];
        float dy = wish[1] * wish_len * p->run_speed - s->vel[1];
        const float gap = sqrtf(dx * dx + dy * dy);
        const float step = (wish_len > 0.05f ? 9.0f : 7.0f) * p->run_speed * h;
        if (gap > step) {
            dx *= step / gap;
            dy *= step / gap;
        }
        s->vel[0] += dx;
        s->vel[1] += dy;
    }
    s->vel[2] = 0.0f;
    rs_copy(next, s->pos);
    rs_add_scaled(next, s->vel, h);
    rs_move(p, in, s, next);
}

static void rs_step_air(const rs_params_t* p, const rs_input_t* in, rs_state_t* s, const float wish[3],
                        float wish_len, float h) {
    static const float up[3] = { 0.0f, 0.0f, 1.0f };
    float next[3];
    if (s->boost_timer > 0.0f) {
        rs_add_scaled(s->vel, s->boost_accel, fminf(h, s->boost_timer));
        s->boost_timer -= h;
    }
    if (wish_len > 0.05f) {
        float flat[3];
        flat[0] = s->vel[0];
        flat[1] = s->vel[1];
        flat[2] = 0.0f;
        if (rs_dot(flat, wish) > -0.5f * rs_len(flat)) {
            rs_turn_toward(flat, wish, up, p->air_steering * RS_DEG * wish_len * h);
            s->vel[0] = flat[0];
            s->vel[1] = flat[1];
        }
        rs_apply_push(p, s->vel, wish, p->acceleration * RS_AIR_PUSH * wish_len, h);
    }
    rs_apply_air(p, s->vel, h);
    s->vel[2] -= p->gravity * h * 0.5f;
    rs_copy(next, s->pos);
    rs_add_scaled(next, s->vel, h);
    s->vel[2] -= p->gravity * h * 0.5f;
    rs_move(p, in, s, next);
}

/* Keep the swing clear of the ground: look under the body, halfway along and under the pivot. */
static void rs_plan_line_length(const rs_params_t* p, const rs_input_t* in, rs_state_t* s, const float body[3]) {
    float floor_z = -RS_COORD_LIMIT;
    float goal = s->base_length * (1.0f - p->line_shorten);
    int i;
    for (i = 0; i < 4; ++i) {
        const float t = (float)i * 0.5f; /* 0, 0.5, 1 toward the pivot, then the same again beyond */
        float from[3];
        float z;
        from[0] = body[0] + (s->line.pivot[0] - body[0]) * t;
        from[1] = body[1] + (s->line.pivot[1] - body[1]) * t;
        from[2] = body[2];
        z = rs_floor_below(in, from, s->line.length + 20.0f, -RS_COORD_LIMIT);
        floor_z = fmaxf(floor_z, z);
        if (i == 0) {
            s->height_above_ground = s->pos[2] - z;
            s->floor_z = z;
        }
    }
    {
        /* The soft floor also needs to know about a roof or step just ahead. */
        float from[3];
        rs_copy(from, body);
        rs_add_scaled(from, s->vel, 0.15f);
        from[2] = body[2];
        s->floor_z = fmaxf(s->floor_z, rs_floor_below(in, from, s->line.length + 20.0f, -RS_COORD_LIMIT));
    }
    goal = fminf(goal, s->line.pivot[2] - floor_z - RS_BODY_HEIGHT - p->ground_clearance);
    rl_reel_to(&s->line, fmaxf(goal, RS_MIN_LINE));
}

static void rs_check_anchor(const rs_input_t* in, rs_state_t* s, const float body[3], float h) {
    rs_raycast_hit_t hit;
    float dir[3];
    float dist;
    int blocked = 0;
    int lost = 0;
    if (s->anchor.host_owned) {
        return;
    }
    dir[0] = s->anchor.point[0] - body[0];
    dir[1] = s->anchor.point[1] - body[1];
    dir[2] = s->anchor.point[2] - body[2];
    dist = rs_normalize(dir);
    if (dist > 0.5f) {
        if (!rs_ray(in, body, dir, dist + 0.5f, &hit)) {
            /* A ray that just slips past an edge is normal, so nudge it into the surface once. */
            float nudged[3];
            rs_copy(nudged, s->anchor.point);
            rs_add_scaled(nudged, s->anchor.normal, -0.15f);
            nudged[2] -= 0.15f;
            nudged[0] -= body[0];
            nudged[1] -= body[1];
            nudged[2] -= body[2];
            dist = rs_normalize(nudged);
            lost = !rs_ray(in, body, nudged, dist + 0.5f, &hit);
        }
        blocked = !lost && hit.distance_m < dist - 0.75f;
    }
    s->blocked_timer = blocked ? s->blocked_timer + h : 0.0f;
    s->lost_timer    = lost ? s->lost_timer + h : 0.0f;
}

/*
 * Soft floor under a swing: the closer to the ground clearance, the slower the body may sink. The
 * speed taken from sinking goes into flying forward, so a low catch skims instead of scraping.
 */
static void rs_soft_floor(const rs_params_t* p, rs_state_t* s) {
    const float room = s->pos[2] - s->floor_z - 0.6f * p->ground_clearance;
    const float allowed = fmaxf(room, -1.0f) / 0.22f;
    const float sink = -s->vel[2];
    const float flat = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1]);
    if (p->ground_clearance <= 0.0f || p->reel_speed <= 0.0f || sink <= fmaxf(allowed, 0.0f)) {
        return;
    }
    s->vel[2] = -fmaxf(allowed, -3.0f); /* Rises gently when already below the clearance */
    if (flat > 1.0f) {
        const float left = fmaxf(allowed, 0.0f);
        const float gain = sqrtf(1.0f + p->momentum_kept * (sink * sink - left * left) / (flat * flat));
        s->vel[0] *= gain;
        s->vel[1] *= gain;
    }
}

static void rs_step_swing(const rs_params_t* p, const rs_input_t* in, rs_state_t* s, const float wish[3],
                          float wish_len, float h) {
    rl_params_t lp;
    float body[3], next[3], out[3], target[3];
    float before_z;

    rl_params_defaults(&lp);
    lp.reel_speed = p->reel_speed;
    lp.reel_accel = 15.0f + 3.0f * p->reel_speed;
    lp.catch_keep = p->momentum_kept;
    lp.min_length = RS_MIN_LINE;
    lp.catch_time = 0.20f + 0.0015f * rs_len(s->vel); /* Faster flight needs a longer cushion */

    rs_body_point(s, body);
    s->swing_time_sec += h;
    s->ground_probe_timer -= h;
    if (s->ground_probe_timer <= 0.0f) {
        s->ground_probe_timer = 0.05f;
        rs_plan_line_length(p, in, s, body);
    }

    rl_begin(&s->line, &lp, body, s->vel, h);

    /* Steering and push act along the swing, never along the line. */
    out[0] = body[0] - s->line.pivot[0];
    out[1] = body[1] - s->line.pivot[1];
    out[2] = body[2] - s->line.pivot[2];
    rs_normalize(out);
    if (p->swing_depth > 0.0f && s->vel[2] < 4.0f && out[2] < -0.2f) {
        /* A loose line cannot guide, so flying at a high anchor would skim under it. Bend the
           flight down toward the arc instead. Only the direction changes, never the speed. */
        const float inward = fminf(s->line.rate, 0.0f) - rs_dot(s->vel, out);
        const float speed = rs_len(s->vel);
        if (inward > 0.0f && speed > 3.0f) {
            const float angle = asinf(fminf(inward / speed, 1.0f));
            const float turn = fminf(angle, p->swing_depth * RS_DIVE_RATE * RS_DEG *
                                                rs_smooth(0.0f, 0.5f, angle) * h);
            float aim[3];
            rs_copy(aim, s->vel);
            rs_normalize(aim);
            rs_add_scaled(aim, out, tanf(turn) / fmaxf(cosf(angle), 0.2f));
            rs_normalize(aim);
            s->vel[0] = aim[0] * speed;
            s->vel[1] = aim[1] * speed;
            s->vel[2] = aim[2] * speed;
        }
    }
    if (wish_len > 0.05f) {
        float along[3], tan_v[3];
        const float radial = rs_dot(s->vel, out);
        rs_copy(along, wish);
        rs_add_scaled(along, out, -rs_dot(wish, out));
        rs_copy(tan_v, s->vel);
        rs_add_scaled(tan_v, out, -radial);
        if (rs_normalize(along) > 0.05f) {
            const float speed = rs_len(tan_v);
            if (speed > 0.5f && rs_dot(tan_v, along) > -0.5f * speed) {
                rs_turn_toward(tan_v, along, out, p->steering * RS_DEG * wish_len * h);
            }
            rs_apply_push(p, tan_v, along, p->acceleration * wish_len, h);
            rs_copy(s->vel, tan_v);
            rs_add_scaled(s->vel, out, radial);
        }
    }
    rs_apply_air(p, s->vel, h);
    rs_soft_floor(p, s);

    before_z = s->vel[2];
    s->vel[2] -= p->gravity * h * 0.5f;
    rs_copy(next, body);
    rs_add_scaled(next, s->vel, h);
    rl_solve_position(&s->line, body, next, s->vel, h);
    s->vel[2] -= p->gravity * h * 0.5f;
    rl_solve_velocity(&s->line, next, s->vel);
    rl_end(&s->line, &lp, next, s->vel);

    rs_copy(target, next);
    target[2] -= RS_BODY_HEIGHT;
    rs_move(p, in, s, target);

    if (before_z < 0.0f && s->vel[2] >= 0.0f && s->line.taut && rs_len(s->vel) > 4.0f) {
        rs_emit(in, s, RS_EVENT_BOTTOM);
    }

    rs_body_point(s, body);
    rs_check_anchor(in, s, body, h);
    if (s->blocked_timer > RS_LINE_GRACE) {
        rs_let_go(p, in, s, RS_RELEASE_BLOCKED);
    } else if (s->lost_timer > RS_LINE_GRACE) {
        rs_let_go(p, in, s, RS_RELEASE_NO_ANCHOR);
    } else if (p->auto_release && body[2] > s->line.pivot[2] + 0.1f * s->line.length && s->vel[2] > 0.0f) {
        rs_let_go(p, in, s, RS_RELEASE_OVER_TOP);
    }
}

static void rs_update_ground(const rs_params_t* p, const rs_input_t* in, rs_state_t* s, int first) {
    int now;
    if (s->ground_lock_timer > 0.0f) {
        s->on_ground = 0;
        return;
    }
    if (in->on_ground >= 0) {
        if (!first) {
            return; /* The host's answer is for the start of the frame */
        }
        now = in->on_ground != 0;
    } else {
        float body[3];
        float z;
        rs_body_point(s, body);
        z = rs_floor_below(in, body, RS_BODY_HEIGHT + (s->on_ground ? 0.30f : 0.03f), -RS_COORD_LIMIT);
        now = z > -RS_COORD_LIMIT && (s->on_ground || s->vel[2] <= 0.0f);
        if (now && s->on_ground) {
            s->pos[2] = z; /* Follow steps and slopes */
        }
    }
    if (now && !s->on_ground && !s->line.active) {
        rs_land(p, in, s, fmaxf(0.0f, -s->prev_vertical_speed));
    } else if (!now && s->on_ground) {
        s->on_ground = 0;
        s->coyote_timer = RS_COYOTE;
        s->phase = RS_AIR;
    }
}

static void rs_update_buttons(const rs_params_t* p, const rs_input_t* in, rs_state_t* s, int first) {
    const int pressed = first && (in->swing_pressed || (in->swing_held && !s->prev_swing_held));
    if (first) {
        s->prev_swing_held = in->swing_held != 0;
    }
    if (p->toggle_swing) {
        if (pressed) {
            s->wants_line = !s->wants_line;
            s->press_open = s->wants_line;
        }
    } else {
        s->wants_line = in->swing_held != 0;
        if (pressed) {
            s->press_open = 1;
        }
    }
    if (pressed && s->wants_line) {
        s->miss_sent    = 0;
        s->search_timer = 0.0f;
        s->regrab_timer = 0.0f;
    }
    if (first && in->jump_pressed) {
        s->jump_buffer_timer = RS_JUMP_BUFFER;
    }
}

/*
 * Jump off the line. The line's own release throw still applies, and the jump comes on top. Part of
 * the sinking is turned into forward flight, so the result is never slower than letting go.
 */
static void rs_jump_off_line(const rs_params_t* p, const rs_input_t* in, rs_state_t* s) {
    const float up = p->line_jump * (0.4f + 0.6f * s->jump_charge);
    const float speed = rs_len(s->vel);
    const float flat = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1]);
    float rise, level;
    rs_let_go(p, in, s, RS_RELEASE_JUMP);
    s->wants_line = 0;
    s->regrab_timer = RS_LINE_JUMP_WAIT;
    s->jump_kind = RS_JUMP_LINE;
    if (up <= 0.0f) {
        return;
    }
    rise = fmaxf(s->vel[2] + up, fminf(0.4f * up, s->vel[2] + 2.2f * up));
    level = fmaxf(flat, sqrtf(fmaxf(speed * speed - rise * rise, 0.0f)));
    if (flat > 1.0f) {
        s->vel[0] *= level / flat;
        s->vel[1] *= level / flat;
    } else {
        rs_flat_dir(in->cam_yaw_rad, s->vel);
        s->vel[0] *= level;
        s->vel[1] *= level;
    }
    s->vel[2] = rise;
}

/* Kick off a wall: away from it and up, keeping the flight along it. */
static int rs_jump_off_wall(const rs_params_t* p, const rs_input_t* in, rs_state_t* s) {
    float out[3], away, want;
    const float up = p->wall_kick * s->jump_charge;
    if (p->wall_kick <= 0.0f || s->wall_timer <= 0.0f || s->wall_kick_timer > 0.0f) {
        return 0;
    }
    rs_copy(out, s->wall_normal);
    out[2] = 0.0f;
    if (rs_normalize(out) < 0.3f) {
        return 0;
    }
    if (s->line.active) {
        rs_let_go(p, in, s, RS_RELEASE_JUMP);
    }
    s->wants_line = 0;
    s->regrab_timer = fmaxf(s->regrab_timer, 0.30f);
    s->boost_timer = 0.0f;
    away = rs_dot(s->vel, out);
    want = 0.85f * p->wall_kick;
    if (s->wall_event_timer > 0.0f) {
        want += fminf(0.3f * s->wall_speed, p->wall_kick); /* A quick kick gives some of the hit back */
    }
    if (want > away) {
        rs_add_scaled(s->vel, out, want - away);
    }
    s->vel[2] = fmaxf(s->vel[2] + 0.35f * up, up);
    s->wall_timer = 0.0f;
    s->wall_kick_timer = RS_WALL_KICK_WAIT;
    s->jump_kind = RS_JUMP_WALL;
    return 1;
}

static void rs_try_jump(const rs_params_t* p, const rs_input_t* in, rs_state_t* s) {
    if (s->jump_buffer_timer <= 0.0f) {
        return;
    }
    if (!s->line.active && s->on_ground) {
        s->vel[2] = fmaxf(s->vel[2], 0.0f) + p->jump_speed;
        s->jump_kind = RS_JUMP_GROUND;
    } else if (rs_jump_off_wall(p, in, s)) {
        s->jump_charge = 0.0f;
    } else if (s->line.active) {
        rs_jump_off_line(p, in, s);
        s->jump_charge = 0.0f;
    } else if (s->coyote_timer > 0.0f) {
        s->vel[2] = fmaxf(s->vel[2], 0.0f) + p->jump_speed;
        s->jump_kind = RS_JUMP_GROUND;
    } else {
        return;
    }
    s->on_ground = 0;
    s->phase = RS_AIR;
    s->coyote_timer = 0.0f;
    s->jump_buffer_timer = 0.0f;
    s->ground_lock_timer = 0.10f;
    rs_emit(in, s, RS_EVENT_JUMPED);
}

/* Jumps in the air are paid for by falling, so chaining them cannot climb. */
static void rs_recharge_jump(const rs_params_t* p, rs_state_t* s, float h) {
    if (s->on_ground) {
        s->jump_charge = 1.0f;
    } else if (s->vel[2] < 0.0f) {
        const float jump = fmaxf(1.0f, fmaxf(p->line_jump, p->wall_kick));
        s->jump_charge = fminf(1.0f, s->jump_charge - s->vel[2] * h * p->gravity / (jump * jump));
    }
}

static void rs_try_attach(const rs_params_t* p, const rs_input_t* in, rs_state_t* s, float h) {
    rs_anchor_t a;
    float body[3];
    s->search_timer -= h;
    s->regrab_timer = fmaxf(0.0f, s->regrab_timer - h);
    if (!s->wants_line || s->line.active || s->regrab_timer > 0.0f || s->search_timer > 1e-5f) {
        return;
    }
    s->search_timer = RS_SEARCH_PERIOD;
    rs_body_point(s, body);
    if (rs_pick_anchor(p, in, body, s->vel, &a)) {
        rs_attach(in, s, &a, p);
    } else if (!s->miss_sent && s->press_open) {
        /* Nothing there: say so once, and keep looking for as long as the button is held. */
        float dir[3];
        const float pitch = rs_clampf(in->cam_pitch_rad, 35.0f * RS_DEG, 80.0f * RS_DEG);
        rs_flat_dir(in->cam_yaw_rad, dir);
        rs_copy(s->miss_point, body);
        rs_add_scaled(s->miss_point, dir, cosf(pitch) * p->line_reach);
        s->miss_point[2] += sinf(pitch) * p->line_reach;
        s->miss_sent = 1;
        rs_emit(in, s, RS_EVENT_MISSED);
    }
}

static void rs_help_camera(const rs_params_t* p, const rs_input_t* in, rs_state_t* s, float h) {
    const float flat = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1]);
    float gap, ease;
    s->look_idle_sec = in->looking ? 0.0f : fminf(s->look_idle_sec + h, 10.0f);
    if (p->camera_help <= 0.0f || s->on_ground || flat < 5.0f || s->look_idle_sec < 0.35f) {
        return;
    }
    gap = rs_wrap_angle(atan2f(-s->vel[0], s->vel[1]) - in->cam_yaw_rad - s->camera_yaw_delta_rad);
    if (fabsf(gap) > 100.0f * RS_DEG) {
        return; /* Swinging backward: do not whip the view around */
    }
    ease = rs_smooth(0.35f, 1.0f, s->look_idle_sec) * rs_smooth(5.0f, 14.0f, flat);
    s->camera_yaw_delta_rad += gap * (1.0f - expf(-3.0f * p->camera_help * ease * h));
}

/* ---- Public --------------------------------------------------------------------------------- */

void rs_state_init(rs_state_t* state) {
    if (state) {
        memset(state, 0, sizeof(*state));
        state->phase = RS_AIR;
        state->height_above_ground = 1000.0f;
        state->jump_charge = 1.0f;
    }
}

/* Copy the input with every number made safe. */
static void rs_clean_input(const rs_input_t* in, const rs_state_t* s, rs_input_t* out) {
    *out = *in;
    if (!rs_usable3(out->pos)) {
        rs_copy(out->pos, s->pos);
    }
    if (!rs_usable3(out->vel)) {
        rs_copy(out->vel, s->vel);
    }
    out->wall_speed = isfinite(in->wall_speed) ? rs_clampf(in->wall_speed, 0.0f, 1000.0f) : 0.0f;
    if (!rs_usable3(out->wall_normal) || rs_normalize(out->wall_normal) < 0.5f || fabsf(out->wall_normal[2]) > 0.5f) {
        out->wall_speed = 0.0f;
    }
    out->wish_forward  = isfinite(in->wish_forward) ? rs_clampf(in->wish_forward, -1.0f, 1.0f) : 0.0f;
    out->wish_right    = isfinite(in->wish_right) ? rs_clampf(in->wish_right, -1.0f, 1.0f) : 0.0f;
    out->cam_yaw_rad   = isfinite(in->cam_yaw_rad) ? fmodf(in->cam_yaw_rad, 2.0f * RS_PI) : 0.0f;
    out->cam_pitch_rad = isfinite(in->cam_pitch_rad) ? rs_clampf(in->cam_pitch_rad, -1.55f, 1.55f) : 0.0f;
}

int rs_find_anchor(const rs_params_t* params, const rs_input_t* input, rs_anchor_t* out_anchor) {
    rs_params_t p;
    rs_input_t in;
    float body[3];
    if (!params || !input || !out_anchor || !rs_usable3(input->pos) || !rs_usable3(input->vel)) {
        return 0;
    }
    p = *params;
    rs_params_sanitize(&p);
    {
        rs_state_t dummy;
        rs_state_init(&dummy);
        rs_clean_input(input, &dummy, &in);
    }
    rs_copy(body, in.pos);
    body[2] += RS_BODY_HEIGHT;
    return rs_pick_anchor(&p, &in, body, in.vel, out_anchor);
}

void rs_step(const rs_params_t* params, const rs_input_t* input, const rs_state_t* in_state, rs_state_t* out_state) {
    rs_params_t p;
    rs_input_t in;
    rs_state_t s;
    float start[3], limit, speed;
    float dt, h;
    int steps, i;

    if (!params || !input || !in_state || !out_state) {
        return;
    }
    s = *in_state;
    s.events = 0;
    s.camera_yaw_delta_rad = 0.0f;
    s.move_delta[0] = s.move_delta[1] = s.move_delta[2] = 0.0f;

    if (!s.initialized && rs_usable3(input->pos)) {
        rs_copy(s.pos, input->pos);
    }
    rs_clean_input(input, &s, &in);
    if (in.safety_abort) {
        rs_copy(s.pos, in.pos);
        rs_copy(s.vel, in.vel);
        rs_let_go(params, &in, &s, RS_RELEASE_ABORT);
        s.wants_line = 0;
        s.boost_timer = 0.0f;
        *out_state = s;
        return;
    }
    if (!isfinite(in.dt_sec) || in.dt_sec <= 0.0f) {
        *out_state = s;
        return;
    }
    p = *params;
    rs_params_sanitize(&p);

    s.initialized = 1;
    rs_copy(s.pos, in.pos);
    rs_copy(s.vel, in.vel);
    rs_copy(start, s.pos);

    /* Last-resort bound for bad host velocities. Normal play stays well below it. */
    limit = 4.0f * p.top_speed + 60.0f;
    speed = rs_len(s.vel);
    if (speed > limit) {
        s.vel[0] *= limit / speed;
        s.vel[1] *= limit / speed;
        s.vel[2] *= limit / speed;
    }

    dt = fminf(in.dt_sec, RS_MAX_DT);
    steps = (int)ceilf(dt / RS_SUB_DT - 1e-3f);
    if (steps < 1) {
        steps = 1;
    }
    h = dt / (float)steps;

    rs_track_wall(&in, &s);
    if (!s.line.active) {
        /* Swinging measures this itself; in free flight it is only telemetry */
        s.ground_probe_timer -= dt;
        if (s.on_ground) {
            s.height_above_ground = 0.0f;
        } else if (s.ground_probe_timer <= 0.0f) {
            float body[3];
            s.ground_probe_timer = 0.05f;
            rs_body_point(&s, body);
            s.height_above_ground = fmaxf(0.0f, s.pos[2] - rs_floor_below(&in, body, 100.0f, s.pos[2] - 1000.0f));
        }
    }
    rs_clear_edges(&p, &in, &s);
    for (i = 0; i < steps; ++i) {
        float forward[3], wish[3];
        float wish_len;

        rs_flat_dir(in.cam_yaw_rad + s.camera_yaw_delta_rad, forward);
        wish[0] = forward[0] * in.wish_forward + forward[1] * in.wish_right;
        wish[1] = forward[1] * in.wish_forward - forward[0] * in.wish_right;
        wish[2] = 0.0f;
        if (s.wall_timer > 0.0f && !s.on_ground && rs_dot(wish, s.wall_normal) < 0.0f) {
            rs_add_scaled(wish, s.wall_normal, -rs_dot(wish, s.wall_normal)); /* Slide along, do not grind */
            wish[2] = 0.0f;
        }
        wish_len = fminf(rs_normalize(wish), 1.0f);

        rs_update_ground(&p, &in, &s, i == 0);
        s.prev_vertical_speed = s.vel[2];
        rs_update_buttons(&p, &in, &s, i == 0);
        if (s.line.active && !s.wants_line) {
            rs_let_go(&p, &in, &s, RS_RELEASE_BUTTON);
        }
        rs_try_jump(&p, &in, &s);
        rs_try_attach(&p, &in, &s, h);

        if (s.line.active) {
            rs_step_swing(&p, &in, &s, wish, wish_len, h);
        } else if (s.on_ground) {
            rs_step_ground(&p, &in, &s, wish, wish_len, h);
        } else {
            s.phase = RS_AIR;
            rs_step_air(&p, &in, &s, wish, wish_len, h);
        }

        s.coyote_timer      = fmaxf(0.0f, s.coyote_timer - h);
        s.jump_buffer_timer = fmaxf(0.0f, s.jump_buffer_timer - h);
        s.ground_lock_timer = fmaxf(0.0f, s.ground_lock_timer - h);
        s.wall_event_timer  = fmaxf(0.0f, s.wall_event_timer - h);
        s.wall_timer        = fmaxf(0.0f, s.wall_timer - h);
        s.wall_kick_timer   = fmaxf(0.0f, s.wall_kick_timer - h);
        rs_recharge_jump(&p, &s, h);
        rs_help_camera(&p, &in, &s, h);
    }

    if (!rs_usable3(s.pos) || !rs_usable3(s.vel)) {
        /* Should be unreachable; never hand the host a broken position. */
        rs_copy(s.pos, start);
        s.vel[0] = s.vel[1] = s.vel[2] = 0.0f;
        rl_release(&s.line);
    }
    s.move_delta[0] = s.pos[0] - start[0];
    s.move_delta[1] = s.pos[1] - start[1];
    s.move_delta[2] = s.pos[2] - start[2];
    s.speed = rs_len(s.vel);
    *out_state = s;
}
