// SPDX-License-Identifier: GPL-3.0-only
/*
 * film.c - Pictures of the test page without a browser: runs web/page.c with a scripted player and draws chosen
 * frames in software, so that poses can be looked at in order and from any side. film.py builds and calls it.
 *
 *   film <out.ppm> <style> <fps> <size> <view> <from> <every> <count> <script>
 *   view    side | other | front | back | game | top | three, + "z<meters>" for the height of the picture (side z2.6)
 *   script  time:command,... in order. Commands: + - fire jump f b l r (keys down / up), yaw=, pitch= (degrees), at=x/y/z,
 *           vel=x/y/z (on foot), wear, style=, turn= (degrees a second), fast, blazing, seed=, move= (this swing or trick, by its name in moves.py)
 * One line per picture goes to stdout: time, mode, clip, speed, height, arc.
 */
#if defined(__GNUC__) && !defined(__wasm__)
#pragma GCC diagnostic ignored "-Wattributes"
#endif
#include "../../web/page.c"
#include "../wsa_moves.h"

#include <stdio.h>
#include <stdlib.h>

static unsigned char* g_pic;
static float* g_far;
static int g_w, g_h, g_ox, g_oy, g_stride;
static float g_e[3], g_f[3], g_r[3], g_u[3], g_zoom;

static float dot3(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross3(const float* a, const float* b, float* o) {
    float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0];
    o[0] = x; o[1] = y; o[2] = z;
}
static void unit3(float* a) {
    float l = sqrtf(dot3(a, a));
    for (int i = 0; i < 3 && l > 1e-9f; i++) a[i] /= l;
}
static void put(int x, int y, float far, const float* c) {
    if (x < 0 || y < 0 || x >= g_w || y >= g_h || far >= g_far[y * g_w + x]) return;
    g_far[y * g_w + x] = far;
    unsigned char* p = &g_pic[((y + g_oy) * g_stride + x + g_ox) * 3];
    for (int i = 0; i < 3; i++) p[i] = (unsigned char)(clampf(c[i], 0, 1) * 255);
}
typedef struct corner { float x, y, z, n[3]; } corner_t;
static corner_t project(const float* p, const float* n) {
    float d[3] = { p[0] - g_e[0], p[1] - g_e[1], p[2] - g_e[2] };
    corner_t c;
    c.z = dot3(d, g_f);
    float k = g_zoom * (float)g_h / fmaxf(c.z, 0.01f);
    c.x = (float)g_w / 2 + dot3(d, g_r) * k;
    c.y = (float)g_h / 2 - dot3(d, g_u) * k;
    memcpy(c.n, n, sizeof c.n);
    return c;
}
static void triangle(const corner_t* a, const corner_t* b, const corner_t* c, const float* color, float glow) {
    if (a->z < 0.05f || b->z < 0.05f || c->z < 0.05f) return;
    float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    if (fabsf(area) < 1e-6f) return;
    int x0 = (int)fmaxf(0, floorf(fminf(a->x, fminf(b->x, c->x)))), x1 = (int)fminf((float)g_w - 1, ceilf(fmaxf(a->x, fmaxf(b->x, c->x))));
    int y0 = (int)fmaxf(0, floorf(fminf(a->y, fminf(b->y, c->y)))), y1 = (int)fminf((float)g_h - 1, ceilf(fmaxf(a->y, fmaxf(b->y, c->y))));
    static const float SUN[3] = { 0.39f, -0.49f, 0.78f };
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f;
            float u = ((px - a->x) * (c->y - a->y) - (py - a->y) * (c->x - a->x)) / area, v = ((b->x - a->x) * (py - a->y) - (b->y - a->y) * (px - a->x)) / area;
            if (u < 0 || v < 0 || u + v > 1) continue;
            float w = 1 - u - v, n[3], col[3];
            for (int i = 0; i < 3; i++) n[i] = a->n[i] * w + b->n[i] * u + c->n[i] * v;
            unit3(n);
            float light = 0.50f + 0.12f * n[2] + 0.48f * fmaxf(dot3(n, SUN), 0);
            for (int i = 0; i < 3; i++) col[i] = color[i] * (light + (1 - light) * glow);
            put(x, y, a->z * w + b->z * u + c->z * v, col);
        }
    }
}
static void draw_part(const part_t* p, int around, int rings) {
    float z[3] = { p->b[0] - p->a[0], p->b[1] - p->a[1], p->b[2] - p->a[2] }, x[3], y[3];
    if (dot3(z, z) < 1e-12f) { z[0] = z[1] = 0; z[2] = 1; }
    unit3(z);
    float k = dot3(p->side, z);
    for (int i = 0; i < 3; i++) x[i] = p->side[i] - z[i] * k;
    if (dot3(x, x) < 1e-4f) { const float any[3] = { fabsf(z[0]) < 0.8f, fabsf(z[0]) >= 0.8f, 0 }; cross3(z, any, x); }
    unit3(x);
    cross3(z, x, y);
    float wide = fabsf(p->flat), ends = p->flat < 0 ? 0.08f : 1;
    corner_t row[2][33];
    for (int r = 0; r < rings * 2 + 2; r++) {
        int end = r > rings;
        float a = (float)(end ? r - rings - 1 : r - rings) / (float)rings * 1.5707963f, cr = cosf(a), sr = sinf(a), rad = end ? p->rb : p->ra;
        for (int s = 0; s <= around; s++) {
            float t = (float)s / (float)around * 6.2831853f, cx = cr * cosf(t), cy = cr * sinf(t), at[3], n[3];
            for (int i = 0; i < 3; i++) {
                at[i] = (end ? p->b[i] : p->a[i]) + (x[i] * cx * wide + y[i] * cy + z[i] * sr * ends) * rad;
                n[i] = x[i] * cx / wide + y[i] * cy + z[i] * sr;
            }
            unit3(n);
            row[r & 1][s] = project(at, n);
        }
        for (int s = 0; r && s < around; s++) {
            triangle(&row[0][s], &row[1][s], &row[1][s + 1], p->color, p->glow);
            triangle(&row[0][s], &row[1][s + 1], &row[0][s + 1], p->color, p->glow);
        }
    }
}
static void draw(const char* view) {
    const char* z = strchr(view, 'z');
    float high = z ? (float)atof(z + 1) : 2.8f, mid[3], way[3] = { 0, 0, 0 };
    static float heading[2] = { 0, 1 };
    const float* v = g_in.vel;
    if (!strncmp(view, "fix", 3)) { heading[0] = 0; heading[1] = 1; } /* along +Y whatever the player does */
    else if (v[0] * v[0] + v[1] * v[1] > 1) { heading[0] = v[0]; heading[1] = v[1]; float l = hypotf(v[0], v[1]); heading[0] /= l; heading[1] /= l; }
    const char* kind = strncmp(view, "fix", 3) ? view : view + 3;
    for (int i = 0; i < 3; i++) mid[i] = (g_body.world_pos[WSA_HIPS][i] * 2 + g_body.world_pos[WSA_CHEST][i]) / 3;
    float f[2] = { heading[0], heading[1] }, r[2] = { heading[1], -heading[0] };
    if (!strncmp(kind, "game", 4)) {
        memcpy(g_e, g_view.eye, sizeof g_e); memcpy(g_f, g_view.fwd, sizeof g_f); memcpy(g_u, g_view.up, sizeof g_u);
        g_zoom = 0.5f / tanf(g_view.fov / 2);
        cross3(g_f, g_u, g_r);
    } else {
        float a = !strncmp(kind, "side", 4) ? 90 : !strncmp(kind, "other", 5) ? -90 : !strncmp(kind, "front", 5) ? 0 : !strncmp(kind, "back", 4) ? 180 : 40, up = 0.12f;
        if (!strncmp(kind, "top", 3)) up = 4;
        a /= 57.29578f;
        for (int i = 0; i < 2; i++) way[i] = f[i] * cosf(a) + r[i] * sinf(a);
        way[2] = up;
        unit3(way);
        float dist = 9;
        for (int i = 0; i < 3; i++) { g_e[i] = mid[i] + way[i] * dist; g_f[i] = -way[i]; }
        const float top[3] = { 0, 0, 1 };
        cross3(g_f, top, g_r); unit3(g_r); cross3(g_r, g_f, g_u);
        g_zoom = dist / high;
    }
    for (int i = 0; i < g_w * g_h; i++) g_far[i] = 1e9f;
    for (int y = 0; y < g_h; y++) { /* the town, by rays from in front of the player, or walls would hide everything */
        for (int x = 0; x < g_w; x++) {
            float a = ((float)x + 0.5f - (float)g_w / 2) / g_zoom / (float)g_h, b = ((float)g_h / 2 - (float)y - 0.5f) / g_zoom / (float)g_h, d[3], from[3], to[3];
            for (int i = 0; i < 3; i++) d[i] = g_f[i] + g_r[i] * a + g_u[i] * b;
            float start = strncmp(kind, "game", 4) ? 7.5f : 0;
            for (int i = 0; i < 3; i++) { from[i] = g_e[i] + d[i] * start; to[i] = g_e[i] + d[i] * 300; }
            float c[3] = { 0.66f, 0.77f, 0.88f }, far = 1e8f;
            ws_raycast_hit_t h;
            if (trace(from, to, &h)) {
                float rel[3] = { h.point[0] - g_e[0], h.point[1] - g_e[1], h.point[2] - g_e[2] };
                far = dot3(rel, g_f);
                int k = fabsf(h.normal[2]) > 0.5f ? 2 : fabsf(h.normal[0]) > 0.5f ? 0 : 1;
                float p = h.point[k == 0 ? 1 : 0], q = h.point[k == 2 ? 1 : 2], line = 0.02f * far / 9;
                int on = fabsf(p - floorf(p + 0.5f)) < line || fabsf(q - floorf(q + 0.5f)) < line;
                float shade = (k == 2 ? 0.62f : 0.72f) * (on ? 0.8f : 1), mist = 1 - expf(-far / 200);
                for (int i = 0; i < 3; i++) c[i] += (shade * (0.95f + 0.05f * (float)i) - c[i]) * (1 - mist);
                if (k == 2) { /* a shadow straight down */
                    float s = 0;
                    for (int j = 0; j < WSA_JOINTS; j++) {
                        const float* w = g_body.world_pos[j];
                        s = fmaxf(s, hypotf(w[0] - h.point[0], w[1] - h.point[1]) < 0.09f && w[2] > h.point[2] - 0.1f && w[2] < h.point[2] + 4);
                    }
                    for (int i = 0; i < 3; i++) c[i] *= 1 - 0.35f * s;
                }
            }
            put(x, y, far, c);
        }
    }
    int n = (int)g_view.parts - (int)g_view.marks;
    for (int i = 0; i < n; i++) draw_part(&g_part[i], i < g_view.body_parts ? 14 : 6, i < g_view.body_parts ? 4 : 1);
}

static int key_of(const char* s) {
    static const struct { const char* name; int key; } K[] = { { "fire", KEY_FIRE }, { "jump", KEY_JUMP }, { "f", KEY_FORWARD }, { "b", KEY_BACK }, { "l", KEY_LEFT }, { "r", KEY_RIGHT } };
    for (int i = 0; i < 6; i++) if (!strcmp(s, K[i].name)) return K[i].key;
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 10) return fprintf(stderr, "film <out.ppm> <style> <fps> <size> <view> <from> <every> <count> <script>\n"), 2;
    int fps = atoi(argv[3]), size = atoi(argv[4]), count = atoi(argv[8]), cols = count < 8 ? count : 8, rows = (count + cols - 1) / cols, keys = 0, shot = 0, forced = -1;
    float from = (float)atof(argv[6]), every = (float)atof(argv[7]), turning = 0;
    g_w = g_h = size;
    g_stride = cols * size;
    g_pic = calloc((size_t)(g_stride * rows * size), 3);
    g_far = malloc(sizeof(float) * (size_t)(g_w * g_h));
    char* next = argv[9];
    page_reset();
    page_set(SET_STYLE, (float)atof(argv[2]));
    float dt = 1 / (float)fps;
    for (int i = 0; shot < count && i < 200 * fps; i++) {
        float t = (float)i * dt;
        while (next && *next && atof(next) <= t + 1e-4f) {
            char cmd[64];
            const char* c = strchr(next, ':') + 1;
            int l = (int)strcspn(c, ",");
            snprintf(cmd, sizeof cmd, "%.*s", l, c);
            next = c[l] ? (char*)c + l + 1 : 0;
            if (*cmd == '+') keys |= key_of(cmd + 1);
            else if (*cmd == '-') keys &= ~key_of(cmd + 1);
            else if (!strncmp(cmd, "yaw=", 4)) g_yaw = (float)atof(cmd + 4) / 57.29578f;
            else if (!strncmp(cmd, "pitch=", 6)) g_pitch = (float)atof(cmd + 6) / 57.29578f;
            else if (!strncmp(cmd, "turn=", 5)) turning = (float)atof(cmd + 5) / 57.29578f;
            else if (!strncmp(cmd, "at=", 3)) { sscanf(cmd + 3, "%f/%f/%f", &g_in.pos[0], &g_in.pos[1], &g_in.pos[2]); g_on_ground = 0; }
            else if (!strncmp(cmd, "vel=", 4)) sscanf(cmd + 4, "%f/%f/%f", &g_in.vel[0], &g_in.vel[1], &g_in.vel[2]);
            else if (!strncmp(cmd, "style=", 6)) page_set(SET_STYLE, (float)atof(cmd + 6));
            else if (!strncmp(cmd, "seed=", 5)) g_anim.pick.seed = (uint32_t)atoi(cmd + 5);
            else if (!strncmp(cmd, "move=", 5)) for (forced = WSM_COUNT - 1; forced >= 0 && strcmp(wsm_move_data[forced].name, cmd + 5); forced--) {}
            else if (!strcmp(cmd, "fast") || !strcmp(cmd, "blazing")) { /* the page's presets, see main.js */
                static const float P[2][9] = { { 1, 1.2f, 1, 1, .67f, 1.7f, 1.5f, 0, .5f }, { 1, 1.5f, 1, 1.3f, .4f, 3, 2, .03f, .7f } };
                for (int j = 0; j < 9; j++) page_set(j, P[*cmd == 'b'][j]);
            }
            else if (!strcmp(cmd, "wear")) page_wear();
            else return fprintf(stderr, "what is \"%s\"?\n", cmd), 2;
        }
        g_yaw += turning * dt;
        page_step(dt, 0, 0, keys, 0);
        if (forced >= 0 && forced <= WSM_s_skim) g_anim.m.swing = g_anim.m.low = forced; /* "move=": this swing or trick, whatever the dice say */
        else if (forced >= 0 && (g_out.events & WS_EV_RELEASE)) { g_anim.m.move = forced; g_anim.m.age = g_anim.m.ported = 0; g_anim.m.rate = 1; g_anim.m.blend = 0.12f; }
        if (t + 1e-4f >= from + every * (float)shot) {
            g_ox = shot % cols * size;
            g_oy = shot / cols * size;
            static box_t town[MAX_BOXES]; /* only the houses near by, or the rays take for ever */
            int all = g_boxes;
            memcpy(town, g_box, sizeof town);
            for (int j = g_boxes = 0; j < all; j++) {
                const float* p = g_in.pos;
                if (town[j].lo[0] < p[0] + 110 && town[j].hi[0] > p[0] - 110 && town[j].lo[1] < p[1] + 110 && town[j].hi[1] > p[1] - 110) g_box[g_boxes++] = town[j];
            }
            draw(argv[5]);
            memcpy(g_box, town, sizeof town);
            g_boxes = all;
            printf("%.2f %s %s %.0fm/s h%.1f a%.0f\n", t, ws_mode_name(g_out.mode), *g_body.move_name ? g_body.move_name : *g_body.clip_name ? g_body.clip_name : "-", g_view.speed, g_in.pos[2], g_out.arc_deg);
            shot++;
        }
    }
    FILE* f = fopen(argv[1], "wb");
    if (!f) return 1;
    fprintf(f, "P6 %d %d 255\n", g_stride, rows * size);
    fwrite(g_pic, 3, (size_t)(g_stride * rows * size), f);
    return fclose(f);
}
