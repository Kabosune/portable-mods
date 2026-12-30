/*
 * Unit tests for what the machine guns, shotguns, snipers and bolt guns add to pilot_guns: speed-up, charge, bolt action,
 * fixed patterns, cone blast, shell-by-shell reload, self-refilling magazine and overheat. At 30, 60, 120 and 240 fps.
 */
#include "pilot_guns.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_fail = 0, g_checks = 0;
#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { g_fail++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, eps) (fabsf((float)(a) - (float)(b)) <= (eps))

static const float kFps[] = {30.0f, 60.0f, 120.0f, 240.0f};
#define FPS_COUNT 4
#define EACH_FPS(f) for (int f = 0; f < FPS_COUNT; ++f)

typedef struct sim { pg_state st; pg_output out; float fps, now; int shots; float at[128]; uint32_t events; float event_at[8]; } sim;

static void start(sim *s, int gun, float fps) {
    memset(s, 0, sizeof(*s));
    pg_init(&s->st, gun, 9);
    s->fps = fps;
}
/* Runs `sec`, all with the same input; presses only count in the first frame */
static void go(sim *s, pg_input in, float sec) {
    for (int n = (int)lroundf(sec * s->fps); n > 0; --n) {
        in.dt_sec = 1.0f / s->fps;
        pg_step(&s->st, &in, &s->out);
        for (int i = 0; i < s->out.shot_count && s->shots < 128; ++i) s->at[s->shots++] = s->now + s->out.shots[i].time_sec;
        s->now += in.dt_sec;
        for (int e = 0; e < 8; ++e) if ((s->out.events >> e) & 1u && !((s->events >> e) & 1u)) s->event_at[e] = s->now;
        s->events |= s->out.events;
        in.fire_pressed = in.reload_pressed = 0;
    }
}
static const pg_input kIdle = {0}, kHold = {.fire_held = 1}, kPress = {.fire_held = 1, .fire_pressed = 1}, kReload = {.reload_pressed = 1};

static void test_speedup(void) {
    float ref[128];
    int ref_shots = 0;
    EACH_FPS(f) {
        sim s;
        start(&s, PG_DEVOTION, kFps[f]);
        go(&s, kHold, 3.0f);
        /* The rate climbs in a straight line: 5 at once, 10 at 0.875 s, 15 from 1.75 s on */
        CHECK(NEAR(s.at[1] - s.at[0], 0.2f, 1e-3f), "first gap %.4f", s.at[1] - s.at[0]);
        for (int i = 1; i < s.shots; ++i) {
            const float rate = 5.0f + 10.0f * fminf(s.at[i - 1] / 1.75f, 1.0f);
            CHECK(NEAR(s.at[i] - s.at[i - 1], 1.0f / rate, 1e-3f), "gap %d at %.0f fps: %.4f, want %.4f", i, kFps[f], s.at[i] - s.at[i - 1], 1.0f / rate);
        }
        CHECK(s.out.speedup_frac == 1.0f && NEAR(s.at[s.shots - 1] - s.at[s.shots - 2], 1.0f / 15.0f, 1e-3f), "top rate");
        if (f == 0) { ref_shots = s.shots; memcpy(ref, s.at, sizeof(ref)); }
        CHECK(s.shots == ref_shots, "%d shots at %.0f fps, %d at 30", s.shots, kFps[f], ref_shots);
        for (int i = 0; i < s.shots; ++i) CHECK(NEAR(s.at[i], ref[i], 2e-3f), "shot %d at %.0f fps: %.4f, %.4f", i, kFps[f], s.at[i], ref[i]);
        /* Any pause starts it over */
        go(&s, kIdle, 0.2f);
        const int from = s.shots;
        go(&s, kHold, 0.7f);
        CHECK(NEAR(s.at[from + 1] - s.at[from], 0.2f, 1e-3f), "after a pause %.4f", s.at[from + 1] - s.at[from]);
    }
}

static void test_charge(void) {
    EACH_FPS(f) {
        sim s;
        start(&s, PG_CHARGE_RIFLE, kFps[f]);
        go(&s, kPress, 1.2f);
        CHECK(NEAR(s.out.charge_frac, 1.2f / 1.3f, 1e-3f) && s.shots == 0, "charging: %.3f", s.out.charge_frac);
        go(&s, kHold, 3.0f);
        CHECK(s.out.charge_frac == 1.0f && s.shots == 0 && NEAR(s.event_at[6], 1.3f, 1.0f / kFps[f] + 1e-3f), "held as long as you like; full at %.3f", s.event_at[6]);
        go(&s, kIdle, 0.1f);
        CHECK(s.shots == 1 && NEAR(s.at[0], 4.2f, 1e-3f) && s.out.charge_frac == 0.0f, "fires when let go: %d at %.3f", s.shots, s.at[0]);
        CHECK(s.st.ammo == 1 && s.st.reload_left_sec == 0.0f && !pg_can_reload(&s.st), "no reload");
        /* One second between shots, then the next charge: 2.3 s from shot to shot at best */
        go(&s, kHold, 2.1f);
        CHECK(s.out.charge_frac < 1.0f, "not ready 2.2 s after the shot: %.2f", s.out.charge_frac);
        go(&s, kHold, 0.2f);
        CHECK(s.out.charge_frac == 1.0f, "ready 2.4 s after it: %.2f", s.out.charge_frac);
        /* Let go early: nothing is fired and the rest counts for the next try */
        start(&s, PG_CHARGE_RIFLE, kFps[f]);
        go(&s, kPress, 0.7f);
        go(&s, kIdle, 0.3f);
        CHECK(s.shots == 0 && NEAR(s.out.charge_frac, 0.7f / 1.3f - 0.3f, 2e-3f), "fades: %.3f", s.out.charge_frac);
        go(&s, kHold, 1.2f);
        CHECK(s.out.charge_frac == 1.0f, "the rest counted: %.3f", s.out.charge_frac);
        pg_holster(&s.st);
        pg_deploy(&s.st, 0.0f);
        go(&s, kIdle, 1.5f);
        CHECK(s.shots == 0 && s.out.charge_frac == 0.0f, "putting it away drops the charge");
        /* Goes off by itself, when the host wants that */
        pg_gun own = *pg_gun_get(PG_CHARGE_RIFLE);
        own.charge_fires_itself = 1;
        own.spare_ammo = 2;
        start(&s, PG_CHARGE_RIFLE, kFps[f]);
        s.st.data = &own;
        go(&s, kHold, 12.0f);
        CHECK(s.shots == 2 && NEAR(s.at[0], 1.3f, 1e-3f) && NEAR(s.at[1], 3.6f, 3e-3f) && s.st.ammo == 0, "by itself, two rounds left: %d at %.3f, %.3f", s.shots, s.at[0], s.at[1]);
        pg_refill(&s.st);
        go(&s, kHold, 1.5f);
        CHECK(s.shots == 3, "and again after a refill");
    }
}

static void test_bolt_action(void) {
    EACH_FPS(f) {
        sim s;
        start(&s, PG_KRABER, kFps[f]);
        const pg_input mash = {.fire_held = 1, .fire_pressed = 1};
        for (int i = 0; i < (int)(6.7f * kFps[f]); ++i) {
            go(&s, mash, 1.0f / kFps[f]);
            if (NEAR(s.now, 1.0f, 0.5f / kFps[f])) CHECK(NEAR(s.out.bolt_frac, 1.0f / 2.1405f, 0.02f), "bolt half way: %.2f", s.out.bolt_frac);
        }
        CHECK(s.shots == 4, "4 rounds, %d shots", s.shots);
        for (int i = 1; i < s.shots; ++i)
            CHECK(s.at[i] - s.at[i - 1] >= 2.1405f - 1e-3f && s.at[i] - s.at[i - 1] < 2.1405f + 1.0f / kFps[f] + 1e-3f, "gap %.4f at %.0f fps", s.at[i] - s.at[i - 1], kFps[f]);
        /* The last shot needs no bolt: the reload of 3.61 s follows after the plain time between shots */
        go(&s, kIdle, 6.0f);
        CHECK(NEAR(s.event_at[1], s.at[3] + 1.0f / 1.85f + 3.61f, 1.5f / kFps[f] + 1e-3f) && s.st.ammo == 4, "reloaded at %.3f", s.event_at[1]);
        /* A quick swap does not close the bolt */
        go(&s, kPress, 0.1f);
        pg_holster(&s.st);
        pg_deploy(&s.st, 0.0f);
        const int from = s.shots;
        go(&s, kHold, 0.05f);
        for (int i = 0; i < (int)(3.0f * kFps[f]) && s.shots == from; ++i) go(&s, mash, 1.0f / kFps[f]);
        CHECK(s.at[from] - s.at[from - 1] > 2.13f, "swap skipped the bolt: %.3f", s.at[from] - s.at[from - 1]);
    }
}

static void test_patterns(void) {
    static const struct { int gun, bolts, cost; float wide_hip, wide_ads, up, life[2]; } want[] = {
        {PG_MOZAMBIQUE, 3, 1, 0.02f, 0.01f, -0.01f, {0.5f, 0.75f}},
        {PG_MASTIFF, 8, 1, 0.06f, 0.03f, 0.0f, {0.65f, 0.85f}},
        {PG_DOUBLE_TAKE, 3, 2, 0.00375f, 0.00375f, 0.0f, {0.0f, 0.0f}},
        {PG_KRABER, 1, 1, 0.0f, 0.0f, 0.0f, {0.0f, 0.0f}}, {PG_WINGMAN_ELITE, 1, 1, 0.0f, 0.0f, 0.0f, {0.0f, 0.0f}}, {PG_LSTAR, 1, 1, 0.0f, 0.0f, 0.0f, {0.0f, 0.0f}}};
    for (int k = 0; k < 6; ++k) for (int aim = 0; aim < 2; ++aim) {
        const pg_gun *g = pg_gun_get(want[k].gun);
        float seen[2] = {99.0f, 0.0f};
        pg_bolt first[PG_MAX_BOLTS];
        for (uint32_t seed = 1; seed <= 300; ++seed) {
            pg_state st;
            pg_output out;
            pg_bolt b[PG_MAX_BOLTS];
            pg_input in = kPress;
            pg_init(&st, want[k].gun, seed);
            st.zoom = (float)aim;
            in.aim_held = aim;
            in.dt_sec = 1.0f / 120.0f;
            pg_step(&st, &in, &out);
            CHECK(out.shot_count == 1 && st.ammo == g->clip_size - want[k].cost, "%s used %d rounds", g->name, g->clip_size - st.ammo);
            const int n = pg_shot_bolts(g, &out.shots[0], b);
            float left = 0.0f, right = 0.0f, low = 0.0f;
            for (int i = 0; i < n; ++i) {
                left = fminf(left, b[i].right);
                right = fmaxf(right, b[i].right);
                low = fminf(low, b[i].up);
                seen[0] = fminf(seen[0], b[i].life_sec);
                seen[1] = fmaxf(seen[1], b[i].life_sec);
            }
            const float wide = aim ? want[k].wide_ads : want[k].wide_hip;
            CHECK(n == want[k].bolts && NEAR(right, wide, 1e-6f) && NEAR(left, -wide, 1e-6f) && NEAR(low, aim ? 0.5f * want[k].up : want[k].up, 1e-6f),
                  "%s aim %d: %d bolts, %.4f..%.4f, low %.4f", g->name, aim, n, left, right, low);
            /* The same pattern every time; only the lifetimes are random */
            if (seed == 1) memcpy(first, b, sizeof(first));
            for (int i = 0; i < n; ++i) {
                CHECK(b[i].right == first[i].right && b[i].up == first[i].up, "%s bolt %d moved", g->name, i);
                /* Only the Double Take's middle bolt is hardly shown */
                CHECK(b[i].faint == (want[k].gun == PG_DOUBLE_TAKE && b[i].right == 0.0f), "%s bolt %d faint %d", g->name, i, b[i].faint);
            }
        }
        const float longer = aim ? g->bolt_life_ads_scale : 1.0f;
        CHECK(seen[0] >= want[k].life[0] * longer - 1e-4f && seen[1] <= want[k].life[1] * longer + 1e-4f && seen[1] - seen[0] >= 0.9f * longer * (want[k].life[1] - want[k].life[0]),
              "%s lives %.3f..%.3f s", g->name, seen[0], seen[1]);
    }
    pg_bolt b[PG_MAX_BOLTS];
    const pg_shot none = {0};
    CHECK(pg_shot_bolts(pg_gun_get(PG_R201), &none, b) == 0 && pg_shot_bolts(pg_gun_get(PG_EVA8), &none, b) == 0, "instant guns have no bolts");
    /* Heads count up to the second distance for bolts, up to the third for bullets */
    CHECK(NEAR(pg_headshot_range_m(pg_gun_get(PG_WINGMAN_ELITE)), 50.8f, 1e-3f) && NEAR(pg_headshot_range_m(pg_gun_get(PG_R101)), 88.9f, 1e-3f), "head range");
}

static void test_cone_blast(void) {
    const pg_gun *g = pg_gun_get(PG_EVA8);
    const float in = PG_METERS_PER_UNIT;
    CHECK(NEAR(pg_cone_half_deg(g, 8.0f), 4.4f, 1e-4f), "half angle %.2f", pg_cone_half_deg(g, 8.0f));
    static const float table[][2] = {{0.0f, 200.0f}, {100.0f, 200.0f}, {200.0f, 100.0f}, {400.0f, 50.0f}, {740.0f, 27.0f}, {751.0f, 10.0f}, {3000.0f, 10.0f}};
    for (int i = 0; i < 7; ++i) CHECK(NEAR(pg_cone_damage(g, table[i][0] * in, 1, 0), table[i][1], 0.01f), "%.0f units: %.2f", table[i][0], pg_cone_damage(g, table[i][0] * in, 1, 0));
    CHECK(NEAR(pg_cone_damage(g, 100.0f * in, 0, 0), 86.0f, 0.01f), "grazed counts as 130 units further: %.2f", pg_cone_damage(g, 100.0f * in, 0, 0));
    CHECK(NEAR(pg_cone_damage(g, 200.0f * in, 1, 1), 125.0f, 0.01f), "head %.2f", pg_cone_damage(g, 200.0f * in, 1, 1));
    CHECK(NEAR(pg_cone_range_m(g), 750.0f * in, 1e-3f), "reach %.2f m", pg_cone_range_m(g));
    /* The blast itself goes straight ahead */
    EACH_FPS(f) {
        sim s;
        start(&s, PG_EVA8, kFps[f]);
        pg_input p = {.fire_held = 1, .fire_pressed = 1, .recoil_off = 1, .dt_sec = 1.0f / kFps[f]};
        int shots = 0;
        for (int i = 0; i < (int)(2.0f * kFps[f]); ++i, p.fire_pressed = 0) {
            pg_step(&s.st, &p, &s.out);
            for (int k = 0; k < s.out.shot_count; ++k, ++shots)
                CHECK(NEAR(s.out.shots[k].offset_deg[0], 0.0f, 1e-4f) && NEAR(s.out.shots[k].offset_deg[1], 0.0f, 1e-4f), "blast off by %.3f %.3f", s.out.shots[k].offset_deg[0], s.out.shots[k].offset_deg[1]);
        }
        CHECK(shots >= 5, "%d blasts", shots);
    }
    /* The cone is the same in every stance */
    EACH_FPS(f) for (int k = 0; k < 6; ++k) {
        sim s;
        pg_input p = {.crouched = k == 1, .airborne = k == 2, .aim_held = k == 3, .wallrunning = k == 4, .speed_mps = k == 5 ? 6.0f : 0.0f};
        start(&s, PG_EVA8, kFps[f]);
        go(&s, p, 0.6f);
        CHECK(NEAR(s.out.spread_deg, 8.0f, 1e-4f), "stance %d: %.2f", k, s.out.spread_deg);
    }
}

static void test_shells(void) {
    EACH_FPS(f) {
        const float frame = 1.0f / kFps[f] + 2e-3f;
        sim s;
        /* From empty: 2.2 s for the first, 0.53 for each more, 0.67 to finish */
        start(&s, PG_MASTIFF, kFps[f]);
        s.st.ammo = 0;
        const float want[] = {2.2f, 2.73f, 3.26f, 3.79f};
        float last = -1.0f;
        int rounds = 0;
        for (int i = 0; i < (int)(6.0f * kFps[f]); ++i) {
            const int before = s.st.ammo;
            go(&s, kIdle, 1.0f / kFps[f]);
            if (s.st.ammo != before) { CHECK(rounds < 4 && NEAR(s.now, want[rounds], frame), "shell %d in at %.3f", rounds, s.now); rounds++; }
            if (s.out.reload_frac >= 0.0f) { CHECK(s.out.reload_frac >= last, "the bar went back %.3f -> %.3f", last, s.out.reload_frac); last = s.out.reload_frac; }
        }
        CHECK(rounds == 4 && NEAR(s.event_at[1], 4.46f, frame), "done at %.3f", s.event_at[1]);
        /* Two missing: 1.03, then one more */
        start(&s, PG_MASTIFF, kFps[f]);
        s.st.ammo = 2;
        go(&s, kReload, 4.0f);
        CHECK(s.st.ammo == 4 && NEAR(s.event_at[4], 1.03f, frame) && NEAR(s.event_at[1], 1.03f + 0.53f + 0.67f, frame), "%.3f, done %.3f", s.event_at[4], s.event_at[1]);
        /* Broken off by a shot at any moment: at once, with the shells that are in */
        const float stop[] = {0.5f, 1.2f, 1.7f, 2.4f};
        const int have[] = {1, 2, 3, 4};
        for (int k = 0; k < 4; ++k) {
            start(&s, PG_MASTIFF, kFps[f]);
            s.st.ammo = 1;
            go(&s, kReload, stop[k]);
            CHECK(s.st.ammo == have[k] && s.shots == 0 && s.st.reload_left_sec > 0.0f, "stop %d: %d in", k, s.st.ammo);
            go(&s, kPress, 0.1f);
            CHECK(s.shots == 1 && NEAR(s.at[0], s.now - 0.1f, 1.5f / kFps[f]) && s.st.ammo == have[k] - 1, "stop %d: %d shots, %d left", k, s.shots, s.st.ammo);
            CHECK(!(s.events & PG_EV_RELOAD_DONE), "not finished");
        }
        /* An empty gun cannot break off before the first shell; put away, it keeps what is in */
        start(&s, PG_MASTIFF, kFps[f]);
        s.st.ammo = 0;
        go(&s, kIdle, 1.0f);
        go(&s, kPress, 0.1f);
        CHECK(s.shots == 0 && s.st.reload_left_sec > 0.0f, "still loading");
        go(&s, kIdle, 1.8f);
        const int in_it = s.st.ammo;
        pg_holster(&s.st);
        pg_deploy(&s.st, 0.0f);
        go(&s, kIdle, 1.0f);
        CHECK(in_it == 2 && s.st.ammo == 2 && s.st.reload_left_sec == 0.0f, "%d shells kept", s.st.ammo);
    }
    /* With limited spare rounds it stops when they are gone */
    pg_gun own = *pg_gun_get(PG_MASTIFF);
    own.spare_ammo = 2;
    sim s;
    start(&s, PG_MASTIFF, 60.0f);
    s.st.data = &own;
    go(&s, kIdle, 0.1f);
    s.st.ammo = 0;
    go(&s, kIdle, 6.0f);
    CHECK(s.st.ammo == 2 && s.st.spare == 0 && (s.events & PG_EV_RELOAD_DONE), "%d + %d", s.st.ammo, s.st.spare);
}

static void test_refill(void) {
    EACH_FPS(f) {
        const float frame = 1.0f / kFps[f] + 2e-3f;
        sim s;
        /* 20 shots, then 0.8 s, then 9 rounds a second */
        start(&s, PG_LSTAR, kFps[f]);
        for (int i = 0; i < 2000 && s.shots < 20; ++i) go(&s, kHold, 1.0f / kFps[f]);
        const int left = 35 - s.shots;
        const float last = s.at[s.shots - 1];
        CHECK(s.st.ammo == left && NEAR(s.out.heat_frac, (float)s.shots / 35.0f, 1e-3f), "heat %.3f", s.out.heat_frac);
        for (int i = 0; i < (int)(5.0f * kFps[f]); ++i) {
            const int before = s.st.ammo;
            go(&s, kIdle, 1.0f / kFps[f]);
            if (s.st.ammo > before) {
                const float want = last + 0.8f + (float)(s.st.ammo - left) / 9.0f;
                CHECK(s.now >= want - 2e-3f && s.now <= want + frame, "round %d back at %.3f, want %.3f at %.0f fps", s.st.ammo, s.now, want, kFps[f]);
            }
        }
        CHECK(s.st.ammo == 35 && s.out.heat_frac == 0.0f && !(s.events & (PG_EV_RELOAD_START | PG_EV_OVERHEAT)), "full again without a reload");
        go(&s, kReload, 0.5f);
        CHECK(s.st.reload_left_sec == 0.0f, "no normal reload");

        /* Fewer than 9 rounds cannot start a string, but a string runs down to the last one */
        start(&s, PG_LSTAR, kFps[f]);
        s.st.ammo = 8;
        go(&s, kHold, 0.5f);
        CHECK(s.shots == 0, "8 rounds started a string");
        s.st.ammo = 9;
        s.st.refill_part = s.st.refill_idle_sec = 0.0f;
        go(&s, kHold, 1.2f);
        CHECK(s.shots == 9 && (s.events & PG_EV_OVERHEAT) && s.st.ammo == 0, "9 rounds: %d shots", s.shots);

        /* Run dry: its own kick, then 6.03 s of venting that remembers its checkpoints */
        start(&s, PG_LSTAR, kFps[f]);
        go(&s, kHold, 3.0f);
        const float dry = s.at[34];
        CHECK(s.shots == 35 && NEAR(s.event_at[5], dry, frame), "35 shots, dry at %.3f", dry);
        go(&s, kIdle, 7.0f);
        CHECK(NEAR(s.event_at[1], dry + 1.0f / 12.0f + 6.03f, 2.0f * frame) && s.st.ammo == 35, "vented at %.3f", s.event_at[1]);
        const float late[] = {4.7f, 3.5f, 2.5f, 1.43f, 0.56f};
        for (int k = 0; k < 5; ++k) {
            start(&s, PG_LSTAR, kFps[f]);
            s.st.ammo = 0;
            go(&s, kIdle, 6.03f - late[k] + 0.08f);
            pg_holster(&s.st);
            pg_deploy(&s.st, 0.0f);
            const float out_at = s.now + 1.0f;
            go(&s, kIdle, 7.0f);
            CHECK(NEAR(s.event_at[1], out_at + late[k], 2.0f * frame), "checkpoint %d: done %.3f after the swap, want %.3f", k, s.event_at[1] - out_at, late[k]);
        }
    }
    /* The overheat kick pushes down, harder when aimed */
    float low[2];
    for (int aim = 0; aim < 2; ++aim) {
        pg_state st;
        pg_output out;
        pg_input in = {.fire_held = 1, .aim_held = aim, .dt_sec = 1e-6f};
        pg_init(&st, PG_LSTAR, 4);
        st.zoom = (float)aim;
        st.ammo = 1;
        st.string_shots = 1;
        pg_step(&st, &in, &out);
        low[aim] = st.kick_vel[0];
        CHECK((out.events & PG_EV_OVERHEAT) && st.kick_deg[0] < -0.9f && st.kick_vel[0] < -18.0f, "overheat kick %.2f deg, %.1f deg/s", st.kick_deg[0], st.kick_vel[0]);
    }
    CHECK(low[1] < 1.2f * low[0], "aimed %.1f, hip %.1f", low[1], low[0]);
}

/* Aimed cone per stance */
static void test_aimed_cone(void) {
    static const struct { int gun; float stand, crouch, air; } want[] = {
        {PG_LONGBOW, 0.05f, 0.0f, 0.15f}, {PG_DEVOTION, 0.4f, 0.2f, 0.5f}, {PG_CHARGE_RIFLE, 0.35f, 0.35f, 0.5f}, {PG_LSTAR, 1.0f, 1.0f, 1.0f}, {PG_KRABER, 0.0f, 0.0f, 0.0f}};
    EACH_FPS(f) for (int k = 0; k < 5; ++k) for (int s = 0; s < 3; ++s) {
        sim m;
        const pg_input in = {.aim_held = 1, .crouched = s == 1, .airborne = s == 2};
        start(&m, want[k].gun, kFps[f]);
        go(&m, in, 1.0f);
        const float w = s == 0 ? want[k].stand : (s == 1 ? want[k].crouch : want[k].air);
        CHECK(NEAR(m.out.spread_deg, w, 1e-4f), "%s stance %d: %.3f, want %.3f", pg_gun_get(want[k].gun)->name, s, m.out.spread_deg, w);
    }
}

int main(void) {
    test_speedup();
    test_charge();
    test_bolt_action();
    test_patterns();
    test_cone_blast();
    test_shells();
    test_refill();
    test_aimed_cone();
    printf("heavy_guns: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
