/* test_qm_stick.c - Which stick movements count as a fresh press, and that such a press lurches exactly like a key. */

#include "qm_physics.h"
#include "qm_stick.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0, g_failures = 0;
#define CHECK(cond, ...)                                                       \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(cond)) {                                                         \
            ++g_failures;                                                      \
            fprintf(stderr, "FAIL [%s:%d]: ", __FILE__, __LINE__);             \
            fprintf(stderr, __VA_ARGS__);                                      \
            fputc('\n', stderr);                                               \
        }                                                                      \
    } while (0)

#define DEG 0.01745329f
static const int RATES[] = { 30, 60, 144, 240, 1000 };
enum { RATE_COUNT = 5 };

typedef struct { qm_stick_press_t s; float dt, deg, last_deg, last_t, t; } stick_t;

static stick_t stick_new(int hz) {
    stick_t k;
    memset(&k, 0, sizeof(k));
    k.dt = 1.0f / (float)hz;
    qm_stick_press_step(&k.s, 0, 0, k.dt);
    return k;
}

/* Clockwise from forward, as a player would say it: 0 = forward, 90 = right */
static int hold(stick_t* k, float deg, float tilt, float sec) {
    int n = 0;
    for (float t = 0; t < sec; t += k->dt) {
        k->t += k->dt;
        if (qm_stick_press_step(&k->s, tilt * sinf(deg * DEG), tilt * cosf(deg * DEG), k->dt)) {
            ++n;
            k->last_deg = deg;
            k->last_t = k->t;
        }
    }
    k->deg = deg;
    return n;
}

/* Sweep along the rim from the current direction */
static int sweep(stick_t* k, float to, float sec) {
    const float from = k->deg, start = k->t;
    int n = 0;
    while (k->t - start < sec) n += hold(k, from + (to - from) * fminf(1.0f, (k->t + k->dt - start) / sec), 1.0f, k->dt * 0.5f);
    k->deg = to;
    return n;
}

static void test_flick(void) {
    for (int r = 0; r < RATE_COUNT; ++r) {
        for (int deg = 0; deg < 360; deg += 15) {
            stick_t k = stick_new(RATES[r]);
            CHECK(hold(&k, (float)deg, 1.0f, 1.0f) == 1, "a flick to %d deg is one press at %d Hz, holding adds none", deg, RATES[r]);
            CHECK(k.last_t <= k.dt * 1.01f, "and it is immediate");
            CHECK(hold(&k, 0, 0, 0.05f) == 0 && hold(&k, (float)deg, 1.0f, 0.2f) == 1, "back to the centre and out again is a new press");
        }
        stick_t k = stick_new(RATES[r]);
        CHECK(hold(&k, 90, 0.5f, 0.5f) == 0, "a half tilt is no press");
        CHECK(hold(&k, 90, 0.7f, 0.1f) == 1 && hold(&k, 90, 0.4f, 0.1f) == 0 && hold(&k, 90, 0.7f, 0.1f) == 0, "easing off without letting go is no release");
        CHECK(hold(&k, 90, 0.0f, 0.03f) == 0 && hold(&k, 270, 0.4f, 0.03f) == 0, "the spring-back after letting go is no press");
    }
}

static void test_snap(void) {
    for (int r = 0; r < RATE_COUNT; ++r) {
        for (int turn = 90; turn <= 180; turn += 15) {
            for (int side = -1; side <= 1; side += 2) {
                for (int ms = 0; ms <= 80; ms += 20) {
                    stick_t k = stick_new(RATES[r]);
                    hold(&k, 170, 1.0f, 0.5f); /* crosses the +-180 seam */
                    const float to = 170.0f + (float)(side * turn);
                    const float t0 = k.t;
                    int n = ms ? sweep(&k, to, (float)ms * 0.001f) : 0;
                    n += hold(&k, to, 1.0f, 0.5f);
                    CHECK(n == 1, "a %d deg snap in %d ms is one press at %d Hz, got %d", side * turn, ms, RATES[r], n);
                    CHECK(fabsf(k.last_deg - to) < 40.0f, "it goes where the snap ends: %.0f for %.0f", k.last_deg, to);
                    CHECK(k.last_t - t0 <= (float)ms * 0.001f + 0.016f + 2.0f * k.dt, "within a frame or two of arriving");
                }
            }
        }
        /* Straight across the centre */
        stick_t k = stick_new(RATES[r]);
        hold(&k, 270, 1.0f, 0.3f);
        int n = 0;
        for (float x = -1.0f; x < 1.0f; x += k.dt / 0.03f) n += hold(&k, x < 0 ? 270 : 90, fabsf(x), k.dt * 0.5f);
        CHECK(n + hold(&k, 90, 1.0f, 0.3f) == 1, "left to right through the centre is one press");
    }
}

static void test_not_a_press(void) {
    for (int r = 0; r < RATE_COUNT; ++r) {
        stick_t k = stick_new(RATES[r]);
        hold(&k, 0, 1.0f, 0.2f);
        CHECK(sweep(&k, 720, 2.5f) == 0 && sweep(&k, -360, 4.0f) == 0, "slow rotation never fires at %d Hz", RATES[r]);
        CHECK(sweep(&k, -335, 0.02f) + sweep(&k, -385, 0.02f) + sweep(&k, -360, 0.02f) == 0, "a 25 deg wobble never fires");
        unsigned seed = 7;
        int n = 0;
        for (int i = 0; i < 20000; ++i) { /* noise around a held stick, around both thresholds and at rest */
            seed = seed * 1664525u + 1013904223u;
            const float a = (float)(seed >> 16 & 255) / 255.0f - 0.5f, b = (float)(seed >> 24) / 255.0f - 0.5f;
            const float tilt = i < 5000 ? 1.0f : i < 10000 ? 0.60f : i < 15000 ? 0.36f : 0.05f;
            n += qm_stick_press_step(&k.s, 0.1f * a, tilt + 0.1f * b, k.dt);
        }
        CHECK(n == 0, "stick noise fired %d times", n);
        memset(&k.s, 0, sizeof(k.s));
        CHECK(hold(&k, 90, 1.0f, 0.3f) == 0, "a stick already held when play resumes is only adopted");
        CHECK(qm_stick_press_step(&k.s, NAN, 0, k.dt) == 0 && hold(&k, 90, 1.0f, 0.1f) == 0, "bad samples are ignored");
    }
}

typedef struct { float vx, vy; int lurches; } hop_t;
typedef enum { KEYS, STICK_ON, STICK_OFF } device_t;

/* Run forward, jump, and `wait` seconds later go for `deg`; the stick also passes through the centre */
static hop_t hop(qm_preset_id_t preset, device_t dev, int hz, float wait, float deg) {
    qm_params_t p;
    qm_state_t st;
    qm_stick_press_t press;
    memset(&press, 0, sizeof(press));
    qm_preset_defaults(preset, &p);
    qm_state_init(&st, &p);
    st.vel[1] = p.max_speed;
    const float dt = 1.0f / (float)hz;
    const int go = 1 + (int)(wait * (float)hz + 0.5f), end = go + (int)(0.1f * (float)hz);
    hop_t out = { 0, 0, 0 };
    for (int i = 0; i < end; ++i) {
        const float d = i >= go ? deg * DEG : 0.0f, tilt = i == go - 1 && i > 0 ? 0.0f : 1.0f;
        qm_input_t in;
        memset(&in, 0, sizeof(in));
        in.dt_sec = dt;
        in.wish_right = tilt * sinf(d);
        in.wish_forward = tilt * cosf(d);
        in.jump_pressed = in.jump_held = i == 0;
        in.on_ground = i == 0;
        in.slope_normal[2] = 1.0f;
        const int flick = qm_stick_press_step(&press, in.wish_right, in.wish_forward, dt);
        in.move_press = dev == KEYS ? (i == go ? 1 : -1) : dev == STICK_ON && flick ? 1 : -1;
        qm_step(&p, &in, &st, &st);
        out.lurches += st.tap_strafed;
    }
    out.vx = st.vel[0];
    out.vy = st.vel[1];
    return out;
}

static void test_same_lurch_as_keys(void) {
    for (int id = 0; id < QM_PRESET_COUNT; ++id) {
        qm_params_t p;
        qm_preset_defaults((qm_preset_id_t)id, &p);
        for (int r = 0; r < 4; ++r) {
            for (int w = 1; w <= 7; ++w) {
                const float wait = 0.1f * (float)w;
                for (int deg = 30; deg <= 180; deg += 50) {
                    const hop_t key = hop((qm_preset_id_t)id, KEYS, RATES[r], wait, (float)deg);
                    const hop_t on = hop((qm_preset_id_t)id, STICK_ON, RATES[r], wait, (float)deg);
                    const hop_t off = hop((qm_preset_id_t)id, STICK_OFF, RATES[r], wait, (float)deg);
                    CHECK(memcmp(&key, &on, sizeof(key)) == 0, "%s: a flick is exactly a key press (%d deg, %.1f s)", qm_preset_name((qm_preset_id_t)id), deg, wait);
                    CHECK(off.lurches == 0, "off: the stick never lurches");
                    if (deg == 180) continue; /* late in the window, straight back has no side to turn to, as with keys */
                    CHECK(on.lurches == (p.tap_strafe_enabled && wait < p.tap_strafe_window_sec - 0.05f) || fabsf(wait - p.tap_strafe_window_sec) < 0.051f,
                          "%s: %d lurches %.1f s after the jump", qm_preset_name((qm_preset_id_t)id), on.lurches, wait);
                }
            }
        }
    }
}

int main(void) {
    test_flick();
    test_snap();
    test_not_a_press();
    test_same_lurch_as_keys();
    if (g_failures) {
        fprintf(stderr, "%d of %d stick checks failed\n", g_failures, g_checks);
        return 1;
    }
    printf("All %d stick press checks passed.\n", g_checks);
    return 0;
}
