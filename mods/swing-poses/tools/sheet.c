// SPDX-License-Identifier: MIT
/* sheet.c - Draws one clip on the courier as a strip of frames: raw RGB on stdout, W x H per frame, side by side. For sheet.py.
 *   sheet <clip> <frames> <views 1..2> */
#include "../courier/courier.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { W = 150, H = 190, S = 2 }; /* S: finer inside */
static float depth[H * S][W * S];
static float color[H * S][W * S][3];

/* yaw: which side it is seen from. The picture is centered on the body and 2.5 m high. */
static void ball(const float p[3], float r, const float c[3], const float mid[3], float yaw) {
    const float k = H * S / 2.5f, cy = cosf(yaw), sy = sinf(yaw);
    float x = p[0] - mid[0], y = p[1] - mid[1], z = p[2] - mid[2], u = x * cy + y * sy, d = -x * sy + y * cy;
    float px = W * S / 2.f + u * k, py = H * S / 2.f - z * k, pr = r * k;
    for (int j = (int)(py - pr); j <= (int)(py + pr) + 1; j++) {
        for (int i = (int)(px - pr); i <= (int)(px + pr) + 1; i++) {
            float a = ((float)i - px) / pr, b = (py - (float)j) / pr, q = 1 - a * a - b * b;
            if (q < 0 || i < 0 || j < 0 || i >= W * S || j >= H * S) {
                continue;
            }
            float n = sqrtf(q), at = d - n * r;
            if (at < depth[j][i]) {
                float lit = .34f + .66f * fmaxf(0, a * -.35f + b * .62f + n * .70f);
                depth[j][i] = at;
                for (int m = 0; m < 3; m++) {
                    color[j][i][m] = c[m] * lit;
                }
            }
        }
    }
}
static void cone(const courier_part_t* p, const float mid[3], float yaw) {
    float wide = fabsf(p->flat);
    int rows = wide > 1.05f ? 5 : 1;
    for (int i = 0; i <= 14; i++) {
        float t = (float)i / 14, r = p->ra + (p->rb - p->ra) * t;
        for (int k = 0; k < rows; k++) {
            float off = rows > 1 ? ((float)k / (float)(rows - 1) * 2 - 1) * (wide - 1) * r : 0, at[3];
            for (int m = 0; m < 3; m++) {
                at[m] = p->a[m] + (p->b[m] - p->a[m]) * t + p->side[m] * off;
            }
            ball(at, r, p->color, mid, yaw);
        }
    }
}

int main(int argc, char** argv) {
    int clip = argc > 1 ? sp_clip_find(argv[1]) : -1, frames = argc > 2 ? atoi(argv[2]) : 8, views = argc > 3 ? atoi(argv[3]) : 1;
    sp_clip_info_t info;
    if (!sp_clip_info(clip, &info) || frames < 2 || frames > 40 || views < 1 || views > 2) {
        return 1;
    }
    static unsigned char out[2 * H][40 * W][3];
    sp_state_t s;
    courier_t c;
    sp_state_init(&s);
    courier_init(&c);
    const float dt = 1 / 120.f, slow = info.kind == SP_CLIP_SWEEP ? 1.6f : 1, run = info.seconds * slow;
    const int lead = info.kind == SP_CLIP_ONCE ? 1 : 60, steps = (int)(run / dt);
    for (int n = -lead, shot = 0; shot < frames && n < steps + 200; n++) {
        float t = fmaxf((float)n, 0) * dt / slow;
        sp_layer_t layer = { clip, info.kind == SP_CLIP_LOOP ? (float)(n + lead) * dt : t, 1, 0 };
        sp_input_t in;
        sp_output_t o;
        memset(&in, 0, sizeof in);
        in.layer = &layer;
        in.layers = 1;
        in.forward[1] = in.up[2] = 1;
        in.hips[2] = info.floor ? .95f : 0;
        if (info.kind == SP_CLIP_SWEEP) { /* on an arc of 45 degrees to both sides */
            float a = (t - .5f) * 1.57f;
            in.up[1] = -sinf(a);
            in.forward[2] = sinf(a);
            in.up[2] = in.forward[1] = cosf(a);
        }
        for (int h = info.holds == 2 ? 0 : 1; info.holds && h < 2; h++) { /* a line overhead */
            in.hand[h].kind = SP_HOLD_LINE;
            in.hand[h].weight = 1;
            float up = info.holds == 2 && !h ? .98f : 1.1f, x = info.holds == 2 ? 0 : .06f;
            in.hand[h].pos[0] = x;
            in.hand[h].pos[1] = in.up[1] * up;
            in.hand[h].pos[2] = in.up[2] * up;
            memcpy(in.hand[h].dir, in.up, sizeof in.up);
        }
        if (info.floor) {
            in.solids = 1;
            in.solid[0].normal[2] = 1;
        }
        const float still[3] = { 0, 0, 0 };
        sp_step(NULL, NULL, &in, dt, &s, &o);
        courier_scarf(&c, &o, still, dt);
        int due = (int)((float)shot * (float)steps / (float)(info.kind == SP_CLIP_LOOP ? frames : frames - 1));
        if (n < due) {
            continue;
        }
        courier_part_t part[COURIER_PARTS];
        int parts = courier_parts(&c, &o, part);
        float mid[3] = { 0, 0, info.floor ? .9f : info.holds ? .1f : 0 };
        for (int v = 0; v < views; v++) {
            for (int j = 0; j < H * S; j++) {
                for (int i = 0; i < W * S; i++) {
                    depth[j][i] = 1e9f;
                    float ground = info.floor && j > H * S / 2 + (int)(.9f * H * S / 2.5f) ? .72f : .95f;
                    color[j][i][0] = color[j][i][1] = color[j][i][2] = ground;
                }
            }
            for (int i = 0; i < parts; i++) {
                cone(&part[i], mid, v ? 3.14159f : 1.5708f);
            }
            if (info.holds) {
                static const float LINE[3] = { .25f, .27f, .32f };
                for (int i = 0; i < 90; i++) {
                    float k = .9f + .008f * (float)i, at[3] = { in.hand[1].pos[0], in.up[1] * k, in.up[2] * k };
                    ball(at, .008f, LINE, mid, v ? 3.14159f : 1.5708f);
                }
            }
            for (int j = 0; j < H; j++) {
                for (int i = 0; i < W; i++) {
                    for (int m = 0; m < 3; m++) {
                        float sum = 0;
                        for (int q = 0; q < S * S; q++) {
                            sum += color[j * S + q / S][i * S + q % S][m];
                        }
                        out[v * H + j][shot * W + i][m] = (unsigned char)(fminf(sum / (S * S), 1) * 255);
                    }
                }
            }
        }
        shot++;
    }
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    for (int j = 0; j < views * H; j++) {
        fwrite(out[j], 3, (size_t)(frames * W), stdout);
    }
    return 0;
}
