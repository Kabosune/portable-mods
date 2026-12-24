// SPDX-License-Identifier: GPL-3.0-only
/*
 * page.c - The small host behind the browser test page: a town of boxes, a player on foot, a camera, rays.
 * Z-up meters like web_swing.h. Everything that swings is ../core/web_swing.c, with its defaults.
 */
#include "../core/web_swing.h"

#include <math.h>
#include <string.h>

#define EXPORT(name) __attribute__((export_name(name)))

enum { MAX_BOXES = 256, TRUCK_ID = 1 };
enum { KEY_FORWARD = 1, KEY_BACK = 2, KEY_LEFT = 4, KEY_RIGHT = 8, KEY_FIRE = 16, KEY_JUMP = 32, KEY_TOGGLE = 64, KEY_CAMERA = 128 };

/* drawn by main.js: min, max, color, kind (0 ground, 1 building, 2 truck) */
typedef struct box { float lo[3], hi[3], color[3], kind; } box_t;

static box_t g_box[MAX_BOXES];
static int   g_boxes, g_truck;

/* what main.js reads after a step, in this order */
static struct {
    float eye[3], fwd[3], up[3], fov;
    float pos[3], face[3], lean[3];
    float web_on, web_from[3], web_to[3];
    float aim_ok, aim[3];
    float mode, speed, height, events, cam_on;
} g_view;

static ws_state_t  g_swing;
static ws_input_t  g_in;
static ws_output_t g_out;
static float g_yaw, g_pitch;
static int   g_on_ground, g_keys;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static box_t* add_box(float x0, float y0, float z0, float x1, float y1, float z1, float shade, float kind) {
    box_t* b = &g_box[g_boxes++];
    box_t v = { { x0, y0, z0 }, { x1, y1, z1 }, { shade, shade, shade }, kind };
    *b = v;
    return b;
}
static void tint(box_t* b, float r, float g, float bl) { b->color[0] = r; b->color[1] = g; b->color[2] = bl; }

static void build_town(void) {
    g_boxes = 0;
    tint(add_box(-400, -400, -5, 400, 400, 0, 0, 0), 0.36f, 0.42f, 0.38f);
    unsigned r = 20260;
    for (int gy = -5; gy < 5; gy++) { /* blocks of 34 m, streets of 22 m */
        for (int gx = -5; gx < 5; gx++) {
            float x = (float)gx * 56 + 11, y = (float)gy * 56 + 11;
            r = r * 1664525u + 1013904223u;
            float h = 22 + (float)(r >> 26);
            r = r * 1664525u + 1013904223u;
            if ((r >> 28) == 0) {
                continue; /* an open square */
            }
            float s = (float)(r >> 24 & 15) / 60;
            tint(add_box(x, y, 0, x + 34, y + 34, h, 0, 1), 0.50f + s, 0.47f + s, 0.50f + s * 0.5f);
            if ((r >> 20 & 3) == 0) { /* a narrower tower on top */
                tint(add_box(x + 8, y + 8, h, x + 26, y + 26, h + 20, 0, 1), 0.42f + s, 0.47f + s, 0.58f);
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
            p[2] + 1.8f > b->lo[2] && p[2] + 0.02f < b->hi[2]) {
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

/* ---- called by main.js ---- */

EXPORT("page_reset") void page_reset(void) {
    memset(&g_in, 0, sizeof g_in);
    memset(&g_out, 0, sizeof g_out);
    build_town();
    move_truck(0);
    ws_state_init(&g_swing);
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
    g_keys = KEY_TOGGLE;
    place_camera();
    g_in.toggle_pressed = 1; /* the web shooters start switched on */
    g_in.dt_sec = 1 / 60.0f;
    ws_step(0, &g_in, &g_swing, &g_out);
}

EXPORT("page_step") void page_step(float dt, float look_right, float look_up, int keys) {
    int pressed = keys & ~g_keys;
    g_keys = keys;
    dt = dt > 0 ? fminf(dt, 0.25f) : 0;
    g_yaw = fmodf(g_yaw - look_right, 6.2831853f);
    g_pitch = clampf(g_pitch + look_up, -1.3f, 1.4f);
    float right = (float)(!!(keys & KEY_RIGHT) - !!(keys & KEY_LEFT)), forward = (float)(!!(keys & KEY_FORWARD) - !!(keys & KEY_BACK));
    if (right != 0 && forward != 0) {
        right *= 0.70710678f;
        forward *= 0.70710678f;
    }

    move_truck(dt);
    place_camera();
    g_in.dt_sec = dt;
    g_in.stick_right = right;
    g_in.stick_forward = forward;
    g_in.fire_held = keys & KEY_FIRE;
    g_in.jump_pressed = pressed & KEY_JUMP;
    g_in.toggle_pressed = pressed & KEY_TOGGLE;
    g_in.cam_toggle_pressed = pressed & KEY_CAMERA;
    int was_held = g_out.holds_player;
    ws_step(0, &g_in, &g_swing, &g_out);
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
        walk(dt, right, forward, pressed & KEY_JUMP);
    }
    if (g_in.pos[2] < -30) {
        page_reset();
    }

    place_camera(); /* again, from the new place: the module's offset belongs to the newest camera */
    for (int k = 0; k < 3; k++) {
        g_view.eye[k] = g_in.cam_pos[k] + (g_out.cam_on ? g_out.cam_offset[k] : 0);
        g_view.fwd[k] = g_in.cam_fwd[k];
        g_view.up[k] = g_in.cam_up[k];
        g_view.pos[k] = g_in.pos[k];
        g_view.face[k] = g_in.fwd[k];
        g_view.lean[k] = g_out.holds_player ? g_out.up[k] : k == 2 ? 1.0f : 0.0f;
        g_view.web_from[k] = g_out.web_from[k];
        g_view.web_to[k] = g_out.web_anchor[k];
        g_view.aim[k] = g_out.aim[k];
    }
    g_view.fov = g_in.cam_fov_y_rad + (g_out.cam_on ? g_out.cam_fov_offset_rad : 0);
    g_view.web_on = (float)g_out.web_on;
    g_view.aim_ok = (float)g_out.aim_ok;
    g_view.mode = (float)g_out.mode;
    g_view.speed = sqrtf(g_in.vel[0] * g_in.vel[0] + g_in.vel[1] * g_in.vel[1] + g_in.vel[2] * g_in.vel[2]);
    g_view.height = g_in.pos[2];
    g_view.events = (float)g_out.events;
    g_view.cam_on = (float)g_swing.cam_wanted;
}

EXPORT("page_view") const void* page_view(void) { return &g_view; }
EXPORT("page_boxes") const void* page_boxes(void) { return g_box; }
EXPORT("page_box_count") int page_box_count(void) { return g_boxes; }
