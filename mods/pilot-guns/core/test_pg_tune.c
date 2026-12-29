/* Unit tests for pg_tune and the parts of pilot_guns that a host's own numbers use. Exits non-zero when a check fails. */
#include "pg_tune.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_fail = 0, g_checks = 0;
#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { g_fail++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, eps) (fabsf((float)(a) - (float)(b)) <= (eps))

static const float kFps[2] = {30.0f, 240.0f};

typedef struct tally { int shots, bad, reloads; float first, last, far_up; } tally;

/* Holds or taps the trigger with every movement in turn; counts shots and anything that is not a sane number */
static tally play(pg_state *st, float fps, float sec, int aim) {
    tally t = {.first = -1.0f};
    float up = 0.0f, charge = 0.0f;
    const int frames = (int)lroundf(sec * fps);
    for (int i = 0; i < frames; ++i) {
        pg_output out;
        const float now = (float)i / fps;
        const int phase = (int)(now / 0.8f) % 5;
        pg_input in = {.dt_sec = 1.0f / fps, .fire_held = 1, .fire_pressed = i % 2 == 0, .aim_held = aim || pg_data(st)->needs_aim, .locked = 1, .crouched = phase == 1,
                       .airborne = phase == 2, .wallrunning = phase == 3, .sprinting = phase == 4 && !aim, .speed_mps = phase ? 5.0f : 0.0f};
        if (pg_data(st)->charge_sec > 0.0f) in.fire_held = charge < 1.0f; /* let go when full */
        const int before = st->ammo;
        pg_step(st, &in, &out);
        charge = out.charge_frac;
        up += out.cam_delta_deg[0];
        t.far_up = fmaxf(t.far_up, fabsf(up));
        const float seen[] = {out.cam_delta_deg[0], out.cam_delta_deg[1], out.cam_roll_deg, out.gun_deg[0], out.gun_deg[1], out.spread_deg, out.zoom_frac, out.move_scale, out.reload_frac,
                              out.charge_frac, out.speedup_frac, out.bolt_frac, out.heat_frac};
        for (size_t k = 0; k < sizeof(seen) / sizeof(seen[0]); ++k) t.bad += !isfinite(seen[k]) || fabsf(seen[k]) > 1000.0f;
        t.bad += out.shot_count > before + (out.events & (PG_EV_RELOAD_DONE | PG_EV_ROUND_IN) || pg_data(st)->refill_per_sec > 0.0f ? 1000 : 0) || st->ammo < 0 || st->ammo > pg_data(st)->clip_size || st->spare < 0;
        t.bad += out.zoom_frac < 0.0f || out.zoom_frac > 1.0f || out.reload_frac > 1.0f || out.spread_deg < 0.0f;
        t.reloads += (out.events & PG_EV_RELOAD_DONE) != 0;
        for (int s = 0; s < out.shot_count; ++s) {
            const float at = now + out.shots[s].time_sec;
            t.bad += !isfinite(out.shots[s].offset_deg[0]) || !isfinite(out.shots[s].offset_deg[1]);
            if (t.first < 0.0f) t.first = at;
            t.last = at;
        }
        t.shots += out.shot_count;
    }
    return t;
}

static void test_defaults(void) {
    for (int g = 0; g < PG_GUN_COUNT; ++g) {
        float v[PGT_COUNT];
        pgt_defaults(g, v);
        const pgt_all all = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
        pg_gun out;
        pgt_apply(g, v, &all, &out);
        CHECK(memcmp(&out, pg_gun_get(g), sizeof(out)) == 0, "%s changed by its defaults", pg_gun_get(g)->name);
        int shown = 0;
        for (int i = 0; i < PGT_COUNT; ++i) {
            const pgt_setting *s = pgt_info(i);
            CHECK(s && s->key && s->label && s->format && s->help && s->hi > s->lo && s->group >= 0 && s->group < PGT_GROUP_COUNT, "setting %d", i);
            for (int k = 0; k < i; ++k) CHECK(strcmp(s->key, pgt_info(k)->key) != 0, "key %s twice", s->key);
            if (!pgt_has(g, i)) continue;
            shown++;
            CHECK(v[i] >= s->lo && v[i] <= s->hi, "%s %s: %f is out of %f..%f", pg_gun_get(g)->name, s->key, v[i], s->lo, s->hi);
            /* What a slider writes back after a small move and a return: the default again, bit for bit */
            CHECK(pgt_set(g, v, i, s->hi) && v[i] == s->hi && pgt_set(g, v, i, pgt_default(g, i) * (1.0f + 1e-5f)) && v[i] == pgt_default(g, i), "%s %s returns", pg_gun_get(g)->name, s->key);
        }
        CHECK(shown >= (pg_gun_get(g)->cone_scale > 0.0f || pg_gun_get(g)->no_magazine ? 20 : 28), "%s has %d settings", pg_gun_get(g)->name, shown);
    }
    CHECK(pgt_info(-1) == NULL && pgt_info(PGT_COUNT) == NULL, "bad ids");
}

static void test_bad_values(void) {
    float v[PGT_COUNT];
    pgt_defaults(PG_R201, v);
    CHECK(!pgt_set(PG_R201, v, PGT_CLIP, NAN) && !pgt_set(PG_R201, v, PGT_CLIP, INFINITY) && !pgt_set(PG_R201, v, PGT_COUNT, 1.0f) && !pgt_set(PG_R201, v, PGT_BURST_COUNT, 3.0f), "refused");
    CHECK(pgt_set(PG_R201, v, PGT_CLIP, 1e9f) && v[PGT_CLIP] == 200.0f && pgt_set(PG_R201, v, PGT_CLIP, -5.0f) && v[PGT_CLIP] == 1.0f, "clamped to %f", v[PGT_CLIP]);
    CHECK(pgt_set(PG_R201, v, PGT_CLIP, 17.6f) && v[PGT_CLIP] == 18.0f, "whole rounds: %f", v[PGT_CLIP]);
    /* Garbage straight into the array is caught by pgt_apply */
    for (int i = 0; i < PGT_COUNT; ++i) v[i] = i % 3 == 0 ? NAN : (i % 3 == 1 ? 1e30f : -1e30f);
    const pgt_all all = {NAN, 1e9f, -4.0f, NAN, INFINITY};
    pg_gun g;
    pgt_apply(PG_R201, v, &all, &g);
    pg_state st;
    pg_init(&st, PG_R201, 1);
    st.data = &g;
    const tally t = play(&st, 60.0f, 6.0f, 1);
    CHECK(t.bad == 0 && t.shots > 0, "garbage: %d bad, %d shots", t.bad, t.shots);
}

/* Each setting alone at both ends, and all of them together, at 30 and 240 fps */
static void test_ends(void) {
    for (int g = 0; g < PG_GUN_COUNT; ++g)
        for (int i = -1; i < PGT_COUNT; ++i)
            for (int end = 0; end < 2; ++end) {
                if (i >= 0 && !pgt_has(g, i)) continue;
                float v[PGT_COUNT];
                pgt_defaults(g, v);
                for (int k = 0; k < PGT_COUNT; ++k)
                    if (i < 0 || i == k) pgt_set(g, v, k, end ? pgt_info(k)->hi : pgt_info(k)->lo);
                const pgt_all all = {i < 0 ? 3.0f * end : 1.0f, i < 0 ? 3.0f * end : 1.0f, i < 0 ? 3.0f * end : 1.0f, i < 0 ? 3.0f * end : 1.0f, i < 0 ? 3.0f * end : 1.0f};
                pg_gun gun;
                pgt_apply(g, v, &all, &gun);
                for (int f = 0; f < 2; ++f) {
                    pg_state st;
                    pg_init(&st, g, 5);
                    st.data = &gun;
                    const tally t = play(&st, kFps[f], i < 0 ? 12.0f : (gun.charge_sec > 2.0f ? 8.0f : 4.0f), f ^ end);
                    CHECK(t.bad == 0 && t.shots > 0, "%s %s %s at %.0f fps: %d bad, %d shots", gun.name, i < 0 ? "everything" : pgt_info(i)->key, end ? "high" : "low", kFps[f], t.bad, t.shots);
                    /* The recoil comes to rest at every setting */
                    pg_output out;
                    const pg_input idle = {.dt_sec = 1.0f / kFps[f]};
                    for (int n = 0; n < (int)(12.0f * kFps[f]); ++n) pg_step(&st, &idle, &out);
                    CHECK(st.kick_deg[0] == 0.0f && st.kick_vel[1] == 0.0f && (out.cam_delta_deg[0] == 0.0f || gun.drift_hip_pitch_speed > 0.0f), "%s %s %s: recoil never rests (%f)", gun.name, i < 0 ? "everything" : pgt_info(i)->key, end ? "high" : "low", st.kick_deg[0]);
                }
                for (float d = 0.0f; d < 300.0f; d += 7.3f) {
                    const float b = pg_damage(&gun, d, 0), h = pg_damage(&gun, d, 1);
                    CHECK(isfinite(b) && b >= 0.0f && h >= b, "%s damage at %.0f m: %f %f", gun.name, d, b, h);
                }
            }
}

static void test_meaning(void) {
    float v[PGT_COUNT];
    pg_gun g;
    pgt_defaults(PG_R201, v);
    pgt_set(PG_R201, v, PGT_NEAR_M, 80.0f); /* past the far distance */
    pgt_set(PG_R201, v, PGT_DAMAGE_NEAR, 90.0f);
    pgt_set(PG_R201, v, PGT_ZOOM, 3.0f);
    pgt_set(PG_R201, v, PGT_FIRE_RATE, 600.0f);
    pgt_set(PG_R201, v, PGT_RELOAD, 2.0f * pg_gun_get(PG_R201)->reload_sec);
    pgt_apply(PG_R201, v, NULL, &g);
    CHECK(g.near_u <= g.far_u && g.far_u < g.very_far_u && pg_damage(&g, 79.0f, 0) == 90.0f, "distances stay in order: %f %f %f", g.near_u, g.far_u, g.very_far_u);
    CHECK(NEAR(pg_zoom_magnification(&g), 3.0f, 1e-3f) && g.fire_rate_per_sec == 10.0f, "zoom %f, rate %f", pg_zoom_magnification(&g), g.fire_rate_per_sec);
    CHECK(NEAR(g.reload_late_sec[0], 2.0f * pg_gun_get(PG_R201)->reload_late_sec[0], 1e-4f), "checkpoints move along");
    pg_state st;
    pg_init(&st, PG_R201, 3);
    st.data = &g;
    const tally t = play(&st, 240.0f, 0.75f, 1);
    CHECK(t.shots == 8 && NEAR((t.last - t.first) / 7.0f, 0.1f, 1e-3f), "%d shots, %.4f s apart", t.shots, (t.last - t.first) / 7.0f);

    /* The settle speed changes how long a kick lasts, not how big it is */
    float peak[2], half[2];
    for (int k = 0; k < 2; ++k) {
        pgt_defaults(PG_WINGMAN, v);
        if (k) pgt_set(PG_WINGMAN, v, PGT_RECOIL_SETTLE, 2.0f);
        pgt_apply(PG_WINGMAN, v, NULL, &g);
        pg_init(&st, PG_WINGMAN, 3);
        st.data = &g;
        pg_output out;
        pg_input in = {.dt_sec = 1.0f / 1000.0f, .fire_held = 1, .fire_pressed = 1};
        peak[k] = 0.0f;
        half[k] = -1.0f;
        for (int i = 0; i < 2000; ++i) {
            pg_step(&st, &in, &out);
            in.fire_held = in.fire_pressed = 0;
            peak[k] = fmaxf(peak[k], st.kick_deg[0]);
            if (half[k] < 0.0f && i > 5 && st.kick_deg[0] < 0.5f * peak[k]) half[k] = (float)i / 1000.0f;
        }
    }
    CHECK(NEAR(peak[0], peak[1], 0.03f * peak[0]) && NEAR(half[1], 0.5f * half[0], 0.004f), "settle: peak %.3f %.3f, half gone after %.3f %.3f s", peak[0], peak[1], half[0], half[1]);

    /* No recoil and no spread at all: every shot goes where the gun points */
    pgt_defaults(PG_CAR, v);
    const pgt_all none = {1.0f, 0.0f, 0.0f, 1.0f, 1.0f};
    pgt_apply(PG_CAR, v, &none, &g);
    pg_init(&st, PG_CAR, 3);
    st.data = &g;
    CHECK(play(&st, 60.0f, 3.0f, 1).far_up == 0.0f && st.spread_base_deg == 0.0f, "recoil 0, spread 0");
}

static void test_spare(void) {
    float v[PGT_COUNT];
    pg_gun g;
    pg_state st;
    pgt_defaults(PG_SMART_PISTOL, v);
    pg_init(&st, PG_SMART_PISTOL, 3);
    CHECK(play(&st, 60.0f, 20.0f, 0).shots > 60, "endless by default");

    pgt_set(PG_SMART_PISTOL, v, PGT_LIMITED_SPARE, 1.0f);
    pgt_apply(PG_SMART_PISTOL, v, NULL, &g);
    pg_init(&st, PG_SMART_PISTOL, 3);
    st.data = &g;
    tally t = play(&st, 60.0f, 20.0f, 0);
    CHECK(t.shots == 36 && t.reloads == 2 && st.ammo == 0 && st.spare == 0 && st.reload_left_sec == 0.0f, "12 + 24 rounds: %d shots, %d reloads", t.shots, t.reloads);
    pg_output out;
    const pg_input press = {.dt_sec = 1.0f / 60.0f, .reload_pressed = 1};
    pg_step(&st, &press, &out);
    CHECK(st.reload_left_sec == 0.0f && !pg_can_reload(&st), "nothing to reload with");
    pg_refill(&st);
    CHECK(st.ammo == 12 && st.spare == 24, "refilled");
    st.ammo = 5; /* a reload takes only what is missing */
    pg_step(&st, &press, &out);
    const pg_input idle = {.dt_sec = 1.0f / 60.0f};
    for (int i = 0; i < 180; ++i) pg_step(&st, &idle, &out);
    CHECK(st.ammo == 12 && st.spare == 17, "%d + %d", st.ammo, st.spare);
    st.data = NULL; /* and back to endless, at any time */
    CHECK(play(&st, 60.0f, 10.0f, 0).shots > 30, "endless again");
}

/* Other numbers in the middle of everything: a few settings jump about every 0.05 s while the gun is used */
static void test_live_changes(void) {
    for (int g = 0; g < PG_GUN_COUNT; ++g)
        for (int f = 0; f < 2; ++f) {
            float v[PGT_COUNT];
            pg_gun gun;
            pg_state st;
            uint32_t r = 77u + (uint32_t)g;
            pgt_defaults(g, v);
            pgt_apply(g, v, NULL, &gun);
            pg_init(&st, g, 5);
            st.data = &gun;
            int bad = 0, shots = 0;
            for (int n = 0; n < 400; ++n) {
                for (int k = 0; k < 3; ++k) {
                    r = r * 1664525u + 1013904223u;
                    const int id = (int)((r >> 8) % PGT_COUNT);
                    const pgt_setting *s = pgt_info(id);
                    pgt_set(g, v, id, s->lo + (s->hi - s->lo) * (float)(r >> 24) / 255.0f);
                }
                pgt_apply(g, v, NULL, &gun);
                const tally t = play(&st, kFps[f], 0.07f, n & 1);
                bad += t.bad;
                shots += t.shots;
            }
            const int slow = pg_sustained_rate(pg_gun_get(g)) < 2.0f || pg_gun_get(g)->gun_class == PG_CLASS_LAUNCHER;
            CHECK(bad == 0 && shots > (slow ? 5 : 20), "%s at %.0f fps: %d bad, %d shots", gun.name, kFps[f], bad, shots);
            /* Not stuck: with its own numbers back, the gun fires within a second and a half after the reload */
            st.data = NULL;
            CHECK(play(&st, kFps[f], 8.0f, 0).shots > (slow ? 1 : 5), "%s is stuck", gun.name);
        }
    /* A magazine that shrinks and grows */
    float v[PGT_COUNT];
    pg_gun gun;
    pg_state st;
    pg_output out;
    const pg_input idle = {.dt_sec = 0.01f};
    pgt_defaults(PG_HEMLOK, v);
    pgt_set(PG_HEMLOK, v, PGT_CLIP, 1.0f);
    pgt_apply(PG_HEMLOK, v, NULL, &gun);
    pg_init(&st, PG_HEMLOK, 5);
    st.data = &gun;
    pg_step(&st, &idle, &out);
    CHECK(st.ammo == 1 && gun.ammo_min_to_fire == 1 && play(&st, 60.0f, 8.0f, 0).shots >= 2, "a magazine of one round works");
    pg_init(&st, PG_HEMLOK, 5);
    pgt_set(PG_HEMLOK, v, PGT_CLIP, 60.0f);
    pgt_apply(PG_HEMLOK, v, NULL, &gun);
    st.data = &gun;
    pg_step(&st, &idle, &out);
    CHECK(st.ammo == 60, "a full magazine stays full: %d", st.ammo);
}

int main(void) {
    test_defaults();
    test_bad_values();
    test_ends();
    test_meaning();
    test_spare();
    test_live_changes();
    printf("pg_tune: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
