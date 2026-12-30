/*
 * test_qm_any_slide.c - slide_any_direction, our own option for the Titanfall 2 and Apex presets: slides started by a
 * crouch press while running backwards, sideways and diagonally, and held keys that keep their direction in a slide.
 */

#include "test_pilot_world.h"

#define PI_F 3.14159265f

static const float k_rates[4] = { 30.0f, 60.0f, 120.0f, 240.0f };
static const qm_preset_id_t k_presets[2] = { QM_PRESET_TITANFALL2, QM_PRESET_APEX_LEGENDS };

/* Keys and stick positions a player slides with. None of them can sprint. */
static const struct { const char* name; float f, r; } k_ways[] = {
    { "back", -1.0f, 0.0f },          { "left", 0.0f, -1.0f },          { "right", 0.0f, 1.0f },
    { "back left", -1.0f, -1.0f },    { "back right", -1.0f, 1.0f },
    { "stick back", -0.98f, 0.06f },  { "stick right", 0.05f, 0.97f },  { "stick back left", -0.72f, -0.68f },
};
#define WAYS ((int)(sizeof(k_ways) / sizeof(k_ways[0])))

static void check_f(int ok, const char* preset, const char* what, const char* way, float hz, float got) {
    char msg[240];
    snprintf(msg, sizeof(msg), "%s, %s, %s at %.0f Hz: %.2f u/s", preset, what, way, (double)hz, (double)(got / 0.0254f));
    CHECK(ok, msg);
}

static void begin(sim_t* s, qm_preset_id_t preset, float hz, int on) {
    sim_init(s, hz);
    qm_preset_defaults(preset, &s->p);
    qm_state_init(&s->st, &s->p);
    s->p.slide_any_direction = on;
}

static ctl_t keys(float f, float r, int crouch, float yaw) {
    ctl_t c = { f, r, yaw, 0, crouch, 1, 0.0f };
    return c;
}

/* Share of the velocity that points along these keys as seen from this yaw */
static float along(const sim_t* s, float f, float r, float yaw) {
    float fw[2], rt[2];
    qm_yaw_basis(yaw, fw, rt);
    const float x = fw[0] * f + rt[0] * r, y = fw[1] * f + rt[1] * r;
    return (s->st.vel[0] * x + s->st.vel[1] * y) / fmaxf(hypotf(x, y) * spd(s), 1e-6f);
}

/* Runs on the ground at full speed, then holds crouch for sec, turning the view by turn over that time */
static void slide_out(sim_t* s, float f, float r, float sec, float turn) {
    run(s, keys(f, r, 0, 0.0f), 0.5f);
    const int n = (int)(sec / s->dt + 0.5f);
    for (int i = 0; i < n; ++i) tick(s, keys(f, r, 1, turn * (float)i / (float)(n > 1 ? n - 1 : 1)));
}

static void test_starts(void) {
    for (int g = 0; g < 2; ++g) for (int h = 0; h < 4; ++h) for (int w = 0; w < WAYS; ++w) {
        const float hz = k_rates[h], f = k_ways[w].f, r = k_ways[w].r;
        const char* name = qm_preset_name(k_presets[g]);
        sim_t s;
        begin(&s, k_presets[g], hz, 0);
        run(&s, keys(f, r, 0, 0.0f), 0.5f);
        const float ran = spd(&s);
        tick(&s, keys(f, r, 1, 0.0f));
        check_f(!s.st.sliding && !s.st.slide_started, name, "off: crouches as in the game", k_ways[w].name, hz, spd(&s));

        begin(&s, k_presets[g], hz, 1);
        run(&s, keys(f, r, 0, 0.0f), 0.5f);
        tick(&s, keys(f, r, 1, 0.0f));
        const float boosted = spd(&s);
        check_f(s.st.slide_started && s.st.sliding && near(boosted, ran + HU(150.0f), HU(18.0f)), name, "boosted start", k_ways[w].name, hz, boosted);
        CHECK(near(s.st.slide_cooldown, s.p.slide_cooldown_sec, 0.05f), "the start begins the cooldown");
        run(&s, keys(f, r, 1, 0.0f), 0.5f);
        check_f(s.st.sliding && along(&s, f, r, 0.0f) > 0.999f, name, "still going that way after 0.5 s", k_ways[w].name, hz, spd(&s));
        if (hz == 120.0f && w < 5) printf("  %s, %s: runs %.0f, boosted to %.0f, %.0f after 0.5 s (units/s)\n", name, k_ways[w].name,
                                          (double)(ran / 0.0254f), (double)(boosted / 0.0254f), (double)(spd(&s) / 0.0254f));

        /* A forward slide from the same speed loses speed at the same pace: the held key is no brake */
        sim_t a;
        begin(&a, k_presets[g], hz, 0);
        a.st.vel[1] = ran;
        a.st.sliding = 1;
        a.st.vel[1] = boosted;
        a.st.duck_sec = 1.0f;
        run(&a, keys(1.0f, 0.0f, 1, 0.0f), 0.5f);
        check_f(near(spd(&a), spd(&s), HU(4.0f)), name, "as long as a forward slide", k_ways[w].name, hz, spd(&s));

        /* Any turn of the view leaves speed and direction alone */
        for (int t = 0; t < 4; ++t) {
            static const float turns[4] = { PI_F, -PI_F, 2.0f * PI_F, 0.5f * PI_F };
            begin(&a, k_presets[g], hz, 1);
            slide_out(&a, f, r, 0.5f + 1.0f / hz, turns[t]);
            check_f(a.st.sliding && near(spd(&a), spd(&s), HU(1.0f)) && along(&a, f, r, 0.0f) > 0.999f, name, "the view turns during the slide", k_ways[w].name, hz, spd(&a));
        }
    }
}

static void test_brakes_and_steers(void) {
    for (int g = 0; g < 2; ++g) for (int h = 0; h < 4; ++h) {
        const float hz = k_rates[h];
        const char* name = qm_preset_name(k_presets[g]);
        sim_t s, k;
        begin(&s, k_presets[g], hz, 1);
        slide_out(&s, -1.0f, 0.0f, 0.1f, 0.0f);
        k = s;
        run(&k, keys(-1.0f, 0.0f, 1, 0.0f), 0.2f);
        const float held = spd(&k);
        k = s;
        run(&k, keys(1.0f, 0.0f, 1, 0.0f), 0.2f);
        check_f(spd(&k) < held - HU(40.0f), name, "pushing against the slide brakes", "forward", hz, spd(&k));
        k = s;
        run(&k, keys(-1.0f, 0.0f, 0, 0.0f), 0.1f);
        CHECK(!k.st.sliding, "letting go of crouch ends it");
        /* Turned round: the key held since the start goes on, pressed anew it means the new view */
        run(&s, keys(-1.0f, 0.0f, 1, PI_F), 0.05f);
        k = s;
        run(&k, keys(-1.0f, 0.0f, 1, PI_F), 0.2f);
        const float on = spd(&k);
        k = s;
        tick(&k, keys(1.0f, 0.0f, 1, PI_F));
        run(&k, keys(1.0f, 0.0f, 1, PI_F), 0.2f);
        check_f(k.st.sliding && spd(&k) > on - HU(6.0f) - HU(200.0f) / hz, name, "forward pushes along the slide once the view faces it", "turned", hz, spd(&k));
        k = s;
        tick(&k, keys(0.0f, 0.0f, 1, PI_F));
        run(&k, keys(-1.0f, 0.0f, 1, PI_F), 0.2f);
        check_f(spd(&k) < on - HU(40.0f), name, "back pressed anew then brakes", "turned", hz, spd(&k));
        /* A side key steers to the side the player sees */
        begin(&s, k_presets[g], hz, 1);
        slide_out(&s, -1.0f, 0.0f, 0.1f, 0.0f);
        run(&s, keys(-1.0f, 1.0f, 1, 0.0f), 0.3f);
        check_f(s.st.sliding && s.st.vel[0] > HU(5.0f) && s.st.vel[1] < 0.0f, name, "right steers right", "back", hz, s.st.vel[0]);
    }
}

static void test_no_start(void) {
    for (int g = 0; g < 2; ++g) for (int h = 0; h < 4; ++h) {
        const float hz = k_rates[h];
        const char* name = qm_preset_name(k_presets[g]);
        sim_t s;
        begin(&s, k_presets[g], hz, 1);
        run(&s, keys(0.0f, 0.0f, 1, 0.0f), 0.2f);
        CHECK(!s.st.sliding, "standing just crouches");
        begin(&s, k_presets[g], hz, 1);
        tick(&s, keys(-1.0f, 0.0f, 1, 0.0f));
        run(&s, keys(-1.0f, 0.0f, 1, 0.0f), 0.5f);
        check_f(!s.st.sliding && near(spd(&s), HU(80.0f), HU(1.0f)), name, "from standing: crouch walk", "back", hz, spd(&s));
        begin(&s, k_presets[g], hz, 1);
        run(&s, keys(-0.6f, 0.0f, 0, 0.0f), 0.5f);
        tick(&s, keys(-0.6f, 0.0f, 1, 0.0f));
        check_f(!s.st.sliding, name, "creeping on the stick", "back", hz, spd(&s));
        begin(&s, k_presets[g], hz, 1);
        run(&s, keys(1.0f, 0.0f, 0, 0.0f), 0.5f);
        tick(&s, keys(-1.0f, 0.0f, 1, 0.0f));
        check_f(!s.st.sliding, name, "pulling back against the run", "back", hz, spd(&s));
        /* Held crouch never starts a second slide */
        begin(&s, k_presets[g], hz, 1);
        slide_out(&s, -1.0f, 0.0f, 4.0f, 0.0f);
        CHECK(!s.st.sliding && near(spd(&s), HU(80.0f), HU(1.0f)), "a slide that ran out leaves a crouch walk");
    }
}

static void test_cooldown(void) {
    for (int g = 0; g < 2; ++g) for (int h = 0; h < 4; ++h) for (int free_boost = 0; free_boost < 2; ++free_boost) {
        const float hz = k_rates[h];
        const char* name = qm_preset_name(k_presets[g]);
        sim_t s;
        begin(&s, k_presets[g], hz, 1);
        s.p.slide_no_cooldown = free_boost;
        slide_out(&s, -1.0f, 0.0f, 0.2f, 0.0f);
        run(&s, keys(-1.0f, 0.0f, 0, 0.0f), 0.5f);
        const float ran = spd(&s);
        tick(&s, keys(-1.0f, 0.0f, 1, 0.0f));
        const float gain = spd(&s) - ran;
        check_f(s.st.sliding && (free_boost ? gain > HU(130.0f) : gain < 0.0f), name, free_boost ? "no cooldown: boosts again" : "game cooldown: slides without a boost", "back", hz, spd(&s));
        run(&s, keys(-1.0f, 0.0f, 0, 0.0f), 2.1f);
        tick(&s, keys(-1.0f, 0.0f, 1, 0.0f));
        check_f(s.st.slide_boost_given > HU(130.0f), name, "after 2 s it boosts", "back", hz, spd(&s));
        /* Backward slides stay under the cap */
        begin(&s, k_presets[g], hz, 1);
        s.p.slide_no_cooldown = free_boost;
        s.st.vel[1] = -HU(380.0f);
        tick(&s, keys(-1.0f, 0.0f, 1, 0.0f));
        check_f(s.st.sliding && spd(&s) < HU(400.5f), name, "boost cap", "back", hz, spd(&s));
    }
}

static void test_jump_and_landing(void) {
    for (int g = 0; g < 2; ++g) for (int h = 0; h < 4; ++h) for (int turned = 0; turned < 2; ++turned) {
        const float hz = k_rates[h], yaw = turned ? PI_F : 0.0f;
        const char* name = qm_preset_name(k_presets[g]);
        sim_t s;
        begin(&s, k_presets[g], hz, 1);
        slide_out(&s, -1.0f, 0.0f, 0.45f, yaw);
        const float before = spd(&s);
        ctl_t c = keys(-1.0f, 0.0f, 1, yaw);
        c.jump = 1;
        tick(&s, c);
        check_f(s.st.slide_jumped && s.st.vel[1] <= -before + HU(3.0f), name, "slide jump keeps the speed", turned ? "turned" : "back", hz, spd(&s));
        const float left = spd(&s);
        /* Landing with crouch held slides on, whatever the view */
        c.jump = 0;
        int again = 0;
        for (int i = 0; i < (int)(1.2f * hz) && !again; ++i) {
            tick(&s, c);
            again = s.st.slide_started;
        }
        check_f(again && s.st.vel[1] < -left + HU(12.0f), name, "and lands in a slide", turned ? "turned" : "back", hz, spd(&s));
        if (turned) { /* on foot, and with the key pressed anew in the air, back is where the view says */
            sim_t k = s;
            run(&k, keys(-1.0f, 0.0f, 0, yaw), 0.5f);
            check_f(k.st.vel[1] > HU(165.0f), name, "on foot the key follows the view", "turned", hz, k.st.vel[1]);
        }
        if (hz == 120.0f && !turned) printf("  %s: slide jump back leaves at %.0f units/s\n", name, (double)(left / 0.0254f));
    }
}

/* Down a 20 degree slope toward -Y, and lean */
static void test_slope_and_lean(void) {
    for (int g = 0; g < 2; ++g) {
        const char* name = qm_preset_name(k_presets[g]);
        float ref = 0.0f;
        for (int h = 3; h >= 0; --h) {
            const float hz = k_rates[h];
            float end[2];
            for (int back = 0; back < 2; ++back) {
                sim_t s;
                begin(&s, k_presets[g], hz, back);
                s.st.vel[1] = -HU(220.0f);
                for (int i = 0; i < (int)(1.5f * hz + 0.5f); ++i) {
                    qm_input_t in;
                    memset(&in, 0, sizeof(in));
                    in.dt_sec = s.dt;
                    in.wish_forward = back ? -1.0f : 1.0f;
                    in.cam_yaw_rad = (back ? 0.0f : PI_F) + (back ? 3.0f * (float)i / hz : 0.0f); /* the view swings round too */
                    in.crouch_held = in.on_ground = 1;
                    in.slope_normal[1] = -sinf(0.349f);
                    in.slope_normal[2] = cosf(0.349f);
                    qm_step(&s.p, &in, &s.st, &s.st);
                }
                end[back] = s.st.sliding ? -s.st.vel[1] : 0.0f;
            }
            check_f(end[1] > HU(330.0f) && near(end[0], end[1], HU(1.0f)), name, "downhill as fast as forward", "back", hz, end[1]);
            if (h == 3) ref = end[1];
            check_f(near(end[1], ref, HU(8.0f)), name, "downhill, same at every rate", "back", hz, end[1]);
            if (h == 2) printf("  %s: 1.5 s down 20 degrees backwards: %.0f units/s\n", name, (double)(end[1] / 0.0254f));

            sim_t s;
            begin(&s, k_presets[g], hz, 1);
            slide_out(&s, -1.0f, 0.0f, 0.4f, 0.0f);
            check_f(fabsf(s.st.view_roll_deg) < 0.01f, name, "level looking straight back along the slide", "back", hz, 0.0f);
            /* The head tips away from where the slide goes: to the left while it goes to the right */
            begin(&s, k_presets[g], hz, 1);
            slide_out(&s, 0.0f, 1.0f, 0.4f, 0.0f);
            const float right = s.st.view_roll_deg;
            begin(&s, k_presets[g], hz, 1);
            slide_out(&s, 0.0f, -1.0f, 0.4f, 0.0f);
            check_f(right < -5.0f && right > -15.1f && near(right, -s.st.view_roll_deg, 0.01f), name, "leans away from a sideways slide", "right", hz, 0.0f);
            /* Turning the view through a backward slide sweeps the lean without a jump, back to level on the other side */
            begin(&s, k_presets[g], hz, 1);
            slide_out(&s, -1.0f, 0.0f, 0.2f, 0.0f);
            float last = s.st.view_roll_deg, step = 0.0f, most = 0.0f;
            const int n = (int)(0.5f * hz);
            for (int i = 1; i <= n; ++i) {
                tick(&s, keys(-1.0f, 0.0f, 1, PI_F * (float)i / (float)n));
                step = fmaxf(step, fabsf(s.st.view_roll_deg - last));
                last = s.st.view_roll_deg;
                most = fmaxf(most, fabsf(last));
            }
            check_f(most > 5.0f && fabsf(last) < 0.2f && step < 0.25f * most + 45.0f / hz, name, "lean sweeps while turning round", "back", hz, 0.0f);
        }
    }
}

/* Other presets, and forward slides with the option on */
static void test_neutral(void) {
    for (int id = 0; id < QM_PRESET_COUNT; ++id) for (int h = 0; h < 4; ++h) {
        const int ours = id == QM_PRESET_TITANFALL2 || id == QM_PRESET_APEX_LEGENDS;
        sim_t a, b;
        begin(&a, (qm_preset_id_t)id, k_rates[h], 0);
        CHECK(a.p.slide_any_direction == 0, "every preset has it off");
        begin(&b, (qm_preset_id_t)id, k_rates[h], 1);
        int same = 1;
        for (int i = 0; i < (int)(3.0f * k_rates[h]); ++i) {
            const float t = (float)i / k_rates[h];
            ctl_t c = keys(ours ? 1.0f : cosf(2.0f * t), ours ? 0.0f : sinf(3.0f * t), fmodf(t, 1.0f) > 0.6f, ours ? 0.0f : t);
            c.jump = !ours && fmodf(t, 0.9f) < 0.05f;
            tick(&a, c);
            tick(&b, c);
            same = same && memcmp(a.st.vel, b.st.vel, sizeof(a.st.vel)) == 0 && memcmp(a.st.pos, b.st.pos, sizeof(a.st.pos)) == 0 && a.st.sliding == b.st.sliding;
        }
        CHECK(same, ours ? "a forward sprint slide with a steady view is the same" : "the option does nothing in the other presets");
    }
}

int main(void) {
    test_starts();
    test_brakes_and_steers();
    test_no_start();
    test_cooldown();
    test_jump_and_landing();
    test_slope_and_lean();
    test_neutral();
    if (g_failures) {
        fprintf(stderr, "%d of %d any-direction slide checks failed\n", g_failures, g_checks);
        return 1;
    }
    printf("All %d any-direction slide checks passed.\n", g_checks);
    return 0;
}
