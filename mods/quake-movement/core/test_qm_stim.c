/* Stim: timing, recharge, healing, and what it does to running, sliding, the air and walls, at 30 to 240 ticks per second. */
#include "qm_stim.h"
#include "test_pilot_world.h"

static const float kHz[] = { 30.0f, 60.0f, 120.0f, 240.0f };
#define EACH_HZ(h) for (int h = 0; h < 4; ++h)

typedef struct stim_sim {
    sim_t            s;
    qm_params_t      plain;
    qm_stim_params_t sp;
    qm_stim_state_t  st;
    float            healed;
} stim_sim;

static void stim_setup(stim_sim* t) {
    t->plain = t->s.p;
    t->healed = 0.0f;
    qm_stim_defaults(&t->sp);
    qm_stim_init(&t->st);
}

static void stim_tick(stim_sim* t, ctl_t c, int press) {
    t->healed += qm_stim_step(&t->sp, &t->st, t->s.dt, press, 1000.0f);
    t->s.p = t->plain;
    qm_stim_apply(&t->sp, &t->st, &t->s.p);
    tick(&t->s, c);
}

static void stim_run(stim_sim* t, ctl_t c, float sec) {
    const int n = (int)(sec / t->s.dt + 0.5f);
    for (int i = 0; i < n; ++i) stim_tick(t, c, 0);
}

static void test_ground(void) {
    const ctl_t kinds[3] = { {.f = 1}, {.f = 1, .sprint = 1}, {.f = 1, .crouch = 1} };
    const float plain[3] = { 173.5f, 260.0f, 80.0f };
    EACH_HZ(h) for (int k = 0; k < 3; ++k) {
        stim_sim t;
        sim_init(&t.s, kHz[h]);
        stim_setup(&t);
        run(&t.s, kinds[k], 1.0f);
        CHECK(near(spd(&t.s), HU(plain[k]), 0.02f), "usual speed before Stim");
        const float before = spd(&t.s);
        stim_tick(&t, kinds[k], 1);
        CHECK(t.st.started, "a press starts it");
        CHECK(spd(&t.s) - before <= HU(2500.0f) * t.s.dt + 0.01f, "no speed at once: the usual acceleration");
        stim_run(&t, kinds[k], 1.0f);
        CHECK(near(spd(&t.s), HU(plain[k]) * 1.8f, 0.02f), "1.8 times the speed");
        stim_run(&t, kinds[k], 2.2f);
        CHECK(near(spd(&t.s), HU(plain[k]) * 1.8f, 0.02f), "still full speed after the 3 seconds");
        stim_run(&t, kinds[k], 0.8f);
        CHECK(near(spd(&t.s), HU(plain[k]), 0.02f), "usual speed after it");
        CHECK(memcmp(&t.s.p, &t.plain, sizeof(t.plain)) == 0, "values are back to the exact bits");
    }
}

static void test_slide(void) {
    float left[4];
    EACH_HZ(h) {
        float end[2];
        for (int on = 0; on < 2; ++on) {
            stim_sim t;
            sim_init(&t.s, kHz[h]);
            stim_setup(&t);
            t.s.st.vel[1] = HU(450.0f);
            t.s.st.slide_cooldown = 1.0f;
            stim_tick(&t, (ctl_t){.f = 1, .crouch = 1}, on);
            CHECK(t.s.st.sliding, "slides");
            stim_run(&t, (ctl_t){.f = 1, .crouch = 1}, 1.0f);
            end[on] = spd(&t.s);
        }
        CHECK(end[1] > end[0] + HU(15.0f) && end[1] < HU(450.0f), "a slide loses speed more slowly, and still loses it");
        left[h] = end[1];
        /* Sideways steering keeps its strength */
        float side[2];
        for (int on = 0; on < 2; ++on) {
            stim_sim t;
            sim_init(&t.s, kHz[h]);
            stim_setup(&t);
            t.s.st.vel[1] = HU(450.0f);
            stim_tick(&t, (ctl_t){.f = 1, .crouch = 1}, on);
            stim_run(&t, (ctl_t){.r = 1, .crouch = 1}, 0.5f);
            side[on] = t.s.st.vel[0];
        }
        CHECK(near(side[0], side[1], 0.12f), "slide steering is not stronger");
    }
    CHECK(near(left[0], left[3], 0.15f), "slide speed does not depend on the tick rate");
}

static void test_air(void) {
    EACH_HZ(h) {
        stim_sim t;
        sim_init(&t.s, kHz[h]);
        stim_setup(&t);
        t.s.w.floor = 0;
        stim_tick(&t, (ctl_t){.f = 1}, 1);
        stim_run(&t, (ctl_t){.f = 1}, 1.0f);
        CHECK(near(spd(&t.s), HU(60.0f * 1.8f), 0.05f), "air steering reaches 1.8 times its speed");
        const float vz = t.s.st.vel[2];
        stim_sim u;
        sim_init(&u.s, kHz[h]);
        stim_setup(&u);
        u.s.w.floor = 0;
        stim_tick(&u, (ctl_t){.f = 1}, 0);
        stim_run(&u, (ctl_t){.f = 1}, 1.0f);
        CHECK(near(u.s.st.vel[2], vz, 1e-4f), "falls the same");
        /* Speed is kept in the air after it ends */
        t.s.st.vel[1] = HU(468.0f);
        stim_run(&t, (ctl_t){.f = 1}, 4.0f);
        CHECK(near(spd(&t.s), HU(468.0f), 0.05f), "speed gained is kept in the air");
    }
}

static void test_wall(void) {
    float top[4], high[4];
    EACH_HZ(h) {
        float end[2], z[2];
        for (int on = 0; on < 2; ++on) {
            stim_sim t;
            sim_beside_wall(&t.s, kHz[h], HU(300.0f));
            stim_setup(&t);
            stim_tick(&t, (ctl_t){.f = 1, .sprint = 1}, on);
            stim_run(&t, (ctl_t){.f = 1, .sprint = 1}, 1.2f);
            CHECK(t.s.st.wall_running, "runs along the wall");
            end[on] = fabsf(t.s.st.vel[1]);
            z[on] = t.s.st.pos[2];
        }
        CHECK(end[1] > 1.5f * end[0], "much faster along a wall");
        CHECK(end[1] <= HU(420.0f * 1.8f) + 0.01f, "never past 1.8 times the wall speed");
        top[h] = end[1];
        high[h] = z[1];
    }
    CHECK(near(top[0], top[3], 0.05f), "wall speed does not depend on the tick rate");
    /* Without Stim the solver's own height already differs by 0.18 m between 30 and 240 ticks */
    CHECK(near(high[0], high[3], 0.32f) && near(high[1], high[3], 0.15f), "nearly the same height at every tick rate");
}

static void test_timing(void) {
    EACH_HZ(h) {
        qm_stim_params_t p;
        qm_stim_state_t st;
        const float dt = 1.0f / kHz[h];
        qm_stim_defaults(&p);
        qm_stim_init(&st);
        CHECK(!qm_stim_active(&st) && qm_stim_speed(&p, &st) == 1.0f && qm_stim_view(&p, &st) == 0.0f && qm_stim_charge(&p, &st) == 1.0f, "ready and off");
        qm_stim_step(&p, &st, dt, 1, 1000.0f);
        CHECK(st.started && qm_stim_speed(&p, &st) == 1.8f && qm_stim_view(&p, &st) == 1.0f, "full strength at once");
        float t = 0.0f, ended = 0.0f, ready = 0.0f, faded = 0.0f, last = 1.8f;
        int denied = 0;
        while (t < 30.0f && ready == 0.0f) {
            t += dt;
            const int press = t < 10.0f;
            qm_stim_step(&p, &st, dt, press, 1000.0f);
            denied += st.denied;
            CHECK(!st.started, "no second use while recharging");
            const float f = qm_stim_speed(&p, &st);
            CHECK(f <= last, "the speed only eases out");
            last = f;
            if (f < 1.8f && faded == 0.0f) faded = t;
            if (t > 1.0f && t < 2.9f) CHECK(qm_stim_charge(&p, &st) == 0.0f, "no recharge during the effect");
            if (st.ended) ended = t;
            if (st.ready) ready = t;
        }
        CHECK(near(faded, 3.25f, 1.6f * dt), "eases out over the last quarter second");
        CHECK(near(ended, 3.5f, 1.6f * dt), "ends after 3.5 seconds");
        CHECK(near(ready, 28.0f, 2.1f * dt), "ready 25 seconds after the effect");
        CHECK(denied > 100, "presses in between are refused");
        qm_stim_step(&p, &st, dt, 1, 1000.0f);
        CHECK(st.started, "works again");

        /* Endless: pressing again starts the time over, the speed does not add up */
        p.recharge_sec = 0.0f;
        for (int i = 0; i < (int)(2.0f * kHz[h]); ++i) qm_stim_step(&p, &st, dt, 0, 1000.0f);
        qm_stim_step(&p, &st, dt, 1, 1000.0f);
        CHECK(st.started && st.speed_left == 3.5f && qm_stim_speed(&p, &st) == 1.8f, "again while active: full time, same speed");
        qm_stim_stop(&st);
        CHECK(!qm_stim_active(&st) && qm_stim_speed(&p, &st) == 1.0f, "stop ends it");
    }
}

static float heal_after(float hz, float hurt_before_use, float hurt_at) {
    qm_stim_params_t p;
    qm_stim_state_t st;
    const float dt = 1.0f / hz;
    float sum = 0.0f;
    qm_stim_defaults(&p);
    qm_stim_init(&st);
    if (hurt_before_use >= 0.0f) {
        qm_stim_damaged(&st);
        for (int i = 0; i < (int)(hurt_before_use * hz + 0.5f); ++i) qm_stim_step(&p, &st, dt, 0, 1000.0f);
    }
    for (int i = 0; i < (int)(4.0f * hz); ++i) {
        if (hurt_at >= 0.0f && i == (int)(hurt_at * hz + 0.5f)) qm_stim_damaged(&st);
        sum += qm_stim_step(&p, &st, dt, i == 0, 1000.0f);
    }
    return sum;
}

static void test_healing(void) {
    EACH_HZ(h) {
        CHECK(near(heal_after(kHz[h], -1.0f, -1.0f), 100.0f, 0.01f), "one use heals a whole pilot");
        CHECK(near(heal_after(kHz[h], 0.0f, -1.0f), 100.0f, 0.01f), "hurt just before: starts 2 seconds later, one second is left");
        CHECK(near(heal_after(kHz[h], -1.0f, 0.5f), 120.0f * 0.5f + 40.0f, 0.01f), "damage interrupts it");
        qm_stim_params_t p;
        qm_stim_state_t st;
        qm_stim_defaults(&p);
        qm_stim_init(&st);
        CHECK(qm_stim_step(&p, &st, 0.1f, 0, 1000.0f) == 0.0f, "no healing without a use");
        p.heal_amount = 25.0f;
        float sum = 0.0f;
        for (int i = 0; i < 1000; ++i) sum += qm_stim_step(&p, &st, 1.0f / kHz[h], i == 0, 1000.0f);
        CHECK(near(sum, 25.0f, 0.01f), "the amount is a limit");
        qm_stim_defaults(&p);
        qm_stim_init(&st);
        qm_stim_step(&p, &st, 0.01f, 1, 0.0f);
        CHECK(st.healed == 0.0f && qm_stim_step(&p, &st, 0.1f, 0, 3.0f) == 3.0f && qm_stim_step(&p, &st, 0.1f, 0, NAN) == 0.0f,
              "never more than is missing, and a full player uses nothing up");
    }
}

/* Every preset: not used, stopped, ended or switched to 1x leaves each bit alone */
static void test_neutral(void) {
    for (int i = 0; i < QM_PRESET_COUNT; ++i) {
        qm_params_t a, b;
        qm_stim_params_t p;
        qm_stim_state_t st;
        qm_preset_defaults((qm_preset_id_t)i, &a);
        b = a;
        qm_stim_defaults(&p);
        qm_stim_init(&st);
        qm_stim_apply(&p, &st, &b);
        CHECK(memcmp(&a, &b, sizeof(a)) == 0, "not used");
        qm_stim_step(&p, &st, 0.01f, 1, 1000.0f);
        qm_stim_apply(&p, &st, &b);
        CHECK(memcmp(&a, &b, sizeof(a)) != 0, "used");
        b = a;
        p.speed_factor = 1.0f;
        qm_stim_apply(&p, &st, &b);
        CHECK(memcmp(&a, &b, sizeof(a)) == 0, "1x changes nothing");
        qm_stim_stop(&st);
        p.speed_factor = 1.8f;
        qm_stim_apply(&p, &st, &b);
        CHECK(memcmp(&a, &b, sizeof(a)) == 0, "stopped");
    }
}

static void test_bad_input(void) {
    qm_stim_params_t p;
    qm_stim_state_t st;
    qm_stim_defaults(&p);
    qm_stim_init(&st);
    qm_stim_step(&p, &st, 0.01f, 1, 1000.0f);
    CHECK(qm_stim_step(&p, &st, NAN, 0, 1000.0f) == 0.0f && qm_stim_step(&p, &st, -1.0f, 0, 1000.0f) == 0.0f && st.speed_left == 3.5f, "bad time steps do nothing");
    p.speed_factor = NAN;
    CHECK(qm_stim_speed(&p, &st) == 1.0f, "a bad factor is no boost");
    p.speed_factor = 5.0f;
    qm_params_t m;
    qm_preset_defaults(QM_PRESET_TITANFALL2, &m);
    qm_stim_apply(&p, &st, &m);
    CHECK(m.slide_keep_per_sec <= 1.0f, "a slide never gains speed from it");
    CHECK(qm_stim_step(&p, &st, 100.0f, 0, 1000.0f) >= 0.0f && !qm_stim_active(&st) && st.ended && st.ready, "one very long step");
    p.duration_sec = 0.0f;
    qm_stim_step(&p, &st, 0.01f, 1, 1000.0f);
    CHECK(!st.started, "no duration, no use");
    qm_stim_defaults(NULL);
    qm_stim_init(NULL);
    qm_stim_stop(NULL);
    qm_stim_damaged(NULL);
    qm_stim_apply(NULL, NULL, NULL);
    CHECK(qm_stim_step(NULL, NULL, 0.1f, 1, 1.0f) == 0.0f && !qm_stim_active(NULL), "missing pointers are safe");
}

int main(void) {
    test_ground();
    test_slide();
    test_air();
    test_wall();
    test_timing();
    test_healing();
    test_neutral();
    test_bad_input();
    printf("test_qm_stim: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
