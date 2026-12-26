// SPDX-License-Identifier: MIT
/* test_gear_training.c - Slashes, the training machines and a scripted round. --report prints the rounds of all presets. */
#include "dummy_pilot.h"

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

static void test_moving(void) { /* Not used yet: only the difference of the two speeds counts */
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

static void report(const fl_world_t* w, int seeds, int check, const char* only) {
    static const int order[6] = { MG_PRESET_FLOW, MG_PRESET_PULSE, MG_PRESET_NIMBLE, MG_PRESET_GLIDE, MG_PRESET_HEAVY, MG_PRESET_STORM };
    int i, a, k;
    if (!check) printf("| Preset | Hooks | All seven down in 3 min | Time, middle | Down on average | Speed of the hits | Slashes for one hit |\n");
    for (i = 0; i < 6; ++i) for (a = 0; a < 2; ++a) {
        if (only && strcmp(only, mg_preset_name((mg_preset_id_t)order[i]))) continue;
        float time[32], speed = 0.0f;
        int done = 0, down = 0, slashes = 0, hits = 0;
        for (k = 0; k < seeds; ++k) {
            const dp_result_t r = dp_round(w, (mg_preset_id_t)order[i], a, rates[k % 3], 180.0f, 7u * (unsigned)k + 1u);
            int j = k;
            done += r.down == PD_COUNT;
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
    if (argc > 1 && !strcmp(argv[1], "--report")) {
        report(&w, 12, 0, argc > 2 ? argv[2] : NULL); /* Of one preset, or all */
        return 0;
    }
    test_sweep();
    test_same_hit();
    test_damage();
    test_only_the_back();
    test_button();
    test_moving();
    test_places(&w);
    test_no_crash();
    test_run();
    report(&w, 2, 1, NULL);
    printf("gear_training: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
