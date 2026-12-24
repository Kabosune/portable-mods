/* scenes.h - Small played scenes, one for each thing the body can do. For test_rope_anim.c and preview.c. */
#ifndef ROPE_ANIM_SCENES_H
#define ROPE_ANIM_SCENES_H

#include "rope_anim.h"

#include <math.h>
#include <string.h>

typedef struct scene_box { float lo[3], hi[3]; } scene_box_t;
typedef struct scene_world { scene_box_t box[96]; int count; float floor; } scene_world_t;

static int scene_ray(const float o[3], const float d[3], float most, rs_raycast_hit_t* out, void* ctx) {
    const scene_world_t* w = (const scene_world_t*)ctx;
    float best = most, n[3] = { 0, 0, 0 };
    int found = 0;
    if (d[2] < -1e-7f && o[2] >= w->floor && (w->floor - o[2]) / d[2] <= best) {
        best = (w->floor - o[2]) / d[2];
        n[2] = 1;
        found = 1;
    }
    for (int i = 0; i < w->count; i++) {
        const scene_box_t* b = &w->box[i];
        float in = -1e9f, away = 1e9f;
        int axis = 0, miss = 0;
        for (int a = 0; a < 3 && !miss; a++) {
            if (fabsf(d[a]) < 1e-9f) { miss = o[a] < b->lo[a] || o[a] > b->hi[a]; continue; }
            float t0 = (b->lo[a] - o[a]) / d[a], t1 = (b->hi[a] - o[a]) / d[a];
            if (t0 > t1) { const float t = t0; t0 = t1; t1 = t; }
            if (t0 > in) { in = t0; axis = a; }
            away = fminf(away, t1);
        }
        if (!miss && in <= away && in >= 0 && in <= best) {
            best = in;
            n[0] = n[1] = n[2] = 0;
            n[axis] = d[axis] > 0 ? -1.0f : 1.0f;
            found = 1;
        }
    }
    if (!found) return 0;
    out->hit = 1;
    out->distance_m = best;
    for (int a = 0; a < 3; a++) { out->point[a] = o[a] + d[a] * best; out->normal[a] = n[a]; }
    return 1;
}

typedef enum scene_id {
    SC_RUN_STOP, SC_JUMP, SC_CITY, SC_PENDULUM, SC_LINE_JUMP, SC_DIVE, SC_LONG_FALL, SC_LAND_SOFT, SC_LAND_FIRM, SC_LAND_HARD, SC_ROLL, SC_SLIDE,
    SC_WALL_TOUCH, SC_WALL_BRACE, SC_WALL_SLAM, SC_WALL_SIDE, SC_WALL_UP, SC_WALL_KICK, SC_WALL_LINE, SC_GROUND_START, SC_HANG, SCENES
} scene_id_t;
static const char* const SCENE_NAME[SCENES] = { "run_stop", "jump", "city", "pendulum", "line_jump", "dive", "long_fall", "land_soft", "land_firm", "land_hard", "roll", "slide",
    "wall_touch", "wall_brace", "wall_slam", "wall_side", "wall_up", "wall_kick", "wall_line", "ground_start", "hang" };
static const float SCENE_SECONDS[SCENES] = { 4.0f, 2.2f, 30.0f, 12.0f, 4.0f, 6.0f, 7.0f, 2.5f, 2.5f, 3.0f, 3.0f, 3.5f, 2.5f, 2.0f, 2.0f, 2.0f, 2.0f, 2.2f, 2.5f, 4.0f, 8.0f };

typedef struct scene {
    scene_id_t    id;
    scene_world_t world;
    rs_params_t   params;
    rs_input_t    in;
    rs_state_t    state;
    rs_motion_t   motion;
    float         t, hook[3], free;
    int           hold, jumped;
} scene_t;

static int scene_hook(const rs_input_t* in, const float body[3], rs_anchor_t* out, void* ctx) {
    (void)in; (void)body;
    memcpy(out->point, ctx, sizeof out->point);
    out->normal[2] = -1;
    out->host_owned = 1;
    return 1;
}
static void scene_add(scene_world_t* w, float x0, float y0, float z0, float x1, float y1, float z1) {
    scene_box_t* b = &w->box[w->count++];
    b->lo[0] = x0; b->lo[1] = y0; b->lo[2] = z0; b->hi[0] = x1; b->hi[1] = y1; b->hi[2] = z1;
}

static void scene_start(scene_t* c, scene_id_t id, rs_preset_id_t preset) {
    memset(c, 0, sizeof *c);
    c->id = id;
    rs_params_defaults(preset, &c->params);
    rs_state_init(&c->state);
    rs_motion_init(&c->motion);
    rs_input_t* in = &c->in;
    in->on_ground = -1;
    in->raycast = scene_ray;
    in->raycast_ctx = &c->world;
#define AT(x, y, z, vx, vy, vz) do { in->pos[0] = x; in->pos[1] = y; in->pos[2] = z; in->vel[0] = vx; in->vel[1] = vy; in->vel[2] = vz; } while (0)
#define HOOK(x, y, z) do { c->hook[0] = x; c->hook[1] = y; c->hook[2] = z; in->anchor_hook = scene_hook; in->anchor_ctx = c->hook; } while (0)
    if (id >= SC_WALL_TOUCH && id <= SC_WALL_LINE) scene_add(&c->world, -40, 10, -100, 60, 20, 300); /* Its face at y = 10 */
    switch (id) {
    case SC_CITY: case SC_GROUND_START: {
        static const float tall[7] = { 46, 34, 58, 40, 66, 44, 52 };
        for (int i = 0; i < 44; i++) {
            const float y = -40.0f + 40.0f * (float)i, h = tall[(i * 3) % 7], g = tall[(i * 5 + 2) % 7];
            scene_add(&c->world, -42, y, 0, -12, y + 28, h);
            scene_add(&c->world, 12, y + 8, 0, 42, y + 36, g);
        }
        if (id == SC_CITY) AT(0, 0, 26, 0, 6, 0);
        break;
    }
    case SC_PENDULUM:  AT(0, 0, 30, 0, 0, 0); HOOK(0, 14, 46); c->params.line_shorten = 0; break;
    case SC_HANG:      AT(0, 0, 30, 1, 3, 0); HOOK(0, 0.5f, 40); break;
    case SC_LINE_JUMP: AT(0, 0, 30, 0, 14, 0); HOOK(0, 14, 52); break;
    case SC_DIVE:      AT(0, 0, 190, 0, 22, 2); break;
    case SC_LONG_FALL: AT(0, 0, 150, 0, 1.5f, 6); break;
    case SC_LAND_SOFT: AT(0, 0, 1.2f, 0, 1, 1); break;
    case SC_LAND_FIRM: AT(0, 0, 6, 0, 1.5f, -6); break;
    case SC_LAND_HARD: AT(0, 0, 14, 0, 1, -18); break;
    case SC_ROLL:      AT(0, 0, 14, 0, 11, -20); break;
    case SC_SLIDE:     AT(0, 0, 4, 0, 24, -7); break;
    case SC_WALL_TOUCH: AT(0, 7, 60, 0, 4, 2); break;
    case SC_WALL_BRACE: AT(0, 6, 60, 0, 11, 1); break;
    case SC_WALL_SLAM: AT(0, 2, 60, 0, 24, 0); break;
    case SC_WALL_SIDE: AT(0, 8.5f, 60, 16, 5, 3); break;
    case SC_WALL_UP:   AT(0, 7, 60, 0, 5, 17); break;
    case SC_WALL_KICK: AT(0, 7, 60, 0, 8, 6); break;
    case SC_WALL_LINE: AT(0, 4, 40, 0, 5, 0); HOOK(0, 9.7f, 62); break;
    default: break;
    }
#undef AT
#undef HOOK
    c->motion.facing_yaw_rad = 0;
}

/* One frame of the player and the movement. */
static void scene_step(scene_t* c, float dt) {
    rs_input_t* in = &c->in;
    rs_state_t* s = &c->state;
    const float t = c->t;
    const float climb = atan2f(s->vel[2], hypotf(s->vel[0], s->vel[1]));
    in->dt_sec = dt;
    in->wish_forward = in->wish_right = 0;
    in->jump_pressed = in->swing_held = 0;
#define TAP(when) (t >= (when) && !c->jumped ? (c->jumped = 1) : 0)
    switch (c->id) {
    case SC_RUN_STOP: in->wish_forward = t > 0.6f && t < 2.4f ? 1.0f : 0.0f; in->wish_right = t > 1.5f && t < 2.4f ? 0.8f : 0.0f; break;
    case SC_JUMP: in->wish_forward = 1; in->jump_pressed = TAP(0.9f); in->jump_held = in->jump_pressed; break;
    case SC_GROUND_START:
    case SC_CITY:
        if (s->line.active) { c->hold = !(climb > 0.45f && s->swing_time_sec > 0.3f); c->free = 0; }
        else { c->free += dt; if (!c->hold) c->hold = c->id == SC_GROUND_START && s->on_ground ? t > 1.0f : c->free > 0.55f && s->vel[2] < 1; }
        in->swing_held = c->hold;
        in->wish_forward = 1;
        in->cam_yaw_rad += s->camera_yaw_delta_rad;
        in->cam_yaw_rad += (atan2f(s->pos[0] * 0.03f, 1) + 0.12f * sinf(t * 0.9f) - in->cam_yaw_rad) * fminf(1, 3 * dt);
        break;
    case SC_PENDULUM: case SC_HANG: in->swing_held = 1; break;
    case SC_LINE_JUMP: in->swing_held = !c->jumped; if (climb > 0.35f && s->swing_time_sec > 0.4f) in->jump_pressed = TAP(0.2f); break;
    case SC_WALL_TOUCH: case SC_WALL_BRACE: case SC_WALL_SLAM: case SC_WALL_UP: in->wish_forward = 1; break;
    case SC_WALL_SIDE: in->wish_forward = 0.5f; in->wish_right = 0.8f; break;
    case SC_WALL_KICK: in->wish_forward = c->jumped ? 0.0f : 1.0f; in->jump_pressed = TAP(0.62f); break;
    case SC_WALL_LINE: in->swing_held = 1; in->wish_forward = 1; break;
    default: break;
    }
#undef TAP
    rs_step(&c->params, in, s, s);
    rs_motion_update(&c->params, s, dt, &c->motion);
    memcpy(in->pos, s->pos, sizeof in->pos);
    memcpy(in->vel, s->vel, sizeof in->vel);
    c->t += dt;
}

#endif /* ROPE_ANIM_SCENES_H */
