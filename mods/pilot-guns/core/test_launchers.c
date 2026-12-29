/*
 * Unit tests for the launchers in pilot_guns: the numbers of their shots and blasts, firing only when aimed or locked, a
 * charge that goes off as a burst, shells, armour, their settings, and the one-target lock. At 30, 60, 120 and 240 fps.
 */
#include "pg_tune.h"
#include "pilot_guns.h"
#include "smart_lock.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_fail = 0, g_checks = 0;
#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { g_fail++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, eps) (fabsf((float)(a) - (float)(b)) <= (eps))
static const float kFps[] = {30.0f, 60.0f, 120.0f, 240.0f};
#define EACH_FPS(f) for (int f = 0; f < 4; ++f)

typedef struct sim { pg_state st; pg_output out; float fps, now; int shots; float at[64]; uint32_t events; } sim;
static void start(sim *s, int gun, float fps) {
    memset(s, 0, sizeof(*s));
    pg_init(&s->st, gun, 9);
    s->fps = fps;
}
static void go(sim *s, pg_input in, float sec) {
    for (int n = (int)lroundf(sec * s->fps); n > 0; --n) {
        in.dt_sec = 1.0f / s->fps;
        pg_step(&s->st, &in, &s->out);
        for (int i = 0; i < s->out.shot_count && s->shots < 64; ++i) s->at[s->shots++] = s->now + s->out.shots[i].time_sec;
        s->now += in.dt_sec;
        s->events |= s->out.events;
        in.fire_pressed = in.reload_pressed = 0;
    }
}

/* The table of the study: speed, blast, armour */
static void test_numbers(void) {
    static const struct { int gun; const char *key; float speed, fall, hit, arm, blast, blast_arm, in, out, force; int clip, spare; } want[] = {
        {PG_EPG, "epg", 2000, 0, 100, 700, 90, 700, 30, 150, 17500, 5, 0},
        {PG_SOFTBALL, "softball", 2500, 750, 10, 0, 90, 330, 50, 150, 7000, 6, 0},
        {PG_SIDEWINDER, "sidewinder", 3300, 0, 50, 115, 15, 150, 1, 16, 1000, 20, 0},
        {PG_COLD_WAR, "coldwar", 3500, 0, 30, 175, 30, 175, 96, 150, 7000, 12, 0},
        {PG_MGL, "mgl", 1200, 750, 20, 330, 35, 70, 50, 100, 700, 6, 30},
        {PG_THUNDERBOLT, "thunderbolt", 500, 0, 70, 1000, 40, 250, 150, 250, 1, 1, 6},
        {PG_ARCHER, "archer", 1200, 0, 100, 2250, 100, 500, 96, 180, 10000, 1, 7}};
    for (int k = 0; k < 7; ++k) {
        const pg_gun *g = pg_gun_get(want[k].gun);
        CHECK(pg_gun_from_key(want[k].key) == want[k].gun && g->gun_class == PG_CLASS_LAUNCHER, "%s", want[k].key);
        CHECK(g->bolt_speed_u == want[k].speed && g->bolt_fall_u == want[k].fall && g->clip_size == want[k].clip && g->spare_ammo == 0, "%s flight", g->name);
        CHECK(pg_damage(g, 30.0f, 0) == want[k].hit && pg_armour_damage(g, 30.0f) == want[k].arm, "%s hits for %.0f, armour %.0f", g->name, pg_damage(g, 30.0f, 0), pg_armour_damage(g, 30.0f));
        CHECK(g->blast_damage == want[k].blast && g->blast_damage_armour == want[k].blast_arm && g->blast_inner_u == want[k].in && g->blast_outer_u == want[k].out && g->blast_force == want[k].force, "%s blast", g->name);
        /* The number of spare rounds, once they are limited */
        float v[PGT_COUNT];
        pg_gun own;
        pgt_defaults(want[k].gun, v);
        CHECK(pgt_set(want[k].gun, v, PGT_LIMITED_SPARE, 1.0f) == (want[k].spare > 0), "%s spare rounds can be limited", g->name);
        pgt_apply(want[k].gun, v, NULL, &own);
        CHECK(own.spare_ammo == want[k].spare, "%s carries %d", g->name, own.spare_ammo);
        pg_shot shot = {.zoom = 1.0f, .seed = 5};
        pg_bolt b[PG_MAX_BOLTS];
        CHECK(pg_shot_bolts(g, &shot, b) == 1 && b[0].right == 0.0f && b[0].life_sec == (want[k].gun == PG_THUNDERBOLT ? 8.0f : 0.0f), "%s: one straight shot", g->name);
    }
    /* Every gun has a damage against armour, except the Softball, whose hit does nothing to it */
    for (int i = 0; i < PG_GUN_COUNT; ++i) CHECK((pg_gun_get(i)->armour_near > 0.0f) != (i == PG_SOFTBALL) && pg_gun_get(i)->armour_near >= pg_gun_get(i)->armour_far, "%s armour", pg_gun_get(i)->name);
    const pg_gun *cr = pg_gun_get(PG_CHARGE_RIFLE), *car = pg_gun_get(PG_CAR);
    CHECK(pg_armour_damage(cr, 10.0f) == 1025.0f && pg_armour_damage(cr, 200.0f) == 725.0f && pg_armour_damage(car, 1250.0f * 0.0254f) == 52.0f, "falloff: %.1f", pg_armour_damage(car, 1250.0f * 0.0254f));
    for (int i = 0; i < PG_EPG; ++i) CHECK(pg_gun_get(i)->blast_outer_u == 0.0f && !pg_gun_get(i)->needs_aim && !pg_gun_get(i)->needs_lock, "%s has no blast", pg_gun_get(i)->name);
}

static void test_aim_and_lock(void) {
    const pg_input hip = {.fire_held = 1, .fire_pressed = 1, .locked = 1}, aim = {.fire_held = 1, .aim_held = 1}, both = {.fire_held = 1, .aim_held = 1, .locked = 1};
    EACH_FPS(f) for (int k = 0; k < 2; ++k) {
        const int gun = k ? PG_ARCHER : PG_THUNDERBOLT;
        sim s;
        start(&s, gun, kFps[f]);
        go(&s, hip, 1.0f);
        CHECK(s.shots == 0, "%s fired from the hip", pg_gun_get(gun)->name);
        start(&s, gun, kFps[f]);
        go(&s, both, 0.34f);
        CHECK(s.shots == 0, "%s fired before it was aimed", pg_gun_get(gun)->name);
        go(&s, both, 1.0f);
        CHECK(s.shots == 1 && NEAR(s.at[0], 0.35f, 2e-3f), "%s fires at full aim: %d shots, %.4f s", pg_gun_get(gun)->name, s.shots, s.at[0]);
        go(&s, both, 0.2f);
        CHECK(s.st.ammo == 0 && s.st.reload_left_sec > 0.0f, "and loads the next one by itself");
        go(&s, both, 3.4f);
        CHECK(s.shots == 2, "%d shots after a reload", s.shots);
        start(&s, gun, kFps[f]);
        go(&s, aim, 2.0f);
        CHECK(s.shots == (k ? 0 : 1), "%s without a lock: %d", pg_gun_get(gun)->name, s.shots);
    }
}

static void test_cold_war(void) {
    const pg_input hold = {.fire_held = 1}, idle = {0};
    EACH_FPS(f) {
        sim s;
        start(&s, PG_COLD_WAR, kFps[f]);
        go(&s, hold, 1.9f);
        /* 0.5 s of charge, four at 12 per second, 0.5 s, the next charge */
        static const float want[] = {0.5f, 0.5833f, 0.6667f, 0.75f, 1.75f, 1.8333f};
        CHECK(s.shots >= 6, "%d shots", s.shots);
        for (int i = 0; i < 6; ++i) CHECK(NEAR(s.at[i], want[i], 3e-3f), "%.0f fps shot %d at %.4f, want %.4f", kFps[f], i, s.at[i], want[i]);
        go(&s, hold, 2.0f);
        CHECK(s.shots == 12 && s.st.ammo == 0 && s.st.reload_left_sec > 0.0f, "three bursts to a magazine: %d", s.shots);
        /* Let go early: nothing. Let go in the burst: it finishes */
        start(&s, PG_COLD_WAR, kFps[f]);
        go(&s, hold, 0.4f);
        go(&s, idle, 1.0f);
        CHECK(s.shots == 0 && s.out.charge_frac == 0.0f, "%d shots after letting go", s.shots);
        go(&s, hold, 0.6f);
        go(&s, idle, 0.5f);
        CHECK(s.shots == 4, "the burst finishes: %d", s.shots);
    }
    CHECK(NEAR(pg_sustained_rate(pg_gun_get(PG_COLD_WAR)), 4.0f / 1.25f, 1e-3f), "rate %.3f", pg_sustained_rate(pg_gun_get(PG_COLD_WAR)));
}

static void test_mgl_and_softball(void) {
    const pg_input press = {.fire_held = 1, .fire_pressed = 1}, idle = {0};
    EACH_FPS(f) {
        sim s;
        start(&s, PG_MGL, kFps[f]);
        for (int k = 0; k < 40; ++k) go(&s, press, 0.05f);
        CHECK(s.shots >= 6 && NEAR(s.at[1] - s.at[0], 1.0f / 6.0f, 2e-3f) && s.at[2] - s.at[1] >= 0.699f && s.at[2] - s.at[1] < 0.8f, "two at a time: %.3f, %.3f", s.at[1] - s.at[0], s.at[2] - s.at[1]);
        start(&s, PG_SOFTBALL, kFps[f]);
        s.st.ammo = 0;
        go(&s, idle, 0.95f + 5 * 0.82f + 0.57f + 0.05f);
        CHECK(s.st.ammo == 6 && s.st.reload_left_sec == 0.0f, "shell by shell: %d in", s.st.ammo);
        go(&s, press, 0.02f);
        CHECK(s.shots == 1, "fires");
    }
}

static void test_settings(void) {
    float v[PGT_COUNT];
    pg_gun g;
    pgt_defaults(PG_SOFTBALL, v);
    CHECK(pgt_set(PG_SOFTBALL, v, PGT_BLAST_RADIUS, 7.62f) && pgt_set(PG_SOFTBALL, v, PGT_BLAST_DAMAGE, 180.0f) && pgt_set(PG_SOFTBALL, v, PGT_GRAVITY, 0.5f), "set");
    pgt_apply(PG_SOFTBALL, v, NULL, &g);
    CHECK(NEAR(g.blast_outer_u, 300.0f, 0.1f) && NEAR(g.blast_inner_u, 100.0f, 0.1f) && g.blast_damage_armour == 660.0f && g.bolt_fall_u == 375.0f, "radius, damage and gravity: %.1f %.1f %.0f", g.blast_outer_u, g.blast_inner_u, g.blast_damage_armour);
    pgt_set(PG_SOFTBALL, v, PGT_STICKY, 0.0f);
    pgt_set(PG_SOFTBALL, v, PGT_FUSE, 2.0f);
    pgt_apply(PG_SOFTBALL, v, NULL, &g);
    CHECK(!g.sticks && g.fuse_sec == 2.0f, "not sticky: it bounces, with a fuse");
    pgt_defaults(PG_MGL, v);
    pgt_set(PG_MGL, v, PGT_STICKY, 1.0f);
    pgt_apply(PG_MGL, v, NULL, &g);
    CHECK(g.sticks && NEAR(g.stick_fuse_sec, 1.2f, 1e-6f) && g.fuse_sec == 0.0f, "a sticky MGL");
    const pgt_all all = {1.0f, 1.0f, 1.0f, 2.0f, 0.0f};
    pgt_defaults(PG_EPG, v);
    pgt_apply(PG_EPG, v, &all, &g);
    CHECK(g.blast_damage == 180.0f && g.blast_damage_armour == 1400.0f && g.blast_force == 0.0f && g.damage_near == 100.0f, "all explosions");
    CHECK(!pgt_has(PG_R201, PGT_BLAST_RADIUS) && !pgt_has(PG_EPG, PGT_FUSE) && pgt_has(PG_ARCHER, PGT_HOMING) && !pgt_has(PG_EPG, PGT_BOLT_DROP) && pgt_has(PG_KRABER, PGT_BOLT_DROP), "who has what");
}

/* 1.05 s up close, 1.55 s at full range, one target only */
static void test_launcher_lock(void) {
    const pg_gun *g = pg_gun_get(PG_ARCHER);
    sl_cfg c;
    sl_cfg_launcher(&c, 1.0f, g->lock_range_u, g->lock_angle_deg, g->lock_sec[0], g->lock_sec[1]);
    const float far_u[] = {40.0f, 3250.0f, 6400.0f}, want[] = {1.05f, 1.30f, 1.55f};
    EACH_FPS(f) for (int k = 0; k < 3; ++k) {
        sl_state st;
        memset(&st, 0, sizeof(st));
        sl_target t[2] = {{.id = 3, .visible = 1, .max_health = 10000, .lock_point = {0, far_u[k], 0}, .box_center = {0, far_u[k], 0}, .box_half = {10, 10, 10}},
                          {.id = 4, .visible = 1, .max_health = 100, .lock_point = {30, far_u[k], 0}, .box_center = {30, far_u[k], 0}, .box_half = {10, 10, 10}}};
        sl_input in = {.dt_sec = 1.0f / kFps[f], .searching = 1, .view = {.forward = {0, 1, 0}, .right = {1, 0, 0}, .up = {0, 0, 1}}};
        float at = -1.0f;
        for (int n = 1; n < 1000 && at < 0.0f; ++n) {
            sl_step(&c, &st, &in, t, 2);
            if (sl_shots(&c, &st) > 0) at = (float)n / kFps[f];
        }
        CHECK(NEAR(at, want[k], 1.0f / kFps[f] + 0.02f), "%.0f units: locked after %.3f s, want %.2f", far_u[k], at, want[k]);
        CHECK(sl_shots(&c, &st) == 1 && sl_begin_burst(&c, &st) == 1 && sl_burst_target(&st, 0) == 3, "one rocket for the nearest to the crosshair");
        /* Out of sight it holds for half a second */
        t[0].visible = 0;
        for (int n = 0; n < (int)(0.4f * kFps[f]); ++n) sl_step(&c, &st, &in, t, 1);
        CHECK(sl_shots(&c, &st) == 1, "still locked");
        for (int n = 0; n < (int)(2.0f * kFps[f]); ++n) sl_step(&c, &st, &in, t, 1);
        CHECK(sl_shots(&c, &st) == 0, "lost");
    }
}

/* Unlimited ammo: every gun at 30 and 240 fps, switched on and off at the worst moments */
static void test_unlimited(void) {
    for (int gun = 0; gun < PG_GUN_COUNT; ++gun) {
        for (int f = 0; f < 4; f += 3) {
            pg_gun limited = *pg_gun_get(gun);
            if (limited.spare_ammo == 0) limited.spare_ammo = 7;
            const pg_gun *g = &limited;
            const int full = g->no_magazine ? 1 : g->clip_size;
            sim s;
            start(&s, gun, kFps[f]);
            s.st.data = g;
            pg_refill(&s.st);
            pg_input in = {.unlimited = 1, .aim_held = 1, .locked = 1};
            go(&s, in, 1.0f);
            /* The trigger again and again, for longer than any magazine and all spare rounds last */
            int shots = 0, bad = 0;
            float last = -1.0f, least = 1e9f;
            const float sec = 40.0f;
            for (int n = 0; n < (int)(sec * kFps[f]); ++n) {
                in.dt_sec = 1.0f / kFps[f];
                in.fire_held = g->charge_sec > 0.0f ? s.out.charge_frac < 1.0f || g->charge_fires_itself : 1;
                in.fire_pressed = g->fire_mode != PG_FIRE_AUTO || n == 0; /* a new press starts a new string */
                pg_step(&s.st, &in, &s.out);
                bad += s.st.ammo != full || s.st.spare != g->spare_ammo || s.out.reload_frac >= 0.0f || s.out.heat_frac > 0.0f ||
                       (s.out.events & (PG_EV_RELOAD_START | PG_EV_EMPTY | PG_EV_OVERHEAT));
                for (int i = 0; i < s.out.shot_count; ++i) {
                    const float at = (float)n / kFps[f] + s.out.shots[i].time_sec;
                    if (last >= 0.0f) least = fminf(least, at - last);
                    last = at;
                    ++shots;
                }
            }
            CHECK(bad == 0, "%s: %d frames with a reload, heat or missing rounds", g->name, bad);
            const float rate = pg_sustained_rate(g);
            CHECK((float)shots > 0.85f * rate * sec && (float)shots < 1.03f * rate * sec + 6.0f, "%s keeps its own rate: %d shots, %.0f expected", g->name, shots, rate * sec);
            CHECK(least > 0.98f / fmaxf(g->fire_rate_per_sec, g->fire_rate_max_per_sec) - 1e-3f, "%s: never faster than the gun, %.3f s apart", g->name, least);
            /* Off again: a full magazine, and the limits are back */
            CHECK(s.st.ammo == full && s.st.spare == g->spare_ammo, "%s is full when it ends", g->name);
            in = (pg_input){.aim_held = 1, .locked = 1};
            go(&s, in, 2.0f);
            for (int n = 0; n < 200 && !(s.events & PG_EV_EMPTY); ++n) {
                in.fire_held = in.fire_pressed = 1;
                go(&s, in, 4.0f);
                in.fire_held = in.fire_pressed = 0;
                go(&s, in, 0.1f);
            }
            CHECK(s.events & PG_EV_EMPTY, "%s runs dry again", g->name);
            /* On in the middle of a reload: it is over at once, and the gun fires */
            start(&s, gun, kFps[f]);
            if (g->no_magazine) continue;
            s.st.ammo = g->refill_per_sec > 0.0f ? 0 : g->clip_size / 2;
            go(&s, (pg_input){.reload_pressed = 1}, 0.3f);
            CHECK(s.out.reload_frac >= 0.0f, "%s reloads", g->name);
            s.events = 0;
            in = (pg_input){.unlimited = 1, .aim_held = 1, .locked = 1};
            go(&s, in, 1.0f / kFps[f]);
            CHECK(s.out.reload_frac < 0.0f && s.st.ammo == full && (s.events & PG_EV_RELOAD_DONE), "%s: the reload ends", g->name);
            go(&s, in, 0.6f);
            in.fire_held = in.fire_pressed = 1;
            go(&s, in, g->charge_sec + 0.1f);
            in.fire_held = 0;
            go(&s, in, 0.1f);
            CHECK(s.shots > 0, "%s fires after it", g->name);
            /* Off in the middle of a string or a burst: the count starts from full */
            in = (pg_input){.fire_held = 1, .aim_held = 1, .locked = 1};
            go(&s, in, 1.0f / kFps[f]);
            CHECK(s.st.ammo >= 0 && s.st.ammo <= full, "%s: %d rounds", g->name, s.st.ammo);
        }
    }
}

int main(void) {
    test_unlimited();
    test_numbers();
    test_aim_and_lock();
    test_cold_war();
    test_mgl_and_softball();
    test_settings();
    test_launcher_lock();
    printf("launchers: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
