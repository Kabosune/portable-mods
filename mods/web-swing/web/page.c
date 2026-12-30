// SPDX-License-Identifier: GPL-3.0-only
/*
 * page.c - The small host behind the browser test page: a town of boxes, a player on foot, a camera, rays.
 * Z-up meters like web_swing.h. Everything that swings is ../core/web_swing.c, with 0.1.1's values unless the settings say otherwise; the poses are
 * ../anim, webs, dust and sounds ../fx, the controller pad.c, the character courier.c. main.js draws and plays it.
 */
#include "../core/web_swing.h"
#include "../anim/web_swing_anim.h"
#include "../fx/web_swing_fx.h"
#include "../fx/web_swing_sound.h"
#include "courier.h"
#include "pad.h"

#include <math.h>
#include <string.h>

#define EXPORT(name) __attribute__((export_name(name)))

enum { MAX_BOXES = 1200, TRUCK_ID = 1 };
enum { KEY_FORWARD = 1, KEY_BACK = 2, KEY_LEFT = 4, KEY_RIGHT = 8, KEY_FIRE = 16, KEY_JUMP = 32, KEY_TOGGLE = 64, KEY_CAMERA = 128 };

/* drawn by main.js: min, max, color, kind (0 ground, 1 building, 2 truck) */
typedef struct box { float lo[3], hi[3], color[3], kind; } box_t;

static box_t g_box[MAX_BOXES];
static int   g_boxes, g_truck;

/* What main.js reads after a step, in this order: VIEW in main.js has the same names. */
static struct {
    float eye[3], fwd[3], up[3], fov;
    float pos[3], web_on, web_to[3], aim_ok;
    float shadow[3], shadow_size;
    float mode, speed, height, events, cam_on, clip, clip_time, release;
    float body_parts, parts, marks, puffs; /* marks: the last few of the parts, drawn over everything */
    float pad_on, pad_used, pad_unplugged, pad_menu, pad_nav, pad_confirm, pad_cancel;
} g_view;

/* The settings, set by main.js. Defaults: Web Shooters'. */
enum { SET_SCALE, SET_RANGE, SET_STRENGTH, SET_GRAVITY, SET_WAIT, SET_TOP_SPEED, SET_ACCEL, SET_DRAG, SET_CARRY, SET_CAMERA, SET_CAMERA_POWER, SET_VOLUME, SET_WEBS, SET_MARKER, SET_DUST, SET_CUFFS,
       SET_STYLE, SET_LOOK, SET_INVERT, SET_COUNT };
static float g_set[SET_COUNT] = { 1, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 0, WSA_FULL, 1, 0 };

enum { SOUND_FRAMES = 4096, MAX_PARTS = COURIER_PARTS + 2 * WSF_STRAND_LINES + WSF_SPLATS * WSF_SPLAT_LINES + 2 * WSF_CUFF_LINES + 4 };

static ws_state_t  g_swing;
static ws_input_t  g_in;
static ws_output_t g_out;
static wsa_state_t g_anim;
static wsa_output_t g_body;
static wsf_state_t g_fx;
static wsf_scene_t g_scene;
static wss_state_t g_sound;
static int16_t     g_samples[SOUND_FRAMES * 2];
static courier_t   g_courier;
static pad_report_t g_report;
static pad_state_t  g_pad;
static part_t      g_part[MAX_PARTS];
static float g_yaw, g_pitch;
static int   g_on_ground, g_keys, g_wear;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static box_t* add_box(float x0, float y0, float z0, float x1, float y1, float z1, float shade, float kind) {
    box_t* b = &g_box[g_boxes++];
    box_t v = { { x0, y0, z0 }, { x1, y1, z1 }, { shade, shade, shade }, kind };
    *b = v;
    return b;
}
static void tint(box_t* b, float r, float g, float bl) { b->color[0] = r; b->color[1] = g; b->color[2] = bl; }

static unsigned add_block(int gx, int gy, unsigned r) {
    float x = (float)gx * 56 + 11, y = (float)gy * 56 + 11;
    r = r * 1664525u + 1013904223u;
    float h = 22 + (float)(r >> 26);
    r = r * 1664525u + 1013904223u;
    if ((r >> 28) == 0) {
        return r; /* an open square */
    }
    float s = (float)(r >> 24 & 15) / 60;
    tint(add_box(x, y, 0, x + 34, y + 34, h, 0, 1), 0.50f + s, 0.47f + s, 0.50f + s * 0.5f);
    if ((r >> 20 & 3) == 0) { /* a narrower tower on top */
        tint(add_box(x + 8, y + 8, h, x + 26, y + 26, h + 20, 0, 1), 0.42f + s, 0.47f + s, 0.58f);
    }
    return r;
}

static void build_town(void) {
    g_boxes = 0;
    tint(add_box(-900, -900, -5, 900, 900, 0, 0, 0), 0.36f, 0.42f, 0.38f);
    unsigned r = 20260;
    for (int gy = -5; gy < 5; gy++) { /* blocks of 34 m, streets of 22 m */
        for (int gx = -5; gx < 5; gx++) {
            r = add_block(gx, gy, r);
        }
    }
    for (int gy = -14; gy < 14; gy++) { /* more of them around, for the fast presets */
        for (int gx = -14; gx < 14; gx++) {
            if (gx < -5 || gx >= 5 || gy < -5 || gy >= 5) {
                r = add_block(gx, gy, r);
            }
        }
    }
    for (int i = 0; i < 3; i++) { /* footbridges to swing under */
        tint(add_box(-11, (float)i * 112 + 60, 14, 11, (float)i * 112 + 64, 15, 0, 1), 0.70f, 0.45f, 0.30f);
    }
    g_truck = g_boxes;
    tint(add_box(0, 0, 0, 1, 1, 1, 0, 2), 0.85f, 0.65f, 0.20f);
}

static void move_truck(float t) { /* up and down the street next to the first one */
    static double way;
    way += t * 10.0;
    float at = (float)fmod(way, 720.0), y = at < 360 ? at - 180 : 540 - at;
    box_t* b = &g_box[g_truck];
    const float lo[3] = { 54.8f, y - 4, 0.3f }, hi[3] = { 57.2f, y + 4, 3.4f };
    memcpy(b->lo, lo, sizeof lo);
    memcpy(b->hi, hi, sizeof hi);
}

/* ---- rays ---- */

static int trace(const float a[3], const float b[3], ws_raycast_hit_t* hit) {
    float best = 1;
    int found = -1, face = 0;
    for (int i = 0; i < g_boxes; i++) {
        float t0 = 0, t1 = 1;
        int in = -1, ok = 1;
        for (int k = 0; k < 3 && ok; k++) {
            float d = b[k] - a[k];
            if (fabsf(d) < 1e-9f) {
                ok = a[k] >= g_box[i].lo[k] && a[k] <= g_box[i].hi[k];
                continue;
            }
            float near_t = ((d > 0 ? g_box[i].lo[k] : g_box[i].hi[k]) - a[k]) / d;
            float far_t = ((d > 0 ? g_box[i].hi[k] : g_box[i].lo[k]) - a[k]) / d;
            if (near_t > t0) {
                t0 = near_t;
                in = d > 0 ? k * 2 + 1 : k * 2;
            }
            t1 = fminf(t1, far_t);
            ok = t0 <= t1;
        }
        if (ok && in >= 0 && t0 < best) {
            best = t0;
            found = i;
            face = in;
        }
    }
    if (found < 0) {
        return 0;
    }
    for (int k = 0; k < 3; k++) {
        hit->point[k] = a[k] + (b[k] - a[k]) * best;
        hit->normal[k] = face / 2 == k ? (face & 1 ? -1.0f : 1.0f) : 0.0f;
    }
    hit->actor = found == g_truck ? TRUCK_ID : 0;
    return 1;
}
static int host_ray(const float from[3], const float to[3], ws_ray_kind_t kind, ws_raycast_hit_t* hit, void* ctx) {
    (void)kind; /* everything here is solid and holds a web */
    (void)ctx;
    return trace(from, to, hit);
}
static int truck_to_world(uint64_t actor, const float in[3], float out[3], void* ctx) {
    (void)ctx;
    for (int k = 0; k < 3; k++) {
        out[k] = in[k] + g_box[g_truck].lo[k];
    }
    return actor == TRUCK_ID;
}
static int truck_to_local(uint64_t actor, const float in[3], float out[3], void* ctx) {
    (void)ctx;
    for (int k = 0; k < 3; k++) {
        out[k] = in[k] - g_box[g_truck].lo[k];
    }
    return actor == TRUCK_ID;
}

/* ---- on foot: the host's own movement ---- */

static int blocked(const float p[3]) {
    for (int i = 0; i < g_boxes; i++) {
        const box_t* b = &g_box[i];
        if (p[0] + 0.35f > b->lo[0] && p[0] - 0.35f < b->hi[0] && p[1] + 0.35f > b->lo[1] && p[1] - 0.35f < b->hi[1] &&
            p[2] + 1.8f > b->lo[2] && p[2] + 0.001f < b->hi[2]) {
            return 1;
        }
    }
    return 0;
}

static void walk(float dt, float right, float forward, int jump) {
    float *p = g_in.pos, *v = g_in.vel, sy = sinf(g_yaw), cy = cosf(g_yaw);
    float want[2] = { (cy * right - sy * forward) * 7, (sy * right + cy * forward) * 7 };
    float grip = 1 - expf(-(g_on_ground ? 12.0f : 1.5f) * dt);
    v[0] += (want[0] - v[0]) * grip;
    v[1] += (want[1] - v[1]) * grip;
    if (jump && g_on_ground) {
        v[2] = 7;
    }
    v[2] = fmaxf(v[2] - 18 * dt, -60);
    g_on_ground = 0;
    if (blocked(p)) { /* the truck drove into the player */
        p[2] += 4 * dt;
        v[2] = 0;
        return;
    }
    for (int k = 0; k < 3; k++) {
        float was = p[k], left = v[k] * dt;
        while (left != 0) { /* short steps, so a wall is never jumped over */
            float go = clampf(left, -0.1f, 0.1f);
            left -= go;
            p[k] += go;
            if (blocked(p)) {
                p[k] = was;
                g_on_ground |= k == 2 && v[k] < 0;
                v[k] = 0;
                break;
            }
            was = p[k];
        }
    }
    if (want[0] * want[0] + want[1] * want[1] > 1) {
        float turn = 1 - expf(-12 * dt), l;
        g_in.fwd[0] += (want[0] / 7 - g_in.fwd[0]) * turn;
        g_in.fwd[1] += (want[1] / 7 - g_in.fwd[1]) * turn;
        g_in.fwd[2] = 0;
        l = sqrtf(g_in.fwd[0] * g_in.fwd[0] + g_in.fwd[1] * g_in.fwd[1]);
        if (l > 0.01f) {
            g_in.fwd[0] /= l;
            g_in.fwd[1] /= l;
        }
    }
}

/* The host's camera: behind the head, kept out of walls. Without the module's offset. */
static void place_camera(void) {
    float sy = sinf(g_yaw), cy = cosf(g_yaw), sp = sinf(g_pitch), cp = cosf(g_pitch);
    const float f[3] = { -sy * cp, cy * cp, sp }, r[3] = { cy, sy, 0 }, u[3] = { sy * sp, -cy * sp, cp };
    memcpy(g_in.cam_fwd, f, sizeof f);
    memcpy(g_in.cam_right, r, sizeof r);
    memcpy(g_in.cam_up, u, sizeof u);
    float eye[3] = { g_in.pos[0], g_in.pos[1], g_in.pos[2] + 1.65f }, to[3];
    float way[3] = { -f[0] * 4.2f + r[0] * 0.3f, -f[1] * 4.2f + r[1] * 0.3f, -f[2] * 4.2f + 0.5f };
    for (int k = 0; k < 3; k++) {
        to[k] = eye[k] + way[k];
    }
    ws_raycast_hit_t h;
    if (trace(eye, to, &h)) {
        for (int k = 0; k < 3; k++) {
            to[k] = eye[k] + (h.point[k] - eye[k]) * 0.92f;
        }
    }
    memcpy(g_in.cam_pos, to, sizeof to);
}

/* ---- the picture ---- */

static void add_lines(const wsf_line_t* line, int count, int* n) {
    static const float COLOR[3][3] = { { 0.97f, 0.98f, 1.0f }, { 0.36f, 0.22f, 0.13f }, { 0.86f, 0.66f, 0.28f } };
    for (int i = 0; i < count && *n < MAX_PARTS; i++) {
        part_t* p = &g_part[(*n)++];
        memcpy(p->a, line[i].a, sizeof p->a);
        memcpy(p->b, line[i].b, sizeof p->b);
        p->ra = line[i].ra;
        p->rb = line[i].rb;
        const float side[3] = { 1, 0, 0 };
        memcpy(p->side, side, sizeof side);
        p->flat = line[i].part == WSF_THREAD ? 1 : -1.0f;
        for (int k = 0; k < 3; k++) {
            p->color[k] = COLOR[line[i].part][k] * (line[i].part == WSF_THREAD ? 0.55f + 0.45f * line[i].shade : 0.4f + 0.6f * line[i].shade);
        }
        p->glow = line[i].part == WSF_THREAD ? 0.6f : 0;
    }
}

static void show(const ws_input_t* given, float dt) {
    static wsf_line_t line[WSF_STRAND_LINES];
    wsa_skeleton_t bones;
    wsa_host_pose_t host;
    wsa_params_t look;
    wsa_input_t in;
    wsa_skeleton_default(&bones, given->body_height_m);
    ws_raycast_hit_t below;
    const float above[3] = { g_in.pos[0], g_in.pos[1], g_in.pos[2] + 0.5f }, deep[3] = { above[0], above[1], above[2] - 60 };
    courier_pose(&g_courier, &bones, g_out.holds_player ? (const float[3]){ 0, 0, 0 } : g_in.vel, g_on_ground, trace(above, deep, &below) ? g_in.pos[2] - below.point[2] : 60, dt, &host);
    wsa_params_defaults(&look);
    look.style = (wsa_style_t)g_set[SET_STYLE];
    memset(&in, 0, sizeof in);
    in.swing_input = given;
    in.swing_state = &g_swing;
    in.swing = &g_out;
    in.skeleton = &bones;
    in.host = &host;
    memcpy(in.pos, g_in.pos, sizeof in.pos);
    memcpy(in.fwd, g_in.fwd, sizeof in.fwd);
    in.eye = g_view.eye;
    wsa_step(&look, &in, &g_anim, &g_body);
    courier_scarf(&g_courier, &g_body, g_in.vel, dt);

    wsf_params_t fx = { g_set[SET_WEBS] != 0, g_set[SET_MARKER] != 0, g_set[SET_DUST] != 0, g_set[SET_CUFFS] != 0 };
    wsf_step(&fx, given, &g_swing, &g_out, (const float (*)[3])g_body.web_hand, &g_fx, &g_scene);
    if (dt > 0) {
        wss_events(&g_sound, g_out.events);
        wss_loops(&g_sound, g_scene.loop);
    }

    int n = courier_parts(&g_courier, &g_body, g_part);
    if (g_scene.cuffs_on) {
        for (int right = 0; right < 2; right++) {
            const float* q = g_body.world_rot[WSA_HAND_L + right]; /* the hand's own +Z */
            const float top[3] = { 2 * (q[0] * q[2] + q[1] * q[3]), 2 * (q[1] * q[2] - q[0] * q[3]), 1 - 2 * (q[0] * q[0] + q[1] * q[1]) };
            add_lines(line, wsf_cuff_lines(g_body.world_pos[WSA_HAND_L + right], g_body.world_pos[WSA_FOREARM_L + right], top, line, WSF_CUFF_LINES), &n);
        }
    }
    g_view.body_parts = (float)n;
    for (int i = 0; i < 2; i++) {
        if (g_scene.strand[i].on) {
            add_lines(line, wsf_strand_lines(&g_scene.strand[i], g_view.eye, line, WSF_STRAND_LINES), &n);
        }
    }
    for (int i = 0; i < WSF_SPLATS; i++) {
        if (g_scene.splat[i].on) {
            add_lines(line, wsf_splat_lines(&g_scene.splat[i], line, WSF_SPLAT_LINES), &n);
        }
    }
    int marks = n;
    if (g_scene.aim_on) { /* four dots around the spot, the same size at every distance */
        float far = 0;
        for (int k = 0; k < 3; k++) {
            far += (g_scene.aim[k] - g_view.eye[k]) * (g_scene.aim[k] - g_view.eye[k]);
        }
        far = sqrtf(far);
        for (int i = 0; i < 4 && n < MAX_PARTS; i++) {
            part_t p = { { 0 }, far * 0.0026f, { 0 }, far * 0.0026f, { 1, 0, 0 }, 1, { 1, 0.84f, 0.25f }, 1 };
            float x = (i & 1 ? 1.0f : -1.0f) * far * 0.011f, y = (i & 2 ? 1.0f : -1.0f) * far * 0.011f;
            for (int k = 0; k < 3; k++) {
                p.a[k] = p.b[k] = g_scene.aim[k] + g_in.cam_right[k] * x + g_in.cam_up[k] * y ;
            }
            g_part[n++] = p;
        }
    }
    g_view.parts = (float)n;
    g_view.marks = (float)(n - marks);
    g_view.puffs = (float)g_scene.puffs;

    ws_raycast_hit_t hit;
    const float from[3] = { g_in.pos[0], g_in.pos[1], g_in.pos[2] + 0.5f }, to[3] = { g_in.pos[0], g_in.pos[1], g_in.pos[2] - 30 };
    g_view.shadow_size = 0;
    if (trace(from, to, &hit) && hit.normal[2] > 0.5f) {
        float high = from[2] - 0.5f - hit.point[2];
        memcpy(g_view.shadow, hit.point, sizeof g_view.shadow);
        g_view.shadow[2] += 0.02f;
        g_view.shadow_size = 0.42f + clampf(high, 0, 20) * 0.05f;
    }
    g_view.clip = (float)g_body.clip;
    g_view.clip_time = g_body.clip_time;
}

/* ---- called by main.js ---- */

static ws_params_t swing_params(void) {
    ws_params_t p = { g_set[SET_SCALE], g_set[SET_RANGE], g_set[SET_STRENGTH], g_set[SET_GRAVITY], g_set[SET_WAIT],
                      g_set[SET_CAMERA] != 0 ? g_set[SET_CAMERA_POWER] : 0,
                      g_set[SET_TOP_SPEED], g_set[SET_ACCEL], g_set[SET_DRAG], g_set[SET_CARRY] };
    return p;
}

EXPORT("page_reset") void page_reset(void) {
    int held = g_keys;
    memset(&g_in, 0, sizeof g_in);
    memset(&g_out, 0, sizeof g_out);
    build_town();
    move_truck(0);
    ws_state_init(&g_swing);
    wsa_state_init(&g_anim);
    wsf_state_init(&g_fx);
    memset(&g_courier, 0, sizeof g_courier);
    if (!g_sound.rate) {
        wss_init(&g_sound, 48000);
    }
    g_in.pos[1] = -20;
    g_in.fwd[1] = 1;
    g_in.body_height_m = 1.8f;
    g_in.cam_fov_y_rad = 0.87f;
    g_in.allowed = 1;
    g_in.raycast = host_ray;
    g_in.actor_to_world = truck_to_world;
    g_in.actor_to_local = truck_to_local;
    g_yaw = -0.25f;
    g_pitch = 0.3f;
    g_on_ground = 0;
    g_keys = held; /* what is down stays "already down" */
    place_camera();
    g_in.toggle_pressed = 1; /* the web shooters start switched on */
    g_in.dt_sec = 1 / 60.0f;
    ws_params_t p = swing_params();
    ws_step(&p, &g_in, &g_swing, &g_out);
    g_in.toggle_pressed = 0;
}

static void set_view(const pad_out_t* pad);

/* One frame. look_right and look_up: the mouse, in radians. paused: the settings are open, only the controller is read. */
EXPORT("page_step") void page_step(float dt, float look_right, float look_up, int keys, int paused) {
    dt = dt > 0 ? fminf(dt, 0.25f) : 0;
    pad_raw_t raw;
    pad_out_t pad;
    const pad_settings_t set = { g_set[SET_LOOK], g_set[SET_INVERT] != 0 };
    pad_read(&g_report, &raw);
    pad_step(&set, &raw, dt, &g_pad, &pad);
    if (pad.restart && !paused) {
        page_reset();
    }
    int pressed = paused ? 0 : keys & ~g_keys;
    g_keys = keys;
    if (paused) {
        show(&g_in, 0);
        set_view(&pad);
        return;
    }
    g_yaw = fmodf(g_yaw - look_right * g_set[SET_LOOK] - pad.look_right, 6.2831853f);
    g_pitch = clampf(g_pitch + look_up * g_set[SET_LOOK] * (set.invert_y ? -1 : 1) + pad.look_up, -1.3f, 1.4f);
    float right = (float)(!!(keys & KEY_RIGHT) - !!(keys & KEY_LEFT)), forward = (float)(!!(keys & KEY_FORWARD) - !!(keys & KEY_BACK));
    if (right == 0 && forward == 0) {
        right = pad.stick_right;
        forward = pad.stick_forward;
    }
    float tilt = sqrtf(right * right + forward * forward);
    if (tilt > 1) { /* a round reach for keys and square sticks */
        right /= tilt;
        forward /= tilt;
    }

    move_truck(dt);
    place_camera();
    g_in.dt_sec = dt;
    g_in.stick_right = right;
    g_in.stick_forward = forward;
    g_in.fire_held = (keys & KEY_FIRE) || pad.fire;
    g_in.jump_pressed = (pressed & KEY_JUMP) || pad.jump;
    g_in.toggle_pressed = (pressed & KEY_TOGGLE) || pad.toggle || g_wear;
    g_in.cam_toggle_pressed = (pressed & KEY_CAMERA) || pad.camera;
    g_wear = 0;
    ws_params_t params = swing_params();
    const ws_input_t given = g_in;
    int was_held = g_out.holds_player;
    ws_step(&params, &g_in, &g_swing, &g_out);
    if (g_out.holds_player) {
        memcpy(g_in.pos, g_out.pos, sizeof g_in.pos);
        memcpy(g_in.vel, g_out.vel, sizeof g_in.vel);
        memcpy(g_in.fwd, g_out.fwd, sizeof g_in.fwd);
        g_on_ground = 0;
    } else {
        if (was_held) {
            memcpy(g_in.vel, g_out.vel, sizeof g_in.vel);
            float l = sqrtf(g_out.fwd[0] * g_out.fwd[0] + g_out.fwd[1] * g_out.fwd[1]);
            g_in.fwd[0] = l > 0.01f ? g_out.fwd[0] / l : 0;
            g_in.fwd[1] = l > 0.01f ? g_out.fwd[1] / l : 1;
            g_in.fwd[2] = 0;
        }
        walk(dt, right, forward, g_in.jump_pressed);
    }
    if (g_in.pos[2] < -30) {
        page_reset();
    }

    if (g_out.last_release != WS_RELEASE_NONE && (g_out.events & WS_EV_RELEASE)) {
        g_view.release = (float)g_out.last_release;
    }
    place_camera(); /* again, from the new place: the module's offset belongs to the newest camera */
    for (int k = 0; k < 3; k++) {
        g_view.eye[k] = g_in.cam_pos[k] + (g_out.cam_on ? g_out.cam_offset[k] : 0);
    }
    show(&given, dt);
    set_view(&pad);
}

static void set_view(const pad_out_t* pad) {
    for (int k = 0; k < 3; k++) {
        g_view.fwd[k] = g_in.cam_fwd[k];
        g_view.up[k] = g_in.cam_up[k];
        g_view.pos[k] = g_in.pos[k];
        g_view.web_to[k] = g_out.web_anchor[k];
    }
    g_view.fov = g_in.cam_fov_y_rad + (g_out.cam_on ? g_out.cam_fov_offset_rad : 0);
    g_view.web_on = (float)g_out.web_on;
    g_view.aim_ok = (float)g_out.aim_ok;
    g_view.mode = (float)g_out.mode;
    g_view.speed = sqrtf(g_in.vel[0] * g_in.vel[0] + g_in.vel[1] * g_in.vel[1] + g_in.vel[2] * g_in.vel[2]);
    g_view.height = g_in.pos[2];
    g_view.events = (float)g_out.events;
    g_view.cam_on = (float)(g_swing.cam_wanted && g_set[SET_CAMERA] != 0);
    g_view.pad_on = (float)g_report.connected;
    g_view.pad_used = (float)pad->used;
    g_view.pad_unplugged = (float)pad->unplugged;
    g_view.pad_menu = (float)pad->menu;
    g_view.pad_nav = (float)pad->nav;
    g_view.pad_confirm = (float)pad->confirm;
    g_view.pad_cancel = (float)pad->cancel;
}

/* One setting: SET_... above, as a factor, 0 / 1, or a wsa_style_t. */
EXPORT("page_set") void page_set(int which, float value) {
    if (which >= 0 && which < SET_COUNT && isfinite(value)) {
        g_set[which] = value;
    }
}
EXPORT("page_wear") void page_wear(void) { g_wear = 1; } /* put on / take off with the next step */

EXPORT("page_sound_rate") void page_sound_rate(int rate) { wss_init(&g_sound, rate); }
EXPORT("page_sound") const void* page_sound(int frames) { /* interleaved stereo, at most SOUND_FRAMES */
    frames = frames < 0 ? 0 : frames > SOUND_FRAMES ? SOUND_FRAMES : frames;
    wss_render(&g_sound, g_samples, frames, g_set[SET_VOLUME]);
    return g_samples;
}

EXPORT("page_pad") void* page_pad(void) { return &g_report; } /* pad_report_t: main.js writes it before a step */
EXPORT("page_parts") const void* page_parts(void) { return g_part; }
EXPORT("page_puffs") const void* page_puffs(void) { return g_scene.puff; }
EXPORT("page_move") const char* page_move(void) { return g_body.move_name ? g_body.move_name : ""; } /* what Full plays instead of the clip */
EXPORT("page_clip") const char* page_clip(void) { return g_body.clip_name ? g_body.clip_name : ""; }
EXPORT("page_joints") const void* page_joints(void) { return g_body.world_pos; } /* for tests */
EXPORT("page_view") const void* page_view(void) { return &g_view; }
EXPORT("page_boxes") const void* page_boxes(void) { return g_box; }
EXPORT("page_box_count") int page_box_count(void) { return g_boxes; }
