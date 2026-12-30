/* Unit tests for qm_tune: the list, both ends of every setting in every preset, and changes in the middle of a move. */
#include "test_pilot_world.h"
#include "qm_tune.h"

static const float kHz[2] = {30.0f, 240.0f};

static int finite_state(const qm_state_t *s) {
    int ok = isfinite(s->view_roll_deg) && fabsf(s->view_roll_deg) < 90.0f;
    for (int i = 0; i < 3; ++i) ok &= isfinite(s->pos[i]) && isfinite(s->vel[i]) && fabsf(s->vel[i]) < 2000.0f;
    return ok;
}

/* Runs, jumps, slides and wall runs along two walls. Returns 0 at the first number that is not sane. */
static int workout(sim_t *s, float sec, unsigned *r) {
    const int n = (int)(sec / s->dt);
    for (int i = 0; i < n; ++i) {
        const float t = (float)i * s->dt, a = fmodf(t, 0.7f), b = fmodf(t, 1.9f);
        if (r && i % 4 == 0) {
            *r = *r * 1664525u + 1013904223u;
            const int id = (int)((*r >> 8) % QMT_COUNT);
            const qmt_setting *k = qmt_info(id);
            qmt_set(&s->p, id, k->lo + (k->hi - k->lo) * (float)(*r >> 24) / 255.0f);
        }
        ctl_t c = {0};
        c.f = 1.0f;
        c.r = b < 0.9f ? 0.6f : -0.4f;
        c.yaw = 0.3f * sinf(t);
        c.sprint = 1;
        c.jump = a > 0.45f && a < 0.5f;
        c.crouch = b > 1.3f;
        tick(s, c);
        if (!finite_state(&s->st)) return 0;
        if (fabsf(s->st.pos[1]) > 900.0f || fabsf(s->st.pos[0]) > 50.0f) s->st.pos[0] = s->st.pos[1] = 0.0f;
    }
    return 1;
}

static void world_of(sim_t *s, float hz) {
    sim_init(s, hz);
    add_wall(s, -1.0f, 0.0f, -1.5f, -1000.0f, 1000.0f);
    add_wall(s, 1.0f, 0.0f, -1.5f, -1000.0f, 1000.0f);
}

int main(void) {
    char msg[200];
    for (int i = 0; i < QMT_COUNT; ++i) {
        const qmt_setting *s = qmt_info(i);
        CHECK(s && s->key && s->label && s->format && s->help && s->hi > s->lo, "a complete entry");
        for (int k = 0; k < i; ++k) CHECK(strcmp(s->key, qmt_info(k)->key) != 0, s->key);
    }
    CHECK(qmt_info(-1) == NULL && qmt_info(QMT_COUNT) == NULL, "bad ids");

    for (int preset = 0; preset < QM_PRESET_COUNT; ++preset) {
        qm_params_t raw, base, wall;
        qm_preset_defaults((qm_preset_id_t)preset, &raw);
        qmt_base((qm_preset_id_t)preset, 0, &base);
        qmt_base((qm_preset_id_t)preset, 1, &wall);
        CHECK(qmt_used(&wall, QMT_CROUCH_KICK) == (preset == QM_PRESET_TITANFALL2), "only the current Pilot has crouch kicks");
        CHECK(memcmp(&raw, &base, sizeof(raw)) == 0, "the base is the preset, bit for bit");
        CHECK(wall.wall_run_time_limit > 0.0f && wall.wall_run_enabled == raw.wall_run_enabled, "wall values for every preset");
        for (int i = 0; i < QMT_COUNT; ++i) {
            const qmt_setting *s = qmt_info(i);
            const float def = qmt_get(&wall, i);
            snprintf(msg, sizeof(msg), "%s %s: %f is out of %f..%f", qm_preset_key((qm_preset_id_t)preset), s->key, def, s->lo, s->hi);
            if (qmt_used(&wall, i)) CHECK(def >= s->lo && def <= s->hi, msg);
            qm_params_t p = wall;
            CHECK(!qmt_set(&p, i, NAN) && memcmp(&p, &wall, sizeof(p)) == 0, "not a number changes nothing");
            CHECK(qmt_set(&p, i, 1e9f) && qmt_get(&p, i) == s->hi && qmt_set(&p, i, -1e9f) && qmt_get(&p, i) == s->lo, s->key);
            for (int f = 0; f < 2; ++f)
                for (int end = 0; end < 2; ++end) {
                    sim_t w;
                    world_of(&w, kHz[f]);
                    w.p = wall;
                    qmt_set(&w.p, i, end ? s->hi : s->lo);
                    snprintf(msg, sizeof(msg), "%s %s %s at %.0f Hz", qm_preset_key((qm_preset_id_t)preset), s->key, end ? "high" : "low", kHz[f]);
                    CHECK(workout(&w, 6.0f, NULL), msg);
                }
        }
        for (int f = 0; f < 2; ++f) {
            for (int end = 0; end < 2; ++end) {
                sim_t w;
                world_of(&w, kHz[f]);
                w.p = wall;
                for (int i = 0; i < QMT_COUNT; ++i) qmt_set(&w.p, i, end ? qmt_info(i)->hi : qmt_info(i)->lo);
                CHECK(workout(&w, 20.0f, NULL), "all at one end");
            }
            /* Other values every few frames, then the preset again: the player still runs and jumps */
            sim_t w;
            unsigned r = 11u + (unsigned)preset;
            world_of(&w, kHz[f]);
            w.p = wall;
            CHECK(workout(&w, 60.0f, &r), "changes in the middle of a move");
            w.p = raw;
            w.w.count = 0;
            run(&w, (ctl_t){0}, 20.0f);
            snprintf(msg, sizeof(msg), "%s: comes to rest on the floor (%.2f m up, %.2f m/s)", qm_preset_key((qm_preset_id_t)preset), w.st.pos[2], spd(&w));
            CHECK(near(w.st.pos[2], 0.0f, 0.05f) && spd(&w) < 0.05f && !w.st.wall_running, msg);
            run(&w, (ctl_t){.f = 1.0f}, 3.0f);
            snprintf(msg, sizeof(msg), "%s: runs again (%.2f m/s)", qm_preset_key((qm_preset_id_t)preset), spd(&w));
            CHECK(spd(&w) > 0.8f * raw.max_speed, msg);
        }
    }
    printf("qm_tune: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
