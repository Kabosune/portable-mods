// SPDX-License-Identifier: GPL-3.0-only
/*
 * test_web_swing.c - Parity with the unmodified Web Shooters 0.1.1 swing core, frame rates, bad input, lost rays.
 *
 * Parity is exact: after every step all outputs, the rope and every ray both cores asked for must have the same
 * bits. Each core flies its own player from its own output, so a difference could only grow.
 *
 * anim/test_parity_with_layers.c builds this file again with WS_TEST_LAYERS: then the animation, web and sound
 * layers run after every step of the new core, and what they choose is compared with the original too.
 */

#include "web_swing.h"
#include "../fixtures/original_host.h"
#ifdef WS_TEST_LAYERS
#include "../anim/web_swing_anim.h"
#include "../fx/web_swing_fx.h"
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int  g_failures = 0;
static long g_checks = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        g_checks++;                                                            \
        if (!(cond)) {                                                         \
            if (g_failures < 40) {                                             \
                fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
            }                                                                  \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

/* ---- a small Z-up world of planes ---- */

enum { MAX_SOLIDS = 160 };
typedef struct solid {
    float    n[6][3], d[6]; /* inside: dot(n, p) <= d for all */
    int      target_only;
    uint64_t actor;
} solid_t;

static solid_t g_solid[MAX_SOLIDS];
static int     g_solids;
static struct { int there; float p[3], half[3]; int solid; } g_actor;
enum { ACTOR_ID = 77 };

enum { RAYS_OK, RAYS_NEVER_HIT, RAYS_SOMETIMES_MISS, RAYS_BAD_NUMBERS };
static int      g_ray_mode;
static long     g_ray_count[2]; /* asked for in this step, by player */
static uint32_t g_ray_hash[2];
static long     g_layer_rays; /* asked for by the animation layer, not by a core */
static int      g_in_layer;

static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float len3(const float a[3]) { return sqrtf(dot3(a, a)); }
static int finite3(const float a[3]) { return isfinite(a[0]) && isfinite(a[1]) && isfinite(a[2]); }

static solid_t* box(float x0, float y0, float z0, float x1, float y1, float z1) {
    solid_t* s = &g_solid[g_solids++];
    const float hi[3] = { x1, y1, z1 }, lo[3] = { x0, y0, z0 };
    memset(s, 0, sizeof *s);
    for (int k = 0; k < 3; k++) {
        s->n[k * 2][k] = 1;
        s->d[k * 2] = hi[k];
        s->n[k * 2 + 1][k] = -1;
        s->d[k * 2 + 1] = -lo[k];
    }
    return s;
}

static void place_actor(void) {
    if (g_actor.solid < 0) {
        return;
    }
    int keep = g_solids;
    g_solids = g_actor.solid;
    float z = g_actor.there ? g_actor.p[2] : -90000.0f;
    solid_t* s = box(g_actor.p[0] - g_actor.half[0], g_actor.p[1] - g_actor.half[1], z - g_actor.half[2],
                     g_actor.p[0] + g_actor.half[0], g_actor.p[1] + g_actor.half[1], z + g_actor.half[2]);
    s->actor = ACTOR_ID;
    g_solids = keep;
}

static int trace(const float a[3], const float b[3], int kind, ws_raycast_hit_t* hit) {
    float best = 1, way[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    int any = 0;
    for (int i = 0; i < g_solids; i++) {
        const solid_t* s = &g_solid[i];
        if (s->target_only && kind == WS_RAY_SOLID) {
            continue;
        }
        float t0 = 0, t1 = 1;
        int in = -1, ok = 1;
        for (int k = 0; k < 6 && ok; k++) {
            float speed = dot3(s->n[k], way), over = dot3(s->n[k], a) - s->d[k];
            if (fabsf(speed) < 1e-9f) {
                ok = over <= 0;
                continue;
            }
            float t = -over / speed;
            if (speed < 0) {
                if (t > t0) {
                    t0 = t;
                    in = k;
                }
            } else if (t < t1) {
                t1 = t;
            }
            ok = t0 <= t1;
        }
        if (ok && in >= 0 && t0 < best) {
            best = t0;
            any = 1;
            for (int k = 0; k < 3; k++) {
                hit->point[k] = a[k] + way[k] * best;
                hit->normal[k] = s->n[in][k];
            }
            hit->actor = s->actor;
        }
    }
    return any;
}

int world_ray(int player, const float from[3], const float to[3], int kind, ws_raycast_hit_t* hit) {
    uint32_t h = 2166136261u, u;
    for (int k = 0; k < 6; k++) {
        float f = k < 3 ? from[k] : to[k - 3];
        f += 0.0f; /* -0 and 0 are the same place */
        memcpy(&u, &f, sizeof u);
        h = (h ^ u) * 16777619u;
    }
    h = (h ^ (uint32_t)kind) * 16777619u;
    if (g_in_layer) {
        g_layer_rays++;
    } else {
        g_ray_count[player]++;
        g_ray_hash[player] = g_ray_hash[player] * 31 + h;
    }
    uint32_t n = h >> 8; /* a fault belongs to the ray, not to how many were asked before it */
    if (g_ray_mode == RAYS_NEVER_HIT || (g_ray_mode == RAYS_SOMETIMES_MISS && n % 5 == 0)) {
        return 0;
    }
    int any = trace(from, to, kind, hit);
    if (any && g_ray_mode == RAYS_BAD_NUMBERS && n % 7 == 0) {
        hit->point[(n >> 4) % 3] = n & 8 ? NAN : INFINITY;
    }
    return any;
}
int world_actor_to_world(uint64_t actor, const float in[3], float out[3]) {
    for (int k = 0; k < 3; k++) {
        out[k] = g_actor.p[k] + in[k];
    }
    return actor == ACTOR_ID && g_actor.there;
}
int world_actor_to_local(uint64_t actor, const float in[3], float out[3]) {
    for (int k = 0; k < 3; k++) {
        out[k] = in[k] - g_actor.p[k];
    }
    return actor == ACTOR_ID && g_actor.there;
}

static int new_ray(const float from[3], const float to[3], ws_ray_kind_t kind, ws_raycast_hit_t* hit, void* ctx) {
    (void)ctx;
    return world_ray(1, from, to, (int)kind, hit);
}
static int new_to_world(uint64_t actor, const float in[3], float out[3], void* ctx) {
    (void)ctx;
    return world_actor_to_world(actor, in, out);
}
static int new_to_local(uint64_t actor, const float in[3], float out[3], void* ctx) {
    (void)ctx;
    return world_actor_to_local(actor, in, out);
}

static void clear_world(void) {
    g_solids = 0;
    memset(&g_actor, 0, sizeof g_actor);
    g_actor.solid = -1;
    g_ray_mode = RAYS_OK;
}
static void add_actor(float x, float y, float z, float hx, float hy, float hz) {
    const float p[3] = { x, y, z }, h[3] = { hx, hy, hz };
    g_actor.there = 1;
    memcpy(g_actor.p, p, sizeof p);
    memcpy(g_actor.half, h, sizeof h);
    g_actor.solid = g_solids++;
    place_actor();
}

enum { STREET, FIELD, ROOM, ISLAND, TRUCK, WORLDS };
static const char* const WORLD_NAME[WORLDS] = { "street", "field", "room", "island", "truck" };
static void build(int world) {
    clear_world();
    if (world == STREET || world == TRUCK) { /* two rows of towers */
        box(-500, -300, -5, 500, 900, 0);
        for (int i = 0; i <= 20; i++) {
            float y = (float)i * 40;
            box(-42, y, 0, -12, y + 34, (float)(40 + i * 37 % 50));
            box(12, y, 0, 42, y + 34, (float)(35 + i * 23 % 60));
        }
    }
    if (world == TRUCK) {
        add_actor(0, 14, 1.5f, 1.2f, 3, 1.5f);
    } else if (world == FIELD) { /* trees, half of the crowns only for webs, a hill, a cliff */
        box(-300, -300, -5, 300, 300, 0);
        solid_t* hill = box(-300, 80, -50, 300, 160, 100);
        float n[3] = { 0, -25, 80 }, l = len3(n);
        for (int k = 0; k < 3; k++) {
            hill->n[4][k] = n[k] / l;
        }
        hill->d[4] = hill->n[4][1] * 80;
        box(-300, 160, 0, 300, 200, 60);
        for (int i = 0; i < 30; i++) {
            float x = (float)(i * 53 % 160 - 80), y = (float)(i * 37 % 150 - 60);
            if (x * x + y * y < 50) {
                continue;
            }
            box(x - 0.4f, y - 0.4f, 0, x + 0.4f, y + 0.4f, 7);
            box(x - 3, y - 3, 5, x + 3, y + 3, 11)->target_only = i % 2;
        }
    } else if (world == ROOM) { /* 24 m wide, 9 m high, a pillar */
        box(-20, -20, -5, 20, 20, 0);
        box(-20, -20, 9, 20, 20, 14);
        box(-20, -20, -1, -12, 20, 10);
        box(12, -20, -1, 20, 20, 10);
        box(-20, -20, -1, 20, -12, 10);
        box(-20, 12, -1, 20, 20, 10);
        box(2, 2, 0, 3, 3, 9);
    } else if (world == ISLAND) { /* nothing below but a platform; towers without a street */
        box(-8, -8, -1, 8, 8, 0);
        for (int i = 0; i < 6; i++) {
            box(12, (float)i * 30, -60, 20, (float)i * 30 + 14, 40);
        }
    }
}

/* ---- a player with a camera, once for each core ---- */

typedef struct player {
    ws_input_t  in;
    ws_output_t out;
    int         was_held;
} player_t;

static player_t         g_p[2]; /* 0 = original, 1 = new */
static ws_state_t       g_s;
static original_extra_t g_x;
static ws_params_t      g_tune;
static float            g_yaw, g_pitch; /* yaw > 0 = left */
static double           g_time;
static struct {
    long steps, held, modes[5], releases[7], returns[8], towing, cam;
    uint32_t events;
} g_seen;

static void aim_camera(player_t* p) {
    float sy = sinf(g_yaw), cy = cosf(g_yaw), sp = sinf(g_pitch), cp = cosf(g_pitch);
    float f[3] = { -sy * cp, cy * cp, sp }, r[3] = { cy, sy, 0 };
    float u[3] = { r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0] };
    memcpy(p->in.cam_fwd, f, sizeof f);
    memcpy(p->in.cam_right, r, sizeof r);
    memcpy(p->in.cam_up, u, sizeof u);
    float eye[3] = { p->in.pos[0], p->in.pos[1], p->in.pos[2] + p->in.body_height_m * 0.9f };
    float way[3] = { sy * 4, -cy * 4, 1 - sp * 3 }, to[3], l = len3(way);
    ws_raycast_hit_t h;
    for (int k = 0; k < 3; k++) {
        to[k] = eye[k] + way[k];
    }
    if (trace(eye, to, WS_RAY_SOLID, &h)) {
        float d[3] = { h.point[0] - eye[0], h.point[1] - eye[1], h.point[2] - eye[2] };
        float go = fmaxf(0.1f, len3(d) - 0.2f);
        for (int k = 0; k < 3; k++) {
            to[k] = eye[k] + way[k] / l * go;
        }
    }
    memcpy(p->in.cam_pos, to, sizeof to);
}

/* The host's own movement after a step: plain falling and stopping. */
static void host_moves(player_t* p, float dt) {
    ws_input_t* in = &p->in;
    in->jump_pressed = in->toggle_pressed = in->cam_toggle_pressed = 0;
    if (p->out.holds_player) {
        memcpy(in->pos, p->out.pos, sizeof in->pos);
        memcpy(in->vel, p->out.vel, sizeof in->vel);
        memcpy(in->fwd, p->out.fwd, sizeof in->fwd);
    } else {
        if (p->was_held) {
            memcpy(in->vel, p->out.vel, sizeof in->vel);
        }
        float t = isfinite(dt) && dt > 0 ? fminf(dt, 0.1f) : 0, to[3], up[3], down[3];
        ws_raycast_hit_t h;
        in->vel[2] -= 18 * t;
        for (int k = 0; k < 3; k++) {
            to[k] = in->pos[k] + in->vel[k] * t;
        }
        memcpy(up, in->pos, sizeof up);
        memcpy(down, to, sizeof down);
        up[2] += 0.6f;
        down[2] += 0.6f;
        if (trace(up, down, WS_RAY_SOLID, &h)) {
            memcpy(to, in->pos, sizeof to);
            in->vel[0] = in->vel[1] = 0;
        }
        memcpy(up, to, sizeof up);
        memcpy(down, to, sizeof down);
        up[2] += 0.6f;
        down[2] -= 0.02f;
        if (trace(up, down, WS_RAY_SOLID, &h)) {
            to[2] = h.point[2];
            in->vel[0] *= 0.8f;
            in->vel[1] *= 0.8f;
            in->vel[2] = 0;
        }
        memcpy(in->pos, to, sizeof to);
    }
    p->was_held = p->out.holds_player;
}

#ifdef WS_TEST_LAYERS
static void layers_reset(void);
#endif
static void start(float x, float y, float z, float body_h) {
    ws_params_defaults(&g_tune);
    memset(g_p, 0, sizeof g_p);
    ws_input_t* in = &g_p[1].in;
    in->pos[0] = x;
    in->pos[1] = y;
    in->pos[2] = z;
    in->fwd[1] = 1;
    in->body_height_m = body_h;
    in->cam_fov_y_rad = 0.87f;
    in->allowed = 1;
    in->raycast = new_ray;
    in->actor_to_world = new_to_world;
    in->actor_to_local = new_to_local;
    g_p[0].in = *in;
    g_yaw = g_pitch = 0;
    g_time = 0;
    original_reset();
    ws_state_init(&g_s);
#ifdef WS_TEST_LAYERS
    layers_reset();
#endif
}

/* Bits, not values; only -0 and 0 count as the same. */
static int same(const float* a, const float* b, int n) {
    for (int k = 0; k < n; k++) {
        float x = a[k] + 0.0f, y = b[k] + 0.0f;
        if (memcmp(&x, &y, sizeof x) != 0) {
            return 0;
        }
    }
    return 1;
}

static const char* g_scene = "";
static int differs(const char* what) {
    if (g_failures < 40) {
        fprintf(stderr, "FAIL parity, %s at %.3f s: %s\n", g_scene, g_time, what);
    }
    g_failures++;
    return 0;
}
static int compare(void) {
    const ws_output_t *a = &g_p[0].out, *b = &g_p[1].out;
    g_checks++;
    if (a->mode != b->mode || a->holds_player != b->holds_player || a->safe_fall != b->safe_fall) return differs("mode");
    if (!same(a->pos, b->pos, 3)) return differs("position");
    if (!same(a->vel, b->vel, 3)) return differs("velocity");
    if (!same(a->fwd, b->fwd, 3) || !same(a->up, b->up, 3)) return differs("facing");
    if (a->web_on != b->web_on || a->web_hand != b->web_hand || !same(a->web_anchor, b->web_anchor, 3) || !same(a->web_from, b->web_from, 3) ||
        !same(a->web_normal, b->web_normal, 3) || !same(&a->web_age_sec, &b->web_age_sec, 1)) return differs("anchor");
    if (a->aim_ok != b->aim_ok || !same(a->aim, b->aim, 3)) return differs("aim");
    if (a->events != b->events || !same(a->event_pos, b->event_pos, 3) || !same(a->event_normal, b->event_normal, 3)) return differs("events");
    if (a->cam_on != b->cam_on || !same(a->cam_offset, b->cam_offset, 3) || !same(&a->cam_fov_offset_rad, &b->cam_fov_offset_rad, 1)) return differs("camera");
    if (g_x.now != g_s.now) return differs("clock");
    if (b->web_on) {
        float rope = g_x.rope_m * g_s.scale, c[3];
        for (int k = 0; k < 3; k++) {
            c[k] = g_x.center[k] * g_s.scale;
        }
        if (!same(c, b->web_center, 3) || !same(&rope, &b->web_length_m, 1) || !same(&g_x.deg, &b->arc_deg, 1)) return differs("rope");
        if (g_x.calm != g_s.web.calm || g_x.tow != b->web_towing || g_x.gone != g_s.web.gone || g_x.actor != g_s.web.actor) return differs("rope state");
    }
    if (b->holds_player && !same(&g_x.ground_m, &g_s.ground, 1)) return differs("ground");
    if (strcmp(g_x.release[0] ? g_x.release : "none", ws_release_reason_name(b->last_release)) != 0) return differs("release reason");
    if (strcmp(g_x.back[0] ? g_x.back : "none", ws_return_reason_name(b->last_return)) != 0) return differs("return reason");
    if (b->events & WS_EV_RELEASE) { /* the original looks at the ground once more, only to pick an animation: 1 ray, or 9 with the feet */
        long more = g_ray_count[0] - g_ray_count[1];
        if (more != 1 && more != 9) return differs("the rays of a release");
#ifdef WS_TEST_LAYERS
        if (more != g_layer_rays) return differs("the animation layer's rays of a release");
    } else if (g_layer_rays) {
        return differs("the animation layer casts rays without need");
#endif
    } else if (g_ray_count[0] != g_ray_count[1] || g_ray_hash[0] != g_ray_hash[1]) return differs("the rays asked for");
    return 1;
}

/* What must hold for the new core on every step, whatever comes in. */
static void sane(void) {
    const ws_output_t* o = &g_p[1].out;
    CHECK(finite3(o->pos) && finite3(o->vel) && finite3(o->fwd) && finite3(o->up) && finite3(o->cam_offset) && isfinite(o->cam_fov_offset_rad) &&
          finite3(o->web_anchor) && finite3(o->web_from) && finite3(o->web_center) && isfinite(o->web_length_m) && finite3(o->aim), "all numbers finite");
    CHECK(fabsf(len3(o->fwd) - 1) < 1e-3f && fabsf(len3(o->up) - 1) < 1e-3f, "fwd and up have length 1");
    CHECK(o->holds_player == (o->mode >= WS_SWING), "holds_player fits the mode");
    CHECK(o->web_on == (o->mode == WS_SWING), "web_on fits the mode");
}

#ifdef WS_TEST_LAYERS
/* ---- the layers that show the swing ---- */

static wsa_state_t g_anim;
static wsf_state_t g_fx;
static int  g_style = WSA_FULL;
static int  g_clip_seen[80];
static long g_clip_steps;

#ifdef WS_COMPARE_PLAYER /* tools/compare_player.py: the original's own player next to ours */
void compare_player_reset(void);
void compare_player(const ws_input_t* in, const ws_output_t* out, int clip, const wsa_output_t* pose, int style, int ran);
#endif
static void layers_reset(void) {
#ifdef WS_COMPARE_PLAYER
    compare_player_reset();
#endif
    wsa_state_init(&g_anim);
    wsf_state_init(&g_fx);
    g_style = WSA_FULL;
}
static void layers_step(void) {
    static ws_state_t  swing;
    static ws_output_t out;
#ifdef WS_COMPARE_PLAYER /* next to the original's player: only what is ported */
    wsa_params_t style = { g_style == WSA_FULL ? WSA_CLASSIC : (wsa_style_t)g_style, 1 };
#else
    wsa_params_t style = { (wsa_style_t)g_style, 1 };
#endif
    wsa_input_t in;
    wsa_output_t pose;
    wsf_scene_t scene;
    memcpy(&swing, &g_s, sizeof swing);
    memcpy(&out, &g_p[1].out, sizeof out);
    memset(&in, 0, sizeof in);
    in.swing_input = &g_p[1].in;
    in.swing_state = &g_s;
    in.swing = &g_p[1].out;
    memcpy(in.pos, g_p[1].out.pos, sizeof in.pos);
    memcpy(in.fwd, g_p[1].out.fwd, sizeof in.fwd);
    in.eye = g_p[1].in.cam_pos;
    g_in_layer = 1;
    wsa_step(&style, &in, &g_anim, &pose);
    wsf_step(0, &g_p[1].in, &g_s, &g_p[1].out, (const float (*)[3])pose.web_hand, &g_fx, &scene);
    g_in_layer = 0;
    CHECK(memcmp(&swing, &g_s, sizeof swing) == 0 && memcmp(&out, &g_p[1].out, sizeof out) == 0, "the layers do not touch the swing");
    g_checks++;

    /* the clip the original would play, bit for bit; the minimal style replaces it afterwards */
    const char* name = g_anim.pick.shown >= 0 ? g_x.clip_name : "";
    if (g_anim.pick.shown != g_x.clip) {
        differs("the clip");
        return;
    }
    if (g_x.clip >= 0) {
        g_clip_steps++;
        g_clip_seen[g_x.clip] = 1;
        if ((g_style == WSA_FULL || g_style == WSA_CLASSIC) && g_s.show.ran && !g_anim.missed && strcmp(name, pose.clip_name) != 0) differs("the clip's name");
        if (!same(&g_x.clip_time, &pose.clip_time, 1) || !same(&g_x.clip_phase, &pose.clip_phase, 1) || !same(&g_x.clip_blend, &pose.clip_blend, 1) ||
            g_x.clip_loop != pose.clip_loops) differs("the clip's place, fade or loop");
    }
    if (g_x.loose_on != scene.strand[1].on) {
        differs("the loose web");
    } else if (g_x.loose_on && (!same(g_x.loose_from, scene.strand[1].p[0], 3) || !same(g_x.loose_to, scene.strand[1].p[WSF_POINTS - 1], 3))) {
        differs("the ends of the loose web");
    }
    if (!same(g_x.loops, scene.loop, 6)) differs("the loop volumes");

    int whole = finite3(pose.hips) && finite3(pose.web_hand[0]) && finite3(pose.web_hand[1]) && isfinite(pose.eye_yaw), unit = 1;
    for (int j = 0; j < WSA_JOINTS; j++) {
        float a = 0, b = 0;
        whole &= finite3(pose.world_pos[j]);
        for (int k = 0; k < 4; k++) {
            a += pose.rot[j][k] * pose.rot[j][k];
            b += pose.world_rot[j][k] * pose.world_rot[j][k];
        }
        unit &= fabsf(a - 1) < 1e-4f && fabsf(b - 1) < 1e-4f;
    }
    for (int i = 0; i < 2; i++) {
        for (int k = 0; k < WSF_POINTS && scene.strand[i].on; k++) {
            whole &= finite3(scene.strand[i].p[k]);
        }
    }
    CHECK(whole && unit, "poses and webs are finite, rotations have length 1");
#ifdef WS_COMPARE_PLAYER
    compare_player(&g_p[1].in, &g_p[1].out, g_anim.pick.shown, &pose, g_style, g_s.show.ran);
#endif
}
#endif

static int step_both(float dt) {
    static ws_return_reason_t last_return;
    for (int k = 0; k < 2; k++) {
        aim_camera(&g_p[k]);
        g_p[k].in.dt_sec = dt;
    }
    memset(g_ray_count, 0, sizeof g_ray_count);
    memset(g_ray_hash, 0, sizeof g_ray_hash);
    g_layer_rays = 0;
    original_step(&g_tune, &g_p[0].in, &g_p[0].out, &g_x);
    ws_step(&g_tune, &g_p[1].in, &g_s, &g_p[1].out);
#ifdef WS_TEST_LAYERS
    layers_step();
#endif
    int ok = compare();
    sane();
    const ws_output_t* o = &g_p[1].out;
    g_seen.steps++;
    g_seen.held += o->holds_player;
    g_seen.modes[o->mode]++;
    g_seen.events |= o->events;
    g_seen.towing += o->web_towing;
    g_seen.cam += o->cam_on;
    if (o->events & WS_EV_RELEASE) {
        g_seen.releases[o->last_release]++;
    }
    if (o->last_return != last_return || (g_p[1].was_held && !o->holds_player)) {
        g_seen.returns[o->last_return]++;
        last_return = o->last_return;
    }
    host_moves(&g_p[0], dt);
    host_moves(&g_p[1], dt);
    g_time += isfinite(dt) ? dt : 0;
    return ok;
}

/* The same input for both players; value is evaluated once. */
#define BOTH(field, value) (g_p[0].in.field = g_p[1].in.field = (value))

static int run_for(float seconds, float dt) {
    for (int n = (int)(seconds / dt + 0.5f); n > 0; n--) {
        if (!step_both(dt)) {
            return 0;
        }
    }
    return 1;
}
static void put_on(float dt) {
    BOTH(toggle_pressed, 1);
    step_both(dt);
    run_for(0.3f, dt);
}

/* On a web down the street, stick forward. */
static int swinging(void) {
    build(STREET);
    start(0, 0, 0, 1.8f);
    put_on(1 / 60.0f);
    g_yaw = 0.35f;
    g_pitch = 0.45f;
    BOTH(stick_forward, 1);
    BOTH(fire_held, 1);
    run_for(0.6f, 1 / 60.0f);
    return g_p[1].out.mode == WS_SWING;
}

/* ---- parity ---- */

static uint32_t g_rand;
static uint32_t rnd(void) { g_rand = g_rand * 1664525u + 1013904223u; return g_rand >> 8; }
static float rnd01(void) { return (float)(rnd() & 0xffff) / 65535.0f; }

static float pick_dt(int kind) {
    static const float FIXED[3] = { 1 / 30.0f, 1 / 60.0f, 1 / 120.0f };
    if (kind < 3) {
        return FIXED[kind];
    }
    if (kind == 3) {
        return 0.004f + rnd01() * 0.05f;
    }
    /* hitches, pauses and nonsense between normal frames */
    static const float BAD[8] = { 0.0f, -0.0f, -0.02f, -1e30f, 0.4f, 1e30f, 1e-20f, 0.1f };
    uint32_t r = rnd() % 40;
    return r < 8 ? BAD[r] : r == 8 ? NAN : r == 9 ? INFINITY : r == 10 ? -INFINITY : 1 / 60.0f;
}

static void test_parity_scripted(void) {
    static const char* const DT_NAME[3] = { "30 fps", "60 fps", "120 fps" };
    static char name[64];
    for (int d = 0; d < 3; d++) {
        float dt = pick_dt(d);
        snprintf(name, sizeof name, "chain down the street, %s", DT_NAME[d]);
        g_scene = name;
        build(STREET);
        start(0, 0, 0, 1.8f);
        put_on(dt);
        BOTH(stick_forward, 1);
        for (int i = 0; i < 8; i++) {
            g_yaw = i % 2 ? 0.35f : -0.35f;
            g_pitch = 0.45f;
            BOTH(fire_held, 1);
            run_for(1.3f, dt);
            BOTH(fire_held, 0);
            run_for(0.45f, dt);
        }
        run_for(5, dt);
        CHECK(g_p[1].in.pos[1] > 60, "the chain gets somewhere");

        snprintf(name, sizeof name, "hold on, tap, skid and jump, %s", DT_NAME[d]);
        start(0, 0, 0, 1.45f);
        put_on(dt);
        g_yaw = 0.35f;
        g_pitch = 0.55f;
        BOTH(fire_held, 1);
        run_for(9, dt); /* comes to rest under the web */
        CHECK(g_s.web.calm, "the swing dies down on a held web");
        BOTH(fire_held, 0);
        run_for(3, dt);
        for (int i = 0; i < 6; i++) { /* taps */
            BOTH(fire_held, 1);
            run_for(0.1f, dt);
            BOTH(fire_held, 0);
            run_for(1.6f, dt);
        }
        run_for(4, dt);
        start(0, 0, 0, 1.45f);
        put_on(dt);
        g_yaw = 0.2f;
        g_pitch = 0.4f;
        run_for(0.2f, dt);
        BOTH(stick_forward, 1);
        BOTH(fire_held, 1);
        run_for(1, dt);
        BOTH(fire_held, 0);
        g_yaw = 0;
        for (int i = 0; i < 1200 && g_p[1].out.mode != WS_SKID; i++) {
            step_both(dt);
        }
        CHECK(g_p[1].out.mode == WS_SKID, "a fast landing skids");
        BOTH(jump_pressed, 1);
        step_both(dt);
        CHECK(g_p[1].out.mode == WS_AIR && g_p[1].out.vel[2] > 4, "jump off the skid");
        BOTH(stick_forward, 0);
        run_for(4, dt);

        snprintf(name, sizeof name, "behind and under a truck, %s", DT_NAME[d]);
        build(TRUCK);
        start(0, 0, 0, 1.8f);
        put_on(dt);
        g_pitch = -0.1f;
        BOTH(fire_held, 1);
        for (float t = 0; t < 14; t += dt) {
            float speed = t < 0.3f ? 0 : t < 5 ? 15.0f : t < 7 ? 2.0f : 12.0f;
            g_actor.p[1] += speed * dt;
            g_actor.p[2] += t > 9 && t < 12 ? 9 * dt : 0; /* takes off */
            BOTH(stick_right, t > 3 && t < 4 ? 1.0f : 0.0f);
            if (t > 13) {
                g_actor.there = 0;
            }
            place_actor();
            if (!step_both(dt)) {
                break;
            }
        }
    }
}

static void test_parity_fuzz(int first, int runs) {
    static const char* const DT_NAME[5] = { "30 fps", "60 fps", "120 fps", "uneven", "bad delta times" };
    static char name[96];
    for (int run = first; run < first + runs; run++) {
        int world = run % WORLDS, dt_kind = (run / WORLDS) % 5;
        g_rand = 1234567u + (uint32_t)run * 7919u;
        build(world);
        start(0, 0, 0, 1.8f);
        if (run % 3 == 1) {
            BOTH(body_height_m, 1.0f + rnd01());
        }
        if (run % 4 == 3) { /* other settings, sometimes past their limits */
            g_tune.scale = 0.3f + rnd01() * 1.5f;
            g_tune.range = rnd01() * 3.5f;
            g_tune.strength = rnd01() * 3.5f;
            g_tune.gravity = rnd01() * 3.5f;
            g_tune.wait = rnd01() * 1.5f;
            g_tune.camera = rnd01() * 2.5f;
            if (run % 16 == 3) {
                g_tune.strength = NAN;
                g_tune.range = INFINITY;
            }
        }
        int ray_mode = run % 11 == 5 ? RAYS_SOMETIMES_MISS : run % 11 == 7 ? RAYS_BAD_NUMBERS : RAYS_OK;
        int lose_rays = run % 13 == 6 ? 300 : 1000000;
        snprintf(name, sizeof name, "fuzz %d (%s, %s, rays %d)", run, WORLD_NAME[world], DT_NAME[dt_kind], ray_mode);
        g_scene = name;
        put_on(1 / 60.0f);
        g_ray_mode = ray_mode;
        float speed = 0, climb = 0;
        for (int i = 0; i < 900; i++) {
            if (i == lose_rays) {
                g_ray_mode = RAYS_NEVER_HIT;
            }
            if (rnd() % 45 == 0) {
                BOTH(fire_held, !g_p[1].in.fire_held);
            }
            if (rnd() % 40 == 0) {
                g_yaw += (rnd01() - 0.5f) * 1.6f;
                g_pitch = rnd01() * 1.5f - 0.4f;
            }
            if (rnd() % 50 == 0) {
                BOTH(stick_right, rnd01() * 2.4f - 1.2f);
                BOTH(stick_forward, rnd01() * 2.4f - 1.2f);
            }
#ifdef WS_TEST_LAYERS
            if (run % 5 == 2 && i % 97 == 0) {
#ifdef WS_COMPARE_PLAYER
                g_style = (g_style + 1) % 3; /* changed in mid flight */
#else
                g_style = (g_style + 1) % 4;
#endif
            }
#endif
            int jump = rnd() % 30 == 0, tog = rnd() % 700 == 0, cam = rnd() % 400 == 0, allow = rnd() % 500 != 0;
            BOTH(jump_pressed, jump);
            BOTH(toggle_pressed, tog);
            BOTH(cam_toggle_pressed, cam);
            BOTH(allowed, allow);
            float dt = pick_dt(dt_kind);
            if (world == TRUCK) {
                if (rnd() % 100 == 0) {
                    speed = rnd01() * 22;
                    climb = rnd() % 3 ? 0 : rnd01() * 8 - 2;
                }
                if (rnd() % 600 == 0) {
                    g_actor.there = !g_actor.there;
                }
                float t = isfinite(dt) && dt > 0 ? fminf(dt, 0.1f) : 0;
                g_actor.p[1] += speed * t;
                g_actor.p[2] = fmaxf(1.5f, g_actor.p[2] + climb * t);
                place_actor();
            }
            if (rnd() % 1200 == 0) { /* the host moves the player */
                for (int k = 0; k < 2; k++) {
                    g_p[k].in.pos[1] += 60;
                }
            }
            player_t keep[2];
            int bad = run % 7 == 4 && rnd() % 25 == 0;
            memcpy(keep, g_p, sizeof keep);
            if (bad) { /* NaN and Inf from the host: the original already guards these, so they must match too */
                float v = rnd() % 2 ? NAN : INFINITY;
                uint32_t which = rnd() % 8;
                for (int k = 0; k < 2; k++) {
                    ws_input_t* in = &g_p[k].in;
                    if (which == 0) in->pos[1] = v;
                    if (which == 1) in->vel[0] = v;
                    if (which == 2) in->fwd[2] = v;
                    if (which == 3) in->stick_right = v;
                    if (which == 4) in->body_height_m = v;
                    if (which == 5) in->cam_fov_y_rad = v;
                    if (which == 6) in->vel[0] = in->vel[1] = in->vel[2] = v;
                    if (which == 7) in->pos[0] = in->pos[2] = v;
                }
            }
            int ok = step_both(dt);
            if (bad) {
                for (int k = 0; k < 2; k++) { /* the host finds its own numbers again */
                    ws_input_t *in = &g_p[k].in, *was = &keep[k].in;
                    if (!finite3(in->pos)) memcpy(in->pos, was->pos, sizeof in->pos);
                    if (!finite3(in->vel)) memcpy(in->vel, was->vel, sizeof in->vel);
                    if (!finite3(in->fwd)) memcpy(in->fwd, was->fwd, sizeof in->fwd);
                    in->stick_right = was->stick_right;
                    in->body_height_m = was->body_height_m;
                    in->cam_fov_y_rad = was->cam_fov_y_rad;
                }
            }
            if (!ok) {
                break;
            }
        }
    }
}

/* The rare ways off a web and back to the host, each on purpose. */
static void test_parity_rare_ways(void) {
    const float dt = 1 / 60.0f;

    g_scene = "dragged into a wall by a truck";
    build(TRUCK);
    box(-12, 60, 0, -0.9f, 62, 6); /* the truck goes past it, the player behind does not */
    box(0.9f, 60, 0, 12, 62, 6);
    box(-0.9f, 60, 0.4f, 0.9f, 62, 6);
    start(0, 0, 0, 1.8f);
    put_on(dt);
    g_pitch = -0.1f;
    BOTH(fire_held, 1);
    for (int i = 0; i < 600 && !(g_p[1].out.events & WS_EV_RELEASE); i++) {
        g_actor.p[1] += (i < 30 ? 0 : 20) * dt;
        place_actor();
        step_both(dt);
    }
    CHECK(g_p[1].out.last_release == WS_RELEASE_WALL, "a wall knocks the player off the web");

    g_scene = "a truck too fast for the web";
    build(TRUCK);
    start(0, 0, 0, 1.8f);
    put_on(dt);
    g_pitch = -0.1f;
    BOTH(fire_held, 1);
    for (int i = 0; i < 900 && !(g_p[1].out.events & WS_EV_RELEASE); i++) {
        g_actor.p[1] += fminf((float)i * 1.5f, 300) * dt;
        place_actor();
        step_both(dt);
    }
    CHECK(g_p[1].out.last_release == WS_RELEASE_TOO_LONG, "the web breaks when it gets too long");

    g_scene = "a web under a low ceiling";
    clear_world();
    box(-50, -50, -5, 50, 50, 0);
    box(-50, -50, 2, 50, 50, 5); /* no room to be lifted off the ground */
    box(-10, 12, 0, 10, 13, 2);
    start(0, 0, 0, 1.8f);
    put_on(dt);
    BOTH(fire_held, 1);
    for (int i = 0; i < 600 && !(g_p[1].out.events & WS_EV_RELEASE); i++) {
        step_both(dt);
    }
    CHECK(g_p[1].out.last_release == WS_RELEASE_ON_GROUND, "standing on the ground with a web ends it");

    g_scene = "stuck in a gap";
    CHECK(swinging(), "on a web");
    BOTH(fire_held, 0);
    step_both(dt);
    BOTH(stick_forward, 0);
    {
        float x = g_p[1].out.pos[0], y = g_p[1].out.pos[1], z = g_p[1].out.pos[2];
        box(x - 2, y - 2, z - 60, x - 0.45f, y + 2, z + 40); /* a shaft as wide as the body ... */
        box(x + 0.45f, y - 2, z - 60, x + 2, y + 2, z + 40);
        box(x - 2, y - 2, z - 60, x + 2, y - 0.45f, z + 40);
        box(x - 2, y + 0.45f, z - 60, x + 2, y + 2, z + 40);
        box(x - 2, y + 0.26f, z - 4, x + 2, y + 0.6f, z - 3); /* ... with a ledge that holds a shoulder but no foot */
        run_for(4, dt);
        CHECK(g_seen.returns[WS_RETURN_STUCK] > 0, "a player who hangs in a gap is given back");
    }

    g_scene = "moved by the host";
    CHECK(swinging(), "on a web");
    for (int i = 0; i < 4; i++) {
        BOTH(pos[1], -200);
        step_both(dt);
        if (!g_p[1].out.holds_player) {
            break;
        }
    }
    CHECK(g_p[1].out.last_return == WS_RETURN_MOVED_BY_HOST && !g_p[1].out.web_on, "the host's own move wins");
}

#ifdef WS_TEST_LAYERS
static int g_clips(void) { return original_clip_count(); }
#endif
/* Fast landings with the camera turned every way, steering or not, tall and short: every direction of a skid. */
static void test_parity_skids(void) {
    const float dt = 1 / 60.0f;
    for (int i = 0; i < 24; i++) {
        g_scene = "skids in every direction";
        build(STREET);
        start(0, 0, 0, i < 12 ? 1.8f : 1.3f);
        put_on(dt);
        g_yaw = 0.2f;
        g_pitch = 0.4f;
        run_for(0.2f, dt);
        BOTH(stick_forward, 1);
        BOTH(fire_held, 1);
        run_for(1, dt);
        BOTH(fire_held, 0);
        g_yaw = 0;
        for (int k = 0; k < 600 && g_p[1].out.holds_player && g_p[1].out.ground_m > 1.5f; k++) {
            step_both(dt);
        }
        g_yaw = (float)(i % 6) * 1.0471976f;
        BOTH(stick_forward, 0);
        BOTH(stick_right, i % 12 < 6 ? 1.0f : 0.0f);
        run_for(2, dt);
    }
    CHECK(g_seen.modes[WS_SKID] > 200, "skids were compared");
}

static void test_parity_covered_everything(void) {
    for (int k = 0; k < 5; k++) {
        CHECK(g_seen.modes[k] > 0, "every mode was compared");
    }
    for (int k = WS_RELEASE_LET_GO; k <= WS_RELEASE_ON_GROUND; k++) {
        if (!g_seen.releases[k]) {
            fprintf(stderr, "  not reached: release '%s'\n", ws_release_reason_name((ws_release_reason_t)k));
        }
        CHECK(g_seen.releases[k] > 0, "every reason to release was compared");
    }
    for (int k = WS_RETURN_LANDED; k < WS_RETURN_BAD_NUMBERS; k++) {
        if (!g_seen.returns[k]) {
            fprintf(stderr, "  not reached: return '%s'\n", ws_return_reason_name((ws_return_reason_t)k));
        }
        CHECK(g_seen.returns[k] > 0, "every way back to the host was compared");
    }
    CHECK(g_seen.events == 511, "every event was compared");
    CHECK(g_seen.towing > 0 && g_seen.cam > 0, "towing and the swing camera were compared");
    printf("  parity: %ld steps, %ld of them held (swing %ld, air %ld, skid %ld, towed %ld), all bits equal\n", g_seen.steps, g_seen.held,
           g_seen.modes[WS_SWING], g_seen.modes[WS_AIR], g_seen.modes[WS_SKID], g_seen.towing);
#ifdef WS_TEST_LAYERS
    int clips = 0;
    for (int k = 0; k < g_clips(); k++) {
        clips += g_clip_seen[k];
        if (!g_clip_seen[k]) {
            fprintf(stderr, "  not reached: clip %d\n", k);
        }
    }
    printf("  layers: %ld steps with a clip, %d of the original's %d clips; clip, place, fade, loose web and loop volumes: all bits equal\n", g_clip_steps, clips, g_clips());
    CHECK(clips >= g_clips() - 3 || g_seen.steps < 250000, "nearly every clip was compared"); /* a short run reaches fewer */
#endif
    printf("  releases: let go %ld, tap %ld, actor gone %ld, wall %ld, too long %ld, on ground %ld\n", g_seen.releases[1], g_seen.releases[2],
           g_seen.releases[3], g_seen.releases[4], g_seen.releases[5], g_seen.releases[6]);
}

/* ---- the new core on its own ---- */

static void test_axes(void) {
    build(STREET);
    g_scene = "axes";
    start(0, 0, 0, 1.8f);
    put_on(1 / 60.0f);
    g_yaw = -0.35f; /* right: +X */
    g_pitch = 0.5f;
    BOTH(stick_forward, 1);
    BOTH(fire_held, 1);
    step_both(1 / 60.0f);
    CHECK(g_p[1].out.mode == WS_SWING && g_p[1].out.web_anchor[0] > 5, "aiming right finds an anchor on +X");
    CHECK(g_p[1].out.web_anchor[2] > 3 && g_p[1].out.web_anchor[1] > 5, "up is +Z, forward is +Y");
    CHECK(g_p[1].out.web_normal[0] < -0.9f || g_p[1].out.web_normal[1] < -0.9f, "the wall's normal comes back as given");
    run_for(1, 1 / 60.0f);
    CHECK(g_p[1].out.pos[1] > 5 && g_p[1].out.vel[1] > 5, "swings forward along +Y");
}

/* The same second and a half of swinging and the flight after it at each rate. */
static void test_frame_rates(void) {
    static const float FPS[3] = { 30, 60, 120 };
    float pos[3][3], speed[3], rope[3];
    for (int d = 0; d < 3; d++) {
        float dt = 1 / FPS[d];
        g_scene = "frame rates";
        build(STREET);
        start(0, 0, 0, 1.8f);
        put_on(1 / 60.0f);
        g_yaw = 0.35f;
        g_pitch = 0.45f;
        run_for(0.5f, dt);
        BOTH(stick_forward, 1);
        BOTH(fire_held, 1);
        run_for(1.4f, dt);
        rope[d] = g_p[1].out.web_length_m;
        BOTH(fire_held, 0);
        run_for(0.6f, dt);
        memcpy(pos[d], g_p[1].out.pos, sizeof pos[d]);
        speed[d] = len3(g_p[1].out.vel);
        printf("  %3.0f fps: rope %.2f m, 2 s after the shot at (%.2f, %.2f, %.2f), %.2f m/s\n", FPS[d], rope[d], pos[d][0], pos[d][1], pos[d][2], speed[d]);
    }
    for (int d = 0; d < 3; d += 2) {
        float gap[3] = { pos[d][0] - pos[1][0], pos[d][1] - pos[1][1], pos[d][2] - pos[1][2] };
        CHECK(len3(gap) < 1.5f, "30 and 120 fps end near 60 fps");
        CHECK(fabsf(speed[d] - speed[1]) < 1.5f && fabsf(rope[d] - rope[1]) < 0.5f, "speed and rope are alike at every rate");
    }
}

static void test_delta_time(void) {
    static const float NONE[6] = { 0.0f, -0.0f, -1 / 60.0f, -1e30f, NAN, INFINITY };
    g_scene = "delta time";
    for (int k = 0; k < 6; k++) {
        CHECK(swinging(), "on a web");
        ws_output_t before = g_p[1].out;
        for (int i = 0; i < 30; i++) {
            step_both(NONE[k]);
        }
        CHECK(memcmp(before.pos, g_p[1].out.pos, sizeof before.pos) == 0 && memcmp(before.vel, g_p[1].out.vel, sizeof before.vel) == 0 &&
              g_p[1].out.mode == WS_SWING && g_p[1].out.events == 0, "no time passes: nothing moves, the web holds");
        step_both(1 / 60.0f);
        CHECK(memcmp(before.pos, g_p[1].out.pos, sizeof before.pos) != 0, "and it goes on afterwards");
    }
    start(0, 0, 0, 1.8f);
    BOTH(toggle_pressed, 1);
    step_both(0); /* pressed while paused */
    CHECK(g_p[1].out.mode == WS_OFF, "a press waits while paused");
    step_both(1 / 60.0f);
    CHECK(g_p[1].out.mode == WS_READY, "and counts on the next frame");

    static const float LARGE[4] = { 0.5f, 10, 1e10f, 3e38f };
    for (int k = 0; k < 4; k++) {
        CHECK(swinging(), "on a web");
        ws_state_t s = g_s;
        ws_input_t in = g_p[1].in;
        ws_output_t a, b;
        in.dt_sec = LARGE[k];
        ws_step(&g_tune, &in, &s, &a);
        s = g_s;
        in.dt_sec = 4 / 30.0f;
        ws_step(&g_tune, &in, &s, &b);
        CHECK(memcmp(&a, &b, sizeof a) == 0, "a very long frame counts as 4/30 s");
        CHECK(run_for(1, 1 / 60.0f), "and does no harm");
    }
}

static void test_missed_rays(void) {
    g_scene = "rays never hit";
    build(STREET);
    start(0, 0, 0, 1.8f);
    put_on(1 / 60.0f);
    g_ray_mode = RAYS_NEVER_HIT;
    g_pitch = 0.5f;
    step_both(1 / 60.0f);
    step_both(1 / 60.0f);
    step_both(1 / 60.0f);
    BOTH(fire_held, 1);
    step_both(1 / 60.0f);
    CHECK((g_p[1].out.events & WS_EV_CANNOT) && !g_p[1].out.web_on && !g_p[1].out.aim_ok && !g_p[1].out.holds_player, "no anchor: no web, the host keeps the player");

    g_scene = "rays stop hitting on a web";
    CHECK(swinging(), "on a web");
    g_ray_mode = RAYS_NEVER_HIT;
    float anchor[3];
    memcpy(anchor, g_p[1].out.web_anchor, sizeof anchor);
    run_for(5, 1 / 60.0f);
    CHECK(g_p[1].out.mode == WS_SWING && memcmp(anchor, g_p[1].out.web_anchor, sizeof anchor) == 0, "the web needs no ray to hold");
    CHECK(len3(g_p[1].out.vel) < 30, "and the speed stays bounded");
    BOTH(fire_held, 0);
    run_for(2, 1 / 60.0f);
    CHECK(!g_p[1].out.holds_player && g_p[1].out.last_return == WS_RETURN_NOTHING_BELOW, "let go over nothing: given back to the host");

    g_scene = "no raycast callback";
    CHECK(swinging(), "on a web");
    ws_input_t in = g_p[1].in;
    ws_output_t out;
    in.raycast = 0;
    in.actor_to_world = in.actor_to_local = 0;
    in.dt_sec = 1 / 60.0f;
    ws_state_t s = g_s;
    for (int i = 0; i < 300; i++) {
        ws_step(0, &in, &s, &out);
        CHECK(finite3(out.pos) && finite3(out.vel), "finite without callbacks");
    }
}

/* Numbers the original lets through: finite, but their squares are not. */
static int unusable(const ws_output_t* o) {
    for (int k = 0; k < 3; k++) {
        if (!(fabsf(o->cam_offset[k]) < 1e6f) || !(fabsf(o->pos[k]) < 1e6f) || !(fabsf(o->vel[k]) < 1e6f)) {
            return 1;
        }
    }
    return fabsf(len3(o->fwd) - 1) > 1e-3f;
}
static void test_absurd_input(void) {
    static const char* const WHAT[5] = { "camera place", "camera direction", "position", "velocity", "facing" };
    g_scene = "absurd input";
    printf("  steps with unusable output out of 20, original / new core:");
    for (int k = 0; k < 5; k++) {
        int bad_steps[2] = { 0, 0 };
        for (int held = 0; held < 2; held++) {
            CHECK(swinging(), "on a web");
            if (!held) {
                BOTH(allowed, 0);
                step_both(1 / 60.0f);
                BOTH(allowed, 1);
            }
            for (int i = 0; i < 10; i++) {
                ws_input_t keep[2] = { g_p[0].in, g_p[1].in };
                for (int j = 0; j < 2; j++) {
                    ws_input_t* in = &g_p[j].in;
                    aim_camera(&g_p[j]);
                    in->dt_sec = 1 / 60.0f;
                    if (i < 5) {
                        float* bad[5] = { in->cam_pos, in->cam_fwd, in->pos, in->vel, in->fwd };
                        bad[k][0] = 1e30f;
                        bad[k][1] = -1e30f;
                    }
                }
                original_step(&g_tune, &g_p[0].in, &g_p[0].out, &g_x);
                ws_step(&g_tune, &g_p[1].in, &g_s, &g_p[1].out);
                sane();
                for (int j = 0; j < 2; j++) {
                    bad_steps[j] += unusable(&g_p[j].out);
                    g_p[j].in = keep[j];
                    if (g_p[j].out.holds_player && !unusable(&g_p[j].out)) {
                        memcpy(g_p[j].in.pos, g_p[j].out.pos, sizeof g_p[j].in.pos);
                        memcpy(g_p[j].in.vel, g_p[j].out.vel, sizeof g_p[j].in.vel);
                    }
                }
            }
        }
        printf("%s %s %d/%d", k ? "," : "", WHAT[k], bad_steps[0], bad_steps[1]);
        CHECK(bad_steps[1] == 0, "the new core's output stays usable");
    }
    printf("\n");
}

static void test_api_safety_and_two_players(void) {
    ws_output_t out;
    ws_state_t s, a, b;
    CHECK(swinging(), "on a web");
    ws_step(0, 0, &g_s, &out);
    ws_step(0, &g_p[1].in, 0, &out);
    ws_step(0, &g_p[1].in, &g_s, 0);
    ws_state_init(0);
    ws_params_defaults(0);
    memset(&s, 0, sizeof s);
    ws_step(0, &g_p[1].in, &s, &out);
    CHECK(out.mode == WS_OFF && s.scale == 1, "a zeroed state starts as if initialised");
    CHECK(strcmp(ws_mode_name((ws_mode_t)99), "?") == 0, "names of unknown values");

    /* two players in one process, and a snapshot that replays to the same result */
    a = b = g_s;
    ws_input_t ia = g_p[1].in, ib = ia;
    ws_output_t oa, ob;
    ib.stick_right = 1;
    ia.dt_sec = ib.dt_sec = 1 / 60.0f;
    for (int i = 0; i < 30; i++) {
        ws_step(0, &ia, &a, &oa);
        ws_step(0, &ib, &b, &ob);
    }
    ws_output_t alone;
    s = g_s;
    for (int i = 0; i < 30; i++) {
        ws_step(0, &ia, &s, &alone);
    }
    CHECK(memcmp(&alone, &oa, sizeof oa) == 0, "a second player does not disturb the first");
    CHECK(memcmp(oa.pos, ob.pos, sizeof oa.pos) != 0, "and has a flight of their own");
}

/* test_web_swing [runs [first]]: how many random flights to compare, and the number of the first one. */
int main(int argc, char** argv) {
    int runs = argc > 1 ? atoi(argv[1]) : 300, first = argc > 2 ? atoi(argv[2]) : 0;
    printf("Running web_swing tests...\n");
    test_parity_scripted();
    test_parity_fuzz(first, runs);
    test_parity_rare_ways();
    test_parity_skids();
    test_parity_covered_everything();
    test_axes();
    test_frame_rates();
    test_delta_time();
    test_missed_rays();
    test_absurd_input();
    test_api_safety_and_two_players();

    if (g_failures > 0) {
        fprintf(stderr, "web_swing tests: %d failure(s)\n", g_failures);
        return 1;
    }
    printf("web_swing tests: ALL PASSED (11 suites, %ld checks)\n", g_checks);
    return 0;
}
