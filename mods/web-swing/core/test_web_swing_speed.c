/* SPDX-License-Identifier: GPL-3.0-only */
/* The speed settings and the test page's presets: a simple player swings down an endless street for a minute.
   Prints the measured speeds. The presets are the ones of web/main.js. */
#include "web_swing.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_checks, g_failed;
#define CHECK(x) do { g_checks++; if (!(x)) { g_failed++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

/* ---- the street: a floor, houses 60 m high on both sides, 22 m apart, with or without side streets, or a wall across ---- */
#define HOUSE_H 60.0f
#define PERIOD  56.0f
static float g_house = PERIOD, g_across; /* length of a house of every 56 m; y of a 0.2 m thin wall across, 0 = none */

static int box(const float a[3], const float d[3], const float lo[3], const float hi[3], float* best, float n[3]) {
    float t0 = 0, t1 = 1;
    int face = -1;
    for (int i = 0; i < 3; i++) {
        if (fabsf(d[i]) < 1e-9f) {
            if (a[i] < lo[i] || a[i] > hi[i]) return 0;
            continue;
        }
        float in = ((d[i] > 0 ? lo[i] : hi[i]) - a[i]) / d[i], out = ((d[i] > 0 ? hi[i] : lo[i]) - a[i]) / d[i];
        if (in > t0) { t0 = in; face = i; }
        t1 = fminf(t1, out);
        if (t0 > t1) return 0;
    }
    if (face < 0 || t0 >= *best) return 0;
    *best = t0;
    n[0] = n[1] = n[2] = 0;
    n[face] = d[face] > 0 ? -1.0f : 1.0f;
    return 1;
}

static int street(const float a[3], const float b[3], ws_ray_kind_t kind, ws_raycast_hit_t* hit, void* user) {
    (void)kind; (void)user;
    float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, best = 2, n[3] = { 0, 0, 1 };
    if (a[2] >= 0 && b[2] < 0) best = a[2] / (a[2] - b[2]);
    int first = (int)floorf((fminf(a[1], b[1]) - PERIOD) / PERIOD), last = (int)ceilf(fmaxf(a[1], b[1]) / PERIOD);
    for (int i = first; i <= last; i++) {
        float y = (float)i * PERIOD;
        box(a, d, (float[]){ -45, y, 0 }, (float[]){ -11, y + g_house, HOUSE_H }, &best, n);
        box(a, d, (float[]){ 11, y, 0 }, (float[]){ 45, y + g_house, HOUSE_H }, &best, n);
    }
    if (g_across > 0) box(a, d, (float[]){ -45, g_across, 0 }, (float[]){ 45, g_across + 0.2f, 400 }, &best, n);
    if (best > 1) return 0;
    memset(hit, 0, sizeof *hit);
    for (int i = 0; i < 3; i++) { hit->point[i] = a[i] + d[i] * best; hit->normal[i] = n[i]; }
    return 1;
}

static int in_a_house(const float p[3]) {
    float x = fabsf(p[0]), y = fmodf(p[1], PERIOD), z = p[2] + 1;
    if (y < 0) y += PERIOD;
    return p[2] < -0.3f || (x > 11.05f && x < 44.9f && z < HOUSE_H && y > 0.05f && y < g_house - 0.05f);
}

/* ---- the player: aims ahead and up to one side in turn, lets go on the way up ---- */
typedef struct run {
    float top, mean, dist, high, cam_far, reach[4]; /* seconds to 21, 30, 45 and 60 m/s */
    int   webs, bad, inside, lost;
} run_t;

static run_t play(const ws_params_t* p, float fps, float seconds, float let_go) {
    static const float MARK[4] = { 20.9f, 30, 45, 60 };
    ws_state_t s;
    ws_input_t in;
    ws_output_t o;
    run_t r;
    memset(&in, 0, sizeof in); memset(&o, 0, sizeof o); memset(&r, 0, sizeof r);
    ws_state_init(&s);
    in.fwd[1] = 1; in.body_height_m = 1.8f; in.cam_fov_y_rad = 0.87f; in.allowed = 1; in.raycast = street; in.dt_sec = 1 / fps;
    float side = 1, held = 0, sum = 0;
    int holding = 0, count = 0, ticks = (int)(seconds * fps);
    for (int i = 0; i < ticks; i++) {
        float t = (float)i / fps, yaw = holding ? in.pos[0] * 0.03f : side * -0.28f, up = sinf(0.6f), flat = cosf(0.6f);
        float f[3] = { -sinf(yaw) * flat, cosf(yaw) * flat, up }, right[3] = { cosf(yaw), sinf(yaw), 0 }, u[3] = { sinf(yaw) * up, -cosf(yaw) * up, flat };
        memcpy(in.cam_fwd, f, sizeof f); memcpy(in.cam_right, right, sizeof right); memcpy(in.cam_up, u, sizeof u);
        for (int k = 0; k < 3; k++) in.cam_pos[k] = in.pos[k] - f[k] * 4 + (k == 2 ? 2.0f : 0);
        in.stick_forward = 1;
        in.stick_right = fmaxf(-1, fminf(1, (in.pos[0] + in.vel[0]) * -0.12f));
        in.toggle_pressed = !s.on;
        if (holding) {
            held += in.dt_sec;
            if ((!o.web_on && held > 0.05f) || (o.arc_deg > let_go && held > 0.35f) || held > 3) {
                r.lost += !o.web_on;
                in.fire_held = 0; holding = 0; side = -side;
            }
        } else if (o.aim_ok && t > 0.5f && (o.vel[2] < 2 || !o.holds_player)) {
            in.fire_held = 1; holding = 1; held = 0;
        }
        ws_step(p, &in, &s, &o);
        if (o.holds_player) {
            r.inside += g_across > 0 && in.pos[1] < g_across && o.pos[1] > g_across && o.pos[2] < 399; /* through the wall across */
            memcpy(in.pos, o.pos, sizeof in.pos); memcpy(in.vel, o.vel, sizeof in.vel); memcpy(in.fwd, o.fwd, sizeof in.fwd);
            r.inside += in_a_house(in.pos);
        } else { /* runs on */
            in.pos[2] = fmaxf(in.pos[2] - 5 * in.dt_sec, 0);
            in.vel[0] = in.vel[2] = 0; in.vel[1] = 5; in.pos[1] += 5 * in.dt_sec;
        }
        float h = hypotf(in.vel[0], in.vel[1]);
        float far_m = sqrtf(o.cam_offset[0] * o.cam_offset[0] + o.cam_offset[1] * o.cam_offset[1] + o.cam_offset[2] * o.cam_offset[2]);
        r.bad += !isfinite(h) || !isfinite(in.pos[0] + in.pos[1] + in.pos[2] + in.vel[2]) || !isfinite(far_m) || !isfinite(o.cam_fov_offset_rad);
        if (o.cam_on) r.cam_far = fmaxf(r.cam_far, far_m);
        r.webs += (o.events & WS_EV_FIRE) != 0;
        r.top = fmaxf(r.top, h); r.high = fmaxf(r.high, in.pos[2]);
        if (t > seconds / 3) { sum += h; count++; }
        for (int k = 0; k < 4; k++) if (!(r.reach[k] > 0) && h >= MARK[k]) r.reach[k] = t;
    }
    r.mean = sum / (float)count;
    r.dist = in.pos[1];
    return r;
}

static void show(const char* name, float fps, const run_t* r) {
    printf("  %-22s %3.0f fps: top %5.1f, mean %5.1f m/s, %4.0f m far, %3.0f m high, %2d webs, camera within %4.1f m; s to 21/30/45/60:",
           name, fps, r->top, r->mean, r->dist, r->high, r->webs, r->cam_far);
    for (int k = 0; k < 4; k++) if (r->reach[k] > 0) printf(" %.1f", r->reach[k]); else printf(" -");
    printf("\n");
}

static int near_to(float a, float b, float share) { return fabsf(a - b) <= share * fmaxf(fabsf(a), fabsf(b)); }

static ws_params_t classic(void) { ws_params_t p; ws_params_defaults(&p); return p; }
/*                              scale range strength gravity wait camera  top   accel drag  carry */
static const ws_params_t FAST    = { 1, 1.2f, 1, 1,    10 / 15.0f, 1,     1.7f, 1.5f, 0,     0.5f };
static const ws_params_t BLAZING = { 1, 1.5f, 1, 1.3f, 6 / 15.0f,  1,     3,    2,    0.03f, 0.7f };

static void test_presets(void) {
    ws_params_t all[3] = { classic(), FAST, BLAZING };
    const char* name[3] = { "Classic", "Fast", "Blazing" };
    run_t r[3][3];
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 3; k++) {
            float fps = (float[]){ 30, 60, 120 }[k];
            r[i][k] = play(&all[i], fps, 60, 38);
            show(name[i], fps, &r[i][k]);
            CHECK(!r[i][k].bad && !r[i][k].inside);
            CHECK(r[i][k].webs >= 10);
        }
        for (int k = 0; k < 3; k += 2) { /* within 8 % of the 60 fps flight */
            CHECK(near_to(r[i][k].top, r[i][1].top, 0.08f) && near_to(r[i][k].mean, r[i][1].mean, 0.08f) && near_to(r[i][k].dist, r[i][1].dist, 0.08f));
        }
    }
    CHECK(r[0][1].top <= 21.01f);
    CHECK(r[1][1].top > 35 && r[1][1].top < 55 && r[1][1].mean > 1.4f * r[0][1].mean);
    CHECK(r[2][1].top > 50 && r[2][1].top < 80 && r[2][1].mean > 1.15f * r[1][1].mean);
    CHECK(r[2][1].reach[1] < 3 && r[2][1].reach[3] > r[2][1].reach[2] + 1); /* the last part takes more swings */
    g_house = 34; /* side streets: corners and front walls come into the way */
    for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) {
        run_t g = play(&all[i], (float[]){ 30, 60, 120 }[k], 60, 38);
        CHECK(!g.bad && !g.inside && g.top <= WS_MAX_SPEED);
    }
    g_house = PERIOD;
}

static void test_each(void) {
    ws_params_t p = classic(), q;
    run_t base = play(&p, 60, 40, 38), r;
    p.top_speed = 2; r = play(&p, 60, 40, 38); show("top speed 200 %", 60, &r);
    CHECK(r.top > 30 && r.top <= 42.1f && r.mean > base.mean);
    p = classic(); p.top_speed = 0.5f; r = play(&p, 60, 40, 38); show("top speed 50 %", 60, &r);
    CHECK(r.mean < 0.6f * base.mean);
    p = classic(); p.top_speed = 2; q = p; q.accel = 2;
    run_t slow = play(&p, 60, 40, 38), quick = play(&q, 60, 40, 38); show("and acceleration 200 %", 60, &quick);
    CHECK(quick.reach[1] < slow.reach[1]);
    q = p; q.drag = 0.3f; r = play(&q, 60, 40, 38); show("and resistance 30 %", 60, &r);
    CHECK(r.top < slow.top && r.mean < slow.mean);
    p = classic(); p.carry = 0.8f; r = play(&p, 60, 40, 38); show("carry 80 %", 60, &r);
    CHECK(r.top > base.top + 3);
    CHECK(base.cam_far > 0);
    p = classic(); p.top_speed = WS_NO_TOP_SPEED; p.accel = 5; p.carry = 1; p.wait = 0; p.strength = 3; p.range = 3;
    for (int k = 0; k < 3; k++) { /* everything open: the ceiling holds, and nothing breaks */
        float fps = (float[]){ 30, 60, 120 }[k];
        r = play(&p, fps, 60, 38); show("everything at most", fps, &r);
        CHECK(!r.bad && !r.inside && r.top <= WS_MAX_SPEED + 0.1f);
    }
}

/* Straight into a thin wall, and down onto the floor, as fast as it goes. */
static void test_hits(void) {
    ws_params_t p = BLAZING;
    p.top_speed = WS_NO_TOP_SPEED; p.accel = 5; p.drag = 0; p.carry = 1;
    for (int k = 0; k < 3; k++) for (int where = 0; where < 8; where++) {
        g_across = 150 + 37.3f * (float)where;
        run_t r = play(&p, (float[]){ 30, 60, 120 }[k], 12, 38);
        /* on foot the test's player walks without looking, so only count what the module did */
        CHECK(!r.bad && !r.inside && r.top > 60 && r.top <= WS_MAX_SPEED + 0.1f);
    }
    g_across = 0;
}

static int same_run(const ws_params_t* a, const ws_params_t* b) {
    run_t x = play(a, 60, 15, 38), y = play(b, 60, 15, 38);
    return !memcmp(&x, &y, sizeof x);
}

static void test_values(void) {
    ws_params_t d = classic(), z = { 1, 1, 1, 1, 1, 1, 0, 0, 0, 0 };
    CHECK(same_run(&d, &z)); /* a host that fills only the first six keeps 0.1.1 */
    float bad[] = { NAN, INFINITY, -INFINITY, -1 };
    for (int i = 0; i < 4; i++) {
        ws_params_t p = d;
        p.top_speed = p.accel = p.drag = p.carry = bad[i];
        run_t r = play(&p, 60, 15, 38);
        CHECK(!r.bad && !r.inside && r.top <= WS_MAX_SPEED + 0.1f);
        if (i != 1) CHECK(same_run(&d, &p));
    }
    ws_params_t big = { 1, 1, 1, 1, 1, 1, 1e9f, 1e9f, 1e9f, 1e9f }, most = { 1, 1, 1, 1, 1, 1, WS_NO_TOP_SPEED, 5, 1, 1 };
    CHECK(same_run(&big, &most));
}

int main(void) {
    test_presets();
    test_each();
    test_hits();
    test_values();
    printf("web_swing speed tests: %s (%d checks)\n", g_failed ? "FAILED" : "ALL PASSED", g_checks);
    return g_failed != 0;
}
