// SPDX-License-Identifier: MIT
/* test_gear_moves.c - Tests for gear_moves.c, in the test world of flight.h. */
#include "gear_moves.h"
#include "flight.h"
#include "practice_traffic.h"

#include <stdio.h>

static int g_pass, g_fail;

#define CHECK(cond, ...)                                             \
    do {                                                             \
        if (cond) ++g_pass;                                          \
        else {                                                       \
            ++g_fail;                                                \
            printf("[FAIL] line %d: ", __LINE__);                    \
            printf(__VA_ARGS__);                                     \
            printf("\n");                                            \
        }                                                            \
    } while (0)

typedef struct rig {
    fl_world_t   w;
    gm_params_t  d;
    mg_params_t  p;
    gm_state_t   ds;
    mg_state_t   s;
    mg_input_t   in;
    gm_camera_t  cam;
    gm_vehicle_t car[PV_COUNT];
    gm_traffic_t traffic;
    int          jump_held;
    int          kicks, boosts, jumps, skids, hook_outs, edges, tows, tow_outs, caught;
    uint32_t     hook_events; /* Of the last tick */
} rig_t;

static float flat(const rig_t* r) { return hypotf(r->s.vel[0], r->s.vel[1]); }

static void add_box(rig_t* r, float x, float y, float z, float hx, float hy, float hz) {
    pt_put(r->w.box, &r->w.count, PT_TOWER, 0, x, y, z - hz, hx, hy, 2.0f * hz);
}

/* A large floor at height 0 */
static rig_t* rig(mg_preset_id_t preset, float x, float y, float z) {
    static rig_t r;
    memset(&r, 0, sizeof(r));
    gm_params_defaults(&r.d);
    mg_params_defaults(preset, &r.p);
    gm_state_init(&r.ds);
    mg_state_init(&r.s);
    gm_camera_init(&r.cam);
    r.s.pos[0] = x;
    r.s.pos[1] = y;
    r.s.pos[2] = z;
    r.in.raycast = fl_ray;
    r.in.raycast_ctx = &r.w;
    r.in.on_ground = -1;
    r.traffic.vehicle = r.car;
    add_box(&r, 0.0f, 0.0f, -5.0f, 3000.0f, 3000.0f, 5.0f);
    return &r;
}

static void street(rig_t* r) {
    int i;
    for (i = 0; i < 12; ++i) {
        add_box(r, -25.0f, 20.0f + 40.0f * (float)i, 60.0f, 10.0f, 10.0f, 60.0f);
        add_box(r, 25.0f, 20.0f + 40.0f * (float)i, 60.0f, 10.0f, 10.0f, 60.0f);
    }
}

static void tick(rig_t* r, float dt) {
    int i, k;
    memcpy(r->in.pos, r->s.pos, sizeof(r->in.pos));
    memcpy(r->in.vel, r->s.vel, sizeof(r->in.vel));
    r->in.dt_sec = dt;
    gm_step(&r->d, &r->p, &r->in, r->jump_held, &r->traffic, &r->ds, &r->s, &r->s);
    for (i = 0; i < r->traffic.count; ++i) for (k = 0; k < 3; ++k) r->car[i].pos[k] += r->car[i].vel[k] * dt;
    r->in.jump_pressed = 0;
    r->hook_events = r->s.hook[0].events | r->s.hook[1].events;
    gm_camera_step(&r->d, &r->p, &r->s, r->hook_events, r->in.cam_yaw_rad, dt, &r->cam);
    r->boosts += (r->ds.events & GM_EVENT_TAP_BOOST) != 0;
    r->jumps += (r->ds.events & GM_EVENT_RUSH_JUMP) != 0;
    r->skids += (r->ds.events & GM_EVENT_SKID) != 0;
    r->hook_outs += (r->ds.events & GM_EVENT_HOOK_OUT) != 0;
    r->tows += (r->ds.events & GM_EVENT_TOW) != 0;
    r->tow_outs += (r->ds.events & GM_EVENT_TOW_OUT) != 0;
    r->kicks += (r->s.events & MG_EVENT_WALL_KICK) != 0;
    r->edges += (r->ds.events & GM_EVENT_EDGE) != 0;
    r->caught += (r->hook_events & MG_HOOK_CAUGHT) != 0;
}

static void run(rig_t* r, float seconds, float fps) {
    int i, n = (int)(seconds * fps + 0.5f);
    for (i = 0; i < n; ++i) tick(r, 1.0f / fps);
}

static const float k_fps[3] = {30.0f, 60.0f, 144.0f};

/* ---- Settings ---- */

static void test_settings(void) {
    int n, i;
    const gm_setting_t* all = gm_settings(&n);
    gm_params_t p, usual;
    CHECK(n * sizeof(float) == sizeof(gm_params_t), "every field has a menu row (%d)", n);
    gm_params_defaults(&usual);
    for (i = 0; i < n; ++i) {
        const float v = gm_setting_get(&usual, &all[i]);
        CHECK(v >= all[i].min_value && v <= all[i].max_value, "%s = %g in range", all[i].key, v);
    }
    memset(&p, 0xFF, sizeof(p));
    gm_params_sanitize(&p);
    for (i = 0; i < n; ++i) {
        const float v = gm_setting_get(&p, &all[i]);
        CHECK(v >= all[i].min_value && v <= all[i].max_value, "%s repaired", all[i].key);
    }
    p = usual;
    p.tap_lift = 1e9f;
    gm_params_sanitize(&p);
    CHECK(p.tap_lift == 30.0f && p.rush_jump == usual.rush_jump, "one wrong value is clamped, the rest stays");
}

/* The gear itself must not change */
static void test_off_is_the_gear(void) {
    rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 30);
    mg_state_t alone;
    int i, same = 1;
    street(r);
    r->d.tap_on = r->d.rush_on = r->d.edge_on = r->d.tow_on = r->d.kick_on = 0;
    alone = r->s;
    r->in.wish_forward = 1.0f;
    for (i = 0; i < 600; ++i) {
        mg_input_t in = r->in;
        in.hook_held[0] = i % 90 < 50;
        in.hook_held[1] = i % 70 < 30;
        in.reel_held = i % 90 > 20;
        in.jump_pressed = i % 45 == 0;
        r->in = in;
        memcpy(in.pos, alone.pos, sizeof(in.pos));
        memcpy(in.vel, alone.vel, sizeof(in.vel));
        in.dt_sec = 1.0f / 60.0f;
        mg_step(&r->p, &in, &alone, &alone);
        tick(r, 1.0f / 60.0f);
        same &= !memcmp(r->s.pos, alone.pos, sizeof(alone.pos)) && !memcmp(r->s.vel, alone.vel, sizeof(alone.vel));
    }
    CHECK(same, "everything off: exactly the flight of the gear");
}

/* With both on, a flight without taps and fast landings is still the gear's */
static void test_normal_swing(void) {
    rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 60);
    mg_state_t alone;
    float apart = 0.0f;
    int i;
    street(r);
    alone = r->s;
    r->in.wish_forward = 1.0f;
    for (i = 0; i < 240; ++i) {
        mg_input_t in;
        r->in.hook_held[0] = i >= 10 && i < 80;
        r->in.hook_held[1] = i >= 90 && i < 160;
        r->in.reel_held = 1;
        in = r->in;
        memcpy(in.pos, alone.pos, sizeof(in.pos));
        memcpy(in.vel, alone.vel, sizeof(in.vel));
        in.dt_sec = 1.0f / 60.0f;
        mg_step(&r->p, &in, &alone, &alone);
        tick(r, 1.0f / 60.0f);
        apart = fmaxf(apart, hypotf(hypotf(r->s.pos[0] - alone.pos[0], r->s.pos[1] - alone.pos[1]), r->s.pos[2] - alone.pos[2]));
    }
    CHECK(r->caught == 2 && r->boosts == 0 && apart < 0.05f, "long holds swing as in the gear (%d caught, %d boosts, %.3f m apart)", r->caught, r->boosts, apart);
}

/* ---- Tap boost ---- */

static void test_tap(void) {
    int f, side;
    for (f = 0; f < 3; ++f) for (side = 0; side < 2; ++side) {
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 40);
        const float fps = k_fps[f];
        float top = -99.0f, ahead;
        int i;
        street(r);
        r->s.vel[1] = 20.0f;
        r->s.vel[2] = -10.0f;
        run(r, 0.1f, fps);
        r->in.hook_held[side] = 1;
        run(r, 0.07f, fps); /* Up again before the hook is even there */
        r->in.hook_held[side] = 0;
        for (i = 0; i < (int)(0.3f * fps); ++i) {
            tick(r, 1.0f / fps);
            top = fmaxf(top, r->s.vel[2]);
        }
        ahead = r->s.vel[1];
        CHECK(r->caught == 1 && r->boosts == 1 && top > 12.0f && top < 13.5f, "a tap catches and lifts (%.0f fps, hook %d: %d caught, up %.1f m/s)", fps, side, r->caught, top);
        CHECK(ahead > 18.0f && r->s.hook[side].phase == MG_HOOK_READY, "keeps the speed ahead (%.1f) and leaves no hook out", ahead);

        r = rig(MG_PRESET_FLOW, 0, 0, 40);
        street(r);
        r->s.vel[1] = 20.0f;
        r->s.vel[2] = -10.0f;
        run(r, 0.1f, fps);
        r->in.hook_held[side] = 1;
        run(r, 0.5f, fps);
        r->in.hook_held[side] = 0;
        run(r, 0.1f, fps);
        CHECK(r->caught == 1 && r->boosts == 0 && r->s.vel[2] < 8.0f, "a hold is a swing, not a boost (up %.1f)", r->s.vel[2]);
    }
}

static void test_tap_both(void) {
    int late;
    for (late = 0; late < 2; ++late) { /* Let go together, or one a little after the other */
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 40);
        float top = 0.0f;
        int i;
        street(r);
        run(r, 0.1f, 60);
        if (late) r->in.hook_held[0] = r->in.hook_held[1] = 1;
        else r->in.both_held = 1;
        run(r, 0.1f, 60);
        r->in.both_held = r->in.hook_held[0] = 0;
        run(r, late ? 0.1f : 0.0f, 60);
        r->in.hook_held[1] = 0;
        for (i = 0; i < 40; ++i) {
            tick(r, 1.0f / 60.0f);
            top = fmaxf(top, r->s.vel[2]);
        }
        CHECK(r->boosts == 1 && top < 13.5f, "both tapped: one boost, no higher (%d, %.1f m/s)", r->boosts, top);
        CHECK(r->s.hook[0].phase == MG_HOOK_READY && r->s.hook[1].phase == MG_HOOK_READY, "and neither stays out");
    }
    { /* Nothing to catch, nothing to jump from */
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 40);
        r->p.cable_reach = 20.0f;
        r->in.cam_pitch_rad = 1.0f;
        r->in.hook_held[0] = 1;
        run(r, 0.1f, 60);
        r->in.hook_held[0] = 0;
        run(r, 0.3f, 60);
        CHECK(r->boosts == 0 && r->s.vel[2] < 0.0f, "a tap at the sky does nothing");
    }
}

/* Taps as fast as they go, with one hook, the other or both, for a minute */
static void test_no_endless_height(void) {
    static const mg_preset_id_t presets[3] = {MG_PRESET_FLOW, MG_PRESET_GLIDE, MG_PRESET_STORM};
    int k, way;
    for (k = 0; k < 4; ++k) for (way = 0; way < 3; ++way) {
        rig_t* r = rig(presets[k % 3], 0, 0, 200);
        float highest = 0.0f, late = 0.0f;
        int i;
        add_box(r, 0.0f, 30.0f, 1500.0f, 60.0f, 10.0f, 1500.0f); /* A wall without a top, too far away to bump into */
        if (k == 3) { /* The most that settings can ask for */
            r->p.gravity = 4.0f;
            r->d.tap_wait = 0.5f;
            r->d.tap_lift = 30.0f;
        }
        for (i = 0; i < 3600; ++i) {
            const int down = i % 12 < 6;
            r->in.hook_held[0] = way != 1 && (way == 2 ? i % 24 < 6 : down);
            r->in.hook_held[1] = way == 1 ? down : way == 2 && i % 24 >= 12 && i % 24 < 18;
            r->s.pos[1] = 0.0f; /* On the spot: this is about height */
            r->s.vel[0] = r->s.vel[1] = 0.0f;
            tick(r, 1.0f / 60.0f);
            if (i < 1200) highest = fmaxf(highest, r->s.pos[2]);
            else late = fmaxf(late, r->s.pos[2]);
        }
        CHECK(r->boosts > 3 && late <= highest + 2.0f, "%s, way %d%s: a minute of taps gains no height (%.0f m, later %.0f m, %d boosts)", mg_preset_name(presets[k % 3]), way,
              k == 3 ? ", light and strong" : "", highest, late, r->boosts);
    }
}

/* Only the boost waits. Hooks never do */
static void test_hooks_do_not_wait(void) {
    rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 60);
    int i;
    street(r);
    run(r, 0.1f, 60);
    r->in.hook_held[0] = 1;
    run(r, 0.1f, 60);
    r->in.hook_held[0] = 0;
    run(r, 0.2f, 60);
    CHECK(r->boosts == 1 && gm_tap_ready(&r->d, &r->p, &r->ds) < 0.3f, "just boosted (%.2f)", gm_tap_ready(&r->d, &r->p, &r->ds));
    r->caught = 0;
    for (i = 0; i < 2; ++i) {
        r->in.hook_held[i] = 1;
        run(r, 0.3f, 60);
        r->in.hook_held[i] = 0;
        run(r, 0.05f, 60);
    }
    CHECK(r->caught == 2, "both hooks catch right after a boost (%d)", r->caught);
    run(r, 1.0f, 60);
    CHECK(gm_tap_ready(&r->d, &r->p, &r->ds) == 1.0f, "and the next boost is ready after the wait");
}

/* On a touch screen a tap leaves the hook out, and the next one lets go: a double tap is the boost */
static void test_tap_latched(void) {
    int quick;
    for (quick = 0; quick < 2; ++quick) {
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 40);
        street(r);
        r->p.hook_mode = MG_HOOKS_EITHER;
        run(r, 0.1f, 60);
        r->in.hook_held[0] = 1;
        run(r, 0.08f, 60);
        r->in.hook_held[0] = 0;
        run(r, quick ? 0.15f : 0.8f, 60);
        CHECK(r->s.hook[0].phase == MG_HOOK_ATTACHED && r->boosts == 0, "one tap hooks and holds");
        r->in.hook_held[0] = 1;
        run(r, 0.05f, 60);
        CHECK(r->boosts == quick, "a quick second tap boosts, a later one lets go (%d)", r->boosts);
    }
}

/* One tap in a street with a given movement, look and stick, until the boost. Steps as small as the gear's own, so that nothing
   comes after the boost in its step. Gives the velocity right after it */
typedef struct push_try {
    mg_preset_id_t preset;
    float ahead, side, yaw, pitch, forward, right, push; /* Movement along the street and across it */
    int   mode, both, autos, boosts;
    float vel[3];
} push_try_t;

static void push_tap(push_try_t* t) {
    rig_t* r = rig(t->preset, 0, 0, 40);
    int i;
    add_box(r, -11.0f, 0.0f, 60.0f, 5.0f, 300.0f, 60.0f); /* Narrow enough for the shortest cables */
    add_box(r, 11.0f, 0.0f, 60.0f, 5.0f, 300.0f, 60.0f);
    r->d.tap_push = t->push;
    r->p.hook_mode = t->mode;
    r->s.vel[0] = t->side;
    r->s.vel[1] = t->ahead;
    r->in.cam_yaw_rad = t->yaw;
    r->in.cam_pitch_rad = t->pitch;
    r->in.wish_forward = t->forward;
    r->in.wish_right = t->right;
    r->in.auto_hooks = t->autos;
    for (i = 0; i < 240 && !r->boosts; ++i) {
        const int down = i >= 5 && (i < 20 || (t->mode != MG_HOOKS_HOLD && i >= 50 && i < 65)); /* Twice where a tap holds on */
        r->in.hook_held[0] = down;
        r->in.hook_held[1] = down && t->both;
        tick(r, 1.0f / 240.0f);
    }
    t->boosts = r->boosts;
    memcpy(t->vel, r->s.vel, sizeof(t->vel));
}

/* The same tap without and with the push. Gives what the push added along the look and checks the rest */
static float pushed(push_try_t t, const char* what, float base[3]) {
    push_try_t old = t;
    float dx, dy, along;
    old.push = 0.0f;
    push_tap(&old);
    push_tap(&t);
    dx = t.vel[0] - old.vel[0];
    dy = t.vel[1] - old.vel[1];
    along = -sinf(t.yaw) * dx + cosf(t.yaw) * dy;
    CHECK(old.boosts == 1 && t.boosts == 1, "%s: boosts with and without the push (%d, %d)", what, t.boosts, old.boosts);
    CHECK(t.vel[2] == old.vel[2] && t.vel[2] == 13.0f, "%s: up as ever (%.3f, %.3f m/s)", what, t.vel[2], old.vel[2]);
    CHECK(fabsf(hypotf(dx, dy) - fabsf(along)) < 0.001f, "%s: only along the look", what);
    CHECK(hypotf(t.vel[0], t.vel[1]) >= hypotf(old.vel[0], old.vel[1]) - 0.001f, "%s: never slower", what);
    if (base) memcpy(base, old.vel, sizeof(old.vel));
    return along;
}

static push_try_t push_try(float ahead, float yaw) {
    push_try_t t;
    gm_params_t d;
    memset(&t, 0, sizeof(t));
    gm_params_defaults(&d);
    t.preset = MG_PRESET_FLOW;
    t.mode = MG_HOOKS_HOLD;
    t.ahead = ahead;
    t.yaw = yaw;
    t.push = d.tap_push;
    return t;
}

static void test_tap_push(void) {
    const float pi = 3.14159265f, full = push_try(0.0f, 0.0f).push;
    push_try_t t;
    float got, last, base[3];
    int i;

    /* Straight ahead, however far up or down the look goes */
    for (i = -1; i <= 1; ++i) {
        t = push_try(20.0f, 0.0f);
        t.pitch = 0.9f * (float)i;
        got = pushed(t, "ahead", NULL);
        CHECK(full > 0.0f && fabsf(got - full) < 0.1f, "ahead, pitch %.1f: the whole push (%.2f m/s)", t.pitch, got);
    }

    /* Across and behind, with the stick forward as well: the movement decides */
    for (i = 0; i < 2; ++i) {
        t = push_try(20.0f, pi);
        t.forward = (float)i;
        CHECK(pushed(t, "looking back", NULL) == 0.0f, "looking back: neither push nor brake");
        t = push_try(20.0f, 0.75f * pi);
        t.forward = (float)i;
        CHECK(pushed(t, "half back", NULL) == 0.0f, "half back: neither push nor brake");
    }
    for (i = -1; i <= 1; i += 2) { /* The cable itself pulls a little toward the look, so this measures the angle it leaves */
        float across;
        got = pushed(push_try(20.0f, 0.5f * pi * (float)i), "sideways", base);
        across = fmaxf(0.0f, -(float)i * base[0] / hypotf(base[0], base[1]));
        CHECK(across < 0.3f && got <= 3.0f * across * across * full + 0.001f, "sideways: nothing but what the cable's own pull turned (%.3f m/s at %.2f)", got, across);
    }

    /* All the way round: always less, and never a step */
    last = pushed(push_try(20.0f, 0.0f), "turning", NULL);
    for (i = 1; i <= 36; ++i) {
        got = pushed(push_try(20.0f, pi * (float)i / 36.0f), "turning", NULL);
        CHECK(got <= last + 0.1f && last - got < 0.12f * full, "%d degrees: fades (%.2f after %.2f m/s)", 5 * i, got, last);
        last = got;
    }

    /* On the spot the stick decides */
    t = push_try(0.0f, 0.0f);
    got = pushed(t, "still", base);
    CHECK(hypotf(base[0], base[1]) < 0.5f && got == 0.0f, "still, no stick: straight up (%.2f of %.2f m/s)", got, hypotf(base[0], base[1]));
    t.forward = -1.0f;
    CHECK(pushed(t, "still, stick back", NULL) < 0.01f, "still, stick back: no push");
    t.forward = 0.0f;
    t.right = 1.0f;
    got = pushed(t, "still, stick aside", base);
    CHECK(got < 0.05f * full, "still, stick aside: no push (%.3f m/s, moving %.2f aside, %.2f ahead)", got, base[0], base[1]);
    t.forward = 1.0f;
    t.right = 0.0f;
    got = pushed(t, "still, stick forward", NULL);
    CHECK(fabsf(got - full) < 0.1f, "still, stick forward: the whole push (%.2f m/s)", got);

    /* Up to the top speed of each preset, and no brake beyond it */
    for (i = 0; i < MG_PRESET_COUNT; ++i) {
        mg_params_t p;
        mg_params_defaults((mg_preset_id_t)i, &p);
        t = push_try(p.top_speed - 1.0f, 0.0f);
        t.preset = (mg_preset_id_t)i;
        t.push = 20.0f;
        t.forward = 1.0f;
        pushed(t, "near the limit", base);
        push_tap(&t);
        got = hypotf(t.vel[0], t.vel[1]);
        CHECK(hypotf(base[0], base[1]) < p.top_speed && fabsf(got - p.top_speed) < 0.01f, "%s: up to the top speed (%.2f of %.0f m/s)", mg_preset_name(t.preset), got, p.top_speed);
        t.ahead = p.top_speed + 15.0f;
        got = pushed(t, "faster already", base);
        CHECK(hypotf(base[0], base[1]) > p.top_speed && got == 0.0f, "%s: faster already (%.1f m/s) stays so", mg_preset_name(t.preset), hypotf(base[0], base[1]));
    }

    /* Every way to use the buttons, one hook or both */
    for (i = 0; i < 6; ++i) {
        static const int modes[3] = {MG_HOOKS_HOLD, MG_HOOKS_TOGGLE, MG_HOOKS_EITHER};
        t = push_try(20.0f, 0.0f);
        t.mode = modes[i / 2];
        t.both = i % 2;
        push_tap(&t);
        got = pushed(t, "buttons", NULL);
        CHECK(fabsf(got - full) < 0.3f, "mode %d, %d hooks: one push (%.2f m/s)", t.mode, 1 + t.both, got);
        t.autos = 1;
        push_tap(&t);
        CHECK(t.boosts == 0, "mode %d: automatic hooks do not boost", t.mode);
    }
}

/* Taps as fast as they go, forward for a minute */
static void test_no_endless_speed(void) {
    int k;
    for (k = 0; k < 2; ++k) {
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 60);
        float most = 0.0f, broke = 0.0f;
        int i;
        add_box(r, -25.0f, 0.0f, 500.0f, 10.0f, 2900.0f, 500.0f);
        add_box(r, 25.0f, 0.0f, 500.0f, 10.0f, 2900.0f, 500.0f);
        if (k) { r->d.tap_push = 20.0f; r->d.tap_wait = 0.5f; }
        r->in.wish_forward = 1.0f;
        for (i = 0; i < 3600; ++i) {
            const float had = flat(r);
            const int boosts = r->boosts;
            r->in.hook_held[0] = i % 12 < 6;
            r->s.pos[0] = r->s.pos[1] = 0.0f; /* The same place of the street again */
            r->s.vel[0] = 0.0f;
            tick(r, 1.0f / 60.0f);
            most = fmaxf(most, flat(r));
            if (r->boosts > boosts && flat(r) > r->p.top_speed) broke = fmaxf(broke, flat(r) - had);
        }
        CHECK(r->boosts > 10 && most > 30.0f && most < r->p.top_speed + 1.0f && broke < 1.0f, "a minute of taps%s ends at the top speed (%.1f of %.0f m/s, %d boosts)", k ? ", the strongest" : "", most, r->p.top_speed, r->boosts);
    }
}

/* ---- Rush ---- */

static rig_t* landing(float speed) { /* Comes down fast on an open floor */
    rig_t* r = rig(MG_PRESET_FLOW, 0, -1000, 3);
    r->s.vel[1] = speed;
    r->s.vel[2] = -5.0f;
    r->in.wish_forward = 1.0f;
    return r;
}

/* offset: s from touchdown to the press. Below 0 the button goes down early and is up again before the landing */
static void chain(rig_t* r, float offset, int jumps, float fps) {
    int i, was_air = 1, wait = -1, done = 0;
    const float g = r->p.gravity;
    for (i = 0; i < (int)(20.0f * fps) && done < jumps; ++i) {
        if (offset < 0.0f) {
            const float z = r->s.pos[2], v = r->s.vel[2], left = (v + sqrtf(fmaxf(0.0f, v * v + 2.0f * g * z))) / g;
            if (!r->s.on_ground && v < 0.0f && was_air && left <= -offset) {
                r->in.jump_pressed = 1;
                was_air = 0;
                ++done;
            }
            if (v > 0.0f) was_air = 1;
        } else {
            if (r->s.on_ground && was_air) {
                wait = (int)(offset * fps);
                was_air = 0;
            }
            if (wait >= 0 && wait-- == 0) {
                r->in.jump_pressed = 1;
                ++done;
            }
            if (!r->s.on_ground) was_air = 1;
        }
        tick(r, 1.0f / fps);
    }
    run(r, 0.2f, fps);
}

static void test_rush_chain(void) {
    static const float offsets[4] = {-0.17f, -0.06f, 0.0f, 0.08f};
    int f, k;
    for (f = 0; f < 3; ++f) for (k = 0; k < 4; ++k) {
        rig_t* r = landing(30.0f);
        chain(r, offsets[k], 10, k_fps[f]);
        CHECK(r->jumps == 10 && r->ds.chain == 10, "%.0f fps, jump at %+.2f s: ten in a row count (%d)", k_fps[f], offsets[k], r->jumps);
        CHECK(flat(r) > 0.97f * 30.0f && flat(r) < 30.2f, "%.0f fps, jump at %+.2f s: ten jumps keep the speed (30 -> %.1f m/s)", k_fps[f], offsets[k], flat(r));
    }
    for (k = 0; k < MG_PRESET_COUNT; ++k) {
        rig_t* r = rig((mg_preset_id_t)k, 0, -1000, 3);
        const float speed = 0.8f * r->p.top_speed;
        r->s.vel[1] = speed;
        r->s.vel[2] = -5.0f;
        r->in.wish_forward = 1.0f;
        chain(r, -0.06f, 10, 60);
        CHECK(r->jumps == 10 && flat(r) > 0.95f * speed, "%s keeps it too (%d jumps, %.1f -> %.1f)", mg_preset_name((mg_preset_id_t)k), r->jumps, speed, flat(r));
    }
    { /* Held down */
        rig_t* r = landing(30.0f);
        r->jump_held = r->in.jump_pressed = 1;
        run(r, 7.0f, 60);
        CHECK(r->jumps >= 8 && flat(r) > 29.0f, "held: hops on by itself (%d jumps, %.1f m/s)", r->jumps, flat(r));
        r = landing(30.0f);
        r->d.rush_hold = 0;
        r->jump_held = 1;
        run(r, 3.0f, 60);
        CHECK(r->jumps == 0, "not with that turned off");
    }
    { /* Late: the skid has begun, and only what it took is gone */
        rig_t* r = landing(30.0f);
        chain(r, 0.35f, 1, 60);
        CHECK(flat(r) > 17.0f && flat(r) < 24.0f, "a late jump keeps what is left (%.1f)", flat(r));
    }
}

static void test_skid(void) {
    int f;
    for (f = 0; f < 3; ++f) {
        rig_t* r = landing(30.0f);
        float at_half, end, came = 0.0f;
        int i;
        for (i = 0; i < 200 && !r->skids; ++i) {
            came = flat(r);
            tick(r, 1.0f / k_fps[f]);
        }
        run(r, 0.08f, k_fps[f]);
        CHECK(flat(r) > came - 0.1f, "the landing itself takes nothing (%.1f -> %.1f)", came, flat(r));
        run(r, 0.4f, k_fps[f]);
        at_half = flat(r);
        CHECK(at_half > 12.0f && at_half < 17.0f && r->s.phase == MG_SLIDE, "no jump: the skid takes about half in a third of a second (%.1f)", at_half);
        run(r, 1.0f, k_fps[f]);
        end = flat(r);
        CHECK(fabsf(end - r->p.run_speed) < 0.1f && r->s.phase == MG_GROUND && r->ds.chain == 0, "and ends in a run (%.1f)", end);
        r->in.wish_forward = 0.0f;
        run(r, 0.5f, k_fps[f]);
        CHECK(flat(r) < 0.1f, "or standing, with the stick released");
    }
}

/* Slow jumps are the gear's, and hopping makes no speed out of nothing */
static void test_no_free_speed(void) {
    rig_t* r = rig(MG_PRESET_FLOW, 0, -1000, 0.1f);
    float most = 0.0f;
    int i;
    r->in.wish_forward = 1.0f;
    run(r, 1.0f, 60);
    r->in.jump_pressed = 1;
    tick(r, 1.0f / 60.0f);
    CHECK(r->s.vel[2] > 8.5f && r->ds.chain == 0, "a jump from a run is the normal one (%.1f m/s up)", r->s.vel[2]);
    for (i = 0; i < 1800; ++i) {
        r->jump_held = 1;
        if (i % 7 == 0) r->in.jump_pressed = 1;
        tick(r, 1.0f / 60.0f);
        most = fmaxf(most, flat(r));
    }
    CHECK(most < 14.5f, "half a minute of hopping stays at what air push gives (%.1f)", most);
}

static void test_wall_ends_rush(void) {
    rig_t* r = landing(30.0f);
    add_box(r, 0.0f, -970.0f, 20.0f, 50.0f, 2.0f, 20.0f);
    r->in.wish_forward = 0.0f;
    run(r, 2.0f, 60);
    CHECK(flat(r) < 11.0f && r->s.pos[1] < -972.0f, "a wall is still a wall (%.1f m/s)", flat(r));
}

static void test_hook_out(void) {
    int side;
    for (side = 0; side < 2; ++side) {
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 1.0f);
        float before = 0.0f, after = 0.0f;
        int i;
        street(r);
        r->s.vel[1] = 30.0f;
        r->s.vel[2] = -5.0f;
        for (i = 0; i < 60 && !r->skids; ++i) tick(r, 1.0f / 60.0f);
        run(r, 0.1f, 60);
        before = flat(r);
        r->in.hook_held[side] = 1; /* No reel */
        for (i = 0; i < 60 && !r->hook_outs; ++i) tick(r, 1.0f / 60.0f);
        after = flat(r);
        CHECK(r->hook_outs == 1 && !r->s.on_ground && r->s.vel[2] > 4.0f, "a hook lifts you out of the skid");
        CHECK(after > 0.98f * before, "with the speed you had (%.1f -> %.1f)", before, after);
        run(r, 0.5f, 60);
        CHECK(r->s.phase == MG_CABLE && r->s.speed > 0.85f * before, "and the swing goes on with it (%.1f)", r->s.speed);
    }
}

static void test_reel_is_no_jump(void) {
    rig_t* r = landing(30.0f);
    add_box(r, 0.0f, -900.0f, 40.0f, 10.0f, 5.0f, 40.0f);
    r->in.hook_held[0] = r->in.hook_held[1] = 1;
    run(r, 0.1f, 60);
    r->in.reel_held = r->jump_held = r->in.jump_pressed = 1; /* Space, to reel */
    run(r, 0.4f, 60);
    CHECK(r->s.phase == MG_CABLE, "reeling");
    r->in.hook_held[0] = r->in.hook_held[1] = 0;
    for (r->skids = 0; !r->skids && r->s.pos[1] < 500.0f && r->s.pos[2] > -50.0f; ) tick(r, 1.0f / 60.0f);
    run(r, 0.2f, 60);
    CHECK(r->jumps == 0, "a button still held from reeling does not jump");
}

/* ---- Edge launch ---- */

/* A hook out in a wall that starts at y = 20, the body `gap` m in front of it and its feet `below` m under the top */
static rig_t* at_wall(mg_preset_id_t preset, float gap, float below, float ahead, float up, int side) {
    rig_t* r = rig(preset, 0, 20.0f - gap, 40.0f - below);
    mg_hook_t* h = &r->s.hook[side];
    add_box(r, 0.0f, 60.0f, 20.0f, 60.0f, 40.0f, 20.0f);
    r->s.vel[1] = ahead;
    r->s.vel[2] = up;
    r->in.wish_forward = 1.0f;
    r->in.hook_held[side] = h->was_held = h->wants = 1;
    h->phase = MG_HOOK_ATTACHED;
    h->anchor[1] = 20.0f;
    h->anchor[2] = h->tip[2] = 38.0f;
    h->tip[1] = 20.0f;
    h->normal[1] = -1.0f;
    h->length = 60.0f;
    h->time = 1.0f;
    return r;
}

static void let_go(rig_t* r, float fps) {
    tick(r, 1.0f / fps);
    r->in.hook_held[0] = r->in.hook_held[1] = r->in.both_held = 0;
    tick(r, 1.0f / fps);
}

static void test_edge(void) {
    static const float gaps[4] = {0.36f, 2.0f, 6.0f, 12.0f}, belows[3] = {1.0f, 5.0f, 11.0f};
    int f, k, b, i;
    for (f = 0; f < 3; ++f) for (k = 0; k < 4; ++k) for (b = 0; b < 3; ++b) {
        rig_t* r = at_wall(MG_PRESET_FLOW, gaps[k], belows[b], k ? 25.0f : 0.0f, 4.0f, k & 1);
        float top = 0.0f, hit = 0.0f, over = 0.0f;
        const float want = k ? fmaxf(18.0f, sqrtf(25.0f * 25.0f - 2.0f * r->p.gravity * (belows[b] + 0.6f))) : 18.0f; /* What the climb leaves of it, if the wall has taken nothing yet */
        let_go(r, k_fps[f]);
        for (i = 0; i < (int)(3.0f * k_fps[f]) && !r->s.on_ground; ++i) {
            tick(r, 1.0f / k_fps[f]);
            top = fmaxf(top, r->s.pos[2]);
            if (r->s.events & MG_EVENT_WALL_HIT) hit = fmaxf(hit, r->s.wall_speed);
            if (r->s.pos[1] > 20.0f && over == 0.0f) over = flat(r);
        }
        CHECK(r->edges == 1 && r->s.on_ground && r->s.pos[2] > 39.9f && r->s.pos[1] > 20.0f, "%.0f fps, %.1f m off, %.0f m below: lands on top (%.1f, %.1f)", k_fps[f], gaps[k], belows[b], r->s.pos[1], r->s.pos[2]);
        CHECK(hit == 0.0f && top > 40.3f && top < 42.5f, "without hitting the wall, and low over the edge (hit %.1f, top %.1f)", hit, top);
        CHECK(flat(r) > want - 2.8f && flat(r) > 17.5f && flat(r) < 25.5f && r->skids == 1, "with its speed, into the skid (%.1f)", flat(r));
        r->in.jump_pressed = 1;
        run(r, 0.1f, k_fps[f]);
        CHECK(r->jumps == 1 && flat(r) > want - 3.0f, "and a jump there rushes on (%.1f)", flat(r));
    }
    for (k = 0; k < MG_PRESET_COUNT; ++k) {
        rig_t* r = at_wall((mg_preset_id_t)k, 1.0f, 8.0f, 0.0f, 0.0f, 0);
        let_go(r, 60);
        run(r, 2.2f, 60);
        CHECK(r->edges == 1 && r->s.pos[2] > 39.9f && r->s.pos[1] > 21.0f, "%s gets over too (%.1f, %.1f)", mg_preset_name((mg_preset_id_t)k), r->s.pos[1], r->s.pos[2]);
    }
    { /* Drifting towards the corner of the building */
        rig_t* r = at_wall(MG_PRESET_FLOW, 3.0f, 8.0f, 20.0f, 0.0f, 0);
        r->s.pos[0] = 57.0f;
        r->s.vel[0] = 12.0f;
        let_go(r, 60);
        run(r, 1.2f, 60);
        CHECK(r->edges == 1 && r->s.pos[2] > 39.9f && r->s.pos[1] > 21.0f && r->s.pos[0] < 60.0f, "the corner does not come before the edge (%.1f, %.1f, %.1f)", r->s.pos[0], r->s.pos[1], r->s.pos[2]);
    }
    { /* A roof that sticks out, touching the wall under it; a tower on the roof */
        rig_t* r = at_wall(MG_PRESET_FLOW, 0.36f, 5.0f, 0.0f, 0.0f, 0);
        add_box(r, 0.0f, 60.0f, 40.35f, 60.5f, 40.5f, 0.35f);
        let_go(r, 60);
        run(r, 1.2f, 60);
        CHECK(r->edges == 1 && r->s.pos[2] > 40.6f && r->s.pos[1] > 21.0f, "a roof that sticks out does not hold it back (%.1f, %.1f)", r->s.pos[1], r->s.pos[2]);
        r = at_wall(MG_PRESET_FLOW, 0.36f, 5.0f, 0.0f, 0.0f, 0);
        add_box(r, 0.0f, 60.0f, 60.0f, 56.0f, 36.0f, 20.0f);
        let_go(r, 60);
        run(r, 0.9f, 60);
        CHECK(r->edges == 1 && fabsf(r->s.pos[2] - 40.0f) < 2.0f && r->s.pos[1] > 20.4f && flat(r) < 8.0f, "a ledge under a higher wall is reached slowly (%.1f, %.1f)", r->s.pos[1], r->s.pos[2]);
    }
}

static void test_no_edge(void) {
    rig_t* r = at_wall(MG_PRESET_FLOW, 1.0f, 5.0f, 0.0f, 0.0f, 0);
    r->d.edge_on = 0;
    let_go(r, 60);
    run(r, 0.5f, 60);
    CHECK(r->edges == 0 && r->s.pos[2] < 35.0f, "turned off it drops");
    r = at_wall(MG_PRESET_FLOW, 1.0f, 20.0f, 0.0f, 0.0f, 0);
    let_go(r, 60);
    CHECK(r->edges == 0, "the top is too far up");
    r = at_wall(MG_PRESET_FLOW, 1.0f, 5.0f, 0.0f, 0.0f, 0);
    r->in.wish_forward = -1.0f;
    let_go(r, 60);
    CHECK(r->edges == 0, "pulled back it drops");
    r = at_wall(MG_PRESET_FLOW, 3.0f, 5.0f, 0.0f, 0.0f, 0);
    r->s.vel[0] = 25.0f;
    r->in.wish_forward = 0.0f;
    let_go(r, 60);
    CHECK(r->edges == 0, "a wall flown past is none to go over");
    r = at_wall(MG_PRESET_FLOW, 30.0f, 5.0f, 20.0f, 0.0f, 0);
    let_go(r, 60);
    CHECK(r->edges == 0, "neither is one far away");
    r = at_wall(MG_PRESET_FLOW, 1.0f, 5.0f, 0.0f, 0.0f, 0);
    add_box(r, 0.0f, 0.0f, 41.0f, 60.0f, 60.0f, 1.0f);
    let_go(r, 60);
    CHECK(r->edges == 0, "nor with a roof overhead");
    r = at_wall(MG_PRESET_FLOW, 1.0f, 5.0f, 0.0f, 0.0f, 0);
    r->s.hook[1] = r->s.hook[0];
    r->in.hook_held[1] = 1;
    tick(r, 1.0f / 60.0f);
    r->in.hook_held[0] = 0;
    run(r, 0.1f, 60);
    CHECK(r->edges == 0, "not while the other hook holds");
    r->in.hook_held[1] = 0;
    run(r, 0.1f, 60);
    CHECK(r->edges == 1, "but when it lets go as well");
    r = at_wall(MG_PRESET_FLOW, 1.0f, 5.0f, 0.0f, 0.0f, 0);
    r->ds.hook_age[0] = 0.1f;
    r->ds.tap_wait = 1.0f;
    let_go(r, 60);
    CHECK(r->edges == 0, "a tap stays a tap, also while the boost waits");
    { /* Something else ends it */
        r = at_wall(MG_PRESET_FLOW, 6.0f, 8.0f, 20.0f, 0.0f, 0);
        let_go(r, 60);
        r->in.crouch_held = 1;
        run(r, 0.1f, 60);
        CHECK(r->edges == 1 && r->ds.edge_time == 0.0f, "a dive ends the launch");
    }
}

/* On the screen a tap keeps the hook, and a later tap lets go */
static void test_edge_latched(void) {
    rig_t* r = at_wall(MG_PRESET_FLOW, 1.0f, 5.0f, 0.0f, 0.0f, 0);
    r->p.hook_mode = MG_HOOKS_EITHER;
    r->p.auto_reel = 1;
    r->s.hook[0].latched = 1;
    r->in.hook_held[0] = r->s.hook[0].was_held = 0;
    tick(r, 1.0f / 60.0f);
    r->in.hook_held[0] = 1;
    tick(r, 1.0f / 60.0f);
    r->in.hook_held[0] = 0;
    run(r, 1.0f, 60);
    CHECK(r->edges == 1 && r->s.pos[2] > 39.9f && r->s.pos[1] > 21.0f, "a tap that lets go launches as well (%.1f, %.1f)", r->s.pos[1], r->s.pos[2]);
}

/* ---- Tow ---- */

/* On an open floor, behind a car that drives north. The hook goes to it as soon as it is pressed */
static rig_t* road(float back, float high, float speed) {
    rig_t* r = rig(MG_PRESET_FLOW, 0, -1000, high);
    r->traffic.count = 1;
    r->car[0].id = 7;
    r->car[0].pos[1] = -1000.0f + back;
    r->car[0].half[0] = 1.0f;
    r->car[0].half[1] = 2.2f;
    r->car[0].half[2] = 0.75f;
    r->car[0].vel[1] = speed;
    r->in.cam_pitch_rad = -atan2f(high + 0.25f, back);
    return r;
}

static float behind(const rig_t* r) { return r->car[0].pos[1] - r->s.pos[1]; }

static void test_tow(void) {
    int f, way;
    for (f = 0; f < 3; ++f) for (way = 0; way < 4; ++way) { /* Each hook, both, and by a tap that stays (touch) */
        rig_t* r = road(20.0f, 0.0f, 20.0f);
        float most = 0.0f, least = 99.0f, quick = 0.0f, was;
        int i, slides = 0;
        const int n = (int)(2.0f * k_fps[f]);
        run(r, 0.1f, k_fps[f]);
        CHECK(r->ds.aim_vehicle == 7, "it is in the crosshair");
        if (way == 3) {
            r->p.hook_mode = MG_HOOKS_EITHER;
            r->p.auto_reel = 1;
        }
        if (way == 2) r->in.both_held = 1;
        else r->in.hook_held[way == 1] = 1;
        run(r, 0.1f, k_fps[f]);
        if (way == 3) r->in.hook_held[0] = 0;
        run(r, 3.0f, k_fps[f]);
        CHECK(r->tows == 1 && r->ds.towed_by == 7, "%.0f fps, way %d: towed (%d)", k_fps[f], way, r->tows);
        for (i = 0; i < n; ++i) {
            was = flat(r);
            tick(r, 1.0f / k_fps[f]);
            quick = fmaxf(quick, fabsf(flat(r) - was) * k_fps[f]);
            most = fmaxf(most, behind(r));
            least = fminf(least, behind(r));
            slides += r->s.phase == MG_SLIDE && r->s.on_ground;
        }
        CHECK(least > 6.5f && most < 12.0f && most - least < 0.5f, "%.0f fps, way %d: it stays behind it (%.1f to %.1f m)", k_fps[f], way, least, most);
        CHECK(fabsf(flat(r) - 20.0f) < 0.5f && quick < 6.0f && slides == n && r->boosts == 0, "at its speed, sliding (%.1f m/s, %d of %d)", flat(r), slides, n);
    }
    { /* The stick swings out to the side, and back */
        rig_t* r = road(20.0f, 0.0f, 20.0f);
        r->in.hook_held[0] = 1;
        run(r, 3.0f, 60);
        r->in.wish_right = 1.0f;
        run(r, 1.5f, 60);
        CHECK(r->s.pos[0] > 2.0f && r->s.pos[0] < 9.0f && r->ds.towed_by == 7, "steering right swings out (%.1f m)", r->s.pos[0]);
        r->in.wish_right = 0.0f;
        run(r, 4.0f, 60);
        CHECK(fabsf(r->s.pos[0]) < 1.5f, "and it trails back behind (%.1f m)", r->s.pos[0]);
    }
    { /* From a roof, and at high speed */
        rig_t* r = road(25.0f, 40.0f, 20.0f);
        r->in.hook_held[1] = 1;
        run(r, 5.0f, 60);
        CHECK(r->ds.towed_by == 7 && r->s.on_ground && behind(r) < 13.0f && fabsf(flat(r) - 20.0f) < 1.5f, "from high up it reels you down to it (%.1f m behind, %.1f m/s)", behind(r), flat(r));
        r = road(38.0f, 2.0f, 20.0f);
        r->s.vel[1] = 45.0f;
        r->in.hook_held[1] = 1;
        run(r, 3.0f, 60);
        CHECK(r->ds.towed_by == 7 && behind(r) > 2.5f && behind(r) < 13.0f && flat(r) < 25.0f, "caught at 45 m/s it slows you down to it (%.1f m behind, %.1f m/s)", behind(r), flat(r));
    }
    { /* Slow and standing vehicles, and one that comes the other way */
        rig_t* r = road(20.0f, 0.0f, 2.0f);
        r->in.hook_held[0] = 1;
        run(r, 4.0f, 60);
        CHECK(r->ds.towed_by == 7 && behind(r) < 12.5f && fabsf(flat(r) - 2.0f) < 1.0f, "behind a slow one (%.1f m, %.1f m/s)", behind(r), flat(r));
        r = road(30.0f, 0.0f, -20.0f);
        r->in.hook_held[0] = 1;
        run(r, 5.0f, 60);
        CHECK(r->ds.towed_by == 7 && r->s.vel[1] < -18.0f && behind(r) > -13.0f && behind(r) < -4.0f, "one that comes towards you takes you along (%.1f m, %.1f m/s)", behind(r), r->s.vel[1]);
    }
}

static rig_t* towed(void) {
    rig_t* r = road(20.0f, 0.0f, 20.0f);
    r->in.hook_held[0] = 1;
    r->in.wish_forward = 1.0f;
    run(r, 3.0f, 60);
    r->tow_outs = r->jumps = r->hook_outs = 0;
    return r;
}

static void test_tow_out(void) {
    int f;
    for (f = 0; f < 3; ++f) { /* Jump off, with the hook button still down */
        rig_t* r = towed();
        r->in.jump_pressed = 1;
        r->jump_held = 1;
        tick(r, 1.0f / k_fps[f]);
        CHECK(r->tow_outs == 1 && r->jumps == 1 && r->s.vel[2] > 5.0f && flat(r) > 19.5f && !r->ds.towed_by && r->s.hook[0].phase == MG_HOOK_READY, "%.0f fps: a jump leaves with the speed (%.1f m/s, up %.1f)", k_fps[f], flat(r), r->s.vel[2]);
        run(r, 3.0f, k_fps[f]);
        CHECK(r->jumps >= 3 && r->ds.chain == r->jumps && flat(r) > 19.0f && r->tows == 1, "and the rush goes on (%d jumps, %.1f m/s)", r->jumps, flat(r));
    }
    { /* Let go: a skid, with a moment to jump from it */
        rig_t* r = towed();
        r->in.hook_held[0] = 0;
        run(r, 0.1f, 60);
        CHECK(!r->ds.towed_by && flat(r) > 19.5f && r->boosts == 0 && r->edges == 0, "letting go keeps the speed (%.1f)", flat(r));
        r->in.jump_pressed = 1;
        tick(r, 1.0f / 60.0f);
        CHECK(r->jumps == 1 && flat(r) > 19.5f, "for a jump (%.1f)", flat(r));
        r = towed();
        r->in.hook_held[0] = 0;
        run(r, 1.5f, 60);
        CHECK(fabsf(flat(r) - r->p.run_speed) < 0.2f, "without one it ends in a run (%.1f)", flat(r));
    }
    { /* The other hook, in a building */
        rig_t* r = towed();
        float before;
        add_box(r, 25.0f, r->s.pos[1] + 40.0f, 40.0f, 10.0f, 30.0f, 40.0f);
        before = flat(r);
        r->in.cam_pitch_rad = 0.2f;
        r->in.cam_yaw_rad = -0.4f;
        r->in.hook_held[1] = 1;
        run(r, 0.3f, 60);
        CHECK(r->tow_outs == 1 && !r->ds.towed_by && r->s.hook[0].phase == MG_HOOK_READY && r->s.hook[1].phase == MG_HOOK_ATTACHED && !r->s.on_ground, "the other hook takes you out of it");
        CHECK(flat(r) > 0.95f * before && r->s.pos[2] > 0.2f, "with the speed (%.1f -> %.1f)", before, flat(r));
    }
    { /* Over to another vehicle */
        rig_t* r = towed();
        r->traffic.count = 2;
        r->car[1] = r->car[0];
        r->car[1].id = 8;
        r->car[1].pos[0] = 8.0f;
        r->car[1].pos[1] += 10.0f;
        r->in.cam_yaw_rad = -atan2f(8.0f, behind(r) + 10.0f);
        r->in.cam_pitch_rad = 0.0f;
        r->in.hook_held[1] = 1;
        run(r, 3.0f, 60);
        CHECK(r->ds.towed_by == 8 && r->s.pos[0] > 5.0f && r->tow_outs == 0, "a hook in another one changes over (%d, %.1f)", r->ds.towed_by, r->s.pos[0]);
    }
}

static void test_tow_ends(void) {
    rig_t* r = towed();
    float before = flat(r);
    r->traffic.count = 0;
    tick(r, 1.0f / 60.0f);
    CHECK(!r->ds.towed_by && r->s.hook[0].phase == MG_HOOK_READY && r->s.hook[0].release == MG_RELEASE_GONE && (r->hook_events & MG_HOOK_RELEASED), "a vehicle that is gone lets go");
    CHECK(fabsf(flat(r) - before) < 0.5f && r->edges == 0 && r->boosts == 0, "and nothing else changes (%.1f -> %.1f)", before, flat(r));
    run(r, 0.5f, 60);
    CHECK(r->s.hook[0].phase == MG_HOOK_READY && isfinite(r->s.pos[0]), "the button has to be pressed anew");

    r = towed();
    before = r->s.pos[1];
    r->car[0].pos[1] += 300.0f; /* Put back to the start of its round */
    tick(r, 1.0f / 60.0f);
    CHECK(!r->ds.towed_by && r->s.pos[1] - before < 1.0f && flat(r) < 21.0f, "one that is put somewhere else does not fling you there");

    r = road(35.0f, 0.0f, 20.0f); /* Gone while the hook flies */
    r->p.hook_speed = 60.0f;
    r->in.hook_held[0] = 1;
    run(r, 0.1f, 60);
    CHECK(r->s.hook[0].phase == MG_HOOK_FLYING && r->ds.vehicle[0] == 7, "on its way");
    r->traffic.count = 0;
    tick(r, 1.0f / 60.0f);
    CHECK(r->s.hook[0].phase == MG_HOOK_READY && !r->ds.vehicle[0], "a hook in flight comes back as well");

    r = road(20.0f, 0.0f, 0.0f); /* Behind a building, before the player gets anywhere near it */
    r->in.hook_held[0] = 1;
    run(r, 0.3f, 60);
    CHECK(r->ds.towed_by == 7, "a parked one pulls you in");
    add_box(r, 0.0f, r->car[0].pos[1] - 4.0f, 5.0f, 5.0f, 0.5f, 5.0f);
    run(r, 0.25f, 60);
    CHECK(r->ds.towed_by == 7, "a lamp post does not end it at once");
    run(r, 0.25f, 60);
    CHECK(!r->ds.towed_by && r->s.hook[0].release == MG_RELEASE_BLOCKED && r->s.pos[1] < r->car[0].pos[1] - 5.0f, "a building in between does (%d)", r->s.hook[0].release);

    r = towed(); /* Dragged into a wall that did not stop the vehicle */
    add_box(r, 0.0f, r->s.pos[1] + 30.0f, 10.0f, 20.0f, 1.0f, 10.0f);
    run(r, 2.5f, 60);
    CHECK(!r->ds.towed_by && r->s.pos[1] < r->w.box[r->w.count - 1].center[1], "a wall in the way ends it too");
}

static void test_no_tow(void) {
    rig_t* r = road(20.0f, 0.0f, 20.0f);
    int k;
    r->d.tow_on = 0;
    r->in.hook_held[0] = 1;
    run(r, 1.0f, 60);
    CHECK(r->tows == 0 && flat(r) < 0.1f, "turned off, vehicles are not there");
    r = road(20.0f, 0.0f, 20.0f);
    r->in.auto_hooks = 1;
    r->in.wish_forward = 1.0f;
    run(r, 2.0f, 60);
    CHECK(r->tows == 0, "automatic hooks leave them alone");
    r = road(60.0f, 0.0f, 20.0f);
    r->in.hook_held[0] = 1;
    run(r, 0.5f, 60);
    CHECK(r->tows == 0, "looking level down the street a far one does not take the hook");
    r = road(20.0f, 0.0f, 20.0f);
    add_box(r, 0.0f, -990.0f, 5.0f, 5.0f, 1.0f, 5.0f);
    r->car[0].vel[1] = 0.0f;
    tick(r, 1.0f / 60.0f);
    CHECK(r->ds.aim_vehicle == 0, "nor one behind a wall");
    r = road(20.0f, 0.0f, 20.0f); /* Nonsense in the list */
    r->car[0].vel[1] = NAN;
    r->in.hook_held[0] = 1;
    for (k = 0; k < 60; ++k) tick(r, 1.0f / 60.0f);
    CHECK(isfinite(r->s.pos[0] + r->s.pos[1] + r->s.pos[2] + r->s.vel[0] + r->s.vel[1]), "broken vehicles do no harm");
}

/* One that flies overhead lifts you like any other hook, and takes you along */
static void test_carried(void) {
    rig_t* r = road(15.0f, 0.0f, 12.0f);
    r->car[0].pos[2] = 25.0f;
    r->in.cam_pitch_rad = atan2f(25.0f, 15.0f);
    r->in.hook_held[0] = r->in.reel_held = 1;
    run(r, 2.0f, 60);
    r->in.reel_held = 0;
    run(r, 6.0f, 60);
    CHECK(r->ds.vehicle[0] == 7 && !r->ds.towed_by && r->s.pos[2] > 2.0f && fabsf(behind(r)) < 24.0f && r->s.vel[1] > 0.0f, "carried along under it (%.1f m up, %.1f m behind, %.1f m/s)", r->s.pos[2], behind(r), flat(r));
}

/* The traffic of the town: smooth, never in a building or in another vehicle */
static void test_traffic(void) {
    static pt_box_t box[PT_MAX_BOXES];
    const int boxes = pt_build(box);
    float nearest = 1e9f, jump = 0.0f, off = -99.0f;
    int i, k, f, inside = 0;
    for (f = 0; f < 1200; ++f) {
        gm_vehicle_t v[PV_COUNT], next;
        const float t = 0.05f * (float)f;
        for (i = 0; i < PV_COUNT; ++i) {
            const gm_vehicle_t* a = &v[i];
            float c, s;
            pv_vehicle(i, t, &v[i]);
            pv_vehicle(i, t + 0.01f, &next);
            jump = fmaxf(jump, hypotf(next.pos[0] - a->pos[0] - 0.01f * a->vel[0], next.pos[1] - a->pos[1] - 0.01f * a->vel[1]));
            off = fmaxf(off, fmaxf(fabsf(a->pos[0]) - PT_HALF_X, fabsf(a->pos[1]) - PT_HALF_Y) + 5.0f);
            c = fabsf(cosf(a->yaw));
            s = fabsf(sinf(a->yaw));
            for (k = 0; k < boxes; ++k) {
                const pt_box_t* b = &box[k];
                if (b->kind == PT_GROUND || b->center[2] - b->half[2] > 4.0f) continue;
                inside += fabsf(a->pos[0] - b->center[0]) < b->half[0] + a->half[0] * c + a->half[1] * s && fabsf(a->pos[1] - b->center[1]) < b->half[1] + a->half[0] * s + a->half[1] * c;
            }
            for (k = 0; k < i; ++k) nearest = fminf(nearest, hypotf(a->pos[0] - v[k].pos[0], a->pos[1] - v[k].pos[1]));
        }
    }
    CHECK(inside == 0 && off < 0.0f, "no vehicle in a building (%d) or off the ground", inside);
    CHECK(nearest > 7.0f, "none in another (%.1f m)", nearest);
    CHECK(jump < 0.02f, "and they drive smoothly (%.3f m)", jump);
    { /* Once round behind one, corners and all */
        rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 0);
        int lost = 0;
        r->w.count = 0;
        for (k = 0; k < boxes; ++k) r->w.box[r->w.count++] = box[k];
        r->traffic.count = PV_COUNT;
        for (f = 0; f < 60 * 57; ++f) {
            for (i = 0; i < PV_COUNT; ++i) pv_vehicle(i, (float)f / 60.0f, &r->car[i]);
            if (f == 0) {
                r->s.pos[0] = r->car[12].pos[0];
                r->s.pos[1] = r->car[12].pos[1] - 15.0f;
                r->in.hook_held[0] = 1;
            }
            tick(r, 1.0f / 60.0f);
            if (f > 60 && !r->ds.towed_by && !lost) lost = f;
        }
        CHECK(!lost, "towed all the way round the town (lost after %.1f s at %.0f, %.0f, why %d)", (float)lost / 60.0f, r->s.pos[0], r->s.pos[1], r->s.hook[0].release);
    }
}

/* ---- Wall kick ---- */

/* In the air in front of a high wall whose face is at y = 20 */
static rig_t* near_wall(mg_preset_id_t preset, float gap, float ahead, float along) {
    rig_t* r = rig(preset, 0, 20.0f - gap, 100.0f);
    add_box(r, 0.0f, 40.0f, 100.0f, 400.0f, 20.0f, 100.0f);
    r->s.vel[0] = along;
    r->s.vel[1] = ahead;
    return r;
}

/* ---- Machine aim ---- */

/* A training machine `ahead` m to the north, level with the player who looks at it. Its plate is on the far side at yaw 0 + pi */
static float seek_top(mg_preset_id_t id) { mg_params_t p; mg_params_defaults(id, &p); return p.top_speed; }

static rig_t* seek_rig(mg_preset_id_t preset, float ahead, float yaw) {
    rig_t* r = rig(preset, 0.0f, 0.0f, 40.0f);
    gm_vehicle_t* v = &r->car[0];
    v->id = 1;
    v->hold = 1;
    v->round = 1.6f;
    v->half[0] = v->half[1] = 1.4f;
    v->half[2] = 1.2f;
    v->pos[1] = ahead;
    v->pos[2] = 41.0f - v->half[2];
    v->yaw = yaw;
    r->traffic.count = 1;
    return r;
}

static void test_seek(void) {
    int f, k, way;
    for (f = 0; f < 3; ++f) {
        const float fps = k_fps[f];
        rig_t* r;
        for (k = 0; k < 2; ++k) for (way = -1; way <= 1; ++way) { /* On it, and a little to either side */
            r = seek_rig(MG_PRESET_FLOW, 35.0f, 0.0f);
            add_box(r, 0.0f, 55.0f, 60.0f, 40.0f, 5.0f, 60.0f);  /* Behind it */
            add_box(r, 14.0f, 30.0f, 60.0f, 8.0f, 15.0f, 60.0f); /* Beside it */
            r->in.cam_yaw_rad = 0.09f * (float)way;
            tick(r, 1.0f / fps);
            CHECK(r->ds.aim_vehicle == 1, "the marks are on it before a button is pressed");
            r->in.hook_pressed[k] = r->in.hook_held[k] = 1;
            tick(r, 1.0f / fps);
            r->in.hook_pressed[k] = 0;
            run(r, 0.6f, fps);
            CHECK(r->ds.vehicle[k] == 1 && !r->ds.vehicle[!k] && r->s.hook[k].phase == MG_HOOK_ATTACHED && r->s.hook[!k].phase == MG_HOOK_READY, "%.0f fps, hook %d, %.2f rad beside: one press, that hook, and the machine before the walls", fps, k, r->in.cam_yaw_rad);
            CHECK(hypotf(r->s.hook[k].anchor[0], r->s.hook[k].anchor[1] - 35.0f) < 1.7f, "it holds on the machine itself");
        }
        r = seek_rig(MG_PRESET_FLOW, 35.0f, 0.0f); /* Both */
        for (k = 0; k < 2; ++k) r->in.hook_pressed[k] = r->in.hook_held[k] = 1;
        tick(r, 1.0f / fps);
        r->in.hook_pressed[0] = r->in.hook_pressed[1] = 0;
        run(r, 0.6f, fps);
        CHECK(r->ds.vehicle[0] == 1 && r->ds.vehicle[1] == 1 && !r->tows, "%.0f fps: both hooks go to it, and it does not tow", fps);

        for (way = 0; way < 5; ++way) { /* Not for it */
            static const char* why[] = {"a building before it", "a building in between", "looking elsewhere", "too far", "off, at a building beside it"};
            r = seek_rig(MG_PRESET_FLOW, way == 3 ? 85.0f : 45.0f, 0.0f);
            add_box(r, 0.0f, 115.0f, 60.0f, 80.0f, 5.0f, 60.0f);
            if (way == 0) { add_box(r, -9.0f, 25.0f, 60.0f, 7.0f, 5.0f, 60.0f); r->in.cam_yaw_rad = 0.09f; }
            if (way == 1) add_box(r, 0.0f, 25.0f, 60.0f, 6.0f, 5.0f, 60.0f);
            if (way == 2) r->in.cam_yaw_rad = 0.25f;
            if (way == 4) { r->d.seek_on = 0; r->d.tow_on = 0; r->in.cam_yaw_rad = 0.09f; }
            r->in.hook_pressed[0] = r->in.hook_held[0] = 1;
            tick(r, 1.0f / fps);
            r->in.hook_pressed[0] = 0;
            CHECK(!r->ds.aim_vehicle && !r->ds.vehicle[0], "%.0f fps: %s, so the hook is not for the machine", fps, why[way]);
            run(r, 0.8f, fps);
            CHECK(!r->ds.vehicle[0], "%s, and does not catch it on the way", why[way]);
        }
        { /* Driving across: the marks and the hook go along */
            r = seek_rig(MG_PRESET_FLOW, 30.0f, 0.5f * 3.14159f);
            r->car[0].vel[0] = 8.0f;
            r->in.hook_pressed[0] = r->in.hook_held[0] = 1;
            tick(r, 1.0f / fps);
            r->in.hook_pressed[0] = 0;
            run(r, 1.5f, fps);
            CHECK(r->ds.vehicle[0] == 1 && r->car[0].pos[0] > 11.0f && hypotf(r->s.hook[0].anchor[0] - r->car[0].pos[0], r->s.hook[0].anchor[1] - r->car[0].pos[1]) < 2.0f && !r->ds.towed_by, "%.0f fps: the hook goes along with one that drives across", fps);
        }
    }
    for (k = 0; k < MG_PRESET_COUNT; ++k) for (f = 0; f < 3; ++f) { /* No faster than the gear is anyway */
        float top[2] = {0.0f, 0.0f}; /* Without and with. A dive is faster than the top speed either way */
        int i, on;
        for (on = 0; on < 2; ++on) {
            rig_t* r = seek_rig((mg_preset_id_t)k, 50.0f, 1.2f);
            r->d.seek_on = on;
            r->s.vel[1] = 25.0f;
            r->in.reel_held = 1;
            r->in.hook_pressed[0] = r->in.hook_held[0] = 1;
            for (i = 0; i < (int)(3.0f * k_fps[f]); ++i) {
                tick(r, 1.0f / k_fps[f]);
                r->in.hook_pressed[0] = 0;
                top[on] = fmaxf(top[on], r->s.speed);
            }
        }
        CHECK(top[1] <= top[0] + fmaxf(1.5f, 0.025f * seek_top((mg_preset_id_t)k)), "%s, %.0f fps: reeling in at a machine is no faster than without the help (%.1f and %.1f m/s)", mg_preset_name((mg_preset_id_t)k), k_fps[f], top[1], top[0]);
    }
    { /* Away from machines nothing changes, whatever the setting says */
        int on;
        float end[2][3];
        for (on = 0; on < 2; ++on) {
            rig_t* r = rig(MG_PRESET_FLOW, 0.0f, -40.0f, 40.0f);
            street(r);
            r->d.seek_on = on;
            r->s.vel[1] = 20.0f;
            r->in.hook_pressed[0] = r->in.hook_held[0] = r->in.reel_held = 1;
            tick(r, 1.0f / 60.0f);
            r->in.hook_pressed[0] = 0;
            run(r, 2.0f, 60.0f);
            memcpy(end[on], r->s.pos, sizeof(end[on]));
        }
        CHECK(!memcmp(end[0], end[1], sizeof(end[0])), "with no machine near, the flight is the same to the last bit");
    }
}

static void press(rig_t* r, float fps) { /* A tap of 0.08 s */
    r->in.jump_pressed = 1;
    r->jump_held = 1;
    run(r, 0.08f, fps);
    r->jump_held = 0;
    tick(r, 1.0f / fps);
}

/* A tap on what moves: a machine hooks hold on to, and a car that would tow. Seconds of the buttons up and down, 0.06 s each */
enum { TAP_MACHINE, TAP_MACHINE_SEEK, TAP_CAR, TAP_CAR_BELOW, TAP_CAR_COMES, TAP_TARGETS };
static rig_t* tap_rig(int target, int mode) {
    rig_t* r = target <= TAP_MACHINE_SEEK ? seek_rig(MG_PRESET_FLOW, 20.0f, 0.0f)
                                          : road(target == TAP_CAR_COMES ? 30.0f : 20.0f, target == TAP_CAR_BELOW ? 12.0f : 0.0f, target == TAP_CAR_COMES ? -12.0f : 12.0f);
    if (target <= TAP_MACHINE_SEEK) {
        r->d.seek_on = target == TAP_MACHINE_SEEK;
        r->car[0].vel[1] = 3.0f;
        r->s.vel[1] = 10.0f;
    }
    r->p.hook_mode = mode;
    r->in.wish_forward = 1.0f;
    run(r, 0.1f, 60);
    return r;
}
static void taps(rig_t* r, int both, float fps) { /* Once, or twice where a tap holds on. Stops with the boost */
    const int times = r->p.hook_mode == MG_HOOKS_HOLD ? 1 : 2, was = r->boosts;
    int i, k, n = (int)(0.06f * fps + 0.5f);
    for (i = 0; i < times; ++i) {
        r->in.hook_held[0] = 1;
        r->in.hook_held[1] = both;
        for (k = 0; k < n && r->boosts == was; ++k) tick(r, 1.0f / fps);
        r->in.hook_held[0] = r->in.hook_held[1] = 0;
        for (k = 0; k < n && r->boosts == was; ++k) tick(r, 1.0f / fps);
    }
    for (k = 0; k < (int)(0.5f * fps) && r->boosts == was; ++k) tick(r, 1.0f / fps);
}

static void test_tap_moving(void) {
    static const int modes[3] = {MG_HOOKS_HOLD, MG_HOOKS_TOGGLE, MG_HOOKS_EITHER};
    int target, m, both, f;
    for (target = 0; target < TAP_TARGETS; ++target) for (m = 0; m < 3; ++m) {
        const int car = target >= TAP_CAR;
        for (both = 0; both < 2; ++both) for (f = 0; f < 3; ++f) {
            float up, on;
            rig_t* r = tap_rig(target, modes[m]);
            r->d.tap_push = 0.0f;
            taps(r, both, k_fps[f]);
            up = r->s.vel[1];
            r = tap_rig(target, modes[m]);
            taps(r, both, k_fps[f]);
            CHECK(r->boosts == 1 && r->s.vel[2] > 12.0f && r->s.vel[2] < 13.01f && !r->s.on_ground, "target %d, mode %d, %d hooks, %.0f fps: boosts (%d, %.1f m/s up)", target, m, 1 + both, k_fps[f], r->boosts, r->s.vel[2]);
            CHECK(r->s.vel[1] - up > 5.0f && r->s.vel[1] - up < 6.1f, "target %d, mode %d, %d hooks, %.0f fps: and forward (%.1f m/s more)", target, m, 1 + both, k_fps[f], r->s.vel[1] - up);
            CHECK(!r->ds.towed_by && !r->ds.vehicle[0] && !r->ds.vehicle[1] && r->tows <= car, "target %d, mode %d: off it (%d tows)", target, m, r->tows);
            r->in.wish_forward = 0.0f; /* No steering in the air */
            on = r->s.vel[1];
            run(r, 0.7f, k_fps[f]);
            CHECK(r->boosts == 1 && r->edges + r->jumps + r->tow_outs + r->kicks == 0 && fabsf(r->s.vel[1] - on) < 2.0f && r->s.hook[0].phase == MG_HOOK_READY && r->s.hook[1].phase == MG_HOOK_READY, "target %d, mode %d: one launch and no other (%d boosts, %d edges, %d jumps, %d tow outs, %.1f -> %.1f m/s)", target, m, r->boosts, r->edges, r->jumps, r->tow_outs, on, r->s.vel[1]);
        }
        { /* The wait is the same one. With automatic hooks there is no boost */
            rig_t* r = tap_rig(target, modes[m]);
            r->ds.tap_wait = 1.4f;
            taps(r, 0, 60);
            CHECK(r->boosts == 0 && !r->ds.towed_by && r->s.vel[2] < 8.0f, "target %d, mode %d: not during the wait", target, m);
            r = tap_rig(target, modes[m]);
            r->in.auto_hooks = 1;
            taps(r, 0, 60);
            CHECK(r->boosts == 0, "target %d, mode %d: not with automatic hooks", target, m);
            r = tap_rig(target, modes[m]);
            r->d.tap_on = 0;
            taps(r, 0, 60);
            CHECK(r->boosts == 0, "target %d, mode %d: not when turned off", target, m);
        }
        { /* Held, or holding by itself after one tap: as ever, and so is letting go */
            rig_t* r = tap_rig(target, modes[m]);
            r->in.hook_held[0] = 1;
            run(r, 0.06f, 60);
            r->in.hook_held[0] = modes[m] == MG_HOOKS_HOLD;
            run(r, 1.0f, 60);
            CHECK(r->s.hook[0].phase == MG_HOOK_ATTACHED && r->tows == car && r->boosts == 0, "target %d, mode %d: a hook that stays holds or tows (%d tows)", target, m, r->tows);
            r->in.hook_held[0] = !r->in.hook_held[0];
            run(r, 0.05f, 60);
            r->in.hook_held[0] = 0;
            run(r, 0.3f, 60);
            CHECK(r->s.hook[0].phase == MG_HOOK_READY && r->boosts + r->edges + r->jumps + r->tow_outs == 0, "target %d, mode %d: letting go later only lets go (%d boosts)", target, m, r->boosts);
        }
        if (target == TAP_CAR) { /* Hooked, and off again by jump at once, with the button up in the same moment */
            rig_t* r = tap_rig(target, modes[m]);
            r->in.hook_held[0] = 1;
            for (f = 0; f < 60 && !r->tows; ++f) tick(r, 1.0f / 60.0f);
            r->in.hook_held[0] = 0;
            r->in.jump_pressed = r->jump_held = 1;
            tick(r, 1.0f / 60.0f);
            r->jump_held = 0;
            run(r, 0.5f, 60);
            CHECK(r->tows == 1 && r->tow_outs == 1 && r->boosts == 0, "mode %d: a jump out of the tow is that and no boost (%d, %d)", m, r->tow_outs, r->boosts);
        }
    }
    { /* Let go while the hook is on its way: it flies on, catches the car, and never tows */
        rig_t* r = tap_rig(TAP_CAR, MG_HOOKS_HOLD);
        r->p.hook_speed = 100.0f;
        taps(r, 0, 60);
        CHECK(r->boosts == 1 && r->caught == 1 && r->tows == 0 && !r->ds.towed_by, "a tap ahead of its hook boosts without a tow (%d, %d tows)", r->boosts, r->tows);
    }
    { /* Towed, and a tap of the other hook on a second car */
        rig_t* r = towed();
        r->traffic.count = 2;
        r->car[1] = r->car[0];
        r->car[1].id = 8;
        r->car[1].pos[0] = 8.0f;
        r->car[1].pos[1] += 10.0f;
        r->in.cam_yaw_rad = -atan2f(8.0f, behind(r) + 10.0f);
        r->in.cam_pitch_rad = 0.0f;
        r->in.hook_held[1] = 1;
        run(r, 0.05f, 60);
        r->in.hook_held[1] = 0;
        run(r, 0.4f, 60);
        CHECK(r->boosts == 1 && !r->ds.towed_by && r->tows == 1 && r->tow_outs + r->jumps + r->edges == 0, "a tap on another car leaves the tow with one boost (%d, %d tows, %d tow outs)", r->boosts, r->tows, r->tow_outs);
    }
}

static void test_kick(void) {
    static const float speeds[5] = {0.0f, 5.0f, 15.0f, 30.0f, 50.0f};
    int f, v, a, k;
    for (f = 0; f < 3; ++f) for (v = 0; v < 5; ++v) for (a = 0; a < 2; ++a) {
        const float fps = k_fps[f], away = 0.35f + 1.2f + 0.12f * speeds[v]; /* The faster, the earlier it is pressed */
        rig_t* r = near_wall(MG_PRESET_FLOW, away, speeds[v], a ? 20.0f : 0.0f);
        float along = a ? 20.0f : 0.0f;
        tick(r, 1.0f / fps);
        press(r, fps);
        for (k = 0; k < (int)(0.3f * fps) && !r->kicks; ++k) tick(r, 1.0f / fps);
        CHECK(r->kicks == 1 && r->s.vel[1] < -8.5f && r->s.vel[2] > 4.0f, "%.0f fps, %.0f m/s from %.1f m: kicks away and up (%d, %.1f, %.1f)", fps, speeds[v], away, r->kicks, r->s.vel[1], r->s.vel[2]);
        CHECK(!a || r->s.vel[0] > along - 1.0f, "and keeps the speed along the wall (%.1f)", r->s.vel[0]);
    }
    for (k = 0; k < MG_PRESET_COUNT; ++k) {
        rig_t* r = near_wall((mg_preset_id_t)k, 1.5f, 3.0f, 0.0f);
        tick(r, 1.0f / 60.0f);
        CHECK(r->p.wall_kick <= 0.0f || r->ds.kick_ready, "%s: it says that a kick is possible", mg_preset_name((mg_preset_id_t)k));
        press(r, 60);
        CHECK(r->p.wall_kick <= 0.0f || (r->kicks == 1 && !r->ds.kick_ready), "%s kicks", mg_preset_name((mg_preset_id_t)k));
    }
    for (f = 0; f < 3; ++f) { /* Just after: 0.1 s past the end of a wall */
        rig_t* r = rig(MG_PRESET_FLOW, 1.0f, -3.0f, 50.0f);
        add_box(r, -10.0f, -50.0f, 50.0f, 10.0f, 50.0f, 50.0f);
        r->s.vel[1] = 20.0f;
        run(r, 0.3f, k_fps[f]); /* 3 m past its end */
        press(r, k_fps[f]);
        CHECK(r->kicks == 1 && r->s.vel[0] > 8.0f, "%.0f fps: a press a moment too late counts (%d, %.1f)", k_fps[f], r->kicks, r->s.vel[0]);
    }
}

static void test_no_kick(void) {
    int f, i;
    rig_t* r;
    for (f = 0; f < 3; ++f) { /* Down the middle of a street, jump pressed all the time, high up and along the floor */
        r = rig(MG_PRESET_FLOW, 0, 0, 60);
        street(r);
        r->s.vel[1] = 45.0f;
        r->in.wish_forward = 1.0f;
        for (i = 0; i < (int)(8.0f * k_fps[f]); ++i) {
            r->jump_held = i % 6 < 3;
            r->in.jump_pressed = i % 6 == 0;
            tick(r, 1.0f / k_fps[f]);
        }
        CHECK(r->kicks == 0, "%.0f fps: none in the middle of a street (%d)", k_fps[f], r->kicks);
        /* Rush jumps along a wall, each pressed a little early */
        r = landing(30.0f);
        add_box(r, 21.2f, 500.0f, 50.0f, 20.0f, 600.0f, 50.0f);
        for (i = 0; i < (int)(6.0f * k_fps[f]); ++i) {
            r->jump_held = r->s.vel[2] < 0.0f && r->s.pos[2] < 0.15f * -r->s.vel[2];
            if (r->jump_held && r->ds.jump_buffer <= 0.0f) r->in.jump_pressed = 1;
            tick(r, 1.0f / k_fps[f]);
        }
        CHECK(r->kicks == 0 && r->jumps >= 5 && flat(r) > 28.0f, "%.0f fps: rushing along a wall goes on (%d kicks, %d jumps, %.1f)", k_fps[f], r->kicks, r->jumps, flat(r));
        /* Holding on to jump kicks once */
        r = near_wall(MG_PRESET_FLOW, 1.5f, 10.0f, 0.0f);
        r->in.wish_forward = 1.0f;
        r->in.jump_pressed = r->jump_held = 1;
        run(r, 1.5f, k_fps[f]);
        CHECK(r->kicks == 1, "%.0f fps: one press, one kick (%d)", k_fps[f], r->kicks);
    }
    r = near_wall(MG_PRESET_FLOW, 5.0f, 0.0f, 0.0f);
    tick(r, 1.0f / 60.0f);
    CHECK(!r->ds.kick_ready, "a wall 5 m away is too far");
    press(r, 60);
    CHECK(r->kicks == 0, "and stays there");
    r = near_wall(MG_PRESET_FLOW, 1.5f, 0.0f, 0.0f);
    r->d.kick_on = 0;
    press(r, 60);
    CHECK(r->kicks == 0 && !r->ds.kick_ready, "turned off, it takes a touch as in the gear");
    r = near_wall(MG_PRESET_FLOW, 0.4f, 8.0f, 0.0f);
    r->d.kick_on = 0;
    run(r, 0.1f, 60);
    press(r, 60);
    CHECK(r->kicks == 1, "which still works");
    r = near_wall(MG_PRESET_FLOW, 1.5f, 0.0f, 0.0f);
    r->p.wall_kick = 0.0f;
    press(r, 60);
    CHECK(r->kicks == 0 && !r->ds.kick_ready, "a gear without a wall kick gets none");
    r = near_wall(MG_PRESET_FLOW, 2.4f, 0.0f, 0.0f);
    r->d.kick_reach = 3.0f;
    press(r, 60);
    CHECK(r->kicks == 1, "the distance can be set");
    for (i = 0; i < MG_PRESET_COUNT; ++i) { /* Back to the same wall, again and again, with jump pressed five times a second */
        float top = 0.0f, late = 0.0f;
        int k;
        r = near_wall((mg_preset_id_t)i, 1.0f, 5.0f, 0.0f);
        r->w.box[1].half[2] = r->w.box[1].center[2] = 1000.0f;
        r->in.wish_forward = 1.0f;
        for (k = 0; k < 1200; ++k) {
            r->jump_held = k % 12 < 6;
            r->in.jump_pressed = k % 12 == 0;
            tick(r, 1.0f / 60.0f);
            if (k < 240) top = fmaxf(top, r->s.pos[2]);
            else late = fmaxf(late, r->s.pos[2]);
            if (r->s.on_ground) break;
        }
        CHECK(top < 115.0f && late < top, "%s: no way up a single wall (%.0f, then %.0f, %d kicks)", mg_preset_name((mg_preset_id_t)i), top, late, r->kicks);
    }
}

/* With a hook in the wall: a tap of jump kicks, holding it reels, letting go of the hook goes over the edge */
static void test_kick_hooked(void) {
    int f, v;
    for (f = 0; f < 3; ++f) for (v = 0; v < 2; ++v) {
        const float fps = k_fps[f], ahead = v ? 25.0f : 0.0f, gap = v ? 3.0f : 1.0f;
        rig_t* r = at_wall(MG_PRESET_FLOW, gap, 9.0f, ahead, 0.0f, 0);
        tick(r, 1.0f / fps);
        press(r, fps);
        CHECK(r->kicks == 1 && r->edges == 0 && r->s.hook[0].phase == MG_HOOK_READY && r->s.vel[1] < -8.0f, "%.0f fps, %.0f m/s: a tap of jump leaves hook and wall (%d, %.1f)", fps, ahead, r->kicks, r->s.vel[1]);
        run(r, 0.3f, fps);
        CHECK(r->s.hook[0].phase == MG_HOOK_READY && r->kicks == 1, "and the hook button has to be pressed anew");

        r = at_wall(MG_PRESET_FLOW, gap, 9.0f, ahead, 0.0f, 0);
        tick(r, 1.0f / fps);
        r->in.jump_pressed = r->jump_held = r->in.reel_held = 1;
        run(r, 0.4f, fps);
        CHECK(r->kicks == 0 && r->s.hook[0].phase == MG_HOOK_ATTACHED, "holding it reels");
        r->jump_held = r->in.reel_held = 0;
        tick(r, 1.0f / fps);
        CHECK(r->kicks == 0, "and does not kick at the end either");

        r = at_wall(MG_PRESET_FLOW, gap, 9.0f, ahead, 0.0f, 0); /* Let go, then jump: over the edge, but the player wants off */
        let_go(r, fps);
        run(r, 0.05f, fps);
        CHECK(r->edges == 1 && r->kicks == 0, "letting go goes over the edge");
        press(r, fps);
        CHECK(r->kicks == 1 && r->ds.edge_time == 0.0f && r->s.vel[1] < -8.0f, "%.0f fps, %.0f m/s: jump on the way up kicks off instead (%d)", fps, ahead, r->kicks);

        r = at_wall(MG_PRESET_FLOW, gap, 9.0f, ahead, 0.0f, 0); /* Jump, and let go of the hook a moment later */
        tick(r, 1.0f / fps);
        r->in.jump_pressed = r->jump_held = 1;
        run(r, 0.07f, fps);
        let_go(r, fps);
        CHECK(r->kicks == 1 && r->edges == 0, "both at once is a kick (%d, %d)", r->kicks, r->edges);

        r = at_wall(MG_PRESET_FLOW, gap, 4.0f, ahead, 0.0f, 0); /* Early for the landing on top */
        let_go(r, fps);
        while (r->ds.edge_time > 0.0f && r->s.pos[2] < 38.4f) tick(r, 1.0f / fps);
        press(r, fps);
        run(r, 1.0f, fps);
        CHECK(r->edges == 1 && r->kicks == 0 && r->s.pos[1] > 20.5f, "close to the edge jump no longer kicks (%d, %.1f)", r->kicks, r->s.pos[1]);
    }
    { /* Automatic hooks: jump near a wall kicks, and the hooks wait a little */
        rig_t* r = at_wall(MG_PRESET_FLOW, 1.0f, 9.0f, 0.0f, 0.0f, 0);
        r->in.auto_hooks = 1;
        r->in.hook_held[0] = 0;
        run(r, 0.05f, 60);
        CHECK(r->ds.kick_ready, "ready with automatic hooks");
        press(r, 60);
        CHECK(r->kicks == 1 && r->s.vel[1] < -6.0f, "and kicks (%d, %.1f)", r->kicks, r->s.vel[1]);
    }
}

/* ---- Camera ---- */

static void test_camera(void) {
    rig_t* r = rig(MG_PRESET_FLOW, 0, -1000, 0.0f);
    gm_camera_t still;
    run(r, 2.0f, 60);
    CHECK(fabsf(r->cam.back) + fabsf(r->cam.side) + fabsf(r->cam.up) < 0.01f && r->cam.fov_scale < 1.01f, "on foot the camera is the usual one");
    r->s.phase = MG_AIR;
    r->s.vel[1] = 40.0f;
    gm_camera_init(&still);
    { int i; for (i = 0; i < 240; ++i) gm_camera_step(&r->d, &r->p, &r->s, 0, 0.0f, 1.0f / 60.0f, &still); }
    CHECK(still.fov_scale > 1.3f && still.fov_scale < 1.5f && still.back < -0.2f && fabsf(still.side) < 0.01f, "fast ahead: wide and further back (%.2f, %.2f m)", still.fov_scale, still.back);
    r->s.vel[0] = 30.0f;
    { int i; for (i = 0; i < 240; ++i) gm_camera_step(&r->d, &r->p, &r->s, 0, 0.0f, 1.0f / 60.0f, &still); }
    CHECK(still.side < -0.6f, "flying to the right it leans to the left (%.2f m)", still.side);
    r->s.vel[0] = 0.0f;
    r->s.vel[2] = -40.0f;
    { int i; for (i = 0; i < 240; ++i) gm_camera_step(&r->d, &r->p, &r->s, 0, 0.0f, 1.0f / 60.0f, &still); }
    CHECK(still.up > 0.5f, "in a dive it rises to look down (%.2f m)", still.up);
}

/* Catches and releases in any rhythm: the pull back stays within one kick, and moves no faster than one does */
static void test_kicks_do_not_stack(void) {
    static const int gaps[7] = {1, 2, 4, 7, 13, 24, 60};
    float single = 0.0f;
    int k, i;
    for (k = -1; k < 7; ++k) {
        gm_params_t d;
        mg_params_t p;
        mg_state_t s;
        gm_camera_t c;
        float deepest = 0.0f, quickest = 0.0f, was = 0.0f, low = 9.0f;
        gm_params_defaults(&d);
        mg_params_defaults(MG_PRESET_FLOW, &p);
        mg_state_init(&s);
        gm_camera_init(&c);
        d.camera_move = 0.0f; /* Kicks only */
        s.phase = MG_CABLE;
        s.hook[0].phase = MG_HOOK_ATTACHED;
        s.vel[1] = 30.0f;
        for (i = 0; i < 60; ++i) gm_camera_step(&d, &p, &s, 0, 0.0f, 1.0f / 60.0f, &c);
        for (i = 0; i < 600; ++i) {
            uint32_t e = 0;
            if (k < 0) e = i == 0 ? MG_HOOK_RELEASED : 0;
            else if (i % gaps[k] == 0) e = (i / gaps[k]) & 1 ? MG_HOOK_RELEASED : MG_HOOK_CAUGHT;
            gm_camera_step(&d, &p, &s, e, 0.0f, 1.0f / 60.0f, &c);
            deepest = fmaxf(deepest, -c.back);
            quickest = fmaxf(quickest, fabsf(c.back - was) * 60.0f);
            if (i > 120) low = fminf(low, -c.back);
            was = c.back;
        }
        if (k < 0) single = quickest;
        CHECK(deepest <= GM_KICK_MAX + 0.001f && deepest > 1.7f, "gap %d: no deeper than one kick (%.2f m)", k < 0 ? 0 : gaps[k], deepest);
        CHECK(quickest <= 1.6f * single + 0.01f, "gap %d: no quicker (%.1f m/s, one alone %.1f)", k < 0 ? 0 : gaps[k], quickest, single);
        if (k >= 0 && gaps[k] < 30) CHECK(low > 1.5f, "gap %d: it stays out instead of pumping (%.2f to %.2f m)", gaps[k], low, deepest);
    }
}

static void test_bad_input(void) {
    rig_t* r = rig(MG_PRESET_FLOW, 0, 0, 5);
    const mg_state_t before = r->s;
    int i;
    tick(r, 0.0f);
    CHECK(!memcmp(before.pos, r->s.pos, sizeof(before.pos)), "no time, no movement");
    memset(&r->d, 0xFF, sizeof(r->d));
    r->d.tap_on = r->d.rush_on = r->d.edge_on = r->d.tow_on = r->d.camera_on = 1;
    for (i = 0; i < 200; ++i) {
        r->in.hook_held[0] = i % 9 < 4;
        r->in.jump_pressed = i % 5 == 0;
        tick(r, i % 3 ? 1.0f / 60.0f : 5.0f);
    }
    CHECK(isfinite(r->s.pos[0] + r->s.pos[1] + r->s.pos[2]) && isfinite(r->cam.back + r->cam.fov_scale), "broken settings and frame times stay finite");
    r->in.safety_abort = 1;
    r->ds.chain = 4;
    tick(r, 1.0f / 60.0f);
    CHECK(r->ds.chain == 0 && r->s.hook[0].phase == MG_HOOK_READY, "an abort ends the rush and both hooks");
}

int main(void) {
    test_settings();
    test_off_is_the_gear();
    test_normal_swing();
    test_tap();
    test_tap_both();
    test_no_endless_height();
    test_hooks_do_not_wait();
    test_tap_latched();
    test_tap_push();
    test_no_endless_speed();
    test_rush_chain();
    test_skid();
    test_no_free_speed();
    test_wall_ends_rush();
    test_hook_out();
    test_reel_is_no_jump();
    test_edge();
    test_no_edge();
    test_edge_latched();
    test_tow();
    test_tow_out();
    test_tow_ends();
    test_no_tow();
    test_carried();
    test_traffic();
    test_seek();
    test_tap_moving();
    test_kick();
    test_no_kick();
    test_kick_hooked();
    test_camera();
    test_kicks_do_not_stack();
    test_bad_input();
    printf("gear_moves: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
