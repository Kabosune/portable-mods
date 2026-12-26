// SPDX-License-Identifier: MIT
/* test_gear_chase.c - The round of practice_chase.h: lanes, moods, tows that catch each cart, what the crosshair picks, and scripted players.
   --rules, --touch, --tow and --pilot run one part. --report [preset] prints rides against flights. */
#include "chase_pilot.h"

#include <stdio.h>
#include <stdlib.h>

static int g_pass, g_fail;
#define CHECK(ok, ...) do { if (ok) ++g_pass; else { ++g_fail; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const float rates[3] = { 30.0f, 60.0f, 144.0f };
static float dice(unsigned* r) { *r = *r * 1664525u + 1013904223u; return (float)(*r >> 12) / 1048576.0f; }

typedef struct flat { float at[2], ahead[2], wide, len; } flat_t; /* A rectangle on the street */

static flat_t flat_of(const float pos[3], float yaw, float wide, float len) {
    const flat_t f = { { pos[0], pos[1] }, { -sinf(yaw), cosf(yaw) }, wide, len };
    return f;
}

/* m between two of them, less than 0 = they overlap (along the best of their four axes) */
static float apart(const flat_t* a, const flat_t* b) {
    float best = -1e9f;
    int k;
    for (k = 0; k < 4; ++k) {
        const flat_t* f = k < 2 ? a : b;
        const float x = k & 1 ? f->ahead[1] : f->ahead[0], y = k & 1 ? -f->ahead[0] : f->ahead[1];
        float room = fabsf((a->at[0] - b->at[0]) * x + (a->at[1] - b->at[1]) * y);
        int i;
        for (i = 0; i < 2; ++i) {
            const flat_t* g = i ? b : a;
            room -= g->len * fabsf(g->ahead[0] * x + g->ahead[1] * y) + g->wide * fabsf(g->ahead[1] * x - g->ahead[0] * y);
        }
        best = fmaxf(best, room);
    }
    return best;
}

/* What a cart covers on the street: wagon and drum, and all the way it falls */
static int covers(int i, const gc_cart_t* c, flat_t out[3]) {
    const float size = ch_specs[i].cart.size, h = ch_specs[i].cart.height;
    int n = 2;
    out[0] = flat_of(c->pos, c->heading, 0.95f * size, 1.57f * size);
    out[1] = flat_of(c->pos, c->yaw, size, size);
    if (c->mood == GC_DOWN) {
        const float far = (h + PD_LONG * size) * sinf(c->fall), mid[3] = { c->pos[0] + c->fall_way[0] * 0.5f * far, c->pos[1] + c->fall_way[1] * 0.5f * far, 0.0f };
        out[n++] = flat_of(mid, atan2f(-c->fall_way[0], c->fall_way[1]), 0.95f * size, 0.5f * far);
    }
    return n;
}

static void test_lanes(const fl_world_t* w) {
    float wall = 1e9f;
    int i, k, lane;
    for (i = 0; i < CH_COUNT; ++i) for (lane = 0; lane < 2; ++lane) {
        gc_spec_t s = ch_cart(i);
        const float half = lane ? 1.05f : s.size, wants = lane ? 0.9f : 1.2f; /* Room for a body beside it */
        float along, whole;
        if (lane) ch_path_of(ch_specs[i].loop, 0.0f, &s);
        whole = gc_path_length(&s);
        for (along = 0.0f; along < whole; along += 1.0f) {
            float at[3], yaw;
            gc_path(&s, along, at, &yaw);
            for (k = 1; k < w->count; ++k) { /* 0 is the ground */
                const pt_box_t* b = &w->box[k];
                const float x = fmaxf(0.0f, fabsf(at[0] - b->center[0]) - b->half[0]), y = fmaxf(0.0f, fabsf(at[1] - b->center[1]) - b->half[1]);
                if (b->center[2] - b->half[2] < 20.0f) wall = fminf(wall, hypotf(x, y) - half - wants);
            }
        }
    }
    CHECK(wall > 0.0f, "cars and carts keep clear of the buildings, with room for a body beside them (%.2f m to spare)", wall);
    CHECK(fabsf(gc_path_length(&(gc_spec_t){ 4.0f, -230.0f, 108.0f, 112.0f, 14.0f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }) - CH_SPEED * ch_car_period()) < 0.1f, "the cars come round");
    CHECK((int)CH_COUNT <= (int)TC_COUNT && ch_loop[0][2] - ch_loop[0][0] == ch_loop[1][2] - ch_loop[1][0] && ch_loop[0][3] == ch_loop[1][3], "both loops are as long");
}

/* Hours of traffic with players who come and go, hits and falls: nothing ever touches anything else */
static void test_apart(void) {
    int f, seed;
    float cars = 1e9f, carts = 1e9f, down = 1e9f;
    for (f = 0; f < 3; ++f) for (seed = 0; seed < 6; ++seed) {
        const float dt = 1.0f / rates[f];
        unsigned r = 77u * (unsigned)seed + 5u;
        pd_run_t run;
        ch_state_t s;
        float t = 0.0f, player[3] = { 0.0f, 0.0f, 20.0f }, next = 0.0f, tow = 0.0f, most = 0.0f;
        int said[CH_COUNT] = { 0 }, n;
        ch_restart(&run, &s);
        run.started = 1;
        for (n = 0; n < (int)(180.0f * rates[f]); ++n) {
            int i, j, k, q;
            t += dt;
            if (t > next) { /* The player shows up near one, or behind a car, and strikes now and then */
                const int who = (int)(dice(&r) * 5.99f);
                next = t + 1.0f + 6.0f * dice(&r);
                tow = dice(&r) < 0.4f;
                for (k = 0; k < 2; ++k) player[k] = s.cart[who].pos[k] + 60.0f * (dice(&r) - 0.5f);
                if (t > 40.0f && dice(&r) < 0.35f) {
                    const float way[3] = { dice(&r) - 0.5f, dice(&r) - 0.5f, 0.0f };
                    const gs_hit_t hit = { who, dice(&r) < 0.3f ? GS_BOUNCE : GS_WEAK, 20.0f, 0.3f, 1, { 0.0f, 0.0f, 0.0f } };
                    gs_hit_t h = hit;
                    h.down = h.kind == GS_WEAK && dice(&r) < 0.5f;
                    ch_hit(&s, &h, way);
                    if (h.down) run.target[who].health = 0.0f;
                }
            }
            ch_step(&run, &s, player, tow > 0.0f, NULL, NULL, dt, said);
            for (i = 0; i < CH_COUNT; ++i) most = fmaxf(most, s.cart[i].speed);
            if (n % (int)(rates[f] / 15.0f)) continue;
            for (i = 0; i < CH_COUNT; ++i) {
                flat_t a[3];
                const int na = covers(i, &s.cart[i], a);
                if (ch_gone(&s.cart[i])) continue;
                for (j = 0; j < CH_CARS; ++j) {
                    gm_vehicle_t v;
                    flat_t b;
                    ch_car(j, t, &v);
                    if (hypotf(v.pos[0] - a[0].at[0], v.pos[1] - a[0].at[1]) > 20.0f) continue;
                    b = flat_of(v.pos, v.yaw, v.half[0], v.half[1]);
                    for (k = 0; k < na; ++k) { const float room = apart(&a[k], &b); if (k == 2) down = fminf(down, room); else cars = fminf(cars, room); }
                }
                for (j = i + 1; j < CH_COUNT; ++j) {
                    flat_t b[3];
                    const int nb = covers(j, &s.cart[j], b);
                    if (ch_gone(&s.cart[j])) continue;
                    for (k = 0; k < na; ++k) for (q = 0; q < nb; ++q) carts = fminf(carts, apart(&a[k], &b[q]));
                }
            }
        }
        CHECK(most < 0.9f * CH_SPEED, "%.0f fps: no cart is as fast as the cars (%.1f m/s)", rates[f], most);
    }
    CHECK(cars > 0.5f, "cars and carts never touch (%.2f m apart at least)", cars);
    CHECK(down > 0.0f, "nor does one that falls over (%.2f m)", down);
    CHECK(carts > 1.0f, "nor two carts (%.2f m)", carts);
    printf("  54 min of traffic: cars and carts at least %.2f m apart, %.2f m from one that falls, two carts %.2f m\n", cars, down, carts);
    for (f = 0; f < CH_CARS; ++f) { /* And the cars among themselves */
        float room = 1e9f, t;
        int k;
        for (t = 0.0f; t < ch_car_period(); t += 0.5f) for (k = f + 1; k < CH_CARS; ++k) {
            gm_vehicle_t a, b;
            ch_car(f, t, &a);
            ch_car(k, t, &b);
            room = fminf(room, hypotf(a.pos[0] - b.pos[0], a.pos[1] - b.pos[1]));
        }
        CHECK(room > 7.0f, "car %d keeps away from the others (%.1f m)", f, room);
    }
}

/* Seen in the air it flees with its shield to the player, slower than the cars. Behind a car nobody is seen */
static void test_moods(void) {
    int i, f;
    for (i = 0; i < CH_COUNT; ++i) for (f = 0; f < 3; ++f) {
        const float dt = 1.0f / rates[f];
        const gc_spec_t* spec = &ch_specs[i].cart;
        pd_run_t run;
        ch_state_t s;
        const gc_cart_t* c = &s.cart[i];
        float p[3], t, sign = -1.0f, guard = -1.0f, rest = -1.0f, most = 0.0f, faced = 0.0f;
        int said[CH_COUNT] = { 0 }, ok = 1;
        ch_restart(&run, &s);
        ch_step(&run, &s, (const float[3]){ 0.0f, -318.0f, 41.0f }, 0, NULL, NULL, 1.0f, said);
        CHECK(c->speed == 0.0f, "they wait for the clock");
        run.started = 1;
        for (t = 0.0f; t < 3.0f; t += dt) ch_step(&run, &s, (const float[3]){ 0.0f, -318.0f, 90.0f }, 0, NULL, NULL, dt, said);
        CHECK(fabsf(c->speed - spec->speed) < 0.1f && c->mood == GC_ROLL, "cart %d rolls (%.1f m/s)", i, c->speed);
        /* Towed behind it, and just after: nothing */
        for (t = 0.0f; t < 5.0f + CH_COVER - 0.1f; t += dt) {
            p[0] = c->pos[0] + 10.0f * sinf(c->heading);
            p[1] = c->pos[1] - 10.0f * cosf(c->heading);
            p[2] = 1.0f;
            ch_step(&run, &s, p, t < 5.0f, NULL, NULL, dt, said);
            ok &= c->mood == GC_ROLL;
        }
        CHECK(ok, "cart %d at %.0f fps does not notice who is towed, nor for a moment after", i, rates[f]);
        for (t = 0.0f; t < 30.0f && rest < 0.0f; t += dt) { /* In the air above and behind it */
            p[0] = c->pos[0] + 20.0f * sinf(c->heading);
            p[1] = c->pos[1] - 20.0f * cosf(c->heading);
            p[2] = 14.0f;
            ch_step(&run, &s, p, 0, NULL, NULL, dt, said);
            if (sign < 0.0f && c->mood == GC_SIGN) sign = t;
            if (guard < 0.0f && c->mood == GC_GUARD) guard = t;
            if (c->mood == GC_REST) rest = t;
            most = fmaxf(most, c->speed);
            if (c->mood == GC_GUARD) faced = fmaxf(faced, cosf(fl_wrap(c->yaw - atan2f(-(p[0] - c->pos[0]), p[1] - c->pos[1]))));
        }
        CHECK(sign >= 0.0f && sign < 0.2f && fabsf(guard - sign - spec->sign) < 2.0f * dt + 0.01f && fabsf(rest - guard - spec->guard) < 2.0f * dt + 0.01f, "cart %d at %.0f fps: seen at %.2f s, on guard at %.2f, tired at %.2f", i, rates[f], sign, guard, rest);
        CHECK(most > 0.85f * ch_specs[i].flee && most < ch_specs[i].flee + 0.1f && ch_specs[i].flee < 0.9f * CH_SPEED && faced > 0.97f, "cart %d at %.0f fps flees at %.1f m/s with its shield to the player", i, rates[f], most);
        for (t = 0.0f; t < spec->rest - 0.2f; t += dt) ch_step(&run, &s, p, 0, NULL, NULL, dt, said);
        CHECK(c->mood == GC_REST && c->speed < spec->speed + 1.5f, "and then it rests, back at its own pace (%.1f m/s)", c->speed);
        /* Fleeing, and the player ducks behind a car: it gives up soon */
        for (t = 0.0f; t < 20.0f && !(c->mood == GC_GUARD && c->time > 1.0f); t += dt) { p[0] = c->pos[0]; p[1] = c->pos[1] - 20.0f; p[2] = 14.0f; ch_step(&run, &s, p, 0, NULL, NULL, dt, said); }
        for (t = 0.0f; t < 3.0f && c->mood == GC_GUARD; t += dt) ch_step(&run, &s, (const float[3]){ c->pos[0], c->pos[1] - 20.0f, 1.0f }, 1, NULL, NULL, dt, said);
        CHECK(c->mood == GC_REST && t < 1.2f, "cart %d at %.0f fps loses who ducks behind a car (%.1f s)", i, rates[f], t);
    }
}

static void test_rates(void) {
    ch_state_t s[3];
    int f, i;
    for (f = 0; f < 3; ++f) {
        pd_run_t run;
        int said[CH_COUNT] = { 0 }, n;
        ch_restart(&run, &s[f]);
        run.started = 1;
        for (n = 0; n < (int)(40.0f * rates[f]); ++n) {
            const float t = (float)(n + 1) / rates[f], p[3] = { 100.0f * sinf(0.1f * t), -60.0f + 170.0f * cosf(0.13f * t), 15.0f };
            ch_step(&run, &s[f], p, fmodf(t, 13.0f) < 4.0f, NULL, NULL, 1.0f / rates[f], said);
        }
    }
    for (f = 0; f < 3; f += 2) for (i = 0; i < CH_COUNT; ++i)
        CHECK(fabsf(s[f].cart[i].along - s[1].cart[i].along) < 1.0f && s[f].cart[i].mood == s[1].cart[i].mood && fabsf(fl_wrap(s[f].cart[i].yaw - s[1].cart[i].yaw)) < 0.15f,
              "cart %d at %.0f fps: %.2f m from 60 fps after 40 s", i, rates[f], s[f].cart[i].along - s[1].cart[i].along);
}

/* The player in the way of both at once: never faster, never held between them */
static void test_between(void) {
    int i, f, a, v, side;
    float deep = 0.0f, longest = 0.0f, lost = 0.0f;
    for (i = 0; i < CH_COUNT; ++i) for (f = 0; f < 3; ++f) for (a = 0; a < 16; ++a) for (v = 0; v < 4; ++v) for (side = 0; side < 3; ++side) {
        static const float speeds[4] = { 0.0f, 12.0f, 25.0f, 48.0f };
        const float dt = 1.0f / rates[f], turn = 0.3927f * (float)a;
        pd_run_t run;
        ch_state_t s;
        gm_vehicle_t car;
        float pos[3], vel[3], body[3], dir[3], t = 0.0f, held = 0.0f, worst = 1e9f, start = 0.0f, came;
        int said[CH_COUNT] = { 0 }, k, j, which = 0;
        ch_restart(&run, &s);
        run.started = 1;
        s.cart[i].speed = ch_specs[i].cart.speed;
        for (t = 0.0f; t < ch_car_period(); t += 0.1f) for (j = 0; j < CH_CARS; ++j) { /* When a car is about to pass it */
            float gap;
            ch_car(j, t, &car);
            gap = hypotf(car.pos[0] - s.cart[i].pos[0], car.pos[1] - s.cart[i].pos[1]);
            if (gap < worst) { worst = gap; start = t; which = j; }
        }
        t = start - 0.4f + ch_car_period();
        ch_car(which, t, &car);
        for (k = 0; k < 3; ++k) { /* From the cart over to the lane of the car */
            const float to = (float)side * 0.5f;
            pos[k] = k == 2 ? 0.0f : s.cart[i].pos[k];
            if (k < 2) pos[k] += (k ? sinf(s.cart[i].heading) : cosf(s.cart[i].heading)) * -CH_LANE * to;
        }
        if (v == 3) pos[2] = ch_specs[i].cart.height - 1.0f;
        vel[0] = -sinf(turn) * speeds[v];
        vel[1] = cosf(turn) * speeds[v];
        vel[2] = 0.0f;
        for (k = 0; k < 2 && v; ++k) pos[k] -= vel[k] * 0.35f;
        came = speeds[v];
        for (k = 0; k < (int)(2.0f * rates[f]); ++k) {
            const float had = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
            float over, in, out;
            for (j = 0; j < 3; ++j) { pos[j] += vel[j] * dt; body[j] = pos[j] + (j == 2 ? MG_BODY_HEIGHT : 0.0f); }
            ch_lead_round(i, &s.cart[i], body, vel, dt);
            out = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
            CHECK(out <= had + 0.01f, "cart %d adds no speed (%.2f to %.2f)", i, had, out);
            if (had > 20.0f) lost = fmaxf(lost, (had - out) / had);
            over = ch_overlap(i, &s.cart[i], body, dir);
            for (j = 0; j < 3 && over > 0.0f; ++j) pos[j] += dir[j] * fminf(over, 12.0f * dt);
            ch_car(which, t, &car); /* The next one is 50 m away */
            in = cp_shove(&car, pos, vel, pos, dt);
            for (j = 0; j < 3; ++j) body[j] = pos[j] + (j == 2 ? MG_BODY_HEIGHT : 0.0f);
            over = ch_overlap(i, &s.cart[i], body, dir);
            held = in > 0.25f && over > 0.25f ? held + dt : 0.0f;
            longest = fmaxf(longest, held);
            if ((float)k * dt > 1.0f) deep = fmaxf(deep, fminf(in, over));
            t += dt;
            ch_step(&run, &s, (const float[3]){ 900.0f, 900.0f, 0.0f }, 0, NULL, NULL, dt, said);
        }
        CHECK(isfinite(pos[0] + pos[1] + vel[0] + vel[1]) && hypotf(vel[0], vel[1]) < hypotf(came, CH_SPEED) + 3.0f, "cart %d: thrown off with %.1f m/s", i, hypotf(vel[0], vel[1]));
    }
    CHECK(longest < 0.2f && deep < 0.1f, "nobody is held between a car and a cart (%.2f s, %.2f m)", longest, deep);
    CHECK(lost < 0.35f, "and flying at a cart is no crash (%.0f%% of the speed at once)", 100.0f * lost);
    printf("  between a car and a cart: %.2f s at most in the way of both, a cart takes at most %.0f%% of the speed at once\n", longest, 100.0f * lost);
}

/* The thing under the crosshair wins, however close the other is */
static void test_crosshair(void) {
    int seek, i, k, wrong = 0, n = 0;
    for (seek = 0; seek < 2; ++seek) for (i = 0; i < 60; ++i) for (k = 0; k < 2; ++k) {
        unsigned r = 31u * (unsigned)i + 9u;
        const float d = 14.0f + 20.0f * dice(&r), off = 3.0f + 2.5f * dice(&r), more = 12.0f * (dice(&r) - 0.5f), high = 3.0f + 10.0f * dice(&r);
        static fl_world_t open;
        gm_vehicle_t v[2];
        gm_traffic_t list = { v, 2 };
        gc_cart_t c;
        gm_params_t moves;
        gm_state_t extra;
        mg_params_t p;
        mg_state_t s;
        mg_input_t in;
        float to[3], len, eye[3];
        int j;
        memset(&c, 0, sizeof c);
        c.pos[0] = off;
        c.pos[1] = d;
        v[0] = tc_hold_of(&ch_specs[i % CH_COUNT].cart, i % CH_COUNT, &c);
        ch_car(i % CH_CARS, 0.0f, &v[1]);
        v[1].pos[0] = 0.0f;
        v[1].pos[1] = d + more;
        v[1].yaw = 0.0f;
        gm_params_defaults(&moves);
        moves.seek_on = seek;
        gm_state_init(&extra);
        mg_params_defaults(MG_PRESET_FLOW, &p);
        mg_state_init(&s);
        memset(&in, 0, sizeof in);
        in.raycast = fl_ray;
        in.raycast_ctx = &open;
        in.dt_sec = 1.0f / 60.0f;
        s.pos[0] = in.pos[0] = -2.0f + 6.0f * dice(&r);
        s.pos[2] = in.pos[2] = high;
        eye[0] = s.pos[0];
        eye[1] = 0.0f;
        eye[2] = high + MG_BODY_HEIGHT;
        for (j = 0; j < 3; ++j) to[j] = v[k].pos[j] + (j == 2 ? v[k].half[2] : 0.0f) - eye[j];
        len = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        for (j = 0; j < 3; ++j) to[j] /= len;
        in.cam_yaw_rad = atan2f(-to[0], to[1]);
        in.cam_pitch_rad = asinf(to[2]);
        extra.under = gm_under(&list, eye, to);
        if (extra.under != v[k].id) continue; /* The other stands in front of it */
        gm_step(&moves, &p, &in, 0, &list, &extra, &s, &s);
        ++n;
        wrong += extra.aim_vehicle != v[k].id;
    }
    CHECK(n > 120 && !wrong, "the thing under the crosshair is what a hook goes to (%d of %d wrong)", wrong, n);
    {
        gm_vehicle_t v;
        const gm_traffic_t list = { &v, 1 };
        ch_car(0, 0.0f, &v);
        v.pos[0] = 0.0f; v.pos[1] = 20.0f; v.yaw = 0.5f;
        CHECK(gm_under(&list, (const float[3]){ 0.0f, 0.0f, 0.7f }, (const float[3]){ 0.0f, 1.0f, 0.0f }) == v.id && !gm_under(&list, (const float[3]){ 0.0f, 0.0f, 0.7f }, (const float[3]){ 0.0f, -1.0f, 0.0f })
              && !gm_under(&list, (const float[3]){ 0.0f, 0.0f, 4.0f }, (const float[3]){ 0.0f, 1.0f, 0.0f }) && !gm_under(NULL, (const float[3]){ 0.0f, 0.0f, 0.0f }, (const float[3]){ 0.0f, 1.0f, 0.0f }), "gm_under: ahead, not behind, not over it, and without a list");
    }
}

/* Behind the car that follows a cart, on guard and fleeing at first: the car catches up, and a jump off it brings the plate into reach */
static void test_tow(const fl_world_t* w) {
    int i, id, f;
    float slowest = 0.0f;
    for (i = 0; i < CH_COUNT; ++i) for (id = 0; id < MG_PRESET_COUNT; ++id) for (f = 0; f < 3; ++f) {
        const float dt = 1.0f / rates[f];
        cp_pilot_t b;
        pd_run_t run;
        ch_state_t s;
        gm_vehicle_t hold[CH_COUNT + CH_CARS];
        gm_params_t moves;
        gm_state_t extra;
        mg_params_t p;
        mg_state_t g;
        mg_input_t in;
        gs_params_t gp;
        gs_state_t gs;
        float t = 0.0f, best = 1e9f, reached = -1.0f, hit_at = -1.0f;
        int said[CH_COUNT] = { 0 }, j, k, car = 0, tows = 0;
        ch_restart(&run, &s);
        run.started = 1;
        for (j = 0; j < CH_COUNT; ++j) if (j != i) run.target[j].health = 0.0f; /* Only this one, but the others roll along */
        s.cart[i].mood = GC_GUARD;
        s.cart[i].speed = ch_specs[i].flee;
        for (j = 0; j < CH_CARS; ++j) { /* The next car behind it */
            gm_vehicle_t v;
            float x, y, gap;
            ch_car(j, 0.0f, &v);
            x = s.cart[i].pos[0] - v.pos[0];
            y = s.cart[i].pos[1] - v.pos[1];
            gap = x * -sinf(s.cart[i].heading) + y * cosf(s.cart[i].heading);
            if (gap > 8.0f && gap < best && hypotf(x, y) < gap + 4.0f) { best = gap; car = j; }
        }
        CHECK(best < 90.0f, "cart %d has a car behind it (%.0f m)", i, best);
        memset(&b, 0, sizeof b);
        b.target = i;
        b.fly.style = FL_GOOD;
        gm_params_defaults(&moves);
        moves.tap_on = moves.edge_on = moves.kick_on = moves.seek_on = 0;
        gm_state_init(&extra);
        mg_params_defaults((mg_preset_id_t)id, &p);
        mg_state_init(&g);
        gs_params_default(&gp);
        gp.full_speed = fminf(28.0f, 0.62f * p.top_speed);
        gs_reset(&gs);
        memset(&in, 0, sizeof in);
        in.raycast = fl_ray;
        in.raycast_ctx = (void*)w;
        in.on_ground = -1;
        in.dt_sec = dt;
        ch_car(car, 0.0f, &hold[0]);
        for (k = 0; k < 2; ++k) { g.pos[k] = hold[0].pos[k] - 0.5f * hold[0].vel[k]; g.vel[k] = hold[0].vel[k]; }
        g.pos[2] = 0.05f;
        b.car = hold[0].id;
        b.yaw = hold[0].yaw;
        while (t < 90.0f && hit_at < 0.0f) {
            gm_traffic_t list = { hold, 0 };
            gs_hit_t hit[4];
            const int was = in.hook_held[0];
            float body[3];
            int slash, n;
            list.count = ch_holds(&run, &s, t, hold);
            memcpy(in.pos, g.pos, sizeof in.pos);
            memcpy(in.vel, g.vel, sizeof in.vel);
            slash = cp_steer(&b, &p, &g, &extra, &run, &s, &list, dt, &in, dp_sees, (void*)w);
            in.hook_pressed[0] = in.hook_held[0] && !was;
            gm_step(&moves, &p, &in, 0, &list, &extra, &g, &g);
            tows += (extra.events & GM_EVENT_TOW) != 0;
            for (k = 0; k < 3; ++k) body[k] = g.pos[k] + (k == 2 ? MG_BODY_HEIGHT : 0.0f);
            ch_lead_round(i, &s.cart[i], body, g.vel, dt);
            t += dt;
            ch_step(&run, &s, body, extra.towed_by, dp_sees, (void*)w, dt, said);
            if (reached < 0.0f && extra.towed_by && hypotf(run.target[i].weak[0] - body[0], run.target[i].weak[1] - body[1]) < 17.0f) reached = t;
            n = gs_step(&gp, &gs, slash, body, g.vel, run.target, PD_COUNT, dt, hit, 4);
            for (k = 0; k < n; ++k) if (hit[k].kind == GS_WEAK) hit_at = t;
            for (k = 0; k < n; ++k) ch_hit(&s, &hit[k], g.vel);
        }
        CHECK(tows >= 1 && reached > 0.0f && reached < 30.0f, "cart %d, %s at %.0f fps: the tow brings you up to it in %.1f s", i, mg_preset_name((mg_preset_id_t)id), rates[f], reached);
        CHECK(hit_at > 0.0f, "cart %d, %s at %.0f fps: and letting go beside it brings a hit (%.1f s, %d tows)", i, mg_preset_name((mg_preset_id_t)id), rates[f], hit_at, tows);
        slowest = fmaxf(slowest, hit_at);
    }
    printf("  towed: a hit on every cart with every preset, %.0f s after the start at most\n", slowest);
}

static void report(const fl_world_t* w, int seeds, int check, const char* only) {
    static const int order[7] = { MG_PRESET_FLOW, MG_PRESET_PULSE, MG_PRESET_PENDULUM, MG_PRESET_NIMBLE, MG_PRESET_GLIDE, MG_PRESET_HEAVY, MG_PRESET_STORM };
    int i, k, how;
    if (!check && !only) printf("| Preset | Player | All six down in 3 min | Time, middle | Down on average | Speed of the hits |\n");
    for (i = 0; i < 7; ++i) {
        float mean[3] = { 0.0f, 0.0f, 0.0f };
        if (only && strcmp(only, mg_preset_name((mg_preset_id_t)order[i]))) continue;
        for (how = 0; how < (check ? 2 : 3); ++how) { /* Rides; flies by hand; flies with automatic hooks */
            float time[32], speed = 0.0f;
            int done = 0, down = 0;
            for (k = 0; k < seeds; ++k) {
                const cp_result_t r = cp_round(w, how ? CP_FLY : CP_RIDE, (mg_preset_id_t)order[i], how == 2, rates[k % 3], 180.0f, 7u * (unsigned)k + 1u);
                int j = k;
                done += r.down == CH_COUNT;
                down += r.down;
                speed += r.speed / (float)seeds;
                mean[how] += r.time / (float)seeds;
                if (check && !how) CHECK(r.sling == r.hits && r.tows > 0 && r.lost < 15.0f, "%s: all its hits come from a tow (%d of %d), at most %.1f m/s lost at a cart", mg_preset_name((mg_preset_id_t)order[i]), r.sling, r.hits, r.lost);
                while (j > 0 && time[j - 1] > r.time) { time[j] = time[j - 1]; --j; }
                time[j] = r.time;
            }
            if (check && !how) CHECK((float)down / (float)seeds >= 5.0f, "%s: the rider gets %d down in %d rounds", mg_preset_name((mg_preset_id_t)order[i]), down, seeds);
            if (!check) printf("| %s | %s | %d of %d | %.0f s | %.1f | %.0f m/s |\n", mg_preset_name((mg_preset_id_t)order[i]), how == 0 ? "Rides" : how == 1 ? "Only flies" : "Only flies, automatic hooks", done, seeds, time[seeds / 2], (float)down / (float)seeds, speed);
        }
        if (check) CHECK(mean[0] < mean[1], "%s: riding pays (%.0f s on average, %.0f s flying)", mg_preset_name((mg_preset_id_t)order[i]), mean[0], mean[1]);
    }
}

int main(int argc, char** argv) {
    static fl_world_t w;
    const char* part = argc > 1 ? argv[1] : "";
    w.count = pt_build(w.box);
    if (!strcmp(part, "--report")) {
        report(&w, 12, 0, argc > 2 ? argv[2] : NULL);
        return 0;
    }
    if (!*part || !strcmp(part, "--rules")) {
        test_lanes(&w);
        test_apart();
        test_moods();
        test_rates();
        test_crosshair();
    }
    if (!*part || !strcmp(part, "--touch")) test_between();
    if (!*part || !strcmp(part, "--tow")) test_tow(&w);
    if (!*part || !strcmp(part, "--pilot")) report(&w, 3, 1, NULL);
    printf("gear_chase %s: %d passed, %d failed\n", part, g_pass, g_fail);
    return g_fail ? 1 : 0;
}
