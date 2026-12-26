// SPDX-License-Identifier: MIT
/* test_gear_training.c - Slashes, the training machines, the carts and scripted rounds. --report and --report-carts print the rounds of all presets.
   --standing, --carts and --aim run one part of the tests. */
#include "dummy_pilot.h"
#include "gear_release.h"

#include <stdio.h>
#include <stdlib.h>

static int g_pass, g_fail;
#define CHECK(ok, ...) do { if (ok) ++g_pass; else { ++g_fail; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static gs_target_t drum(void) { /* Front to +Y, the weak spot to -Y */
    const pd_spot_t s = { { 0.0f, 0.0f, 0.0f }, 0.0f, 20.0f, 2.8f };
    return pd_target(&s);
}

typedef struct pass { int weak, bounce, down; float damage, speed, when; } pass_t;

/* Flies straight from `from` with `vel`, presses at `press` s, and tells what happened. */
static pass_t fly_past(gs_target_t* t, const float from[3], const float vel[3], float press, float fps, float shift, float seconds) {
    gs_params_t p;
    gs_state_t s;
    pass_t r = { 0, 0, 0, 0.0f, 0.0f, -1.0f };
    const float dt = 1.0f / fps;
    float time = -shift * dt;
    int pressed = 0;
    gs_params_default(&p);
    gs_reset(&s);
    while (time < seconds) {
        gs_hit_t h[4];
        float pos[3];
        int k, n, now = 0;
        if (!pressed && time >= press - 0.5f * dt) now = pressed = 1; /* Buttons are read once a frame */
        time += dt;
        for (k = 0; k < 3; ++k) { pos[k] = from[k] + vel[k] * time; t->a[k] += t->vel[k] * dt; t->b[k] += t->vel[k] * dt; t->weak[k] += t->vel[k] * dt; }
        n = gs_step(&p, &s, now, pos, vel, t, 1, dt, h, 4);
        for (k = 0; k < n; ++k) {
            if (h[k].kind == GS_WEAK) { ++r.weak; r.damage = h[k].damage; r.speed = h[k].speed; r.when = time; r.down |= h[k].down; }
            else { ++r.bounce; CHECK(h[k].damage == 0.0f, "a bounce does nothing"); }
        }
    }
    return r;
}

static const float rates[4] = { 30.0f, 60.0f, 90.0f, 144.0f };

static void test_sweep(void) {
    int r, k, i, side;
    for (r = 0; r < 4; ++r) for (k = 0; k < 6; ++k) for (side = 0; side < 3; ++side) {
        static const float speeds[6] = { 12.0f, 25.0f, 45.0f, 70.0f, 95.0f, 140.0f };
        const float v = speeds[k];
        int hit = 0, tries = 0, early = 0, late = 0;
        for (i = 0; i < 24; ++i) { /* Every place between two frames, and every moment of a sensible press */
            const float shift = (float)(i % 8) / 8.0f;
            const float off = side == 2 ? 0.7f : 0.0f;
            const float from[3] = { side ? -v : 0.5f, side ? -6.0f - off * v : -4.0f - v, 21.0f }, vel[3] = { side ? v : 0.0f, side ? off * v : v, 0.0f }; /* At the plate, across it, and slanting in */
            const float press = 1.0f - 0.30f + 0.17f * (float)(i % 3); /* 0.30 s early to 0.04 s late */
            gs_target_t t = drum();
            const pass_t p = fly_past(&t, from, vel, press, rates[r], shift, 1.8f);
            ++tries;
            hit += p.weak == 1 && !(v >= 28.0f && !p.down);
        }
        CHECK(hit == tries, "%.0f m/s, way %d at %.0f fps: %d of %d slashes hit", v, side, rates[r], hit, tries);
        for (i = 0; i < 8; ++i) { /* And one far too early or too late does not */
            const float from[3] = { 0.5f, -4.0f - v, 21.0f }, vel[3] = { 0.0f, v, 0.0f };
            gs_target_t t = drum(), u = drum();
            early += fly_past(&t, from, vel, 0.02f, rates[r], (float)i / 8.0f, 1.8f).weak;
            late += fly_past(&u, from, vel, 1.5f, rates[r], (float)i / 8.0f, 2.2f).weak;
        }
        if (v >= 25.0f) CHECK(!early && !late, "%.0f m/s at %.0f fps: %d far too early, %d far too late", v, rates[r], early, late);
    }
}

static void test_same_hit(void) { /* The moment and the damage do not depend on the frame rate */
    int k;
    for (k = 0; k < 3; ++k) {
        const float v = 14.0f + 8.0f * (float)k, from[3] = { 0.0f, -4.0f - v, 20.0f }, vel[3] = { 0.0f, v, 0.0f };
        pass_t p[3];
        int r;
        for (r = 0; r < 3; ++r) { gs_target_t t = drum(); p[r] = fly_past(&t, from, vel, 0.75f, rates[r == 2 ? 3 : r], 0.0f, 1.5f); }
        CHECK(p[0].damage == p[1].damage && p[1].damage == p[2].damage && fabsf(p[0].when - p[2].when) < 0.035f, "%.0f m/s: %.2f, %.2f, %.2f", v, p[0].damage, p[1].damage, p[2].damage);
    }
}

static void test_damage(void) {
    gs_params_t p;
    float was = 0.0f, v;
    int rises = 1, hits = 0;
    gs_target_t t = drum();
    const float from[3] = { 0.0f, -20.0f, 20.0f }, vel[3] = { 0.0f, 16.0f, 0.0f };
    gs_params_default(&p);
    for (v = 1.0f; v < p.full_speed; v += 0.5f) { const float d = gs_damage(&p, v); rises &= d > was && d < 1.0f; was = d; }
    CHECK(rises, "damage rises with speed");
    CHECK(gs_damage(&p, p.full_speed) == 1.0f && gs_damage(&p, 200.0f) == 1.0f && gs_damage(&p, 0.0f) > 0.0f && gs_damage(&p, 0.0f) < 0.1f, "one good hit is enough, a tap is not");
    CHECK(gs_damage(&p, 0.5f * p.full_speed) < 0.4f, "half the speed does much less than half");
    while (t.health > 0.0f && hits < 9) { fly_past(&t, from, vel, 0.8f, 60.0f, 0.0f, 1.6f); ++hits; }
    CHECK(hits == 3, "16 m/s: down after %d", hits);
    CHECK(fly_past(&t, from, vel, 0.8f, 60.0f, 0.0f, 1.6f).weak == 0, "one that is down is left alone");
}

static void test_only_the_back(void) {
    int r, k;
    for (r = 0; r < 4; ++r) for (k = 0; k < 3; ++k) {
        static const float speeds[3] = { 15.0f, 45.0f, 90.0f };
        const float v = speeds[k];
        const float front[3] = { 0.0f, 5.0f + v, 20.0f }, back[3] = { 0.0f, -v, 0.0f };   /* Straight at the boards */
        const float edge[3] = { 3.8f, v, 20.0f };                                         /* Close past its side, from the front */
        const float cross[3] = { -v, 4.5f, 20.0f }, right[3] = { v, 0.0f, 0.0f };         /* Across the front */
        const float over[3] = { 0.0f, v, 25.0f };                                         /* Over it */
        const float wide[3] = { -v, -18.0f, 20.0f };                                      /* Behind it, but out of reach */
        gs_target_t t = drum();
        pass_t p = fly_past(&t, front, back, 0.95f, rates[r], 0.3f, 1.8f);
        CHECK(!p.weak && p.bounce == 1 && t.health == 1.0f, "from the front at %.0f m/s, %.0f fps: %d weak, %d bounced", v, rates[r], p.weak, p.bounce);
        p = fly_past(&t, edge, back, 0.9f, rates[r], 0.3f, 1.8f);
        CHECK(!p.weak && p.bounce == 1, "past its side: %d weak, %d bounced", p.weak, p.bounce);
        p = fly_past(&t, cross, right, 0.9f, rates[r], 0.3f, 1.8f);
        CHECK(!p.weak && p.bounce == 1, "across the front: %d weak, %d bounced", p.weak, p.bounce);
        p = fly_past(&t, over, back, 0.9f, rates[r], 0.3f, 1.8f);
        CHECK(!p.weak, "over it");
        p = fly_past(&t, wide, right, 0.9f, rates[r], 0.3f, 1.8f);
        CHECK(!p.weak && !p.bounce, "out of reach");
    }
}

static void test_button(void) {
    gs_params_t p;
    gs_state_t s;
    const float pos[3] = { 0.0f, 0.0f, 0.0f }, vel[3] = { 0.0f, 0.0f, 0.0f };
    int i, begun = 0;
    gs_params_default(&p);
    gs_reset(&s);
    for (i = 0; i < 600; ++i) begun += (gs_step(&p, &s, i % 6 == 0, pos, vel, NULL, 0, 1.0f / 60.0f, NULL, 0), s.began);
    CHECK(begun == s.count && begun >= 19 && begun <= 23, "pressed as fast as it goes for 10 s: %d slashes", begun);
    gs_reset(&s);
    gs_step(&p, &s, 1, pos, vel, NULL, 0, 1.0f / 60.0f, NULL, 0);
    CHECK(s.active > 0.3f && s.count == 1, "it starts in the frame of the press");
    for (i = 0; i < 20; ++i) gs_step(&p, &s, 0, pos, vel, NULL, 0, 1.0f / 60.0f, NULL, 0);
    gs_step(&p, &s, 1, pos, vel, NULL, 0, 1.0f / 60.0f, NULL, 0); /* 0.1 s too soon */
    for (i = 0; i < 12; ++i) gs_step(&p, &s, 0, pos, vel, NULL, 0, 1.0f / 60.0f, NULL, 0);
    CHECK(s.count == 2, "a press a little too soon is remembered");
    {
        const gs_state_t was = s;
        const float bad[3] = { NAN, 0.0f, 0.0f };
        gs_step(&p, &s, 1, pos, vel, NULL, 0, 0.0f, NULL, 0);
        gs_step(&p, &s, 1, pos, vel, NULL, 0, NAN, NULL, 0);
        gs_step(&p, &s, 1, bad, vel, NULL, 0, 0.01f, NULL, 0);
        CHECK(!memcmp(&was, &s, sizeof s), "no time or no place: nothing happens");
    }
}

static void test_moving(void) { /* Only the difference of the two speeds counts */
    gs_target_t t = drum(), u = drum();
    const float from[3] = { 0.0f, -34.0f, 20.0f }, fast[3] = { 0.0f, 30.0f, 0.0f }, more[3] = { 0.0f, 50.0f, 0.0f };
    pass_t a, b;
    t.vel[1] = 20.0f;
    a = fly_past(&t, from, more, 0.8f, 60.0f, 0.0f, 1.6f);
    b = fly_past(&u, from, fast, 0.8f, 60.0f, 0.0f, 1.6f);
    CHECK(a.weak == 1 && b.weak == 1 && fabsf(a.speed - b.speed) < 0.01f && fabsf(a.when - b.when) < 0.02f, "one that runs away at 20 is hit with 30 (%.1f)", a.speed);
}

static void test_places(const fl_world_t* w) {
    int i, j, k;
    for (i = 0; i < PD_COUNT; ++i) {
        const pd_spot_t* s = &pd_spots[i];
        const float mid = s->foot[2] + s->height, half = PD_LONG * s->size, down[3] = { 0.0f, 0.0f, -1.0f };
        float gap = 1e9f, clear = 0.0f, n[3] = { 0.0f, 0.0f, 0.0f };
        mg_ray_hit_t h;
        for (j = 0; j < w->count; ++j) { /* Air all round the drum */
            const pt_box_t* b = &w->box[j];
            const float dx = fmaxf(0.0f, fabsf(b->center[0] - s->foot[0]) - b->half[0]), dy = fmaxf(0.0f, fabsf(b->center[1] - s->foot[1]) - b->half[1]);
            const float dz = fmaxf(0.0f, fabsf(b->center[2] - mid) - b->half[2] - half);
            gap = fminf(gap, sqrtf(dx * dx + dy * dy + dz * dz) - (dz > 0.0f ? 0.0f : s->size));
        }
        CHECK(gap > 1.5f, "drum %d has %.1f m of air", i, gap);
        CHECK(fl_ray((float[3]){ s->foot[0], s->foot[1], s->foot[2] + 0.5f }, down, 1.0f, &h, (void*)w) && fabsf(h.distance_m - 0.5f) < 0.01f, "drum %d stands on something", i);
        { /* And room to come at the plate */
            const gs_target_t t = pd_target(s);
            clear = fl_ray(t.weak, t.out, 60.0f, &h, (void*)w) ? h.distance_m : 60.0f;
            CHECK(clear > 14.0f, "drum %d: %.0f m free behind it", i, clear);
            for (k = 0; k < 16; ++k) { /* Hooks bite the drum from every side */
                const float a = 0.3927f * (float)k, o[3] = { s->foot[0] + 12.0f * cosf(a), s->foot[1] + 12.0f * sinf(a), mid }, d[3] = { -cosf(a), -sinf(a), 0.0f };
                const float at = pd_ray(s, o, d, 60.0f, n);
                CHECK(fabsf(at - (12.0f - s->size)) < 0.01f && n[0] * d[0] + n[1] * d[1] < -0.99f, "a ray meets the drum (%.2f)", at);
            }
        }
        for (j = 0; j < i; ++j) CHECK(hypotf(s->foot[0] - pd_spots[j].foot[0], s->foot[1] - pd_spots[j].foot[1]) > 40.0f, "drums %d and %d stand apart", i, j);
    }
    CHECK(pd_ray(&pd_spots[0], (float[3]){ 0.0f, -300.0f, 60.0f }, (float[3]){ 0.0f, 1.0f, 0.0f }, 200.0f, (float[3]){ 0 }) < 0.0f, "over it: nothing");
    CHECK(pd_ray(&pd_spots[0], (float[3]){ 0.0f, -300.0f, 25.0f }, (float[3]){ 0.0f, 1.0f, 0.0f }, 20.0f, (float[3]){ 0 }) < 0.0f, "too far: nothing");
}

/* Flying right at one: led round it, without a bump and without gaining anything */
static void test_no_crash(void) {
    int i, r, k;
    for (r = 0; r < 4; ++r) for (k = 0; k < 4; ++k) for (i = 0; i < 9; ++i) {
        const pd_spot_t* s = &pd_spots[0];
        const float v0 = 15.0f + 22.0f * (float)k, dt = 1.0f / rates[r], room = s->size + 0.7f;
        float body[3] = { s->foot[0] - 2.0f + 0.5f * (float)i, s->foot[1] - v0, s->foot[2] + s->height + (i % 3 - 1) * 2.0f }, vel[3] = { 0.0f, v0, 0.0f }, bump = 0.0f, deep = 0.0f, most = 0.0f;
        int n;
        for (n = 0; n < (int)(2.0f / dt); ++n) {
            float dir[3], over, was[3], d;
            int j;
            memcpy(was, vel, sizeof was);
            pd_lead_round(s, body, vel, dt);
            d = sqrtf((vel[0] - was[0]) * (vel[0] - was[0]) + (vel[1] - was[1]) * (vel[1] - was[1]) + (vel[2] - was[2]) * (vel[2] - was[2]));
            bump = fmaxf(bump, d);
            most = fmaxf(most, sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]));
            for (j = 0; j < 3; ++j) body[j] += vel[j] * dt;
            over = pd_overlap(s, body, dir);
            deep = fmaxf(deep, over);
            for (j = 0; j < 3; ++j) body[j] += dir[j] * (over > 0.0f ? over : 0.0f);
        }
        CHECK(most < v0 * 1.001f, "%.0f m/s: never faster (%.2f)", v0, most);
        CHECK(sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]) > 0.93f * v0 && body[1] > s->foot[1] + room, "%.0f m/s at %.0f fps, %.1f m off: gets past with %.1f", v0, rates[r], -2.0f + 0.5f * (float)i, hypotf(vel[0], vel[1]));
        CHECK(deep < 0.6f, "%.0f m/s at %.0f fps: %.2f m inside", v0, rates[r], deep);
    }
}

static void test_run(void) {
    pd_run_t r;
    int i;
    pd_restart(&r);
    CHECK(r.left == PD_COUNT && !r.done && r.time == 0.0f, "all stand");
    pd_update(&r, 0, 1.0f);
    CHECK(r.time == 0.0f, "the clock waits at the start");
    pd_update(&r, 1, 1.0f);
    pd_update(&r, 0, 1.0f);
    CHECK(r.time == 2.0f, "and then runs");
    for (i = 0; i < PD_COUNT; ++i) {
        CHECK(!r.done, "not yet");
        r.target[i].health = 0.0f;
        CHECK(pd_update(&r, 0, 0.5f) == (i == PD_COUNT - 1) && r.left == PD_COUNT - 1 - i, "%d left", r.left);
    }
    CHECK(!pd_update(&r, 0, 1.0f) && r.time == 2.0f + 0.5f * PD_COUNT, "finished once, and the clock stands");
    pd_restart(&r);
    CHECK(r.left == PD_COUNT && r.time == 0.0f && r.target[3].health == 1.0f, "they stand up again");
}

/* ---- Carts ---- */

static float rl_random(unsigned* r);

static void test_cart_paths(const fl_world_t* w) { /* Smooth, on the street, and with air round drum and mast all the way */
    int i, j;
    for (i = 0; i < TC_COUNT; ++i) {
        const gc_spec_t* s = &tc_specs[i];
        const float whole = gc_path_length(s), low = s->height - PD_LONG * s->size;
        float was[3], old, at, gap = 1e9f, jump = 0.0f, bend = 0.0f, astray = 0.0f;
        gc_path(s, 0.0f, was, &old);
        for (at = 0.25f; at <= whole + 0.3f; at += 0.25f) {
            float p[3], yaw, moved[2];
            gc_path(s, at, p, &yaw);
            moved[0] = p[0] - was[0];
            moved[1] = p[1] - was[1];
            jump = fmaxf(jump, fabsf(hypotf(moved[0], moved[1]) - 0.25f));
            bend = fmaxf(bend, fabsf(fl_wrap(yaw - old)));
            astray = fmaxf(astray, fabsf(fl_wrap(atan2f(-moved[0], moved[1]) - yaw)));
            for (j = 0; j < w->count; ++j) {
                const pt_box_t* b = &w->box[j];
                const float dx = fmaxf(0.0f, fabsf(b->center[0] - p[0]) - b->half[0]), dy = fmaxf(0.0f, fabsf(b->center[1] - p[1]) - b->half[1]);
                if (b->kind == PT_GROUND || b->center[2] - b->half[2] > s->height + (PD_LONG + 0.7f) * s->size) continue;
                gap = fminf(gap, hypotf(dx, dy) - s->size);
            }
            memcpy(was, p, sizeof was);
            old = yaw;
        }
        CHECK(jump < 0.01f && bend < 0.06f && astray < 0.06f, "cart %d: its path is smooth (%.3f m, %.3f and %.3f rad)", i, jump, bend, astray);
        CHECK(gap > 1.5f, "cart %d: %.1f m of air all the way", i, gap);
        CHECK(low > 3.0f, "cart %d: a player on the street walks under the drum (%.1f m)", i, low);
        if (i) CHECK(s->speed >= s[-1].speed && s->size <= s[-1].size && s->turn >= s[-1].turn && s->sign <= s[-1].sign && s->rest <= s[-1].rest && s->tough >= s[-1].tough, "cart %d is no easier than the one before", i);
    }
}

/* The player hurries round it in every way there is: the shield keeps its limit, and nothing turns without a sign */
static void test_cart_shield(void) {
    int i, r;
    for (i = 0; i < TC_COUNT; ++i) for (r = 0; r < 4; ++r) {
        const gc_spec_t* s = &tc_specs[i];
        const float dt = 1.0f / rates[r];
        gc_cart_t c;
        unsigned dice = 5u + (unsigned)i;
        float fastest = 0.0f, early = 0.0f, since = 99.0f, p[3] = { 0.0f, 0.0f, 0.0f };
        int n, signs = 0, turns = 0, rests = 0, unsaid = 0;
        gc_reset(s, &c);
        for (n = 0; n < (int)(60.0f * rates[r]); ++n) {
            const float was = c.yaw;
            const gc_mood_t mood = c.mood;
            int said;
            if (n % (int)(0.7f * rates[r]) == 0) { p[0] = c.pos[0] + 60.0f * (rl_random(&dice) - 0.5f); p[1] = c.pos[1] + 60.0f * (rl_random(&dice) - 0.5f); p[2] = 40.0f * rl_random(&dice); }
            if (n % (int)(14.0f * rates[r]) == (int)(13.0f * rates[r])) gc_hit(s, &c, n > (int)(28.0f * rates[r]), 0, p);
            said = gc_step(s, &c, p, 1, dt);
            fastest = fmaxf(fastest, fabsf(fl_wrap(c.yaw - was)) / dt);
            since += dt;
            if (said & GC_EVENT_SIGN) { ++signs; since = 0.0f; }
            if (said & GC_EVENT_TURN) { ++turns; early = fmaxf(early, s->sign - since); }
            if (said & GC_EVENT_REST) ++rests;
            unsaid += mood != GC_GUARD && c.mood == GC_GUARD && !(said & GC_EVENT_TURN);
        }
        CHECK(fastest <= s->turn * 1.002f, "cart %d at %.0f fps: turns with %.2f of %.2f rad/s", i, rates[r], fastest, s->turn);
        CHECK(signs >= 2 && turns >= 2 && rests >= 2 && turns <= signs && !unsaid && early < 1.5f * dt, "cart %d at %.0f fps: %d signs, %d turns, %d rests, %.2f s early", i, rates[r], signs, turns, rests, early);
    }
}

static void test_cart_rates(void) { /* The same at every frame rate */
    int i, r;
    for (i = 0; i < TC_COUNT; ++i) {
        gc_cart_t end[3];
        for (r = 0; r < 3; ++r) {
            const int fps = r == 0 ? 30 : r == 1 ? 60 : 144;
            int n;
            gc_reset(&tc_specs[i], &end[r]);
            for (n = 0; n < 9 * fps; ++n) {
                const float t = (float)(n + 1) / (float)fps, p[3] = { end[r].pos[0] + 25.0f * cosf(t), end[r].pos[1] + 25.0f * sinf(t), 20.0f };
                gc_step(&tc_specs[i], &end[r], p, 1, 1.0f / (float)fps);
            }
        }
        for (r = 0; r < 3; r += 2)
            CHECK(hypotf(end[r].pos[0] - end[1].pos[0], end[r].pos[1] - end[1].pos[1]) < 0.15f && fabsf(fl_wrap(end[r].yaw - end[1].yaw)) < 0.06f && end[r].mood == end[1].mood,
                  "cart %d: %.2f m and %.3f rad from 60 fps", i, hypotf(end[r].pos[0] - end[1].pos[0], end[r].pos[1] - end[1].pos[1]), fl_wrap(end[r].yaw - end[1].yaw));
    }
}

/* A player who has been noticed from the front swings round it, 22 m away at 28 m/s, with the shield after them */
static void test_cart_beaten(void) {
    int i, side, r;
    for (i = 0; i < TC_COUNT; ++i) for (side = -1; side <= 1; side += 2) for (r = 0; r < 4; ++r) {
        const gc_spec_t* s = &tc_specs[i];
        gc_cart_t c;
        float t = 0.0f, a, open = -1.0f;
        gc_reset(s, &c);
        a = c.heading;
        while (t < 20.0f && open < 0.0f) {
            const float p[3] = { c.pos[0] - 22.0f * sinf(a), c.pos[1] + 22.0f * cosf(a), s->height };
            gs_target_t g;
            gc_step(s, &c, p, 1, 1.0f / rates[r]);
            g = tc_target(i, &c, 1.0f);
            if (((p[0] - c.pos[0]) * g.out[0] + (p[1] - c.pos[1]) * g.out[1]) / 22.0f > 0.7f) open = t;
            a += (float)side * 28.0f / 22.0f / rates[r];
            t += 1.0f / rates[r];
        }
        CHECK(open >= 0.0f && open < 5.0f, "cart %d, way %d, %.0f fps: its back is open after %.1f s", i, side, rates[r], open);
    }
}

static void test_cart_hits(void) {
    const float way[3] = { 0.0f, 20.0f, 0.0f };
    int i, r;
    for (i = 0; i < TC_COUNT; ++i) for (r = 0; r < 4; ++r) {
        const gc_spec_t* s = &tc_specs[i];
        const float dt = 1.0f / rates[r];
        gc_cart_t c;
        float p[3], yaw, t, open = 0.0f;
        int n, landed = 0;
        gc_reset(s, &c);
        for (n = 0; n < (int)(3.0f * rates[r]); ++n) { p[0] = c.pos[0] + 15.0f; p[1] = c.pos[1]; p[2] = 15.0f; gc_step(s, &c, p, 1, dt); }
        CHECK(c.mood == GC_GUARD, "cart %d follows the player", i);
        gc_hit(s, &c, 1, 0, way);
        yaw = c.yaw;
        for (t = 0.0f; t < 2.5f; t += dt) gc_step(s, &c, p, 1, dt);
        CHECK(c.mood == GC_DAZED && c.speed == 0.0f && fabsf(fl_wrap(c.yaw - yaw)) < 0.12f, "a weak hit stops it, and its shield (%.2f m/s, %.2f rad)", c.speed, fl_wrap(c.yaw - yaw));
        for (t = 0.0f; t < 20.0f && c.mood != GC_SIGN; t += dt) { gc_step(s, &c, p, 1, dt); open = t; }
        CHECK(open >= s->rest - 0.1f, "and it notices nobody for %.1f s more", open);
        gc_reset(s, &c);
        gc_hit(s, &c, 0, 0, way);
        CHECK(c.mood == GC_DAZED && c.time > -2.0f, "a blow on the shield rattles it for less long");
        gc_hit(s, &c, 1, 1, way);
        for (t = 0.0f; t < 6.0f; t += dt) landed += (gc_step(s, &c, p, 1, dt) & GC_EVENT_LANDED) != 0;
        CHECK(c.mood == GC_DOWN && landed == 1 && c.fall_speed == 0.0f && c.fall > 1.1f && c.fall < 1.5f, "a good one topples it, once (%d, %.2f rad)", landed, c.fall);
        gc_hit(s, &c, 1, 0, way);
        CHECK(c.mood == GC_DOWN, "and it stays down");
    }
}

/* Flying into one from any side, and standing in its way: never a hard crash, never more speed, never deep inside */
static void test_cart_touch(void) {
    int i, r, k, a;
    for (i = 0; i < TC_COUNT; ++i) for (r = 0; r < 4; ++r) for (k = 0; k < 4; ++k) for (a = 0; a < 16; ++a) {
        const gc_spec_t* s = &tc_specs[i];
        const float v0 = 25.0f * (float)k, dt = 1.0f / rates[r], turn = 0.3927f * (float)a, off = (float)(a % 5 - 2) * 0.6f;
        gc_cart_t c;
        float body[3], vel[3], lost = 0.0f, most = 0.0f, deep = 0.0f, end;
        int n, j;
        gc_reset(s, &c);
        c.speed = s->speed;
        c.vel[0] = -sinf(c.heading) * s->speed;
        c.vel[1] = cosf(c.heading) * s->speed;
        vel[0] = -sinf(turn) * v0;
        vel[1] = cosf(turn) * v0;
        vel[2] = 0.0f;
        body[0] = c.pos[0] + (k ? 0.6f * (c.vel[0] - vel[0]) : 5.0f * c.vel[0] / s->speed) + cosf(turn) * off;
        body[1] = c.pos[1] + (k ? 0.6f * (c.vel[1] - vel[1]) : 5.0f * c.vel[1] / s->speed) + sinf(turn) * off;
        body[2] = s->height + (float)(a % 3 - 1) * 1.5f;
        for (n = 0; n < (int)(2.0f / dt); ++n) {
            const float had = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]), far[3] = { 900.0f, 900.0f, 0.0f };
            float dir[3], over, has;
            pd_spot_t spot = tc_spot(i, &c);
            tc_lead_round(i, &c, body, vel, dt);
            has = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
            lost = fmaxf(lost, had - has);
            most = fmaxf(most, has);
            for (j = 0; j < 3; ++j) body[j] += vel[j] * dt;
            gc_step(s, &c, far, 0, dt);
            spot = tc_spot(i, &c);
            over = pd_overlap(&spot, body, dir);
            deep = fmaxf(deep, over);
            for (j = 0; j < 3 && over > 0.0f; ++j) body[j] += dir[j] * fminf(over, 12.0f * dt); /* As the host does */
        }
        end = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
        CHECK(most <= v0 * 1.001f + 1e-3f, "cart %d, %.0f m/s: never faster (%.2f)", i, v0, most);
        CHECK(end >= v0 - 2.0f * s->speed - 0.07f * v0 - 0.01f && lost <= 0.25f * v0 + 0.01f, "cart %d, %.0f m/s from %d at %.0f fps: %.1f left, %.1f lost at once", i, v0, a, rates[r], end, lost);
        CHECK(deep < 1.0f, "cart %d, %.0f m/s from %d at %.0f fps: %.2f m inside", i, v0, a, rates[r], deep);
    }
}

/* A hook in a cart goes along with it, never tows, and lets go when it is down */
static void test_cart_hook(const fl_world_t* w) {
    int i, r;
    for (i = 0; i < TC_COUNT; ++i) for (r = 0; r < 4; ++r) {
        const float dt = 1.0f / rates[r], far[3] = { 900.0f, 900.0f, 0.0f };
        gc_cart_t c;
        gm_params_t moves;
        gm_state_t extra;
        mg_params_t p;
        mg_state_t s;
        mg_input_t in;
        gm_vehicle_t v;
        gm_traffic_t list = { &v, 1 };
        float off = 0.0f, went, from[3], top = 0.0f;
        int n, k, held = 0, tows = 0;
        gc_reset(&tc_specs[i], &c);
        c.speed = tc_specs[i].speed;
        gm_params_defaults(&moves);
        gm_state_init(&extra);
        mg_params_defaults(MG_PRESET_FLOW, &p);
        mg_state_init(&s);
        memset(&in, 0, sizeof in);
        in.raycast = fl_ray;
        in.raycast_ctx = (void*)w;
        in.on_ground = -1;
        in.dt_sec = dt;
        in.cam_yaw_rad = c.heading; /* From behind it, a little lower */
        in.cam_pitch_rad = 0.2f;
        s.pos[0] = c.pos[0] + 18.0f * sinf(c.heading);
        s.pos[1] = c.pos[1] - 18.0f * cosf(c.heading);
        s.pos[2] = tc_specs[i].height - 5.0f;
        in.hook_pressed[0] = in.hook_held[0] = 1;
        memcpy(from, c.pos, sizeof from);
        for (n = 0; n < (int)(4.0f / dt); ++n) {
            memcpy(in.pos, s.pos, sizeof in.pos);
            memcpy(in.vel, s.vel, sizeof in.vel);
            v = tc_hold(i, &c);
            gm_step(&moves, &p, &in, 0, &list, &extra, &s, &s);
            in.hook_pressed[0] = 0;
            gc_step(&tc_specs[i], &c, far, 0, dt);
            tows += (extra.events & GM_EVENT_TOW) != 0 || extra.towed_by;
            if (s.hook[0].phase == MG_HOOK_ATTACHED && extra.vehicle[0] == i + 1) {
                float d[3];
                ++held;
                for (k = 0; k < 3; ++k) d[k] = s.hook[0].anchor[k] - c.pos[k] - (k == 2 ? tc_specs[i].height : 0.0f);
                off = fmaxf(off, fabsf(hypotf(d[0], d[1]) - 0.92f * tc_specs[i].size)); /* On the skin of the drum */
                top = fmaxf(top, s.speed);
            }
        }
        went = hypotf(c.pos[0] - from[0], c.pos[1] - from[1]);
        CHECK(held > (int)(3.4f / dt) && !tows && went > 10.0f, "cart %d at %.0f fps: the hook holds for %.1f s and %.0f m, %d tows", i, rates[r], (float)held * dt, went, tows);
        CHECK(off < 0.45f * tc_specs[i].size, "cart %d at %.0f fps: it stays on the drum (%.2f m)", i, rates[r], off);
        CHECK(top < p.top_speed, "cart %d: no sling (%.0f m/s)", i, top);
        list.count = 0;
        went = s.speed;
        memcpy(in.pos, s.pos, sizeof in.pos);
        memcpy(in.vel, s.vel, sizeof in.vel);
        gm_step(&moves, &p, &in, 0, &list, &extra, &s, &s);
        CHECK(s.hook[0].phase == MG_HOOK_READY && fabsf(s.speed - went) < 1.0f, "it lets go of one that is down, and the speed stays");
    }
}

static void test_cart_round(void) {
    pd_run_t r;
    gc_cart_t cart[TC_COUNT];
    const float far[3] = { 0.0f, -318.0f, 200.0f }, vel[3] = { 0.0f, 30.0f, 0.0f };
    int i, said[TC_COUNT] = { 0 };
    float was;
    tc_restart(&r, cart);
    was = cart[2].along;
    tc_step(&r, cart, far, NULL, NULL, 0.5f, said);
    CHECK(r.left == TC_COUNT && cart[2].along == was, "they wait for the clock, so that every round is the same");
    pd_update(&r, 1, 0.1f);
    tc_step(&r, cart, far, NULL, NULL, 0.1f, said);
    CHECK(cart[2].along > was && !r.done && r.target[2].vel[1] > 0.0f, "and set off with it");
    for (i = 0; i < TC_COUNT; ++i) {
        const gs_hit_t hit = { i, GS_WEAK, 30.0f, 1.0f, 1, { 0.0f, 0.0f, 0.0f } };
        r.target[i].health = 0.0f;
        tc_hit(cart, &hit, vel);
        CHECK(cart[i].mood == GC_DOWN && pd_update(&r, 0, 0.5f) == (i == TC_COUNT - 1), "%d left", r.left);
    }
    CHECK(r.done && r.left == 0, "all down");
}

/* ---- The well-timed release ---- */

typedef struct swing { mg_params_t gear; mg_state_t s[700]; gt_state_t judge[700]; mg_input_t in; int n, best; } swing_t;

static float rl_random(unsigned* r) { *r = *r * 1664525u + 1013904223u; return (float)(*r >> 12) / 1048576.0f; }

/* One swing or pull on held cables through the town, with a judge that watches. best: where its cable stops helping */
static int rl_swing(const fl_world_t* w, mg_preset_id_t preset, unsigned seed, int reel, float fps, swing_t* o) {
    gt_params_t g;
    gt_state_t j;
    mg_state_t s;
    unsigned r = seed * 2654435u + 77u;
    const int side = (int)(seed & 1u), two = seed % 5u == 0u;
    float v;
    int i, after = (int)(0.4f * fps);
    mg_params_defaults(preset, &o->gear);
    gt_params_default(&g);
    gt_reset(&j);
    mg_state_init(&s);
    memset(&o->in, 0, sizeof o->in);
    s.pos[0] = (rl_random(&r) - 0.5f) * 16.0f;
    s.pos[1] = -300.0f + rl_random(&r) * 480.0f;
    s.pos[2] = 25.0f + rl_random(&r) * 35.0f;
    o->in.cam_yaw_rad = (rl_random(&r) - 0.5f) * 0.5f;
    v = o->gear.top_speed * (0.4f + 0.5f * rl_random(&r));
    s.vel[0] = -sinf(o->in.cam_yaw_rad) * v;
    s.vel[1] = cosf(o->in.cam_yaw_rad) * v;
    s.vel[2] = -5.0f + 10.0f * rl_random(&r);
    o->in.cam_pitch_rad = 0.1f;
    o->in.dt_sec = 1.0f / fps;
    o->in.reel_held = reel;
    o->in.wish_forward = 1.0f;
    o->in.on_ground = -1;
    o->in.raycast = fl_ray;
    o->in.raycast_ctx = (void*)w;
    o->in.hook_held[side] = 1;
    o->in.hook_held[!side] = two;
    o->n = 0;
    o->best = -1;
    for (i = 0; i < (int)(4.0f * fps) && o->n < 700; ++i) {
        memcpy(o->in.pos, s.pos, sizeof s.pos);
        memcpy(o->in.vel, s.vel, sizeof s.vel);
        mg_step(&o->gear, &o->in, &s, &s);
        gt_step(&g, &o->gear, &j, &s, 0, 1.0f / fps);
        if (j.on_cable) {
            o->s[o->n] = s;
            o->judge[o->n] = j;
            if (o->best < 0 && j.since >= 0.0f && j.time > g.held + 0.1f) o->best = o->n;
            o->n++;
        } else if (o->n) break;
        if (o->best >= 0 && o->n > o->best + after) break;
    }
    return o->best >= (int)(0.3f * fps) && o->n > o->best + after - 1 && o->judge[o->best].time > g.held + 0.1f && o->judge[o->best].way > g.way + 3.0f && o->judge[o->best].sharp > g.turn && o->s[o->best].speed > 0.6f * o->gear.top_speed;
}

/* Lets go by the button after step k. Returns whether that was well timed; carry: m ahead until down again */
static int rl_let_go(const swing_t* w, int k, float down, const float dir[2], float* carry) {
    static const fl_world_t nothing;
    mg_state_t s = w->s[k];
    gt_state_t j = w->judge[k];
    gt_params_t g;
    mg_input_t in = w->in;
    int i, cue = 0;
    gt_params_default(&g);
    in.hook_held[0] = in.hook_held[1] = 0;
    in.raycast_ctx = (void*)&nothing; /* Open sky from here */
    for (i = 0; i < 900 && (i == 0 || (carry && (s.pos[2] > down || s.vel[2] > 0.0f))); ++i) {
        memcpy(in.pos, s.pos, sizeof s.pos);
        memcpy(in.vel, s.vel, sizeof s.vel);
        mg_step(&w->gear, &in, &s, &s);
        cue |= gt_step(&g, &w->gear, &j, &s, 0, in.dt_sec);
        in.on_ground = 0;
        in.dt_sec = 1.0f / 60.0f;
    }
    if (carry) *carry = (s.pos[0] - w->s[0].pos[0]) * dir[0] + (s.pos[1] - w->s[0].pos[1]) * dir[1];
    return cue;
}

static void test_release(const fl_world_t* w, int print, const char* only) {
    static const int order[7] = { MG_PRESET_FLOW, MG_PRESET_PULSE, MG_PRESET_PENDULUM, MG_PRESET_NIMBLE, MG_PRESET_GLIDE, MG_PRESET_HEAVY, MG_PRESET_STORM };
    static swing_t a;
    int i, reel, f;
    if (print) printf("| Preset | Reeling | Swings | Further than 0.25 s earlier | than 0.25 s later | Gain | Share of a swing that counts |\n");
    for (i = 0; i < 7; ++i) for (reel = 0; reel < 2; ++reel) {
        int n = 0, early = 0, late = 0, cued = 0, holes = 0;
        float gain[2] = { 0.0f, 0.0f }, share = 0.0f;
        unsigned seed;
        if (only && strcmp(only, mg_preset_name((mg_preset_id_t)order[i]))) continue;
        for (seed = 1; seed < (print || order[i] == MG_PRESET_NIMBLE || order[i] == MG_PRESET_PENDULUM ? 120u : 24u); ++seed) {
            float dir[2], len, down, at[3];
            int k, q, on = 0, turns = 0, was = -9;
            if (!rl_swing(w, (mg_preset_id_t)order[i], seed, reel, 60.0f, &a)) continue;
            dir[0] = a.s[a.best].vel[0]; dir[1] = a.s[a.best].vel[1];
            len = fmaxf(hypotf(dir[0], dir[1]), 0.1f);
            dir[0] /= len; dir[1] /= len;
            down = a.judge[a.best].lowest - 10.0f;
            for (q = 0; q < 3; ++q) {
                const int cue = rl_let_go(&a, a.best + (q - 1) * 15, down, dir, &at[q]);
                if (q == 1) cued += cue;
                else CHECK(!cue, "%s: no cue a quarter second off", mg_preset_name((mg_preset_id_t)order[i]));
            }
            ++n;
            early += at[1] > at[0];
            late += at[1] > at[2];
            gain[0] += at[1] - at[0];
            gain[1] += at[1] - at[2];
            for (k = 0; k < a.n; ++k) { /* Every moment to let go of this swing: one stretch of about 0.2 s */
                const int cue = rl_let_go(&a, k, 0.0f, dir, NULL);
                on += cue;
                turns += cue && k > was + 2;
                if (cue) was = k;
            }
            holes += turns != 1 || on < 7 || on > 17;
            share += (float)on / (float)a.n;
        }
        if (print) printf("| %s | %s | %d | %.0f%% | %.0f%% | %.0f m, %.0f m | %.0f%% |\n", mg_preset_name((mg_preset_id_t)order[i]), reel ? "Yes" : "No", n, 100.0f * (float)early / (float)n, 100.0f * (float)late / (float)n,
                          gain[0] / (float)n, gain[1] / (float)n, 100.0f * share / (float)n);
        CHECK(n >= 5 && cued == n, "%s, reel %d: %d of %d swings cue at the best moment", mg_preset_name((mg_preset_id_t)order[i]), reel, cued, n);
        CHECK((float)early >= 0.85f * (float)n && (float)late >= 0.65f * (float)n && gain[0] > 0.0f && gain[1] > 0.0f, "%s, reel %d: further than earlier %d, than later %d of %d", mg_preset_name((mg_preset_id_t)order[i]), reel, early, late, n);
        CHECK((float)holes <= 0.2f * (float)n && share < 0.25f * (float)n, "%s, reel %d: %d of %d without one clear moment, %.0f%% of the time counts", mg_preset_name((mg_preset_id_t)order[i]), reel, holes, n, 100.0f * share / fmaxf(1.0f, (float)n));
    }
    for (f = 0; f < 3; ++f) { /* The same moment at any frame rate */
        static swing_t b;
        unsigned seed;
        int n = 0, same = 0;
        float apart = 0.0f;
        for (seed = 1; seed < 40u; ++seed) {
            if (!rl_swing(w, MG_PRESET_FLOW, seed, 1, 240.0f, &a) || !rl_swing(w, MG_PRESET_FLOW, seed, 1, rates[f], &b)) continue;
            ++n;
            apart = fmaxf(apart, fabsf((float)a.best / 240.0f - (float)b.best / rates[f]));
            same += rl_let_go(&b, b.best, 0.0f, NULL, NULL);
        }
        CHECK(n > 8 && same == n && apart < 0.06f, "%.0f fps: %d of %d cue, at most %.3f s from 240 fps", rates[f], same, n, apart);
    }
    { /* Never: automatic hooks, a tap, a cable that ends by itself, on the ground */
        unsigned seed;
        int n = 0, cues = 0, early = 0;
        gt_params_t g;
        gt_params_default(&g);
        for (seed = 1; seed < 40u; ++seed) {
            gt_state_t j;
            mg_state_t s;
            if (!rl_swing(w, MG_PRESET_FLOW, seed, 1, 60.0f, &a)) continue;
            ++n;
            s = a.s[a.best];
            s.hook[0].phase = s.hook[1].phase = MG_HOOK_READY;
            s.hook[0].events = MG_HOOK_RELEASED;
            s.hook[0].release = MG_RELEASE_BUTTON;
            j = a.judge[a.best];
            cues += gt_step(&g, &a.gear, &j, &s, 1, 1.0f / 60.0f);
            j = a.judge[a.best];
            s.hook[0].release = MG_RELEASE_PASSED;
            cues += gt_step(&g, &a.gear, &j, &s, 0, 1.0f / 60.0f);
            s.hook[0].release = MG_RELEASE_BUTTON;
            j = a.judge[a.best];
            j.time = 0.3f;
            cues += gt_step(&g, &a.gear, &j, &s, 0, 1.0f / 60.0f);
            s.on_ground = 1;
            j = a.judge[a.best];
            cues += gt_step(&g, &a.gear, &j, &s, 0, 1.0f / 60.0f);
            s.on_ground = 0;
            j = a.judge[a.best];
            early += gt_step(&g, &a.gear, &j, &s, 0, 1.0f / 60.0f);
        }
        CHECK(cues == 0 && early == n && n > 8, "%d swings: %d cues where there should be none, %d where there should", n, cues, early);
    }
}

/* One hook straight at a machine and the reel held, from `bearing` round its plate (0 = behind it). Whether the plate can be cut */
static int approach(const fl_world_t* w, mg_preset_id_t preset, int i, int guards, float bearing, float dist, int seek, float fps, float* lost) {
    const float dt = 1.0f / fps, speed = 25.0f;
    gc_cart_t c;
    gm_params_t moves;
    gm_state_t extra;
    mg_params_t p;
    mg_state_t s;
    mg_input_t in;
    gs_params_t gp;
    gs_target_t t;
    float a;
    int n, k;
    gc_reset(&tc_specs[i], &c);
    c.speed = 0.0f;
    if (guards) { c.mood = GC_GUARD; c.speed = tc_specs[i].speed; }
    memset(&moves, 0, sizeof moves);
    moves.tow_on = 1;
    moves.seek_on = seek;
    gm_state_init(&extra);
    mg_params_defaults(preset, &p);
    mg_state_init(&s);
    gs_params_default(&gp);
    gp.full_speed = fminf(28.0f, 0.62f * p.top_speed);
    t = tc_target(i, &c, 1);
    a = atan2f(t.out[1], t.out[0]) + bearing;
    s.pos[0] = c.pos[0] + cosf(a) * dist;
    s.pos[1] = c.pos[1] + sinf(a) * dist;
    s.pos[2] = tc_specs[i].height + 3.0f;
    s.vel[0] = -cosf(a) * speed;
    s.vel[1] = -sinf(a) * speed;
    memset(&in, 0, sizeof in);
    in.raycast = fl_ray;
    in.raycast_ctx = (void*)w;
    in.on_ground = -1;
    in.dt_sec = dt;
    in.reel_held = in.hook_held[0] = in.hook_pressed[0] = 1;
    in.wish_forward = 1.0f;
    for (n = 0; n < (int)(3.0f / dt); ++n) {
        gm_vehicle_t v = tc_hold(i, &c);
        gm_traffic_t list = { &v, 1 };
        pd_spot_t spot;
        float body[3], dir[3], over, had, d = 0.0f, out = 0.0f, away = 0.0f, fast = 0.0f, x = c.pos[0] - s.pos[0], y = c.pos[1] - s.pos[1];
        in.cam_yaw_rad = atan2f(-x, y);
        in.cam_pitch_rad = atan2f(tc_specs[i].height - 1.0f - s.pos[2], hypotf(x, y));
        memcpy(in.pos, s.pos, sizeof in.pos);
        memcpy(in.vel, s.vel, sizeof in.vel);
        gm_step(&moves, &p, &in, 0, &list, &extra, &s, &s);
        in.hook_pressed[0] = 0;
        for (k = 0; k < 3; ++k) body[k] = s.pos[k] + (k == 2 ? MG_BODY_HEIGHT : 0.0f);
        had = sqrtf(s.vel[0] * s.vel[0] + s.vel[1] * s.vel[1] + s.vel[2] * s.vel[2]);
        tc_lead_round(i, &c, body, s.vel, dt);
        *lost = fmaxf(*lost, (had - sqrtf(s.vel[0] * s.vel[0] + s.vel[1] * s.vel[1] + s.vel[2] * s.vel[2])) * fminf(1.0f, dt * 60.0f));
        spot = tc_spot(i, &c);
        over = pd_overlap(&spot, body, dir);
        for (k = 0; k < 3 && over > 0.0f; ++k) { s.pos[k] += dir[k] * over; body[k] += dir[k] * over; }
        if (guards) gc_step(&tc_specs[i], &c, body, 1, dt);
        t = tc_target(i, &c, 1);
        for (k = 0; k < 3; ++k) {
            const float r = body[k] - t.weak[k], u = s.vel[k] - t.vel[k];
            d += r * r;
            out += r * t.out[k];
            away += u * t.out[k];
            fast += u * u;
        }
        d = sqrtf(d);
        fast = sqrtf(fast);
        if (d < gp.reach + fminf(gp.reach_speed * fast, 2.0f) + t.weak_radius && out >= 0.5f * d && away <= 0.7f * fast) return 1;
    }
    return 0;
}

/* The hook helps from behind and beside, and does not make a hit from dead ahead free */
static void test_seek_plate(void) {
    static fl_world_t open; /* Without buildings, for every bearing */
    int guards, r, f, seek;
    for (guards = 0; guards < 2; ++guards) for (f = 0; f < 3; ++f) {
        int cut[2][2] = { { 0 } }, n[2] = { 0 }, id, k, m;
        float lost = 0.0f;
        for (seek = 0; seek < 2; ++seek) for (id = 0; id < MG_PRESET_COUNT; ++id) for (m = 0; m < 3; m += 2) for (k = -9; k <= 9; ++k) for (r = 0; r < 2; ++r) {
            const int front = abs(k) >= 8, beside = abs(k) <= 6;
            if (!front && !beside) continue;
            n[front] += seek;
            cut[seek][front] += approach(&open, (mg_preset_id_t)id, m, guards, 0.34907f * (float)k, r ? 40.0f : 28.0f, seek, rates[f], &lost);
        }
        CHECK(cut[1][0] > cut[0][0] * 5 / 4 && cut[1][0] > n[0] / 2, "%.0f fps, %s: from behind and beside the plate comes into reach %d of %d times, %d without", rates[f], guards ? "on guard" : "at rest", cut[1][0], n[0], cut[0][0]);
        CHECK(cut[1][1] < n[1] / 2, "%.0f fps, %s: from dead ahead %d of %d, %d without: no free hit", rates[f], guards ? "on guard" : "at rest", cut[1][1], n[1], cut[0][1]);
        CHECK(lost < 14.0f, "and no hard bump on the way (%.1f m/s)", lost);
    }
}

/* The scripted player that hooks the machines, with and without machine aim */
static void test_seek_pilot(const fl_world_t* w) {
    static const mg_preset_id_t who[2] = { MG_PRESET_FLOW, MG_PRESET_NIMBLE };
    int carts, i, k, seek;
    for (carts = 0; carts < 2; ++carts) {
        int down[2] = { 0, 0 };
        float time[2] = { 0.0f, 0.0f }, lost = 0.0f;
        for (seek = 0; seek < 2; ++seek) for (i = 0; i < 2; ++i) for (k = 0; k < 6; ++k) {
            const dp_result_t r = dp_round(w, carts, who[i], 0, DP_SIMPLE, seek, rates[k % 3], 180.0f, 7u * (unsigned)k + 1u);
            down[seek] += r.down;
            time[seek] += r.time / 12.0f;
            if (seek) lost = fmaxf(lost, r.lost);
        }
        CHECK(down[1] > down[0], "%s: the scripted player gets %d down with machine aim (%.0f s a round), %d without (%.0f s)", carts ? "carts" : "standing", down[1], time[1], down[0], time[0]);
        CHECK(lost < 16.0f, "%s: at most %.1f m/s lost at once", carts ? "carts" : "standing", lost);
        printf("  %s: %d down with machine aim, %.0f s a round; %d without, %.0f s; at most %.1f m/s lost at once\n", carts ? "carts" : "standing", down[1], time[1], down[0], time[0], lost);
    }
}

static void report(const fl_world_t* w, int carts, int seeds, int check, const char* only) {
    static const int order[7] = { MG_PRESET_FLOW, MG_PRESET_PULSE, MG_PRESET_PENDULUM, MG_PRESET_NIMBLE, MG_PRESET_GLIDE, MG_PRESET_HEAVY, MG_PRESET_STORM };
    int i, a, k;
    if (!check) printf("| Preset | Hooks | All %s down in 3 min | Time, middle | Down on average | Speed of the hits | Slashes for one hit |\n", carts ? "six" : "seven");
    for (i = 0; i < 7; ++i) for (a = 0; a < 2; ++a) {
        if (only && strcmp(only, mg_preset_name((mg_preset_id_t)order[i]))) continue;
        float time[32], speed = 0.0f;
        int done = 0, down = 0, slashes = 0, hits = 0;
        for (k = 0; k < seeds; ++k) {
            const dp_result_t r = dp_round(w, carts, (mg_preset_id_t)order[i], a, DP_NEVER, 0, rates[k % 3], 180.0f, 7u * (unsigned)k + 1u);
            int j = k;
            done += r.down == (carts ? TC_COUNT : PD_COUNT);
            if (check) CHECK(r.lost < 12.0f, "%s: a drum took %.1f m/s at once", mg_preset_name((mg_preset_id_t)order[i]), r.lost);
            down += r.down;
            slashes += r.slashes;
            hits += r.hits;
            speed += r.damage_speed / (float)seeds;
            while (j > 0 && time[j - 1] > r.time) { time[j] = time[j - 1]; --j; }
            time[j] = r.time;
        }
        if (check) CHECK((float)down / (float)seeds > (a ? 4.0f : 1.0f), "%s, %s: %d down in %d rounds", mg_preset_name((mg_preset_id_t)order[i]), a ? "automatic" : "by hand", down, seeds);
        else printf("| %s | %s | %d of %d | %.0f s | %.1f | %.0f m/s | %.1f |\n", mg_preset_name((mg_preset_id_t)order[i]), a ? "Automatic" : "By hand", done, seeds, time[seeds / 2], (float)down / (float)seeds, speed, (float)slashes / fmaxf(1.0f, (float)hits));
    }
}

int main(int argc, char** argv) {
    static fl_world_t w;
    w.count = pt_build(w.box);
    if (argc > 1 && !strcmp(argv[1], "--release")) {
        test_release(&w, 1, argc > 2 ? argv[2] : NULL);
        printf("%d passed, %d failed\n", g_pass, g_fail);
        return g_fail != 0;
    }
    if (argc > 1 && !strcmp(argv[1], "--report")) {
        report(&w, 0, 12, 0, argc > 2 ? argv[2] : NULL); /* Of one preset, or all */
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "--report-carts")) {
        report(&w, 1, 12, 0, argc > 2 ? argv[2] : NULL);
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "--carts")) goto carts;
    if (argc > 1 && !strcmp(argv[1], "--aim")) goto aim;
    test_sweep();
    test_same_hit();
    test_damage();
    test_only_the_back();
    test_button();
    test_moving();
    test_places(&w);
    test_no_crash();
    test_run();
    test_release(&w, 0, NULL);
    report(&w, 0, 2, 1, NULL);
    if (argc > 1) goto end; /* --standing */
carts:
    test_cart_paths(&w);
    test_cart_shield();
    test_cart_rates();
    test_cart_beaten();
    test_cart_hits();
    test_cart_touch();
    test_cart_hook(&w);
    test_cart_round();
    report(&w, 1, 2, 1, NULL);
    if (argc > 1) goto end;
aim:
    test_seek_plate();
    test_seek_pilot(&w);
end:
    printf("gear_training: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
