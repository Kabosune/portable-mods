/*
 * test_rope_swing.c - Standalone pure-C11 tests for rope_line and rope_swing.
 *
 * Run with --report to print the measured speeds quoted in README.md.
 */

#include "rope_motion.h"
#include "rope_swing.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, ...)                                              \
    do {                                                              \
        g_checks++;                                                   \
        if (!(cond)) {                                                \
            fprintf(stderr, "FAIL [%s:%d]: ", __FILE__, __LINE__);    \
            fprintf(stderr, __VA_ARGS__);                             \
            fprintf(stderr, "\n");                                    \
            g_failures++;                                             \
        }                                                             \
    } while (0)

#define PI_F 3.14159265358979323846f

static float len3(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
static float flat2(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1]); }
static int finite3(const float v[3]) { return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]); }

/* ---- Box world ---------------------------------------------------------------------------- */

typedef struct box { float lo[3], hi[3]; } box_t;
#define MAX_BOXES 256
typedef struct world {
    box_t box[MAX_BOXES];
    int   count;
    int   has_floor;
    int   dead;   /* 1 = every ray misses from now on */
    int   garbage;/* 1 = hits come back full of NaN */
    long  rays;
} world_t;

static void add_box(world_t* w, float x0, float y0, float z0, float x1, float y1, float z1) {
    box_t* b = &w->box[w->count++];
    b->lo[0] = x0; b->lo[1] = y0; b->lo[2] = z0;
    b->hi[0] = x1; b->hi[1] = y1; b->hi[2] = z1;
}

static int world_ray(const float o[3], const float d[3], float max_dist, rs_raycast_hit_t* out, void* ctx) {
    world_t* w = (world_t*)ctx;
    float best = max_dist;
    int i, a, found = 0;
    w->rays++;
    if (w->dead) return 0;
    if (w->garbage) {
        out->hit = 1;
        for (a = 0; a < 3; ++a) out->point[a] = out->normal[a] = NAN;
        out->distance_m = NAN;
        return 1;
    }
    if (w->has_floor && d[2] < -1e-7f && o[2] >= 0.0f && -o[2] / d[2] <= best) {
        best = -o[2] / d[2];
        out->normal[0] = out->normal[1] = 0.0f;
        out->normal[2] = 1.0f;
        found = 1;
    }
    for (i = 0; i < w->count; ++i) {
        float t0 = -1e9f, t1 = 1e9f;
        int axis = 0, miss = 0;
        if ((w->box[i].lo[1] > o[1] && w->box[i].lo[1] > o[1] + d[1] * best) ||
            (w->box[i].hi[1] < o[1] && w->box[i].hi[1] < o[1] + d[1] * best)) continue;
        for (a = 0; a < 3; ++a) {
            if (fabsf(d[a]) < 1e-9f) {
                if (o[a] < w->box[i].lo[a] || o[a] > w->box[i].hi[a]) miss = 1;
            } else {
                float n = (w->box[i].lo[a] - o[a]) / d[a];
                float f = (w->box[i].hi[a] - o[a]) / d[a];
                if (n > f) { const float t = n; n = f; f = t; }
                if (n > t0) { t0 = n; axis = a; }
                if (f < t1) t1 = f;
            }
        }
        if (!miss && t0 <= t1 && t0 >= 0.0f && t0 <= best) {
            best = t0;
            out->normal[0] = out->normal[1] = out->normal[2] = 0.0f;
            out->normal[axis] = d[axis] > 0.0f ? -1.0f : 1.0f;
            found = 1;
        }
    }
    if (!found) return 0;
    out->hit = 1;
    out->distance_m = best;
    for (a = 0; a < 3; ++a) out->point[a] = o[a] + d[a] * best;
    return 1;
}

static int inside_world(const world_t* w, const float body[3]) {
    int i;
    if (w->has_floor && body[2] < 0.0f) return 1;
    for (i = 0; i < w->count; ++i) {
        const box_t* b = &w->box[i];
        if (body[0] > b->lo[0] && body[0] < b->hi[0] && body[1] > b->lo[1] && body[1] < b->hi[1] &&
            body[2] > b->lo[2] && body[2] < b->hi[2]) return 1;
    }
    return 0;
}

/* A 24 m wide avenue along +Y between mixed buildings, with cross streets. */
static void make_city(world_t* w) {
    static const float heights[12] = { 46, 34, 58, 40, 70, 30, 52, 44, 62, 36, 50, 38 };
    int i, side;
    memset(w, 0, sizeof(*w));
    w->has_floor = 1;
    for (i = 0; i < 100; ++i) {
        for (side = 0; side < 2; ++side) {
            const float y0 = -40.0f + 40.0f * (float)i;
            const float h = heights[(i * 5 + side * 7) % 12];
            if (side == 0) add_box(w, -42.0f, y0, 0.0f, -12.0f, y0 + 28.0f, h);
            else           add_box(w, 12.0f, y0 + 8.0f, 0.0f, 42.0f, y0 + 36.0f, h);
        }
    }
}

static void make_input(rs_input_t* in, world_t* w, float dt) {
    memset(in, 0, sizeof(*in));
    in->dt_sec = dt;
    in->on_ground = -1;
    in->raycast = world_ray;
    in->raycast_ctx = w;
}

/* ---- Scripted player ----------------------------------------------------------------------- */

typedef struct run_stats {
    float average, peak, peak_flat, distance, seconds;
    int   swings, launches, scrapes, wall_hits, landings, misses;
    float worst_kick;      /* Biggest speed change in one 1/60 s frame, walls and landings aside */
    float lowest_bottom;
    float air_share;
    int   tunnelled, broken;
} run_stats_t;

/* Jump off a roof, hold until climbing at `release_deg`, let go, catch again when falling. */
static run_stats_t run_bot(world_t* w, const rs_params_t* p, float seconds, float fps, float release_deg,
                           float cam_yaw, int trace) {
    rs_state_t s;
    rs_input_t in;
    run_stats_t r;
    float t = 0.0f, since_release = 0.0f;
    float air = 0.0f;
    int hold = 0;
    int frame = 0;
    memset(&r, 0, sizeof(r));
    r.lowest_bottom = 1e9f;
    rs_state_init(&s);
    make_input(&in, w, 1.0f / fps);
    in.pos[1] = 0.0f;
    in.pos[2] = 26.0f;
    in.wish_forward = 1.0f;
    in.cam_yaw_rad = cam_yaw;
    in.vel[1] = 6.0f;
    while (t < seconds) {
        const float was[3] = { s.vel[0], s.vel[1], s.vel[2] };
        float body[3];
        const float climb = atan2f(s.vel[2], flat2(s.vel)) * 180.0f / PI_F;
        if (s.line.active) {
            hold = !(climb > release_deg && s.swing_time_sec > 0.3f);
            since_release = 0.0f;
        } else {
            since_release += in.dt_sec;
            hold = hold ? 1 : (since_release > 0.12f && (s.vel[2] < 1.0f || s.on_ground));
        }
        in.swing_held = hold;
        rs_step(p, &in, &s, &s);
        memcpy(in.pos, s.pos, sizeof(in.pos));
        memcpy(in.vel, s.vel, sizeof(in.vel));
        in.cam_yaw_rad += s.camera_yaw_delta_rad;
        /* Look back down the avenue like a player would */
        in.cam_yaw_rad += (atan2f(s.pos[0] * 0.03f, 1.0f) + cam_yaw - in.cam_yaw_rad) * fminf(1.0f, 3.0f * in.dt_sec);
        t += in.dt_sec;
        memcpy(body, s.pos, sizeof(body));
        body[2] += RS_BODY_HEIGHT;
        if (!finite3(s.pos) || !finite3(s.vel)) { r.broken = 1; break; }
        if (inside_world(w, body)) r.tunnelled++;
        if (s.events & RS_EVENT_ATTACHED) r.swings++;
        if (s.events & RS_EVENT_LAUNCHED) r.launches++;
        if (s.events & RS_EVENT_WALL_HIT) r.wall_hits++;
        if (s.events & RS_EVENT_LANDED) r.landings++;
        if (s.events & RS_EVENT_MISSED) r.misses++;
        if (s.line.active && s.pos[2] < 0.05f && s.swing_time_sec > 0.3f) r.scrapes++;
        if (s.events & RS_EVENT_BOTTOM) r.lowest_bottom = fminf(r.lowest_bottom, s.pos[2]);
        if (!(s.events & (RS_EVENT_WALL_HIT | RS_EVENT_LANDED | RS_EVENT_JUMPED)) && !s.on_ground && frame > 2 &&
            s.wall_event_timer <= 0.0f) {
            const float dv[3] = { s.vel[0] - was[0], s.vel[1] - was[1], s.vel[2] - was[2] };
            const float kick = len3(dv) / (in.dt_sec * 60.0f);
            if (trace && kick > 3.0f) printf("   kick %.1f at %.2f s: d(%.1f %.1f %.1f) swing %.2f rate %.1f taut %d\n", (double)kick,
                (double)t, (double)dv[0], (double)dv[1], (double)dv[2], (double)s.swing_time_sec, (double)s.line.rate, s.line.taut);
            r.worst_kick = fmaxf(r.worst_kick, kick);
        }
        if (!s.on_ground) air += in.dt_sec;
        r.peak = fmaxf(r.peak, s.speed);
        r.peak_flat = fmaxf(r.peak_flat, flat2(s.vel));
        if (trace && frame % (int)(fps / 10.0f) == 0) {
            printf("%5.2f  x%6.1f y%7.1f z%5.1f  v%5.1f vz%6.1f  %-6s L%5.1f %s%s%s%s%s\n", (double)t, (double)s.pos[0],
                   (double)s.pos[1], (double)s.pos[2], (double)s.speed, (double)s.vel[2], rs_phase_name(s.phase),
                   (double)(s.line.active ? s.line.length : 0.0f), (s.events & RS_EVENT_ATTACHED) ? "attach " : "",
                   (s.events & RS_EVENT_RELEASED) ? rs_release_reason_name(s.release_reason) : "",
                   (s.events & RS_EVENT_WALL_HIT) ? " WALL" : "", (s.events & RS_EVENT_LANDED) ? " LAND" : "",
                   (s.events & RS_EVENT_MISSED) ? " miss" : "");
        }
        frame++;
    }
    r.seconds = t;
    r.distance = sqrtf(s.pos[0] * s.pos[0] + s.pos[1] * s.pos[1]);
    r.average = r.distance / t;
    r.air_share = air / t;
    return r;
}

static void report(void) {
    static world_t city;
    int i;
    make_city(&city);
    printf("Scripted player, 40 s down the test avenue, 60 fps, lets go while climbing at 25 degrees\n");
    printf("%-8s %5s | %7s %7s %6s %7s %7s %6s %6s %6s %6s %6s\n", "preset", "top", "average", "peak", "swings",
           "launch", "bottom", "kick", "walls", "lands", "scrape", "misses");
    for (i = 0; i < RS_PRESET_CUSTOM; ++i) {
        rs_params_t p;
        run_stats_t r;
        rs_params_defaults((rs_preset_id_t)i, &p);
        r = run_bot(&city, &p, 40.0f, 60.0f, 25.0f, 0.0f, 0);
        printf("%-8s %5.0f | %7.1f %7.1f %6d %7d %7.1f %6.2f %6d %6d %6d %6d\n", rs_preset_name((rs_preset_id_t)i),
               (double)p.top_speed, (double)r.average, (double)r.peak, r.swings, r.launches, (double)r.lowest_bottom,
               (double)r.worst_kick, r.wall_hits, r.landings, r.scrapes, r.misses);
    }
}


/* ---- rope_line on its own --------------------------------------------------------------------- */

/* Body on lines with gravity only, following the order documented in rope_line.h. */
static void step_lines(rl_line_t* lines, int n, const rl_params_t* p, float pos[3], float vel[3], float g, float h) {
    const int rounds = n > 1 ? 8 : 1;
    float next[3];
    int i, k;
    for (i = 0; i < n; ++i) rl_begin(&lines[i], p, pos, vel, h);
    vel[2] -= g * h * 0.5f;
    for (k = 0; k < 3; ++k) next[k] = pos[k] + vel[k] * h;
    for (k = 0; k < rounds; ++k)
        for (i = 0; i < n; ++i) rl_solve_position(&lines[i], pos, next, vel, h);
    vel[2] -= g * h * 0.5f;
    for (k = 0; k < rounds; ++k)
        for (i = 0; i < n; ++i) rl_solve_velocity(&lines[i], next, vel);
    for (i = 0; i < n; ++i) rl_end(&lines[i], p, next, vel);
    memcpy(pos, next, sizeof(next));
}

static void test_line_pendulum(void) {
    static const float amplitudes[3] = { 5.0f, 45.0f, 80.0f };
    const float g = 9.81f, L = 20.0f, h = 1.0f / 240.0f;
    const float pivot[3] = { 3.0f, -2.0f, 50.0f };
    int a;
    for (a = 0; a < 3; ++a) {
        const float th = amplitudes[a] * PI_F / 180.0f;
        float pos[3] = { pivot[0] + L * sinf(th), pivot[1], pivot[2] - L * cosf(th) };
        float vel[3] = { 0, 0, 0 };
        const float e0 = g * pos[2];
        float worst_e = 0.0f, worst_l = 0.0f, fastest = 0.0f, fastest_x = 9.0f, first = -1.0f, last = -1.0f;
        float agm_a = 1.0f, agm_g = cosf(th * 0.5f), period;
        int crossings = 0, i;
        rl_line_t line;
        rl_params_t p;
        rl_params_defaults(&p);
        CHECK(rl_attach(&line, pivot, pos), "line attaches");
        for (i = 0; i < 240 * 60; ++i) {
            const float was = pos[0] - pivot[0];
            float d[3];
            step_lines(&line, 1, &p, pos, vel, g, h);
            d[0] = pos[0] - pivot[0]; d[1] = pos[1] - pivot[1]; d[2] = pos[2] - pivot[2];
            worst_l = fmaxf(worst_l, fabsf(len3(d) - L));
            worst_e = fmaxf(worst_e, fabsf(0.5f * len3(vel) * len3(vel) + g * pos[2] - e0));
            if (len3(vel) > fastest) { fastest = len3(vel); fastest_x = fabsf(d[0]); }
            if (was < 0.0f && d[0] >= 0.0f) {
                const float when = ((float)i + was / (was - d[0])) * h;
                if (first < 0.0f) first = when;
                last = when;
                crossings++;
            }
        }
        /* Exact period: 2 pi sqrt(L/g) / agm(1, cos(theta/2)) */
        for (i = 0; i < 12; ++i) {
            const float m = 0.5f * (agm_a + agm_g);
            agm_g = sqrtf(agm_a * agm_g);
            agm_a = m;
        }
        period = 2.0f * PI_F * sqrtf(L / g) / agm_a;
        CHECK(crossings > 4, "swings back and forth");
        CHECK(fabsf((last - first) / (float)(crossings - 1) / period - 1.0f) < 0.003f, "period %.4f s vs exact %.4f s at %.0f deg",
              (double)((last - first) / (float)(crossings - 1)), (double)period, (double)amplitudes[a]);
        CHECK(worst_e < 0.01f * g * L, "energy stays within 1%% of g*L for 60 s (%.3f)", (double)worst_e);
        CHECK(worst_l < 0.02f, "stays on the arc (%.4f m off)", (double)worst_l);
        CHECK(fabsf(fastest / sqrtf(2.0f * g * L * (1.0f - cosf(th))) - 1.0f) < 0.01f, "bottom speed matches sqrt(2 g h)");
        CHECK(fastest_x < 0.05f * L, "the bottom is the fastest point");
    }
}

static void test_line_reel_and_catch(void) {
    const float pivot[3] = { 0, 0, 0 };
    float pos[3] = { 20.0f, 0, 0 };
    float vel[3] = { 0, 5.0f, 0 };
    rl_params_t p;
    rl_line_t line;
    int i;
    /* No gravity, full reel power: speed grows as 1/length (angular momentum). */
    rl_params_defaults(&p);
    p.reel_power = 1.0f;
    p.reel_speed = 2.0f; /* Slow enough that the line never goes loose */
    p.reel_accel = 4.0f;
    CHECK(rl_attach(&line, pivot, pos), "attach");
    rl_reel_to(&line, 10.0f);
    for (i = 0; i < 240 * 8; ++i) step_lines(&line, 1, &p, pos, vel, 0.0f, 1.0f / 240.0f);
    CHECK(fabsf(line.length - 10.0f) < 0.05f, "reels to the goal (%.2f)", (double)line.length);
    CHECK(fabsf(len3(vel) - 10.0f) < 0.3f, "half the length, twice the speed (%.2f)", (double)len3(vel));
    rl_reel_to(&line, 15.0f);
    CHECK(line.target_length <= line.length, "never lengthens on request");

    /* Falling onto a tight line: outward speed fades, no energy appears, no single hard step. */
    for (i = 0; i <= 4; ++i) {
        float e, prev, worst = 0.0f, longest = 0.0f;
        int k;
        rl_params_defaults(&p);
        p.catch_keep = 0.25f * (float)i;
        pos[0] = 12.0f; pos[1] = 0.0f; pos[2] = -9.0f;
        vel[0] = 10.0f; vel[1] = 0.0f; vel[2] = -25.0f;
        rl_attach(&line, pivot, pos);
        prev = len3(vel);
        e = 0.5f * prev * prev;
        for (k = 0; k < 240; ++k) {
            float was[3], dv[3];
            memcpy(was, vel, sizeof(was));
            step_lines(&line, 1, &p, pos, vel, 0.0f, 1.0f / 240.0f);
            dv[0] = vel[0] - was[0]; dv[1] = vel[1] - was[1]; dv[2] = vel[2] - was[2];
            worst = fmaxf(worst, len3(dv));
            longest = fmaxf(longest, line.length);
            CHECK(0.5f * len3(vel) * len3(vel) <= e * 1.001f, "catch adds no energy");
        }
        CHECK(worst < 1.5f, "soft catch: worst change %.2f m/s per 1/240 s", (double)worst);
        CHECK(longest < 15.0f + 25.0f * p.catch_time + 0.5f, "pays out a short length only (%.1f)", (double)longest);
        if (i == 4) CHECK(len3(vel) > 0.95f * prev, "keep = 1 keeps the speed (%.1f of %.1f)", (double)len3(vel), (double)prev);
        if (i == 0) CHECK(len3(vel) < 0.8f * prev, "keep = 0 loses the outward part");
    }
    {
        const float bad[3] = { NAN, 0, 0 };
        CHECK(!rl_attach(&line, bad, pos) && !line.active, "NaN pivot is refused");
        CHECK(!rl_attach(&line, pos, pos) && !line.active, "zero-length line is refused");
    }
}

static void test_two_lines_one_body(void) {
    /* Two independent lines hold one body in a V; then one lets go and the other carries it. */
    const float left[3] = { -10, 0, 20 }, right[3] = { 10, 0, 20 };
    float pos[3] = { 1.0f, 0.0f, 6.0f }, vel[3] = { 0, 0, 0 };
    rl_line_t line[2];
    rl_params_t p;
    int i;
    float dl[3], dr[3];
    rl_params_defaults(&p);
    p.take_up_speed = 0.0f; /* So each length only changes when asked */
    CHECK(rl_attach(&line[0], left, pos) && rl_attach(&line[1], right, pos), "both attach");
    rl_reel_to(&line[0], 13.0f);
    for (i = 0; i < 240 * 40; ++i) {
        step_lines(line, 2, &p, pos, vel, 9.81f, 1.0f / 240.0f);
        vel[0] *= 0.998f; vel[1] *= 0.998f; vel[2] *= 0.998f;
    }
    for (i = 0; i < 3; ++i) { dl[i] = pos[i] - left[i]; dr[i] = pos[i] - right[i]; }
    CHECK(finite3(pos) && len3(vel) < 0.1f, "V hang settles (%.3f m/s)", (double)len3(vel));
    CHECK(fabsf(len3(dl) - line[0].length) < 0.05f && fabsf(len3(dr) - line[1].length) < 0.05f, "both lines are tight");
    CHECK(fabsf(line[0].length - 13.0f) < 0.1f && line[1].length > 14.0f, "only the reeled line got shorter");
    rl_release(&line[0]);
    for (i = 0; i < 240 * 2; ++i) step_lines(line, 2, &p, pos, vel, 9.81f, 1.0f / 240.0f);
    for (i = 0; i < 3; ++i) dr[i] = pos[i] - right[i];
    CHECK(!line[0].active && line[1].active && len3(dr) < line[1].length + 0.05f, "the other line carries on alone");
    CHECK(len3(vel) > 1.0f, "and swings");
}

/* ---- rope_swing -------------------------------------------------------------------------------- */

static void feed_back(rs_input_t* in, const rs_state_t* s) {
    memcpy(in->pos, s->pos, sizeof(in->pos));
    memcpy(in->vel, s->vel, sizeof(in->vel));
    in->swing_pressed = in->jump_pressed = 0;
}

static void no_help(rs_params_t* p) {
    rs_params_defaults(RS_PRESET_RELAXED, p);
    p->acceleration = p->air_resistance = p->steering = p->swing_depth = p->release_boost = 0.0f;
    p->ground_clearance = p->line_shorten = p->reel_speed = p->street_centering = p->camera_help = 0.0f;
    p->auto_release = 0;
    p->top_speed = 100.0f;
}

static int fixed_anchor(const rs_input_t* in, const float body[3], rs_anchor_t* out, void* ctx) {
    (void)in; (void)body;
    memcpy(out->point, ctx, 3 * sizeof(float));
    return 1;
}

static void test_swing_is_a_pendulum(void) {
    float hook[3] = { 0, 0, 60 };
    const float L = 25.0f, th = 50.0f * PI_F / 180.0f;
    rs_params_t p;
    rs_input_t in;
    rs_state_t s;
    float fastest = 0.0f, far_y = -99.0f, e0;
    int i, bottoms = 0;
    no_help(&p);
    rs_state_init(&s);
    make_input(&in, NULL, 1.0f / 60.0f);
    in.raycast = NULL;
    in.anchor_hook = fixed_anchor;
    in.anchor_ctx = hook;
    in.swing_held = 1;
    in.pos[1] = -L * sinf(th);
    in.pos[2] = hook[2] - L * cosf(th) - RS_BODY_HEIGHT;
    e0 = p.gravity * in.pos[2];
    for (i = 0; i < 60 * 20; ++i) {
        rs_step(&p, &in, &s, &s);
        feed_back(&in, &s);
        fastest = fmaxf(fastest, s.speed);
        far_y = fmaxf(far_y, s.pos[1]);
        bottoms += (s.events & RS_EVENT_BOTTOM) != 0;
    }
    CHECK(s.phase == RS_SWING, "still swinging");
    CHECK(fabsf(fastest / sqrtf(2.0f * p.gravity * L * (1.0f - cosf(th))) - 1.0f) < 0.01f, "bottom speed %.2f", (double)fastest);
    CHECK(fabsf(far_y / (L * sinf(th)) - 1.0f) < 0.01f, "rises as far on the other side");
    CHECK(fabsf(0.5f * s.speed * s.speed + p.gravity * s.pos[2] - e0) < 0.01f * p.gravity * L, "energy kept for 20 s");
    CHECK(bottoms >= 4, "bottom events (%d)", bottoms);
}

static float reject_right(const rs_anchor_t* a, void* ctx) {
    (void)ctx;
    return a->point[0] > 0.0f ? -1000.0f : a->score;
}

static int refuse(const rs_input_t* in, const float body[3], rs_anchor_t* out, void* ctx) {
    (void)in; (void)body; (void)out; (void)ctx;
    return -1;
}

static void test_anchor_choice(void) {
    static world_t w;
    rs_params_t p;
    rs_input_t in;
    rs_anchor_t a;
    int yaw;
    rs_params_defaults(RS_PRESET_RELAXED, &p);
    make_city(&w);
    make_input(&in, &w, 1.0f / 60.0f);
    in.pos[1] = 100.0f; in.pos[2] = 15.0f;
    in.vel[1] = 20.0f;
    for (yaw = -30; yaw <= 30; yaw += 15) {
        float d[3], pull;
        in.cam_yaw_rad = (float)yaw * PI_F / 180.0f;
        CHECK(rs_find_anchor(&p, &in, &a), "finds an anchor on the avenue at yaw %d", yaw);
        d[0] = a.point[0]; d[1] = a.point[1] - 100.0f; d[2] = a.point[2] - 15.0f - RS_BODY_HEIGHT;
        pull = d[0] * -sinf(in.cam_yaw_rad) + d[1] * cosf(in.cam_yaw_rad);
        CHECK(d[2] > 3.0f && pull > 0.0f, "it is above and ahead of the view");
        CHECK(len3(d) <= p.line_reach + 0.1f, "within reach");
    }
    /* Looking right at a wall picks that wall. */
    in.cam_yaw_rad = -50.0f * PI_F / 180.0f;
    in.cam_pitch_rad = 0.6f;
    in.vel[1] = 0.0f;
    CHECK(rs_find_anchor(&p, &in, &a) && a.point[0] > 11.0f, "uses the side the player looks at");
    /* Host filter. */
    in.cam_yaw_rad = 0.0f; in.cam_pitch_rad = 0.0f; in.vel[1] = 20.0f;
    in.score_hook = reject_right;
    CHECK(rs_find_anchor(&p, &in, &a) && a.point[0] < 0.0f, "score hook can reject anchors");
    in.score_hook = NULL;
    in.anchor_hook = refuse;
    CHECK(!rs_find_anchor(&p, &in, &a), "anchor hook can say no");
    in.anchor_hook = NULL;
    /* Aimed mode only uses what is pointed at. */
    p.anchor_mode = RS_ANCHOR_AIMED;
    CHECK(!rs_find_anchor(&p, &in, &a), "aimed: open avenue ahead gives nothing");
    in.cam_yaw_rad = -35.0f * PI_F / 180.0f;
    in.cam_pitch_rad = 0.6f;
    CHECK(rs_find_anchor(&p, &in, &a), "aimed: pointing at a building works");
    /* A single low ledge. */
    rs_params_defaults(RS_PRESET_RELAXED, &p);
    memset(&w, 0, sizeof(w));
    w.has_floor = 1;
    add_box(&w, -5, 14, 0, 5, 20, 12);
    in.cam_yaw_rad = in.cam_pitch_rad = 0.0f;
    in.pos[0] = 0; in.pos[1] = 0; in.pos[2] = 0.0f;
    in.vel[1] = 0.0f;
    CHECK(rs_find_anchor(&p, &in, &a) && a.point[2] <= 12.01f, "a lone ledge is good enough");
}

static void test_open_air_miss(void) {
    static world_t w;
    rs_params_t p;
    rs_input_t in;
    rs_state_t s;
    int i, misses = 0, attached = 0;
    float peak_change = 0.0f;
    memset(&w, 0, sizeof(w));
    w.has_floor = 1;
    rs_params_defaults(RS_PRESET_RELAXED, &p);
    rs_state_init(&s);
    make_input(&in, &w, 1.0f / 60.0f);
    in.pos[2] = 40.0f;
    in.vel[1] = 15.0f;
    in.swing_held = 1;
    for (i = 0; i < 90; ++i) {
        const float was = in.vel[1];
        rs_step(&p, &in, &s, &s);
        feed_back(&in, &s);
        misses += (s.events & RS_EVENT_MISSED) != 0;
        attached += s.line.active;
        peak_change = fmaxf(peak_change, fabsf(s.vel[1] - was));
    }
    CHECK(misses == 1 && !attached, "one miss event, no line (%d)", misses);
    CHECK(peak_change < 0.2f, "missing does not disturb the flight");
    /* A building comes into reach while the button is still held. */
    add_box(&w, -30, s.pos[1] + 15.0f, 0, 30, s.pos[1] + 40.0f, s.pos[2] + 25.0f);
    for (i = 0; i < 15 && !s.line.active; ++i) { rs_step(&p, &in, &s, &s); feed_back(&in, &s); }
    CHECK(s.line.active, "keeps trying while held");
}

/* Swing on the avenue until the flight climbs at `climb_deg`, leaving in/s ready for a release. */
static void swing_until(world_t* w, const rs_params_t* p, rs_input_t* in, rs_state_t* s, float climb_deg) {
    int i;
    rs_state_init(s);
    make_input(in, w, 1.0f / 60.0f);
    in->pos[2] = 30.0f;
    in->vel[1] = 14.0f;
    in->swing_held = 1;
    for (i = 0; i < 600; ++i) {
        rs_step(p, in, s, s);
        feed_back(in, s);
        if (s->line.active && s->swing_time_sec > 0.7f &&
            atan2f(s->vel[2], flat2(s->vel)) * 180.0f / PI_F >= climb_deg) return;
    }
    CHECK(0, "swing never climbed to %.0f deg", (double)climb_deg);
}

static void test_release(void) {
    static world_t w;
    rs_params_t p;
    rs_input_t in;
    rs_state_t s;
    float before[3], good, flat_gain, up_gain;
    int i;
    make_city(&w);
    rs_params_defaults(RS_PRESET_RELAXED, &p);

    p.release_boost = 0.0f;
    swing_until(&w, &p, &in, &s, 25.0f);
    memcpy(before, s.vel, sizeof(before));
    in.swing_held = 0;
    rs_step(&p, &in, &s, &s);
    CHECK((s.events & RS_EVENT_RELEASED) && s.release_reason == RS_RELEASE_BUTTON && s.phase == RS_AIR, "lets go on button up");
    CHECK(len3(s.vel) > 0.97f * len3(before), "release keeps the speed");

    rs_params_defaults(RS_PRESET_RELAXED, &p);
    swing_until(&w, &p, &in, &s, 25.0f);
    good = len3(s.vel);
    in.swing_held = 0;
    for (i = 0; i < 9; ++i) { rs_step(&p, &in, &s, &s); feed_back(&in, &s); if (!i) CHECK(s.events & RS_EVENT_LAUNCHED, "good timing launches"); }
    CHECK(len3(s.vel) > good + 0.2f, "boost beats gravity right after release (%.1f -> %.1f)", (double)good, (double)len3(s.vel));
    CHECK(len3(s.vel) < good + p.release_boost + 0.1f, "never more than the setting");

    /* Looking up throws higher, looking level throws farther. */
    swing_until(&w, &p, &in, &s, 25.0f);
    before[2] = s.vel[2]; before[1] = s.vel[1];
    in.swing_held = 0; in.cam_pitch_rad = 1.2f;
    for (i = 0; i < 9; ++i) { rs_step(&p, &in, &s, &s); feed_back(&in, &s); }
    up_gain = s.vel[2] - before[2];
    swing_until(&w, &p, &in, &s, 25.0f);
    in.swing_held = 0; in.cam_pitch_rad = 0.0f;
    for (i = 0; i < 9; ++i) { rs_step(&p, &in, &s, &s); feed_back(&in, &s); }
    flat_gain = s.vel[2] - before[2];
    CHECK(up_gain > flat_gain + 0.3f, "view steers the throw");

    /* Early release: no launch, no penalty. */
    swing_until(&w, &p, &in, &s, -40.0f);
    good = len3(s.vel);
    in.swing_held = 0;
    rs_step(&p, &in, &s, &s);
    CHECK(!(s.events & RS_EVENT_LAUNCHED) && len3(s.vel) > 0.98f * good, "early release is only plain");

    /* Jump off the line. */
    swing_until(&w, &p, &in, &s, 10.0f);
    before[2] = s.vel[2];
    in.jump_pressed = 1;
    rs_step(&p, &in, &s, &s);
    CHECK(s.release_reason == RS_RELEASE_JUMP && (s.events & RS_EVENT_JUMPED) && s.vel[2] > before[2] + 3.0f, "jump leaves the line upward");

    /* Press mode. */
    p.toggle_swing = 1;
    rs_state_init(&s);
    make_input(&in, &w, 1.0f / 60.0f);
    in.pos[2] = 30.0f; in.vel[1] = 14.0f;
    in.swing_held = in.swing_pressed = 1;
    rs_step(&p, &in, &s, &s); feed_back(&in, &s);
    in.swing_held = 0;
    for (i = 0; i < 30; ++i) { rs_step(&p, &in, &s, &s); feed_back(&in, &s); }
    CHECK(s.line.active, "press mode stays on after letting go of the button");
    in.swing_held = in.swing_pressed = 1;
    rs_step(&p, &in, &s, &s);
    CHECK(!s.line.active, "second press lets go");

    /* Abort. */
    p.toggle_swing = 0;
    swing_until(&w, &p, &in, &s, 0.0f);
    in.safety_abort = 1;
    memcpy(before, in.vel, sizeof(before));
    rs_step(&p, &in, &s, &s);
    CHECK(!s.line.active && s.release_reason == RS_RELEASE_ABORT && memcmp(before, s.vel, sizeof(before)) == 0, "abort only drops the line");
}

static void test_auto_release_over_top(void) {
    float hook[3] = { 0, 0, 60 };
    rs_params_t p;
    int on;
    for (on = 0; on < 2; ++on) {
        rs_input_t in;
        rs_state_t s;
        int i, let_go = 0;
        no_help(&p);
        p.auto_release = on;
        rs_state_init(&s);
        make_input(&in, NULL, 1.0f / 60.0f);
        in.raycast = NULL; in.anchor_hook = fixed_anchor; in.anchor_ctx = hook;
        in.pos[2] = 40.0f - RS_BODY_HEIGHT; in.vel[1] = 32.0f; in.swing_held = 1;
        for (i = 0; i < 120; ++i) {
            rs_step(&p, &in, &s, &s); feed_back(&in, &s);
            if ((s.events & RS_EVENT_RELEASED) && s.release_reason == RS_RELEASE_OVER_TOP) let_go = 1;
        }
        CHECK(let_go == on, "auto release over the top = %d", on);
    }
}

static void test_anchor_trouble(void) {
    static world_t w;
    rs_params_t p;
    int kind;
    rs_params_defaults(RS_PRESET_RELAXED, &p);
    for (kind = 0; kind < 4; ++kind) {
        rs_input_t in;
        rs_state_t s;
        int i, released = -1;
        make_city(&w);
        swing_until(&w, &p, &in, &s, -60.0f);
        if (kind == 0) w.dead = 1;
        if (kind == 1) w.garbage = 1;
        if (kind == 2) in.raycast = NULL;
        if (kind == 3) { /* A wall slides in between */
            const float y = 0.5f * (s.pos[1] + s.anchor.point[1]);
            add_box(&w, -60, y, s.pos[2] + 2.5f, 60, y + 80.0f, 200);
        }
        for (i = 0; i < 40; ++i) {
            rs_step(&p, &in, &s, &s); feed_back(&in, &s);
            CHECK(finite3(s.pos) && finite3(s.vel), "finite with ray trouble %d", kind);
            if (released < 0 && (s.events & RS_EVENT_RELEASED)) released = i;
        }
        CHECK(released >= 5 && released <= 20, "case %d lets go after a short grace (frame %d)", kind, released);
        CHECK(kind == 3 || s.release_reason == RS_RELEASE_NO_ANCHOR, "case %d reason %s", kind, rs_release_reason_name(s.release_reason));
    }
}

static void test_frame_rates(void) {
    static const float rates[5] = { 120, 60, 30, 144, 47 };
    static world_t w;
    int preset, r;
    make_city(&w);
    for (preset = 0; preset < RS_PRESET_CUSTOM; ++preset) {
        float end[5][3];
        rs_params_t p;
        rs_params_defaults((rs_preset_id_t)preset, &p);
        for (r = 0; r < 5; ++r) {
            rs_input_t in;
            rs_state_t s;
            const float dt = 1.0f / rates[r];
            const int frames = (int)(rates[r] * 4.0f + 0.5f);
            int i;
            rs_state_init(&s);
            make_input(&in, &w, dt);
            in.pos[2] = 34.0f; in.vel[1] = 10.0f; in.wish_forward = 1.0f;
            for (i = 0; i < frames; ++i) {
                const float t = (float)i / rates[r];
                in.swing_held = (t >= 0.5f - 1e-4f && t < 2.0f - 1e-4f) || t >= 3.0f - 1e-4f;
                rs_step(&p, &in, &s, &s); feed_back(&in, &s);
                in.cam_yaw_rad += s.camera_yaw_delta_rad;
            }
            memcpy(end[r], s.pos, sizeof(s.pos));
        }
        for (r = 1; r < 5; ++r) {
            const float d[3] = { end[r][0] - end[0][0], end[r][1] - end[0][1], end[r][2] - end[0][2] };
            /* 144 and 47 fps cannot press the button at the same instant, so only expect a similar trip. */
            const float limit = r < 3 ? 0.05f : 0.12f * end[0][1];
            CHECK(len3(d) < limit, "%s: %.0f fps ends %.3f m from 120 fps", rs_preset_name((rs_preset_id_t)preset), (double)rates[r], (double)len3(d));
        }
    }
}

static void test_bad_delta_time(void) {
    static const float bad[5] = { 0.0f, -1.0f, NAN, INFINITY, -INFINITY };
    static world_t w;
    rs_params_t p;
    rs_input_t in;
    rs_state_t s, was;
    int i;
    make_city(&w);
    rs_params_defaults(RS_PRESET_RELAXED, &p);
    swing_until(&w, &p, &in, &s, 0.0f);
    was = s;
    for (i = 0; i < 5; ++i) {
        in.dt_sec = bad[i];
        rs_step(&p, &in, &s, &s);
        CHECK(memcmp(s.pos, was.pos, sizeof(s.pos)) == 0 && memcmp(s.vel, was.vel, sizeof(s.vel)) == 0 &&
              memcmp(&s.line, &was.line, sizeof(s.line)) == 0 && s.events == 0 && len3(s.move_delta) == 0.0f, "dt case %d changes nothing", i);
    }
    in.dt_sec = 1.0e9f;
    rs_step(&p, &in, &s, &s);
    CHECK(finite3(s.pos) && len3(s.move_delta) < 0.1f * 1.5f * p.top_speed, "huge dt moves one short step (%.2f m)", (double)len3(s.move_delta));
    /* Broken host values. */
    in.dt_sec = 1.0f / 60.0f;
    in.pos[0] = NAN; in.vel[2] = INFINITY; in.wish_forward = NAN; in.cam_yaw_rad = NAN; in.cam_pitch_rad = INFINITY;
    rs_step(&p, &in, &s, &s);
    CHECK(finite3(s.pos) && finite3(s.vel) && isfinite(s.camera_yaw_delta_rad), "broken input falls back to the last good state");
    rs_step(NULL, &in, &s, &s);
    rs_step(&p, NULL, &s, &s);
    rs_state_init(NULL);
}

static void test_no_tunnelling(void) {
    static const float rates[3] = { 30, 60, 120 };
    int r, a, v;
    /* Thin wall and thin floor, hit at every angle, up to the hardest speed the core allows. */
    for (r = 0; r < 3; ++r) for (a = -80; a <= 80; a += 8) for (v = 20; v <= 460; v += 88) {
        static world_t w;
        rs_params_t p;
        rs_input_t in;
        rs_state_t s;
        int i;
        const float ang = (float)a * PI_F / 180.0f;
        memset(&w, 0, sizeof(w));
        add_box(&w, -5000, 20.0f, -5000, 5000, 20.05f, 5000);
        add_box(&w, -5000, -5000, -0.05f, 5000, 5000, 0.0f);
        rs_params_defaults(RS_PRESET_ROCKET, &p);
        p.top_speed = 100.0f;
        rs_state_init(&s);
        make_input(&in, &w, 1.0f / rates[r]);
        in.pos[2] = 12.0f;
        in.vel[0] = sinf(ang) * (float)v; in.vel[1] = cosf(ang) * (float)v; in.vel[2] = -0.3f * (float)v;
        for (i = 0; i < (int)rates[r]; ++i) { rs_step(&p, &in, &s, &s); feed_back(&in, &s); }
        CHECK(s.pos[1] < 20.0f - 0.05f && s.pos[2] > -0.2f, "wall and floor hold at %d m/s, %d deg, %.0f fps (y %.2f z %.2f)", v, a,
              (double)rates[r], (double)s.pos[1], (double)s.pos[2]);
    }
}

static void test_ground_wall_and_slide(void) {
    static world_t w;
    rs_params_t p;
    rs_input_t in;
    rs_state_t s;
    int i, landed = 0, slid = 0, walls = 0, stop_frame = -1;
    float was, worst = 0.0f, highest = 0.0f, hit_speed = 0.0f;
    memset(&w, 0, sizeof(w));
    w.has_floor = 1;
    rs_params_defaults(RS_PRESET_RELAXED, &p);
    rs_state_init(&s);
    make_input(&in, &w, 1.0f / 60.0f);
    in.pos[2] = 5.0f; in.vel[1] = 26.0f;
    was = 26.0f;
    for (i = 0; i < 60 * 6; ++i) {
        rs_step(&p, &in, &s, &s); feed_back(&in, &s);
        landed += (s.events & RS_EVENT_LANDED) != 0;
        slid += (s.events & RS_EVENT_SLIDING) != 0;
        worst = fmaxf(worst, was - flat2(s.vel));
        was = flat2(s.vel);
        if (stop_frame < 0 && s.on_ground && was < 0.01f) stop_frame = i;
    }
    CHECK(landed == 1 && slid == 1, "one clean landing into a slide (%d, %d)", landed, slid);
    CHECK(stop_frame > 60 && worst < 1.2f, "slides to a stop without a sudden cut (frame %d, worst %.2f)", stop_frame, (double)worst);
    CHECK(fabsf(s.pos[2]) < 0.05f, "stands on the floor");
    in.wish_forward = 1.0f;
    for (i = 0; i < 60; ++i) { rs_step(&p, &in, &s, &s); feed_back(&in, &s); }
    CHECK(fabsf(flat2(s.vel) - p.run_speed) < 0.1f, "runs at run speed");
    in.jump_pressed = 1;
    for (i = 0; i < 90; ++i) { rs_step(&p, &in, &s, &s); feed_back(&in, &s); highest = fmaxf(highest, s.pos[2]); }
    CHECK(fabsf(highest - p.jump_speed * p.jump_speed / (2.0f * p.gravity)) < 0.15f, "jump height %.2f m", (double)highest);
    CHECK(s.on_ground, "lands again");
    /* Fly into a wall. */
    add_box(&w, -100, s.pos[1] + 30.0f, 0, 100, s.pos[1] + 40.0f, 100);
    in.pos[2] = 30.0f; in.vel[0] = 12.0f; in.vel[1] = 24.0f; in.vel[2] = 0.0f; in.wish_forward = 0.0f;
    was = in.vel[1];
    for (i = 0; i < 120; ++i) {
        rs_step(&p, &in, &s, &s); feed_back(&in, &s);
        if (s.events & RS_EVENT_WALL_HIT) { walls++; hit_speed = s.speed; }
    }
    CHECK(walls == 1 && s.wall_normal[1] < -0.9f, "one wall hit");
    CHECK(hit_speed > 8.0f && hit_speed < 27.0f, "wall hit slides along instead of stopping dead (%.1f)", (double)hit_speed);
    /* Host-owned ground flag. */
    rs_state_init(&s);
    make_input(&in, NULL, 1.0f / 60.0f);
    in.raycast = NULL;
    in.on_ground = 0; in.pos[2] = 3.0f; in.vel[2] = -10.0f;
    rs_step(&p, &in, &s, &s); feed_back(&in, &s);
    in.on_ground = 1; in.vel[2] = 0.0f;
    rs_step(&p, &in, &s, &s);
    CHECK((s.events & RS_EVENT_LANDED) && s.impact_speed > 9.0f && s.phase == RS_GROUND, "host ground flag lands (%.1f)", (double)s.impact_speed);
}

static int g_hook_events;
static void count_event(rs_event_t e, const rs_state_t* s, void* ctx) {
    (void)s; (void)ctx;
    g_hook_events |= (int)e;
}

static void test_ground_start_and_events(void) {
    static world_t w;
    rs_params_t p;
    rs_input_t in;
    rs_state_t s;
    uint32_t bits = 0;
    int i;
    float highest = 0.0f;
    make_city(&w);
    rs_params_defaults(RS_PRESET_RELAXED, &p);
    rs_state_init(&s);
    make_input(&in, &w, 1.0f / 60.0f);
    in.event_hook = count_event;
    in.pos[2] = 0.0f; in.wish_forward = 1.0f;
    g_hook_events = 0;
    for (i = 0; i < 240; ++i) {
        in.swing_held = i > 10;
        rs_step(&p, &in, &s, &s); feed_back(&in, &s);
        bits |= s.events;
        if (i > 30) highest = fmaxf(highest, s.pos[2]);
    }
    CHECK((bits & RS_EVENT_ATTACHED) && highest > 5.0f, "can start a swing from standing (%.1f m up)", (double)highest);
    CHECK(g_hook_events == (int)bits, "event hook sees the same events");
}

static uint32_t g_seed = 12345;
static float rnd(float lo, float hi) {
    g_seed = g_seed * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(g_seed >> 8) / 16777216.0f;
}

/* Trajectory with running, jumping, flying, landing and swinging, sampled for comparison. */
static void mixed_run(world_t* w, const rs_params_t* p, float start_z, float* out, int samples) {
    rs_input_t in;
    rs_state_t s;
    int i, k = 0;
    rs_state_init(&s);
    make_input(&in, w, 1.0f / 60.0f);
    in.wish_forward = 1.0f;
    in.pos[2] = start_z;
    for (i = 0; i < 60 * 12; ++i) {
        const int beat = i % 100;
        if (i == 330) { in.pos[0] = 0; in.pos[1] = 0; in.pos[2] = 3.0f; in.vel[0] = 0; in.vel[1] = 24.0f; in.vel[2] = 0; }
        in.jump_pressed = i == 40;
        in.swing_pressed = beat == 70 && i < 330;
        in.swing_held = (beat >= 70 || beat < 45) && i > 60 && i < 330;
        in.wish_right = (i / 45) % 3 == 0 ? 0.6f : 0.0f;
        in.wish_forward = i > 420 ? 0.0f : 1.0f;
        rs_step(p, &in, &s, &s);
        feed_back(&in, &s);
        in.cam_yaw_rad += s.camera_yaw_delta_rad;
        if (i % (720 / samples) == 0) { memcpy(&out[k * 3], s.pos, sizeof(s.pos)); k++; }
    }
}

static void test_settings_table(void) {
    static world_t w;
    int n = 0, i, e, preset;
    const rs_setting_t* all = rs_settings(&n);
    make_city(&w);
    CHECK(n == 24, "every field is in the table (%d)", n);
    for (preset = 0; preset < RS_PRESET_COUNT; ++preset) {
        rs_params_t p, q;
        rs_preset_id_t found = RS_PRESET_COUNT;
        rs_params_defaults((rs_preset_id_t)preset, &p);
        q = p;
        rs_params_sanitize(&q);
        CHECK(memcmp(&p, &q, sizeof(p)) == 0, "preset %s is inside every range", rs_preset_name((rs_preset_id_t)preset));
        CHECK(rs_preset_from_name(rs_preset_key((rs_preset_id_t)preset), &found) && (int)found == preset, "preset key round trip");
        CHECK(rs_preset_help((rs_preset_id_t)preset)[0] != '\0', "preset has a description");
    }
    for (i = 0; i < n; ++i) {
        float path[2][144], diff = 0.0f;
        int k;
        rs_params_t p;
        CHECK(all[i].help[0] && all[i].label[0] && all[i].key[0] && all[i].min_value < all[i].max_value, "%s is documented", all[i].key);
        rs_params_defaults(RS_PRESET_RELAXED, &p);
        rs_setting_set(&p, &all[i], NAN);
        CHECK(isfinite(rs_setting_get(&p, &all[i])), "%s: NaN is refused", all[i].key);
        for (e = 0; e < 2; ++e) {
            run_stats_t r;
            rs_params_defaults(RS_PRESET_RELAXED, &p);
            rs_setting_set(&p, &all[i], e ? 1e9f : -1e9f);
            CHECK(rs_setting_get(&p, &all[i]) == (e ? all[i].max_value : all[i].min_value), "%s clamps", all[i].key);
            r = run_bot(&w, &p, 12.0f, 60.0f, 25.0f, 0.0f, 0);
            CHECK(!r.broken && r.tunnelled == 0 && r.peak < 2.2f * p.top_speed + 25.0f, "%s = %.1f is stable (peak %.1f)", all[i].key,
                  (double)rs_setting_get(&p, &all[i]), (double)r.peak);
            mixed_run(&w, &p, 0.0f, path[e], 24);
            mixed_run(&w, &p, 45.0f, path[e] + 72, 24);
        }
        for (k = 0; k < 144; ++k) diff = fmaxf(diff, fabsf(path[0][k] - path[1][k]));
        if (strcmp(all[i].key, "auto_release") == 0 || strcmp(all[i].key, "line_jump") == 0 ||
            strcmp(all[i].key, "wall_kick") == 0) continue; /* Have their own tests */
        CHECK(diff > 1.5f, "%s makes a real difference (%.2f m)", all[i].key, (double)diff);
    }
}

static void test_setting_directions(void) {
    static world_t w;
    rs_params_t p;
    run_stats_t lo, hi;
    make_city(&w);
#define COMPARE(field, a, b)                                                       \
    rs_params_defaults(RS_PRESET_RELAXED, &p); p.field = (a);                      \
    lo = run_bot(&w, &p, 20.0f, 60.0f, 20.0f, 0.0f, 0);                            \
    rs_params_defaults(RS_PRESET_RELAXED, &p); p.field = (b);                      \
    hi = run_bot(&w, &p, 20.0f, 60.0f, 20.0f, 0.0f, 0)
    COMPARE(top_speed, 20.0f, 40.0f);
    CHECK(hi.average > lo.average + 3.0f, "top speed: %.1f -> %.1f", (double)lo.average, (double)hi.average);
    COMPARE(acceleration, 2.0f, 20.0f);
    CHECK(hi.average > lo.average + 2.0f, "acceleration: %.1f -> %.1f", (double)lo.average, (double)hi.average);
    COMPARE(air_resistance, 0.0f, 0.5f);
    CHECK(hi.average < lo.average - 2.0f, "air resistance: %.1f -> %.1f", (double)lo.average, (double)hi.average);
    COMPARE(release_boost, 0.0f, 12.0f);
    CHECK(hi.average > lo.average, "release boost: %.1f -> %.1f", (double)lo.average, (double)hi.average);
#undef COMPARE
}

static void test_soft_top_speed(void) {
    /* Holding forward settles near top speed; arriving above it eases back with no hard edge. */
    static world_t w;
    int preset;
    memset(&w, 0, sizeof(w));
    for (preset = 0; preset < RS_PRESET_CUSTOM; ++preset) {
        rs_params_t p;
        rs_input_t in;
        rs_state_t s;
        float was, change = 0.0f, jerk = 0.0f;
        int i;
        rs_params_defaults((rs_preset_id_t)preset, &p);
        rs_state_init(&s);
        make_input(&in, &w, 1.0f / 60.0f);
        in.pos[2] = 9000.0f;
        in.vel[1] = 1.6f * p.top_speed;
        was = in.vel[1];
        for (i = 0; i < 120; ++i) {
            float now;
            in.vel[2] = 0.0f; /* Look at level flight only */
            rs_step(&p, &in, &s, &s);
            in.vel[1] = s.vel[1];
            now = was - s.vel[1];
            if (i > 0) jerk = fmaxf(jerk, fabsf(now - change));
            change = now;
            was = s.vel[1];
        }
        CHECK(jerk < 0.012f * p.top_speed, "%s: drag fades in smoothly (%.3f)", rs_preset_name((rs_preset_id_t)preset), (double)jerk);
        CHECK(was < 1.3f * p.top_speed && was > 0.7f * p.top_speed, "%s: eases back toward top speed (%.1f)", rs_preset_name((rs_preset_id_t)preset), (double)was);
    }
}

static void test_feel_of_presets(void) {
    static const float timing[4] = { 0, 12, 25, 40 };
    static world_t w;
    int preset, t;
    make_city(&w);
    for (preset = 0; preset < RS_PRESET_CUSTOM; ++preset) for (t = 0; t < 4; ++t) {
        rs_params_t p;
        run_stats_t r;
        const char* name = rs_preset_name((rs_preset_id_t)preset);
        rs_params_defaults((rs_preset_id_t)preset, &p);
        r = run_bot(&w, &p, 20.0f, 60.0f, timing[t], 0.0f, 0);
        CHECK(!r.broken && !r.tunnelled, "%s stays sane", name);
        CHECK(r.scrapes == 0, "%s, let go at %.0f deg: no scraping (%d frames)", name, (double)timing[t], r.scrapes);
        CHECK(r.average > 0.5f * p.top_speed, "%s, let go at %.0f deg: keeps moving (%.1f)", name, (double)timing[t], (double)r.average);
        CHECK(r.peak < 1.7f * p.top_speed, "%s: peak %.1f stays near top speed", name, (double)r.peak);
        if (preset == RS_PRESET_RELAXED) {
            CHECK(r.worst_kick < 3.0f, "default has no jerks (%.2f m/s in a frame)", (double)r.worst_kick);
            CHECK(r.landings == 0 && r.wall_hits == 0, "default never drops the player on the avenue");
        }
    }
}

static void test_no_runaway_energy(void) {
    static world_t w;
    float hook[3] = { 0, 0, 100 };
    int preset, i;
    make_city(&w);
    /* Hands off: total energy only falls once the line is tight (no reel, no push). */
    for (preset = 0; preset < RS_PRESET_CUSTOM; ++preset) {
        rs_params_t p;
        rs_input_t in;
        rs_state_t s;
        float start, e = 0.0f, most = -1e9f;
        rs_params_defaults((rs_preset_id_t)preset, &p);
        rs_state_init(&s);
        make_input(&in, NULL, 1.0f / 60.0f);
        in.raycast = NULL; in.anchor_hook = fixed_anchor; in.anchor_ctx = hook;
        p.line_shorten = 0.0f;
        in.swing_held = 1; in.pos[1] = -30.0f; in.pos[2] = 60.0f; in.vel[1] = 10.0f; in.vel[2] = -5.0f;
        start = 0.5f * 125.0f + p.gravity * in.pos[2];
        for (i = 0; i < 60 * 60; ++i) {
            rs_step(&p, &in, &s, &s); feed_back(&in, &s);
            e = 0.5f * s.speed * s.speed + p.gravity * s.pos[2];
            most = fmaxf(most, e);
        }
        CHECK(most < start + 0.02f * p.gravity * 40.0f, "%s: hands off never gains energy", rs_preset_name((rs_preset_id_t)preset));
        CHECK(e < start, "%s: and settles", rs_preset_name((rs_preset_id_t)preset));
    }
    /* Mashing the button and pumping back and forth for a minute. */
    for (preset = 0; preset < RS_PRESET_CUSTOM; ++preset) {
        rs_params_t p;
        rs_input_t in;
        rs_state_t s;
        float peak = 0.0f;
        rs_params_defaults((rs_preset_id_t)preset, &p);
        rs_state_init(&s);
        make_input(&in, &w, 1.0f / 60.0f);
        in.pos[1] = 1500.0f; in.pos[2] = 30.0f;
        for (i = 0; i < 60 * 60; ++i) {
            in.swing_held = i % 9 < 6;
            in.wish_forward = s.vel[1] >= 0.0f ? 1.0f : -1.0f;
            in.jump_pressed = i % 50 == 0;
            rs_step(&p, &in, &s, &s);
            memcpy(in.pos, s.pos, sizeof(in.pos)); memcpy(in.vel, s.vel, sizeof(in.vel)); in.swing_pressed = 0;
            peak = fmaxf(peak, s.speed);
        }
        CHECK(peak < 1.8f * p.top_speed, "%s: mashing tops out at %.1f", rs_preset_name((rs_preset_id_t)preset), (double)peak);
    }
}

static void test_odd_combinations(void) {
    static world_t w;
    int n = 0, run, i;
    const rs_setting_t* all = rs_settings(&n);
    make_city(&w);
    for (run = 0; run < 160; ++run) {
        rs_params_t p;
        rs_input_t in;
        rs_state_t s;
        int bad = 0, inside = 0;
        float peak = 0.0f;
        rs_params_defaults(RS_PRESET_RELAXED, &p);
        for (i = 0; i < n; ++i) { /* Half the runs use only the extremes */
            const float u = run % 2 ? (rnd(0, 1) > 0.5f ? 1.0f : 0.0f) : rnd(0, 1);
            rs_setting_set(&p, &all[i], all[i].min_value + u * (all[i].max_value - all[i].min_value));
        }
        rs_state_init(&s);
        make_input(&in, &w, 1.0f / 60.0f);
        in.pos[1] = 1000.0f; in.pos[2] = rnd(0, 60);
        for (i = 0; i < 600; ++i) {
            float body[3];
            if (i % 20 == 0) {
                in.swing_held = rnd(0, 1) > 0.35f;
                in.wish_forward = rnd(-1, 1); in.wish_right = rnd(-1, 1);
                in.cam_yaw_rad = rnd(-7, 7); in.cam_pitch_rad = rnd(-1.5f, 1.5f);
                in.dt_sec = rnd(0.001f, 0.12f);
            }
            in.jump_pressed = rnd(0, 1) > 0.95f;
            rs_step(&p, &in, &s, &s);
            feed_back(&in, &s);
            if (!finite3(s.pos) || !finite3(s.vel) || !isfinite(s.line.length)) { bad = 1; break; }
            memcpy(body, s.pos, sizeof(body)); body[2] += RS_BODY_HEIGHT;
            inside += inside_world(&w, body);
            peak = fmaxf(peak, s.speed);
        }
        CHECK(!bad, "combination %d stays finite", run);
        CHECK(inside == 0, "combination %d never enters a building (%d frames)", run, inside);
        CHECK(peak < 2.0f * p.top_speed + 40.0f, "combination %d: peak %.1f at top speed %.1f", run, (double)peak, (double)p.top_speed);
    }
}

static void test_camera_help(void) {
    static world_t w;
    rs_params_t p;
    rs_input_t in;
    rs_state_t s;
    int look, i;
    memset(&w, 0, sizeof(w));
    for (look = 0; look < 2; ++look) {
        rs_params_defaults(RS_PRESET_RELAXED, &p);
        rs_state_init(&s);
        make_input(&in, &w, 1.0f / 60.0f);
        in.pos[2] = 5000.0f; in.vel[0] = 20.0f; in.vel[1] = 20.0f; in.looking = look;
        for (i = 0; i < 180; ++i) { rs_step(&p, &in, &s, &s); feed_back(&in, &s); in.cam_yaw_rad += s.camera_yaw_delta_rad; }
        if (look) CHECK(in.cam_yaw_rad == 0.0f, "camera help waits while the player looks around");
        else CHECK(in.cam_yaw_rad < -0.5f && in.cam_yaw_rad > -0.8f, "camera drifts toward travel (%.2f)", (double)in.cam_yaw_rad);
    }
}

/* A ledge or beam that only catches the feet or the head must not be flown into. */
static void test_clears_low_edges(void) {
    static const float speeds[3] = { 12.0f, 30.0f, 70.0f };
    static const float rates[3] = { 30.0f, 60.0f, 144.0f };
    int i, j, k, m;
    for (i = 0; i < 3; ++i) for (j = 0; j < 3; ++j) for (k = 0; k < 6; ++k) for (m = 0; m < 2; ++m) {
        const float overlap = 0.1f + 0.2f * (float)k; /* How much of the feet or head it catches */
        world_t w;
        rs_params_t p; rs_input_t in; rs_state_t s;
        float before, lowest_speed = 1e9f;
        int n, clipped = 0;
        memset(&w, 0, sizeof(w));
        rs_params_defaults(RS_PRESET_ROCKET, &p);
        p.gravity = 1.0f;
        if (m == 0) add_box(&w, -20, 10, 0, 20, 14, 30.0f + overlap);
        else add_box(&w, -20, 10, 30.0f + RS_BODY_HEIGHT + 0.7f - overlap, 20, 14, 60);
        make_input(&in, &w, 1.0f / rates[j]);
        rs_state_init(&s);
        in.pos[0] = 0; in.pos[1] = 10.0f - 0.3f * speeds[i]; in.pos[2] = 30;
        in.vel[0] = 0; in.vel[1] = speeds[i]; in.vel[2] = 0;
        in.on_ground = 0;
        before = speeds[i];
        for (n = 0; n < (int)(rates[j] * (0.3f + 6.0f / speeds[i])); ++n) {
            rs_step(&p, &in, &s, &s);
            feed_back(&in, &s);
            lowest_speed = fminf(lowest_speed, len3(s.vel));
            if (s.pos[1] > 10.0f && s.pos[1] < 11.0f) {
                if (m == 0 && s.pos[2] < 30.0f + overlap - 0.02f) clipped = 1;
                if (m == 1 && s.pos[2] > 30.0f - overlap + 0.02f) clipped = 1;
            }
        }
        CHECK(!clipped && s.pos[1] > 10.0f && lowest_speed > 0.85f * before,
              "%s caught by %.1f m at %.0f m/s, %.0f fps: clipped %d, y %.1f, slowest %.1f", m ? "beam" : "ledge",
              (double)overlap, (double)speeds[i], (double)rates[j], clipped, (double)s.pos[1], (double)lowest_speed);
    }
}

/* ---- Jumps, walls and motion ----------------------------------------------------------------- */

static const float k_rates[3] = { 30.0f, 60.0f, 120.0f };

/* Swing in the city until `climb` degrees at the given rate, then jump or let go, and coast. */
static void leave_line(const rs_params_t* p, float fps, float climb, int jump, int toggle, rs_state_t* s, float* speed, float* top) {
    static world_t w;
    rs_params_t q = *p;
    rs_input_t in;
    int i, wait = 0;
    make_city(&w);
    q.toggle_swing = toggle;
    rs_state_init(s);
    make_input(&in, &w, 1.0f / fps);
    in.pos[2] = 34.0f; in.vel[1] = 0.6f * p->top_speed; in.wish_forward = 1.0f;
    in.swing_held = in.swing_pressed = 1;
    for (i = 0; i < (int)(6.0f * fps); ++i) {
        rs_step(&q, &in, s, s); feed_back(&in, s);
        if (toggle) in.swing_held = 0;
        if (s->line.active && s->swing_time_sec > 0.35f && atan2f(s->vel[2], flat2(s->vel)) * 180.0f / PI_F >= climb) break;
    }
    *speed = len3(s->vel);
    in.jump_pressed = jump;
    if (!jump) { in.swing_held = toggle; in.swing_pressed = toggle; }
    rs_step(&q, &in, s, s); feed_back(&in, s);
    if (jump) {
        CHECK((s->events & RS_EVENT_JUMPED) && s->jump_kind == RS_JUMP_LINE && !s->line.active,
              "jump leaves the line in the same frame (%.0f fps, toggle %d)", (double)fps, toggle);
        CHECK(len3(s->vel) > *speed - 1.0f, "jump keeps the speed (%.1f -> %.1f)", (double)*speed, (double)len3(s->vel));
    }
    if (!jump || toggle) in.swing_held = 0;
    *top = s->pos[2];
    for (i = 1; i < (int)(0.4f * fps); ++i) {
        rs_step(&q, &in, s, s); feed_back(&in, s);
        *top = fmaxf(*top, s->pos[2]);
        if (s->line.active) wait++;
    }
    CHECK(wait == 0, "no new line for 0.4 s after jumping, button held (%.0f fps, toggle %d)", (double)fps, toggle);
    if (jump) {
        for (i = 0; i < (int)(3.0f * fps) && !s->line.active; ++i) { rs_step(&q, &in, s, s); feed_back(&in, s); }
        CHECK(s->line.active == !toggle, "held button catches again later, press mode waits (toggle %d)", toggle);
    }
}

static void test_line_jump(void) {
    static const float climbs[4] = { -35.0f, -10.0f, 10.0f, 30.0f };
    int preset, r, c;
    for (preset = 0; preset < RS_PRESET_CUSTOM; ++preset) for (r = 0; r < 3; ++r) for (c = 0; c < 4; ++c) {
        rs_params_t p;
        rs_state_t s;
        float speed, top[2];
        rs_params_defaults((rs_preset_id_t)preset, &p);
        leave_line(&p, k_rates[r], climbs[c], 0, c & 1, &s, &speed, &top[0]);
        leave_line(&p, k_rates[r], climbs[c], 1, c & 1, &s, &speed, &top[1]);
        CHECK(top[1] > top[0] + (climbs[c] > 0.0f ? 0.8f : -0.01f), "%s at %.0f deg, %.0f fps: jumping goes higher than letting go (%.1f, %.1f)",
              rs_preset_name((rs_preset_id_t)preset), (double)climbs[c], (double)k_rates[r], (double)top[1], (double)top[0]);
    }
    {
        /* Strength setting, and a jump pressed just before the catch does not undo it. */
        static world_t w;
        rs_params_t p;
        rs_input_t in;
        rs_state_t s;
        float speed, lo, hi;
        rs_params_defaults(RS_PRESET_RELAXED, &p);
        p.line_jump = 2.0f;  leave_line(&p, 60.0f, 10.0f, 1, 0, &s, &speed, &lo);
        p.line_jump = 15.0f; leave_line(&p, 60.0f, 10.0f, 1, 0, &s, &speed, &hi);
        CHECK(hi > lo + 2.0f, "jump strength is felt (%.1f, %.1f)", (double)lo, (double)hi);
        make_city(&w);
        rs_state_init(&s);
        make_input(&in, &w, 1.0f / 60.0f);
        in.pos[2] = 34.0f; in.vel[1] = 16.0f; in.jump_pressed = 1;
        rs_step(&p, &in, &s, &s); feed_back(&in, &s);
        in.swing_held = 1;
        rs_step(&p, &in, &s, &s); feed_back(&in, &s);
        rs_step(&p, &in, &s, &s);
        CHECK(s.line.active, "an early jump press does not throw the new line away");
    }
}

/* Mash jump with the swing button held and no push: chaining jumps must not climb. */
static void test_jump_cannot_climb(void) {
    int preset, r;
    for (preset = 0; preset < RS_PRESET_CUSTOM; ++preset) for (r = 0; r < 3; ++r) {
        static world_t w;
        rs_params_t p;
        rs_input_t in;
        rs_state_t s;
        float early = 0.0f, late = 0.0f, first = 0.0f;
        int i, jumps = 0;
        const int n = (int)(30.0f * k_rates[r]);
        memset(&w, 0, sizeof(w));
        w.has_floor = 1;
        add_box(&w, -30, -400, 0, -8, 3000, 900); /* Endless walls: there is always an anchor higher up */
        add_box(&w, 8, -400, 0, 30, 3000, 900);
        rs_params_defaults((rs_preset_id_t)preset, &p);
        p.acceleration = 0.0f;
        rs_state_init(&s);
        make_input(&in, &w, 1.0f / k_rates[r]);
        in.pos[2] = 300.0f; in.vel[1] = 0.6f * p.top_speed; in.swing_held = 1;
        for (i = 0; i < n; ++i) {
            float energy;
            in.jump_pressed = s.line.active && s.swing_time_sec > 0.02f;
            rs_step(&p, &in, &s, &s);
            jumps += (s.events & RS_EVENT_JUMPED) != 0;
            feed_back(&in, &s);
            energy = s.pos[2] + 0.5f * len3(s.vel) * len3(s.vel) / p.gravity;
            if (i == 0) first = energy;
            if (i < n / 2) early = fmaxf(early, energy); else late = fmaxf(late, energy);
        }
        CHECK(jumps > 8, "%s: jumps were made (%d)", rs_preset_name((rs_preset_id_t)preset), jumps);
        CHECK(late < early && early < first + 30.0f, "%s at %.0f fps: %d mashed jumps do not climb (%.0f, %.0f, %.0f m)",
              rs_preset_name((rs_preset_id_t)preset), (double)k_rates[r], jumps, (double)first, (double)early, (double)late);
    }
}

static void test_wall_contact(void) {
    static const float into[3] = { 4.5f, 10.0f, 22.0f };
    int preset, r, k;
    for (preset = 0; preset < RS_PRESET_CUSTOM; ++preset) for (r = 0; r < 3; ++r) for (k = 0; k < 3; ++k) {
        static world_t w;
        rs_params_t p;
        rs_input_t in;
        rs_state_t s;
        const char* name = rs_preset_name((rs_preset_id_t)preset);
        float along = 0.0f, worst = 0.0f, was[3];
        int i, hits = 0, touching = 0, flips = 0, prev = 0;
        memset(&w, 0, sizeof(w));
        add_box(&w, 10, -500, -500, 20, 5000, 900);
        rs_params_defaults((rs_preset_id_t)preset, &p);
        rs_state_init(&s);
        make_input(&in, &w, 1.0f / k_rates[r]);
        in.on_ground = 0;
        in.pos[0] = 9.5f; in.pos[2] = 300.0f;
        in.vel[0] = into[k]; in.vel[1] = 18.0f;
        in.wish_right = 0.7f; in.wish_forward = 0.7f; /* Keep pushing into it */
        for (i = 0; i < (int)(1.2f * k_rates[r]); ++i) {
            float dv[3]; int a;
            memcpy(was, in.vel, sizeof(was));
            rs_step(&p, &in, &s, &s); feed_back(&in, &s);
            if (s.events & RS_EVENT_WALL_HIT) {
                hits++;
                along = s.vel[1];
                if (hits == 1) CHECK((int)s.wall_strength == k + 1, "%.1f m/s into the wall is strength %d (%d)", (double)into[k], k + 1, (int)s.wall_strength);
                CHECK(len3(s.vel) <= len3(was) + 0.5f, "a wall never adds speed");
            } else if (hits && k == 0) {
                for (a = 0; a < 3; ++a) dv[a] = s.vel[a] - was[a];
                worst = fmaxf(worst, len3(dv) * k_rates[r] / 60.0f);
            }
            touching += s.wall_timer > 0.0f;
            flips += (s.wall_timer > 0.0f) != prev;
            prev = s.wall_timer > 0.0f;
        }
        CHECK(hits == 1 || (k == 2 && hits == 2 && s.wall_strength == RS_STRENGTH_LIGHT), "%s, %.1f m/s at %.0f fps: one hit, at most a soft second tap (%d)", name, (double)into[k], (double)k_rates[r], hits);
        CHECK(along > 13.0f && s.vel[1] > 10.0f, "%s: flight along the wall goes on (%.1f, %.1f)", name, (double)along, (double)s.vel[1]);
        CHECK(flips <= 3 && worst < 2.5f, "%s: steady contact (%d changes, %.2f m/s)", name, flips, (double)worst);
        CHECK(k == 2 || touching > (int)(0.8f * k_rates[r]), "%s: contact is held while pushing (%d)", name, touching);
        CHECK(s.pos[0] < 10.0f, "stays outside");
    }
}

static void test_wall_kick(void) {
    int preset, r;
    for (preset = 0; preset < RS_PRESET_CUSTOM; ++preset) for (r = 0; r < 3; ++r) {
        static world_t w;
        rs_params_t p;
        rs_input_t in;
        rs_state_t s;
        const char* name = rs_preset_name((rs_preset_id_t)preset);
        float energy, first = 0.0f, best = -1e9f, late = -1e9f;
        int i, kicks = 0, out = 0;
        const int n = (int)(20.0f * k_rates[r]);
        /* One kick */
        memset(&w, 0, sizeof(w));
        add_box(&w, 10, -5000, -20000, 10.05f, 5000, 20000);
        add_box(&w, 6.95f, -5000, -20000, 7, 5000, 20000);
        rs_params_defaults((rs_preset_id_t)preset, &p);
        rs_state_init(&s);
        make_input(&in, &w, 1.0f / k_rates[r]);
        in.on_ground = 0;
        in.pos[0] = 8.5f; in.vel[0] = 9.0f; in.vel[1] = 12.0f; in.vel[2] = -3.0f;
        in.jump_pressed = 1; /* A little early: the press waits for the wall */
        for (i = 0; i < (int)(0.2f * k_rates[r]) && !(s.events & RS_EVENT_JUMPED); ++i) { rs_step(&p, &in, &s, &s); feed_back(&in, &s); }
        CHECK(s.jump_kind == RS_JUMP_WALL && s.vel[0] < -0.8f * p.wall_kick && s.vel[2] > 0.6f * p.wall_kick && s.vel[1] > 11.0f,
              "%s at %.0f fps: kicks away and up, keeps going along (%.1f %.1f %.1f)", name, (double)k_rates[r], (double)s.vel[0], (double)s.vel[1], (double)s.vel[2]);
        /* Mash jump between two walls 3 m apart. The height may only go down in the long run. */
        for (i = 0; i < n; ++i) {
            in.jump_pressed = 1;
            rs_step(&p, &in, &s, &s); feed_back(&in, &s);
            kicks += (s.events & RS_EVENT_JUMPED) != 0;
            energy = s.pos[2] + 0.5f * s.vel[2] * s.vel[2] / p.gravity;
            if (i == 0) first = energy;
            if (i < n / 4) best = fmaxf(best, energy);
            if (i > n * 3 / 4) late = fmaxf(late, energy);
            if (s.pos[0] > 10.0f || s.pos[0] < 7.0f) out++;
            CHECK(len3(s.vel) < 3.0f * p.top_speed + 60.0f, "speed stays bounded");
        }
        CHECK(out == 0, "%s: never through a 5 cm wall (%d)", name, out);
        CHECK(kicks > 10 && late < best - 1.0f && best < first + 1.5f * p.wall_kick * p.wall_kick / p.gravity, "%s at %.0f fps: %d kicks do not climb (%.1f, %.1f, %.1f)", name,
              (double)k_rates[r], kicks, (double)first, (double)best, (double)late);
    }
    {
        /* On the line against a wall, a light touch keeps the line and jump kicks off. Host-reported contact works too. */
        static world_t w;
        float hook[3] = { 8.0f, 20.0f, 60.0f };
        rs_params_t p;
        rs_input_t in;
        rs_state_t s;
        int i, touched = 0;
        memset(&w, 0, sizeof(w));
        add_box(&w, 10, -500, -500, 20, 500, 500);
        rs_params_defaults(RS_PRESET_RELAXED, &p);
        rs_state_init(&s);
        make_input(&in, &w, 1.0f / 60.0f);
        in.anchor_hook = fixed_anchor; in.anchor_ctx = hook;
        in.on_ground = 0; in.pos[0] = 9.0f; in.pos[2] = 40.0f; in.vel[0] = 5.0f; in.vel[1] = 15.0f; in.swing_held = 1;
        for (i = 0; i < 20; ++i) { rs_step(&p, &in, &s, &s); feed_back(&in, &s); touched |= s.wall_timer > 0.0f; }
        CHECK(touched && s.line.active && s.speed > 10.0f, "a light touch does not end the swing");
        in.wall_speed = 5.0f; in.wall_normal[0] = -1.0f; in.jump_pressed = 1;
        rs_step(&p, &in, &s, &s);
        CHECK(s.jump_kind == RS_JUMP_WALL && !s.line.active && s.vel[0] < -5.0f, "jump kicks off the wall from the line");
        in.wall_speed = NAN; in.wall_normal[0] = NAN;
        rs_step(&p, &in, &s, &s);
        CHECK(finite3(s.vel) && finite3(s.pos), "bad wall input is ignored");
    }
}

static void test_motion(void) {
    int preset, r;
    for (preset = 0; preset < RS_PRESET_CUSTOM; ++preset) for (r = 0; r < 3; ++r) {
        static world_t w;
        rs_params_t p;
        rs_input_t in;
        rs_state_t s, plain;
        rs_motion_t m;
        const char* name = rs_preset_name((rs_preset_id_t)preset);
        int i, parts = 0, actions = 0, changes = 0, same = 1, swings = 0;
        float load = 0.0f, hanging = 0.0f;
        make_city(&w);
        rs_params_defaults((rs_preset_id_t)preset, &p);
        rs_state_init(&s); rs_state_init(&plain); rs_motion_init(&m);
        make_input(&in, &w, 1.0f / k_rates[r]);
        in.pos[2] = 34.0f; in.vel[1] = 12.0f; in.wish_forward = 1.0f;
        for (i = 0; i < (int)(16.0f * k_rates[r]); ++i) {
            const rs_action_t was = m.action;
            rs_state_t copy;
            in.swing_held = i < (int)(12.0f * k_rates[r]) && (s.line.active ? s.vel[2] < 0.45f * s.speed || s.swing_time_sec < 0.3f : s.vel[2] < 0.0f);
            rs_step(&p, &in, &plain, &plain);
            rs_step(&p, &in, &s, &s);
            copy = s;
            rs_motion_update(&p, &s, in.dt_sec, &m);
            if (memcmp(&copy, &s, sizeof(s)) || memcmp(plain.pos, s.pos, sizeof(s.pos))) same = 0;
            feed_back(&in, &s);
            parts |= 1 << m.swing_part; actions |= 1 << m.action;
            changes += was != m.action;
            swings += (s.events & RS_EVENT_ATTACHED) != 0;
            load = fmaxf(load, m.line_load);
            if (!isfinite(m.line_load + m.facing_yaw_rad + m.turn_rate + m.swing_angle_rad + m.time_to_land + m.climb_rad)) same = 0;
        }
        CHECK(same, "%s: reading the motion changes nothing", name);
        CHECK((parts & 0x1e) == 0x1e, "%s at %.0f fps: catch, down, bottom and up all appear (%x)", name, (double)k_rates[r], parts);
        CHECK((actions & (1 << RS_ACTION_FALL)) && (actions & (1 << RS_ACTION_RISE)) && (actions & (1 << RS_ACTION_SWING)), "%s: swing, rise and fall", name);
        CHECK(changes < 5 * swings + 14, "%s: actions do not flicker (%d in %d swings)", name, changes, swings);
        CHECK(load > 1.3f && load < 60.0f, "%s: the line pulls hardest at the bottom (%.1f times body weight)", name, (double)load);
        CHECK(m.since_land < 10.0f && m.land_strength != RS_STRENGTH_NONE, "%s: landing is reported", name);
        /* Hanging still is exactly one body weight. */
        {
            float hook[3] = { 0, 0, 100 };
            no_help(&p);
            rs_state_init(&s); rs_motion_init(&m);
            make_input(&in, &w, 1.0f / k_rates[r]);
            in.raycast = NULL; in.anchor_hook = fixed_anchor; in.anchor_ctx = hook;
            in.pos[2] = 80.0f; in.swing_held = 1;
            for (i = 0; i < (int)(3.0f * k_rates[r]); ++i) { rs_step(&p, &in, &s, &s); feed_back(&in, &s); rs_motion_update(&p, &s, in.dt_sec, &m); }
            hanging = m.line_load;
        }
        CHECK(fabsf(hanging - 1.0f) < 0.1f && m.swing_part == RS_SWING_HANG && m.line_dir[2] > 0.99f, "hanging still carries one body weight (%.2f)", (double)hanging);
    }
}

typedef struct named_test { const char* name; void (*run)(void); } named_test_t;

static const named_test_t k_tests[] = {
    { "line_pendulum", test_line_pendulum },
    { "line_reel_and_catch", test_line_reel_and_catch },
    { "two_lines_one_body", test_two_lines_one_body },
    { "swing_is_a_pendulum", test_swing_is_a_pendulum },
    { "anchor_choice", test_anchor_choice },
    { "open_air_miss", test_open_air_miss },
    { "release", test_release },
    { "auto_release_over_top", test_auto_release_over_top },
    { "anchor_trouble", test_anchor_trouble },
    { "frame_rates", test_frame_rates },
    { "bad_delta_time", test_bad_delta_time },
    { "no_tunnelling", test_no_tunnelling },
    { "ground_wall_and_slide", test_ground_wall_and_slide },
    { "ground_start_and_events", test_ground_start_and_events },
    { "settings_table", test_settings_table },
    { "setting_directions", test_setting_directions },
    { "soft_top_speed", test_soft_top_speed },
    { "feel_of_presets", test_feel_of_presets },
    { "no_runaway_energy", test_no_runaway_energy },
    { "odd_combinations", test_odd_combinations },
    { "camera_help", test_camera_help },
    { "line_jump", test_line_jump },
    { "jump_cannot_climb", test_jump_cannot_climb },
    { "wall_contact", test_wall_contact },
    { "wall_kick", test_wall_kick },
    { "motion", test_motion },
    { "clears_low_edges", test_clears_low_edges },
};

int main(int argc, char** argv) {
    if (argc > 1 && strcmp(argv[1], "--list") == 0) {
        size_t i;
        for (i = 0; i < sizeof(k_tests) / sizeof(k_tests[0]); ++i) printf("%s\n", k_tests[i].name);
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "--sweep") == 0) {
        static world_t city;
        static const float angles[6] = { -10, 5, 15, 25, 40, 55 };
        int i, j;
        make_city(&city);
        for (i = 0; i < RS_PRESET_CUSTOM; ++i) for (j = 0; j < 6; ++j) {
            rs_params_t p; run_stats_t r;
            rs_params_defaults((rs_preset_id_t)i, &p);
            r = run_bot(&city, &p, 25.0f, 60.0f, angles[j], j == 2 ? 0.25f : 0.0f, 0);
            printf("%-8s rel%4.0f avg %5.1f peak %5.1f swings %2d kick %5.2f walls %2d lands %d scr %d miss %d tun %d\n",
              rs_preset_name((rs_preset_id_t)i), (double)angles[j], (double)r.average, (double)r.peak, r.swings,
              (double)r.worst_kick, r.wall_hits, r.landings, r.scrapes, r.misses, r.tunnelled);
        }
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "--report") == 0) {
        report();
        return 0;
    }
    if (argc > 2 && strcmp(argv[1], "--trace") == 0) {
        static world_t city;
        rs_params_t p;
        rs_preset_id_t id = RS_PRESET_RELAXED;
        rs_preset_from_name(argv[2], &id);
        make_city(&city);
        rs_params_defaults(id, &p);
        run_bot(&city, &p, 14.0f, 60.0f, 25.0f, 0.0f, 1);
        return 0;
    }
    {
        const char* only = argc > 1 ? argv[1] : NULL; /* A test name runs just that one */
        size_t i;
        for (i = 0; i < sizeof(k_tests) / sizeof(k_tests[0]); ++i) {
            const int before = g_failures;
            if (only && strcmp(only, k_tests[i].name) != 0) continue;
            k_tests[i].run();
            printf("[%s] %s\n", g_failures == before ? "PASS" : "FAIL", k_tests[i].name);
        }
    }
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
