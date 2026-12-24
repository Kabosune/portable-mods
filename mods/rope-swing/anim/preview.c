/* preview.c - Draws a played scene as rows of frames, one row per view: raw RGB on stdout, a line per frame on stderr. For preview.py.
 *   preview <scene> <from s> <to s> <frames> <style 1..2> <preset 0..4> */
#include "scenes.h"

#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { W = 170, H = 200, S = 2, VIEWS = 4 };
#define TALL 3.1f
static float depth[H * S][W * S], color[H * S][W * S][3];
typedef struct view { float right[3], up[3], in[3]; } view_t; /* in: away from the eye */

static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void ball(const view_t* v, const float p[3], float r, const float c[3], const float mid[3]) {
    const float k = H * S / TALL, o[3] = { p[0] - mid[0], p[1] - mid[1], p[2] - mid[2] };
    const float px = W * S / 2.f + dot3(o, v->right) * k, py = H * S / 2.f - dot3(o, v->up) * k, pr = fmaxf(r * k, .6f), d = dot3(o, v->in);
    if (!(px > -500 && px < 2000 && py > -500 && py < 2000)) return;
    for (int j = (int)(py - pr); j <= (int)(py + pr) + 1; j++) for (int i = (int)(px - pr); i <= (int)(px + pr) + 1; i++) {
        const float a = ((float)i - px) / pr, b = (py - (float)j) / pr, q = 1 - a * a - b * b;
        if (q < 0 || i < 0 || j < 0 || i >= W * S || j >= H * S) continue;
        const float n = sqrtf(q), at = d - n * r;
        if (at < depth[j][i]) {
            const float lit = .34f + .66f * fmaxf(0, a * -.35f + b * .62f + n * .70f);
            depth[j][i] = at;
            for (int m = 0; m < 3; m++) color[j][i][m] = c[m] * lit;
        }
    }
}
static void cone(const view_t* v, const courier_part_t* p, const float mid[3]) {
    const float wide = fabsf(p->flat);
    const int rows = wide > 1.05f ? 5 : 1;
    for (int i = 0; i <= 14; i++) {
        const float t = (float)i / 14, r = p->ra + (p->rb - p->ra) * t;
        for (int k = 0; k < rows; k++) {
            float off = rows > 1 ? ((float)k / (float)(rows - 1) * 2 - 1) * (wide - 1) * r : 0, at[3];
            for (int m = 0; m < 3; m++) at[m] = p->a[m] + (p->b[m] - p->a[m]) * t + p->side[m] * off;
            ball(v, at, r, p->color, mid);
        }
    }
}

int main(int argc, char** argv) {
    int id = -1;
    for (int i = 0; argc > 1 && i < SCENES; i++) if (!strcmp(argv[1], SCENE_NAME[i])) id = i;
    const float from = argc > 2 ? (float)atof(argv[2]) : 0, to = argc > 3 ? (float)atof(argv[3]) : 2;
    const int frames = argc > 4 ? atoi(argv[4]) : 10, style = argc > 5 ? atoi(argv[5]) : 2, preset = argc > 6 ? atoi(argv[6]) : 0;
    if (id < 0 || frames < 2 || frames > 24) return 1;
    static scene_t c;
    static ra_state_t a;
    static unsigned char out[VIEWS * H][24 * W][3];
    scene_start(&c, (scene_id_t)id, (rs_preset_id_t)preset);
    ra_init(&a, 7);
    const float dt = 1 / 60.f;
    for (int shot = 0; shot < frames; ) {
        ra_near_t near_by;
        scene_step(&c, dt);
        ra_look_around(scene_ray, &c.world, &c.state, &c.motion, &near_by);
        ra_step((ra_style_t)style, &c.params, &c.state, &c.motion, &near_by, dt, &a);
        if (c.t < from + (to - from) * (float)shot / (float)(frames - 1) - 1e-4f) continue;
        sp_clip_info_t info = { 0 };
        sp_clip_info(a.clip, &info);
        fprintf(stderr, "%.2f|%s|%s|%.0f m/s\n", (double)c.t, ra_mode_name(a.mode), info.name ? info.name : "-", (double)c.state.speed);
        courier_part_t part[COURIER_PARTS];
        const int parts = courier_parts(&a.courier, &a.body, part);
        const float mid[3] = { a.body.pos[SP_HIPS][0], a.body.pos[SP_HIPS][1], a.body.pos[SP_HIPS][2] + .12f };
        for (int n = 0; n < VIEWS; n++) {
            /* From the right, from the front, from behind and above, from the left front low; all seen from the way it travels */
            static const float YAW[VIEWS] = { 1.5708f, 3.1416f, .45f, -2.4f }, PITCH[VIEWS] = { 0, 0, .5f, -.15f };
            const float y = c.motion.facing_yaw_rad + YAW[n], q = PITCH[n];
            const view_t v = { { cosf(y), sinf(y), 0 }, { -sinf(y) * sinf(q), cosf(y) * sinf(q), cosf(q) }, { -sinf(y) * cosf(q), cosf(y) * cosf(q), -sinf(q) } };
            for (int j = 0; j < H * S; j++) for (int i = 0; i < W * S; i++) {
                const float x = ((float)i - W * S / 2.f) * TALL / (H * S), z = (H * S / 2.f - (float)j) * TALL / (H * S);
                float o[3];
                for (int m = 0; m < 3; m++) o[m] = mid[m] + v.right[m] * x + v.up[m] * z - v.in[m] * 1.3f; /* what is nearer is left out */
                rs_raycast_hit_t h = { 0 };
                depth[j][i] = 1e9f;
                for (int m = 0; m < 3; m++) color[j][i][m] = .95f;
                if (scene_ray(o, v.in, 30, &h, &c.world)) {
                    const float *p = h.point, one = fabsf(h.normal[2]) > .5f ? p[0] : fabsf(h.normal[0]) > .5f ? p[1] : p[0], two = fabsf(h.normal[2]) > .5f ? p[1] : p[2];
                    const float shade = (((int)floorf(one * 2) + (int)floorf(two * 2)) & 1 ? .74f : .68f) + (fabsf(h.normal[2]) > .5f ? 0 : .08f);
                    depth[j][i] = h.distance_m - 1.3f;
                    for (int m = 0; m < 3; m++) color[j][i][m] = shade;
                }
            }
            for (int i = 0; i < parts; i++) cone(&v, &part[i], mid);
            if (c.state.line.active) {
                static const float LINE[3] = { .85f, .15f, .15f };
                float d[3] = { c.state.anchor.point[0] - a.grip[0], c.state.anchor.point[1] - a.grip[1], c.state.anchor.point[2] - a.grip[2] };
                const float l = sqrtf(dot3(d, d));
                for (float k = 0; k < fminf(l, 4); k += .008f) {
                    const float at[3] = { a.grip[0] + d[0] / l * k, a.grip[1] + d[1] / l * k, a.grip[2] + d[2] / l * k };
                    ball(&v, at, .010f, LINE, mid);
                }
            }
            for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) for (int m = 0; m < 3; m++) {
                float sum = 0;
                for (int q2 = 0; q2 < S * S; q2++) sum += color[j * S + q2 / S][i * S + q2 % S][m];
                out[n * H + j][shot * W + i][m] = (unsigned char)(fminf(sum / (S * S), 1) * 255);
            }
        }
        shot++;
    }
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    for (int j = 0; j < VIEWS * H; j++) fwrite(out[j], 3, (size_t)(frames * W), stdout);
    return 0;
}
