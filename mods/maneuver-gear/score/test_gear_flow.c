// SPDX-License-Identifier: MIT
/* The flow score: first with made-up flights, then with scripted players in the practice town. With --table and a preset: what each
   style scores there, about a minute for one. */
#include "gear_flow.h"
#include "practice_traffic.h"
#define FL_PILOT_ONLY
#include "flight.h"

#include <stdio.h>
#include <stdlib.h>

static int g_pass, g_fail;
#define CHECK(cond, ...)                     \
    do {                                     \
        if (cond) ++g_pass;                  \
        else { ++g_fail; printf("[FAIL] line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } \
    } while (0)

/* ---- Made-up flights ---- */

typedef struct fake { mg_params_t p; mg_state_t s; gm_state_t m; gf_state_t f; int moves, levels, bests, ends; } fake_t;

static void fake_init(fake_t* k, float share) { /* Flies at this share of the top speed */
    memset(k, 0, sizeof *k);
    mg_params_defaults(MG_PRESET_FLOW, &k->p);
    mg_state_init(&k->s);
    gm_state_init(&k->m);
    gf_reset(&k->f);
    k->s.vel[1] = share * k->p.top_speed;
}

static void tick(fake_t* k, int hits, float dt) {
    gf_step(&k->p, &k->f, &k->s, &k->m, hits, dt);
    k->moves += (k->f.events & GF_EVENT_MOVE) != 0;
    k->levels += (k->f.events & GF_EVENT_LEVEL) != 0;
    k->bests += (k->f.events & GF_EVENT_BEST) != 0;
    k->ends += (k->f.events & GF_EVENT_END) != 0;
    k->s.events = k->m.events = 0;
    k->s.hook[0].events = k->s.hook[1].events = 0;
}

static void wait(fake_t* k, float seconds, float fps) {
    int i, n = (int)(seconds * fps + 0.5f);
    for (i = 0; i < n; ++i) tick(k, 0, 1.0f / fps);
}

static void cable(fake_t* k, int side, float seconds, float fps, mg_release_t how) {
    mg_hook_t* h = &k->s.hook[side];
    int i, n = (int)(seconds * fps + 0.5f);
    h->phase = MG_HOOK_ATTACHED;
    h->events = MG_HOOK_CAUGHT;
    for (i = 0; i < n; ++i) { h->time = (float)(i + 1) / fps; tick(k, 0, 1.0f / fps); }
    h->phase = MG_HOOK_READY;
    h->events = MG_HOOK_RELEASED;
    h->release = how;
}

static void act(fake_t* k, gf_move_t m, float fps) { /* Takes half a second and a frame, whatever it is */
    if (m == GF_HOOK || m == GF_RELEASE) {
        cable(k, 0, 0.5f, fps, m == GF_RELEASE ? MG_RELEASE_BUTTON : MG_RELEASE_GONE);
        tick(k, 0, 1.0f / fps);
        return;
    }
    if (m == GF_TOW) {
        k->m.towed_by = 7;
        wait(k, 0.6f, fps);
        k->m.towed_by = 0;
        return;
    }
    wait(k, 0.5f, fps);
    if (m == GF_KICK) k->s.events = MG_EVENT_WALL_KICK;
    if (m == GF_TAP) k->m.events = GM_EVENT_TAP_BOOST;
    if (m == GF_RUSH) k->m.events = GM_EVENT_RUSH_JUMP;
    if (m == GF_EDGE) k->m.events = GM_EVENT_EDGE;
    tick(k, m == GF_SLASH, 1.0f / fps);
}

static void test_moves(void) {
    int m;
    fake_t k;
    for (m = 0; m < GF_MOVES; ++m) {
        fake_init(&k, 0.6f);
        act(&k, (gf_move_t)m, 60.0f);
        CHECK((int)k.f.move == m && k.f.score > 0 && gf_combo(&k.f) == 1 && k.moves == (m == GF_RELEASE ? 2 : 1), "%s counts once (%d moves, %d points)", gf_move_name((gf_move_t)m), k.moves, k.f.score);
        fake_init(&k, 0.05f);
        if (m == GF_TOW) continue; /* A vehicle is fast enough */
        act(&k, (gf_move_t)m, 60.0f);
        CHECK(!k.moves && k.f.score == 0, "%s at a crawl does not", gf_move_name((gf_move_t)m));
    }
    fake_init(&k, 0.6f); /* Both hooks together */
    k.s.hook[1].phase = MG_HOOK_ATTACHED;
    k.s.hook[1].time = 0.02f;
    for (m = 0; m < 60; ++m) {
        k.s.hook[0].phase = MG_HOOK_ATTACHED;
        k.s.hook[0].time = (float)m / 60.0f;
        k.s.hook[1].time = (float)m / 60.0f + 0.02f;
        tick(&k, 0, 1.0f / 60.0f);
    }
    CHECK(k.moves == 1, "two hooks at once are one move");
    k.s.hook[0].phase = MG_HOOK_READY;
    k.s.hook[0].events = MG_HOOK_RELEASED;
    k.s.hook[0].release = MG_RELEASE_BUTTON;
    tick(&k, 0, 1.0f / 60.0f);
    CHECK(k.moves == 1, "and letting go of only one is none");
    fake_init(&k, 0.6f); /* A tap catches too, for a moment */
    cable(&k, 0, 0.1f, 60.0f, MG_RELEASE_BUTTON);
    k.m.events = GM_EVENT_TAP_BOOST;
    tick(&k, 0, 1.0f / 60.0f);
    CHECK(k.moves == 1 && k.f.move == GF_TAP, "a tap is only a tap boost");
    fake_init(&k, 0.6f);
    cable(&k, 0, 0.5f, 60.0f, MG_RELEASE_BUTTON);
    k.s.events = MG_EVENT_WALL_KICK;
    tick(&k, 0, 1.0f / 60.0f);
    CHECK(k.moves == 2 && k.f.move == GF_KICK, "a kick off the cable is no release as well");
    fake_init(&k, 0.6f);
    gf_step(&k.p, &k.f, &k.s, NULL, 0, 0.1f);
    CHECK(k.f.score == 0, "works without the moves");
}

static const gf_move_t k_mix[8] = {GF_HOOK, GF_KICK, GF_RELEASE, GF_RUSH, GF_TAP, GF_EDGE, GF_TOW, GF_RUSH};

static void test_variety(void) {
    int m, i;
    fake_t mixed;
    fake_init(&mixed, 0.6f);
    for (i = 0; i < 40; ++i) act(&mixed, k_mix[i % 8], 60.0f);
    CHECK(gf_combo(&mixed.f) == GF_COMBO_MAX && mixed.ends == 0 && mixed.levels == 4, "a mix reaches the full combo (x%d, %d levels)", gf_combo(&mixed.f), mixed.levels);
    for (m = 0; m < GF_MOVES; ++m) {
        fake_t k;
        fake_init(&k, 0.6f);
        for (i = 0; i < 40; ++i) act(&k, (gf_move_t)m, 60.0f);
        CHECK(mixed.f.score > 25 * k.f.best, "the same time of %s only is worth little: %d against %d", gf_move_name((gf_move_t)m), k.f.best, mixed.f.score);
        CHECK(m == GF_RELEASE || k.ends > 0, "and does not keep a combo");
        CHECK(k.f.points < 100, "the last one brought %d", k.f.points); /* A fresh one in the mix: over a thousand */
    }
    { /* Two in turn */
        fake_t k;
        fake_init(&k, 0.6f);
        for (i = 0; i < 40; ++i) act(&k, i % 2 ? GF_KICK : GF_EDGE, 60.0f);
        CHECK(mixed.f.score > 12 * k.f.best, "two in turn: %d against %d", k.f.best, mixed.f.score);
    }
    { /* The same mix, slowly */
        fake_t k;
        fake_init(&k, 0.25f);
        for (i = 0; i < 40; ++i) act(&k, k_mix[i % 8], 60.0f);
        CHECK(mixed.f.score > k.f.score && k.f.score > 0, "speed pays: %d against %d", mixed.f.score, k.f.score);
    }
}

static void test_fade(void) {
    int i;
    float fast, slow;
    fake_t k;
    fake_init(&k, 0.6f);
    for (i = 0; i < 24; ++i) act(&k, k_mix[i % 8], 60.0f);
    {
        const fake_t top = k;
        const int score = k.f.score;
        CHECK(gf_combo(&k.f) == GF_COMBO_MAX, "starts at the top");
        for (fast = 0.0f; k.f.combo > 0.0f && fast < 60.0f; fast += 0.1f) wait(&k, 0.1f, 60.0f);
        CHECK(k.ends == 1 && k.f.last_score == score && k.f.score == 0 && k.f.best == score, "the run ends by itself and keeps its score");
        k = top;
        k.s.vel[1] = 0.0f;
        k.s.on_ground = 1;
        wait(&k, 1.0f, 60.0f);
        CHECK(gf_combo(&k.f) == GF_COMBO_MAX && k.f.left > 1.0f && k.f.left < top.f.left - 2.0f, "a second of standing costs only time (%.1f s left)", k.f.left);
        wait(&k, 2.0f, 60.0f);
        CHECK(gf_combo(&k.f) < GF_COMBO_MAX && gf_combo(&k.f) >= 6 && k.f.score == score, "after three some of the combo is gone, but no points (x%d)", gf_combo(&k.f));
        {
            const int left = gf_combo(&k.f);
            k.s.vel[1] = 0.6f * k.p.top_speed;
            k.s.on_ground = 0;
            act(&k, GF_EDGE, 60.0f);
            CHECK(gf_combo(&k.f) >= left - 1 && k.f.left > 2.0f && k.ends == 0, "and one good move saves the rest (x%d, %.1f s)", gf_combo(&k.f), k.f.left);
        }
        k = top;
        k.s.vel[1] = 0.0f;
        for (slow = 0.0f; k.f.combo > 0.0f && slow < 60.0f; slow += 0.1f) wait(&k, 0.1f, 60.0f);
    }
    CHECK(slow > 5.0f && slow < 9.0f && fast > 2.0f * slow, "standing drains a full combo in %.1f s, flying on without moves in %.1f s", slow, fast);
}

static void test_frame_rates(void) {
    static const float fps[4] = {30.0f, 60.0f, 144.0f, 240.0f};
    int score[4], i, n;
    float combo[4], left[4];
    for (n = 0; n < 4; ++n) {
        fake_t k;
        fake_init(&k, 0.4f);
        for (i = 0; i < 20; ++i) act(&k, k_mix[(i * 3) % 8], fps[n]);
        k.s.vel[1] = 0.0f;
        wait(&k, 4.0f, fps[n]);
        score[n] = k.f.score;
        combo[n] = k.f.combo;
        left[n] = k.f.left;
        CHECK(abs(score[n] - score[0]) <= score[0] / 100 && fabsf(combo[n] - combo[0]) < 0.12f && fabsf(left[n] - left[0]) < 0.1f,
              "%.0f fps: %d points, combo %.2f, %.2f s; at 30: %d, %.2f, %.2f", fps[n], score[n], combo[n], left[n], score[0], combo[0], left[0]);
    }
}

static void test_best(void) {
    int i;
    fake_t k;
    fake_init(&k, 0.6f);
    for (i = 0; i < 6; ++i) act(&k, k_mix[i], 60.0f);
    CHECK(k.f.best == k.f.score && k.bests == 0, "the first best is no news");
    gf_reset(&k.f);
    CHECK(k.f.score == 0 && k.f.combo == 0.0f && k.f.best > 0, "a new run keeps it");
    {
        const int saved = k.f.best; /* What a host would write and read back */
        fake_init(&k, 0.6f);
        k.f.best = saved;
        for (i = 0; i < 5; ++i) act(&k, k_mix[i], 60.0f);
        CHECK(k.bests == 0 && k.f.best == saved, "not passed yet");
        for (; i < 12; ++i) act(&k, k_mix[i % 8], 60.0f);
        CHECK(k.bests == 1 && k.f.best == k.f.score && k.f.best > saved, "passed, and told once");
    }
    k.f.score = k.f.best = GF_SCORE_MAX - 5;
    act(&k, GF_EDGE, 60.0f);
    CHECK(k.f.score == GF_SCORE_MAX && k.f.best == GF_SCORE_MAX, "it cannot overflow");
}

static void test_bad_input(void) {
    fake_t k, was;
    fake_init(&k, 0.6f);
    act(&k, GF_KICK, 60.0f);
    was = k;
    k.s.events = MG_EVENT_WALL_KICK;
    gf_step(&k.p, &k.f, &k.s, &k.m, 0, 0.0f);
    gf_step(&k.p, &k.f, &k.s, &k.m, 0, NAN);
    gf_step(NULL, &k.f, &k.s, &k.m, 0, 0.1f);
    CHECK(k.f.score == was.f.score && k.f.left == was.f.left && k.f.events == 0, "no time, no points");
    k.s.vel[0] = NAN;
    gf_step(&k.p, &k.f, &k.s, &k.m, 0, 0.1f);
    CHECK(isfinite(k.f.combo) && isfinite(k.f.left) && k.f.score == was.f.score, "a broken speed counts as none");
}

/* ---- Scripted players ---- */

typedef enum style { ST_STAND, ST_TAPS, ST_KICKS, ST_RUSH, ST_BOTH, ST_SWING, ST_AUTO, ST_AUTO_JUMPS, ST_MIXED, ST_COUNT } style_t;
static const char* const k_style[ST_COUNT] = {"Stands on the roof", "Tap boosts only", "Wall kicks only", "Rush jumps only", "Holds both hooks", "Swings: hook, let go, hook",
                                              "Automatic hooks, only steers", "Automatic hooks, kicks and rush jumps", "Mixes everything"};

typedef struct flown { int best, runs, moves, kind[GF_MOVES], top; float speed; } flown_t;

static flown_t fly(const fl_world_t* w, mg_preset_id_t preset, style_t style, float seconds, float fps, int start, int score) {
    flown_t r;
    fl_pilot_t pilot;
    mg_params_t p;
    gm_params_t d;
    mg_state_t s;
    gm_state_t m;
    gf_state_t f;
    mg_input_t in;
    gm_vehicle_t car[PV_COUNT];
    gm_traffic_t traffic = {car, PV_COUNT};
    float clock = 0.0f, tap = 0.0f, since_tap = 0.0f, since_kick = 9.0f, low = 0.0f, tow = 0.0f;
    const float dt = 1.0f / fps;
    int i, n = (int)(seconds * fps), jump = 0;
    memset(&r, 0, sizeof r);
    memset(&pilot, 0, sizeof pilot);
    memset(&in, 0, sizeof in);
    memset(&f, 0, sizeof f);
    mg_params_defaults(preset, &p);
    gm_params_defaults(&d);
    mg_state_init(&s);
    gm_state_init(&m);
    gf_reset(&f);
    pilot.style = style == ST_AUTO || style == ST_AUTO_JUMPS ? FL_AUTO : style == ST_BOTH ? FL_AGAIN : FL_GOOD;
    s.pos[0] = PT_START_X + 0.7f * (float)start;
    s.pos[1] = PT_START_Y + 8.0f;
    s.pos[2] = PT_START_Z + 0.05f;
    in.raycast = fl_ray;
    in.raycast_ctx = (void*)w;
    in.on_ground = -1;
    in.auto_release = style == ST_BOTH;
    for (i = 0; i < n; ++i) {
        const int was[2] = {in.hook_held[0], in.hook_held[1]}, gas = in.gas_held, free_ = s.hook[0].phase == MG_HOOK_READY && s.hook[1].phase == MG_HOOK_READY;
        int k;
        for (k = 0; k < PV_COUNT; ++k) pv_vehicle(k, clock, &car[k]);
        memcpy(in.pos, s.pos, sizeof in.pos);
        memcpy(in.vel, s.vel, sizeof in.vel);
        in.dt_sec = dt;
        jump = 0;
        fl_steer(&pilot, &p, &s, dt, &in);
        since_tap += dt;
        since_kick += dt;
        low += dt;
        if (style == ST_STAND) { in.wish_forward = 0.0f; in.jump_pressed = in.gas_held = in.reel_held = in.hook_held[0] = in.hook_held[1] = 0; }
        if (style == ST_TAPS || style == ST_KICKS || style == ST_RUSH) in.hook_held[0] = in.hook_held[1] = in.reel_held = 0;
        if (style == ST_KICKS || style == ST_RUSH) in.gas_held = s.gas > 0.3f && (style == ST_RUSH || s.vel[2] < 4.0f);
        if (style == ST_RUSH) jump = in.jump_pressed = s.on_ground;
        if (style == ST_KICKS && m.kick_ready) in.jump_pressed = 1;
        if (style == ST_KICKS) in.cam_yaw_rad += 0.9f * dt * sinf(0.7f * clock); /* Into the walls now and then */
        if (style == ST_AUTO_JUMPS && m.kick_ready && since_kick > 2.5f) { in.jump_pressed = 1; since_kick = 0.0f; }
        if (style == ST_MIXED) {
            if (m.kick_ready && since_kick > 2.5f && !m.towed_by) { /* A kick, also off the cable */
                in.jump_pressed = 1;
                in.hook_held[0] = in.hook_held[1] = in.reel_held = 0;
                since_kick = 0.0f;
            }
            if (low > 11.0f && !m.towed_by) { /* Down to the street, for a few jumps along it and a vehicle */
                float near_ = 40.0f;
                in.hook_held[0] = in.hook_held[1] = in.reel_held = 0;
                in.crouch_held = !s.on_ground && s.ground_gap > 6.0f;
                in.gas_held = !in.crouch_held && s.gas > 0.5f;
                for (k = 0; k < PV_COUNT && s.pos[2] < 15.0f; ++k) {
                    const float x = car[k].pos[0] - s.pos[0], y = car[k].pos[1] - s.pos[1], far = hypotf(x, y);
                    if (far >= near_ || (x * s.vel[0] + y * s.vel[1]) < 0.0f) continue;
                    near_ = far;
                    in.cam_yaw_rad = atan2f(-x, y);
                    in.cam_pitch_rad = atan2f(1.0f - s.pos[2] - MG_BODY_HEIGHT, far);
                }
                if (m.aim_vehicle && m.chain > 0) in.hook_held[0] = 1;
                if (low > 17.0f) { low = 0.0f; since_tap = 9.0f; }
            } else {
                in.crouch_held = 0;
            }
            if (m.towed_by) { /* Along for a second, then off with a jump */
                tow += dt;
                in.hook_held[0] = 1;
                in.hook_held[1] = in.jump_pressed = 0;
                if (tow > 1.0f) { in.jump_pressed = 1; low = 0.0f; }
            } else {
                tow = 0.0f;
            }
        }
        if ((style == ST_TAPS || (style == ST_MIXED && low < 10.0f && since_tap > 5.0f)) && free_ && tap <= 0.0f && gm_tap_ready(&d, &p, &m) >= 1.0f) { tap = 0.1f; since_tap = 0.0f; }
        if (tap > 0.0f) { in.hook_held[0] = 1; in.hook_held[1] = 0; tap -= dt; }
        else if (style == ST_MIXED && since_tap < 0.6f) in.hook_held[0] = in.hook_held[1] = 0;
        for (k = 0; k < 2; ++k) in.hook_pressed[k] = in.hook_held[k] && !was[k];
        in.gas_pressed = in.gas_held && !gas;
        gm_step(&d, &p, &in, jump || in.jump_pressed, &traffic, &m, &s, &s);
        in.cam_yaw_rad += s.camera_yaw_delta_rad;
        clock += dt;
        r.speed += s.speed / (float)n;
        if (!score) continue;
        {
            const mg_state_t before = s;
            const gm_state_t extra = m;
            gf_step(&p, &f, &s, &m, 0, dt);
            if (memcmp(&before, &s, sizeof s) != 0 || memcmp(&extra, &m, sizeof m) != 0) ++g_fail;
        }
        r.top = r.top > gf_combo(&f) ? r.top : gf_combo(&f);
        r.runs += (f.events & GF_EVENT_END) != 0;
        if (f.events & GF_EVENT_MOVE) { ++r.moves; ++r.kind[f.move]; }
    }
    r.best = f.best;
    return r;
}

static int by_size(const void* a, const void* b) { return *(const int*)a - *(const int*)b; }

static int middle(const fl_world_t* w, mg_preset_id_t preset, style_t style, int flights, float seconds, flown_t* sum) { /* The middle best of a few flights */
    int best[5], i, k;
    memset(sum, 0, sizeof *sum);
    for (i = 0; i < flights; ++i) {
        const flown_t r = fly(w, preset, style, seconds, 60.0f, i - 2, 1);
        best[i] = r.best;
        sum->runs += r.runs;
        sum->moves += r.moves;
        sum->speed += r.speed / (float)flights;
        sum->top = sum->top > r.top ? sum->top : r.top;
        for (k = 0; k < GF_MOVES; ++k) sum->kind[k] += r.kind[k];
    }
    qsort(best, (size_t)flights, sizeof best[0], by_size);
    return best[flights / 2];
}

static void test_players(const fl_world_t* w, int only, int table) {
    int style, preset, k;
    for (preset = 0; preset < MG_PRESET_COUNT; ++preset) {
        int best[ST_COUNT];
        if (preset != only) continue;
        for (style = 0; style < ST_COUNT; ++style) {
            flown_t r;
            best[style] = middle(w, (mg_preset_id_t)preset, (style_t)style, table ? 5 : 3, table ? 120.0f : 45.0f, &r);
            if (!table) continue;
            printf("%-9s %-38s best %7d  top x%-2d  runs %3d  %3.0f m/s  ", mg_preset_name((mg_preset_id_t)preset), k_style[style], best[style], r.top, r.runs, r.speed);
            for (k = 0; k < GF_MOVES; ++k) if (r.kind[k]) printf(" %s %d", gf_move_name((gf_move_t)k), r.kind[k]);
            printf("\n");
            fflush(stdout);
        }
        CHECK(best[ST_STAND] == 0, "standing brings nothing");
        for (style = 0; style < ST_MIXED; ++style) CHECK(2 * best[ST_MIXED] > 3 * best[style], "%s: mixed %d beats '%s' %d", mg_preset_name((mg_preset_id_t)preset), best[ST_MIXED], k_style[style], best[style]);
    }
    if (table) return;
    { /* The flight is the same with and without it */
        const flown_t a = fly(w, MG_PRESET_FLOW, ST_MIXED, 30.0f, 60.0f, 0, 1), b = fly(w, MG_PRESET_FLOW, ST_MIXED, 30.0f, 60.0f, 0, 0);
        CHECK(a.speed == b.speed, "scoring changes nothing about the flight");
    }
}

int main(int argc, char** argv) {
    static fl_world_t town;
    town.count = pt_build(town.box);
    if (argc > 1) {
        mg_preset_id_t only = MG_PRESET_FLOW;
        if (argc > 2) mg_preset_from_name(argv[2], &only);
        test_players(&town, only, 1);
        return g_fail != 0;
    }
    test_moves();
    test_variety();
    test_fade();
    test_frame_rates();
    test_best();
    test_bad_input();
    test_players(&town, MG_PRESET_FLOW, 0);
    printf("gear_flow: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail != 0;
}
