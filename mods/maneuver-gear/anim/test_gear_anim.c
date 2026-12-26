// SPDX-License-Identifier: MIT
/* test_gear_anim.c - Flies the scripted players of ../core/flight.h and looks at the body. --report prints the measurements. */
#include "gear_anim.h"
#define FL_PILOT_ONLY
#include "../core/flight.h"

#include <stdio.h>
#include <stdlib.h>

static int checks, failed, report;
#define CHECK(ok, ...) do { checks++; if (!(ok)) { failed++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static fl_world_t world;

static float gap(const float a[3], const float b[3]) { return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }

typedef struct seen { unsigned modes; float seconds[GA_MODES], snap, far, hip_off, deep, buried, point, forward, aiming, astray; int finite, changed, flips; ga_mode_t snap_mode; } seen_t;

static float depth(const float p[3], float r) {
    float deep = 0.0f;
    for (int i = 0; i < world.count; i++) {
        float in = 1e9f;
        for (int k = 0; k < 3; k++) in = fminf(in, world.box[i].half[k] + r - fabsf(p[k] - world.box[i].center[k]));
        deep = fmaxf(deep, in);
    }
    return deep;
}

static void fly(int preset, int pilot_style, ga_style_t style, int tricks, float fps, float seconds, seen_t* n) {
    mg_params_t p;
    mg_state_t s, before;
    mg_input_t in;
    fl_pilot_t pilot = { 0 };
    static ga_state_t a;
    ga_near_t around;
    float was[SP_JOINTS][3];
    const float dt = 1.0f / fps;
    mg_params_defaults((mg_preset_id_t)preset, &p);
    p.rehook = pilot_style == FL_BOTH || pilot_style == FL_ONE || pilot_style == FL_GAS; /* They never press again */
    memset(&in, 0, sizeof in);
    mg_state_init(&s);
    s.pos[1] = PT_START_Y + 8.0f;
    s.pos[2] = PT_START_Z + 0.05f;
    in.raycast = fl_ray;
    in.raycast_ctx = &world;
    in.on_ground = -1;
    pilot.style = (fl_style_t)pilot_style;
    ga_init(&a, 7u + (uint32_t)pilot_style);
    a.tricks = tricks;
    for (int f = 0; f < (int)(seconds * fps); f++) {
        memcpy(in.pos, s.pos, sizeof in.pos);
        memcpy(in.vel, s.vel, sizeof in.vel);
        in.dt_sec = dt;
        fl_steer(&pilot, &p, &s, dt, &in);
        in.crouch_held = pilot_style == FL_SWING && f % (int)(9 * fps) > (int)(7 * fps);
        if (in.crouch_held) in.hook_held[0] = in.hook_held[1] = 0;
        mg_step(&p, &in, &s, &s);
        in.cam_yaw_rad += s.camera_yaw_delta_rad;
        before = s;
        ga_look_around(fl_ray, &world, &s, &around);
        ga_step(style, &p, &s, &around, in.cam_yaw_rad, dt, &a);
        n->changed += memcmp(&before, &s, sizeof s) != 0;
        n->modes |= 1u << a.mode;
        n->seconds[a.mode] += dt;
        n->flips += a.mode == GA_FLIP && a.mode_time == 0.0f;
        const float middle[3] = { s.pos[0], s.pos[1], s.pos[2] + 0.95f };
        for (int j = 0; j < SP_JOINTS; j++) {
            float local[3];
            for (int k = 0; k < 3; k++) {
                n->finite &= isfinite(a.body.pos[j][k]);
                local[k] = a.body.pos[j][k] - a.body.pos[SP_HIPS][k];
            }
            n->far = fmaxf(n->far, gap(a.body.pos[j], middle));
            if (f > 1) {
                const float v = gap(local, was[j]) / dt;
                if (v > 34.0f && report) printf("  %.2f s %s in %s %.2f s clip %d: %.0f m/s, hold %.2f point %.2f L%d R%d\n", f * dt, sp_joint_name(j), ga_mode_name(a.mode), a.mode_time, a.clip, v, a.hold[j > SP_HEAD && (j & 1) == 0], a.point[j > SP_HEAD && (j & 1) == 0], s.hook[0].phase, s.hook[1].phase);
                if (v > n->snap) { n->snap = v; n->snap_mode = a.mode; }
            }
            memcpy(was[j], local, sizeof local);
        }
        if (a.mode == GA_REEL && a.mode_time > 0.4f && s.speed > 30.0f && s.vel[2] > -0.2f * s.speed) { /* Chest first, but never upside down */
            float to[3], way = 0.0f;
            for (int k = 0; k < 3; k++) to[k] = a.body.pos[SP_NECK][k] - a.body.pos[SP_HIPS][k];
            for (int k = 0; k < 3; k++) way += to[k] * s.vel[k] / s.speed;
            n->forward = fminf(n->forward, fminf(way + 0.15f, to[2] + 0.1f));
        }
        const float deep = fmaxf(depth(a.body.pos[SP_HEAD], 0.10f), depth(a.body.pos[SP_CHEST], 0.10f));
        n->deep = fmaxf(n->deep, deep);
        n->buried += deep > 0.12f ? dt : 0.0f;
        for (int k = 0; k < 2; k++) {
            n->hip_off = fmaxf(n->hip_off, gap(a.hip[k], a.body.pos[SP_HIPS]));
            if (s.hook[k].phase == MG_HOOK_FLYING && s.hook[k].time > 0.12f && a.mode != GA_FLIP && a.hold[k] > 0.9f) { /* Not while the arm comes back from a flip */
                float d[3], t[3], l = gap(s.hook[k].anchor, a.body.pos[SP_CHEST]), dots = 0;
                for (int i = 0; i < 3; i++) {
                    t[i] = (s.hook[k].anchor[i] - a.body.pos[SP_CHEST][i]) / l;
                    d[i] = a.body.palm[k][i] - a.body.pos[SP_CHEST][i];
                    dots += t[i] * d[i];
                }
                n->point = fminf(n->point, dots);
                n->aiming += dt;
                n->astray += dots < 0.1f ? dt : 0.0f; /* The body can turn faster than an arm comes across */
            }
        }
    }
}

/* A made-up flight on a cable: 24 m/s, up and down in arcs, and as a whole rising, level or sinking. */
typedef struct sway { float feet, drive, stretch, tuck, forward, effort; float knee[240][3]; } sway_t;

static void swing(float trend, int glance, ga_style_t style, sway_t* o) {
    enum { FPS = 60, WARM = 240, FRAMES = 240 };
    mg_params_t p;
    mg_state_t s;
    ga_state_t a;
    float y[2][FRAMES], z[2][FRAMES], mean[4] = { 0 };
    mg_params_defaults(MG_PRESET_FLOW, &p);
    mg_state_init(&s);
    ga_init(&a, 5);
    memset(o, 0, sizeof *o);
    o->drive = -9.0f;
    s.phase = MG_CABLE;
    s.pos[2] = 300.0f;
    s.ground_gap = 300.0f;
    s.speed = 24.0f;
    s.hook[0].phase = MG_HOOK_ATTACHED;
    s.hook[0].reeling = 1;
    for (int f = 0; f < WARM + FRAMES; f++) {
        const float t = (float)f / FPS, turn = 6.2831853f * t / 1.6f;
        s.vel[2] = trend + 7.0f * sinf(turn);
        s.vel[1] = sqrtf(24.0f * 24.0f - s.vel[2] * s.vel[2]);
        for (int k = 0; k < 3; k++) s.pos[k] += s.vel[k] / FPS;
        s.hook[0].tension = p.reel_power * (trend > 0.0f ? 1.0f : trend < 0.0f ? 0.3f : 0.6f);
        s.hook[0].time = s.hook[0].load = t;
        s.hook[0].anchor[0] = -12.0f;
        s.hook[0].anchor[1] = s.pos[1] + 18.0f;
        s.hook[0].anchor[2] = s.pos[2] + 16.0f;
        s.look_climb = glance ? sinf(6.0f * t) : 0.0f;
        ga_step(style, &p, &s, NULL, 0.0f, 1.0f / FPS, &a);
        if (f < WARM) continue;
        for (int k = 0; k < 2; k++) {
            y[k][f - WARM] = a.body.pos[SP_FOOT_L + k][1] - a.body.pos[SP_HIPS][1];
            z[k][f - WARM] = a.body.pos[SP_FOOT_L + k][2] - a.body.pos[SP_HIPS][2];
            mean[k] += y[k][f - WARM] / FRAMES;
            mean[2 + k] += z[k][f - WARM] / FRAMES;
        }
        for (int k = 0; k < 3; k++) o->knee[f - WARM][k] = a.body.pos[SP_SHIN_L][k] - a.body.pos[SP_HIPS][k];
        const float long_ = gap(a.body.pos[SP_HEAD], a.body.pos[SP_FOOT_L]);
        o->stretch = fmaxf(o->stretch, long_);
        o->tuck += long_ / FRAMES;
        o->forward += (a.body.pos[SP_HEAD][1] - a.body.pos[SP_HIPS][1]) / FRAMES;
        o->effort += a.effort / FRAMES;
        if (fabsf(s.vel[2] - trend) < 2.0f && cosf(turn) > 0.0f) /* Through the bottom */
            o->drive = fmaxf(o->drive, fmaxf(a.body.pos[SP_SHIN_L][1], a.body.pos[SP_SHIN_R][1]) - a.body.pos[SP_HIPS][1]);
    }
    for (int k = 0; k < 2; k++) for (int f = 0; f < FRAMES; f++) o->feet += (powf(y[k][f] - mean[k], 2.0f) + powf(z[k][f] - mean[2 + k], 2.0f)) / (2 * FRAMES);
    o->feet = sqrtf(o->feet);
}

static void test_swing_size(void) {
    for (int style = GA_STYLE_CALM; style <= GA_STYLE_FULL; style++) {
        static sway_t up, level, down, looked;
        swing(8.0f, 0, (ga_style_t)style, &up);
        swing(0.0f, 0, (ga_style_t)style, &level);
        swing(-8.0f, 0, (ga_style_t)style, &down);
        swing(0.0f, 1, (ga_style_t)style, &looked);
        if (report) printf("style %d: feet move %.2f / %.2f / %.2f m climbing / level / descending, knee ahead %.2f / %.2f / %.2f, head to foot %.2f / %.2f / %.2f, head ahead %.2f / %.2f / %.2f\n", style,
            up.feet, level.feet, down.feet, up.drive, level.drive, down.drive, up.stretch, level.stretch, down.tuck, up.forward, level.forward, down.forward);
        CHECK(up.feet > 1.4f * level.feet && down.feet < 0.8f * level.feet, "style %d: swings of %.2f, %.2f, %.2f m", style, up.feet, level.feet, down.feet);
        CHECK(up.drive > level.drive + (style == GA_STYLE_FULL ? 0.05f : 0.03f) && up.stretch > level.stretch - 0.02f, "style %d: the legs drive (%.2f, %.2f) and the body opens (%.2f, %.2f)", style, up.drive, level.drive, up.stretch, level.stretch);
        CHECK(down.tuck < level.tuck - (style == GA_STYLE_FULL ? 0.1f : 0.02f) && down.forward > level.forward, "style %d: tucked (%.2f, %.2f) and leaning in (%.2f, %.2f)", style, down.tuck, level.tuck, down.forward, level.forward);
        float moved = 0.0f;
        for (int f = 0; f < 240; f++) moved = fmaxf(moved, gap(looked.knee[f], level.knee[f]));
        CHECK(moved < 0.05f, "style %d: glancing up and down moves a knee %.3f m", style, moved);
    }
}

/* The line comes tight: the body gathers for a moment, then the haul takes over. The same at every frame rate, and nothing without load */
static void test_brace(void) {
    static const float rates[3] = { 30.0f, 60.0f, 144.0f };
    for (int preset = 0; preset < MG_PRESET_COUNT; preset++) for (int r = 0; r < 3; r++) for (int pulled = 0; pulled < 2; pulled++) {
        mg_params_t p;
        mg_state_t s;
        ga_state_t a;
        float most = 0.0f, when = 0.0f, hauled = 0.0f;
        mg_params_defaults((mg_preset_id_t)preset, &p);
        mg_state_init(&s);
        ga_init(&a, 5);
        s.phase = MG_CABLE;
        s.pos[2] = s.ground_gap = 100.0f;
        s.vel[1] = s.speed = 20.0f;
        s.hook[0].phase = MG_HOOK_ATTACHED;
        s.hook[0].reeling = s.hook[0].taut = 1;
        s.hook[0].anchor[1] = 30.0f;
        s.hook[0].anchor[2] = 124.0f;
        for (int f = 0; f < (int)(0.5f * rates[r]); f++) {
            s.hook[0].load = s.hook[0].time = (float)(f + 1) / rates[r];
            s.hook[0].tension = pulled ? p.reel_power * fminf(1.0f, s.hook[0].load / 0.06f) : 0.0f;
            ga_step(GA_STYLE_FULL, &p, &s, NULL, 0.0f, 1.0f / rates[r], &a);
            if (a.brace > most) { most = a.brace; when = s.hook[0].load; }
            hauled = a.tug;
        }
        CHECK(pulled ? most > 0.5f && when < 0.2f && a.brace < 0.15f && hauled > 0.35f : most == 0.0f, "preset %d, %.0f fps: gathers %.2f at %.2f s, %.2f left as it hauls (%.2f)", preset, rates[r], most, when, a.brace, hauled);
    }
}

/* The belt is pulled, so the body lies along the line while the reel bites, and hangs loose again afterwards */
static void test_hauled(void) {
    for (int preset = 0; preset < MG_PRESET_COUNT; preset++) for (int style = GA_STYLE_CALM; style <= GA_STYLE_FULL; style++) {
        float along[2], tug[2];
        for (int pulled = 0; pulled < 2; pulled++) {
            mg_params_t p;
            mg_state_t s;
            ga_state_t a;
            float to[3], torso[3];
            mg_params_defaults((mg_preset_id_t)preset, &p);
            mg_state_init(&s);
            ga_init(&a, 5);
            s.phase = MG_CABLE;
            s.pos[2] = s.ground_gap = 100.0f;
            s.vel[1] = s.speed = 20.0f;
            s.hook[0].phase = MG_HOOK_ATTACHED;
            s.hook[0].reeling = 1;
            s.hook[0].taut = 1;
            for (int f = 0; f < 30; f++) {
                s.pos[1] += s.vel[1] / 60.0f;
                s.hook[0].time = 0.4f + (float)f / 60.0f;
                s.hook[0].load = 0.1f;
                s.hook[0].tension = pulled ? p.reel_power : 0.0f;
                s.hook[0].anchor[0] = -20.0f;
                s.hook[0].anchor[1] = s.pos[1] + 30.0f;
                s.hook[0].anchor[2] = s.pos[2] + 24.0f;
                ga_step((ga_style_t)style, &p, &s, NULL, 0.0f, 1.0f / 60.0f, &a);
            }
            for (int k = 0; k < 3; k++) to[k] = s.hook[0].anchor[k] - a.body.pos[SP_HIPS][k];
            for (int k = 0; k < 3; k++) torso[k] = a.body.pos[SP_NECK][k] - a.body.pos[SP_HIPS][k];
            along[pulled] = (to[0] * torso[0] + to[1] * torso[1] + to[2] * torso[2]) / (sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]) * sqrtf(torso[0] * torso[0] + torso[1] * torso[1] + torso[2] * torso[2]));
            tug[0] = a.tug;
            s.hook[0].phase = MG_HOOK_READY;
            s.hook[0].reeling = s.hook[0].taut = 0;
            for (int f = 0; f < 30; f++) ga_step((ga_style_t)style, &p, &s, NULL, 0.0f, 1.0f / 60.0f, &a);
            tug[1] = a.tug;
            CHECK(pulled ? tug[0] > 0.6f && tug[1] < 0.05f : tug[0] < 0.01f, "preset %d: tugged %.2f, afterwards %.2f", preset, tug[0], tug[1]);
        }
        CHECK(along[1] > 0.8f && along[1] > along[0] + 0.05f, "preset %d style %d: leans into the line (%.2f, without load %.2f)", preset, style, along[1], along[0]);
    }
}

/* A slash: a wide cut with a blade in one hand, while the other arm, the legs and the flight go on. */
static void test_slash(void) {
    static const float RATE[3] = { 30.0f, 60.0f, 144.0f };
    for (int hook = -1; hook < 2; hook++) for (int r = 0; r < 3; r++) {
        mg_params_t p;
        mg_state_t s;
        ga_state_t a, calm;
        courier_part_t part[GA_BLADE_PARTS];
        float swept = 0.0f, reach = 0.0f, last[3] = { 0 }, jump = 0.0f, other = 0.0f;
        int parts = 0, bad = 0, arm = -1, shown = 0;
        mg_params_defaults(MG_PRESET_FLOW, &p);
        mg_state_init(&s);
        ga_init(&a, 5);
        s.phase = hook < 0 ? MG_AIR : MG_CABLE;
        s.pos[2] = s.ground_gap = 30.0f;
        s.vel[1] = 30.0f;
        if (hook >= 0) s.hook[hook].phase = MG_HOOK_ATTACHED;
        calm = a;
        for (int f = 0; f < (int)(2.5f * RATE[r]); f++) {
            const float dt = 1.0f / RATE[r], t = (float)f * dt;
            s.pos[1] += s.vel[1] * dt;
            if (hook >= 0) {
                s.hook[hook].anchor[0] = hook ? 15.0f : -15.0f;
                s.hook[hook].anchor[1] = s.pos[1] + 15.0f;
                s.hook[hook].anchor[2] = 50.0f;
            }
            if (f == (int)RATE[r] || f == (int)(1.8f * RATE[r])) ga_slash(&a); /* Forehand, backhand */
            ga_step(GA_STYLE_FULL, &p, &s, NULL, 0.0f, dt, &a);
            ga_step(GA_STYLE_FULL, &p, &s, NULL, 0.0f, dt, &calm);
            if (t < 0.99f) CHECK(!memcmp(&a.body, &calm.body, sizeof a.body), "no slash, no difference");
            const int n = ga_blade_parts(&a, part);
            parts = n > parts ? n : parts;
            for (int j = 0; j < SP_JOINTS; j++) for (int c = 0; c < 3; c++) bad += !isfinite(a.body.pos[j][c]);
            if (a.blade > 0.5f) {
                float tip[3];
                for (int c = 0; c < 3; c++) tip[c] = a.blade_tip[c] - s.pos[c];
                if (shown) { swept += gap(tip, last); jump = fmaxf(jump, gap(tip, last) / dt); }
                memcpy(last, tip, sizeof tip);
                shown = 1;
                arm = a.slash_arm;
                reach = fmaxf(reach, sqrtf(tip[0] * tip[0] + tip[1] * tip[1]));
                if (hook >= 0) other = fmaxf(other, gap(a.body.palm[hook], calm.body.palm[hook]));
            } else shown = 0;
        }
        CHECK(!bad && parts > 0 && parts <= GA_BLADE_PARTS && ga_blade_parts(&a, part) == 0, "hook %d, %.0f fps: a blade of %d parts comes and goes", hook, RATE[r], parts);
        CHECK(swept > 2.5f && reach > 1.1f && jump < 60.0f, "it cuts a wide way: %.1f m, %.1f m out, at most %.0f m/s", swept, reach, jump);
        if (hook >= 0) CHECK(arm == !hook && other < 0.45f, "hook %d: the other arm (%d) cuts, this one stays on its cable (%.2f m)", hook, arm, other);
        if (report) printf("slash, hook %2d %3.0f fps: %.1f m swept, reach %.2f, %.0f m/s, cable arm moves %.2f\n", hook, RATE[r], swept, reach, jump, other);
    }
}

/* Every place has its own deck; all of it comes up before anything returns, and nothing twice running */
static void test_deck(void) {
    static const struct { float arc, gap; gk_place_t place; } where[] = { { -89, 30, GK_START }, { -50, 30, GK_BACK }, { 0, 30, GK_MID }, { 40, 30, GK_HIGH }, { 40, 3, GK_LOW }, { 80, 3, GK_TOP }, { 120, 30, GK_TOP } };
    const float body[3] = { 0, 0, 0 }, north[3] = { 0, 9, -3 }, still[3] = { 0, 0, 0 };
    const float ahead[3] = { 0, 10, 0.01f }, above[3] = { 3, 0, 10 }, behind[3] = { 0, -10, 10 };
    gk_deck_t deck;
    uint32_t seed = 1;
    int last = -1, again = 0, wrong = 0, seen[SP_CLIPS] = { 0 };
    for (int i = 0; i < (int)(sizeof where / sizeof *where); i++) CHECK(gk_place(where[i].arc, where[i].gap) == where[i].place, "%.0f degrees, %.0f m up", where[i].arc, where[i].gap);
    CHECK(gk_arc(ahead, body, north) < -85.0f && fabsf(gk_arc(above, body, north)) < 1.0f && fabsf(gk_arc(behind, body, north) - 45.0f) < 1.0f && gk_arc(ahead, body, still) == 0.0f, "places on the arc");
    for (int place = 0; place < GK_PLACES; place++) {
        const int n = gk_count((gk_place_t)place);
        unsigned round = 0;
        memset(&deck, 0, sizeof deck);
        last = -1;
        for (int i = 0; i < 40 * n; i++) {
            const int clip = gk_deal(&deck, (gk_place_t)place, seed = seed * 1664525u + 1013904223u);
            int k = 0;
            while (k < n && gk_clip((gk_place_t)place, k) != clip) k++;
            wrong += k == n;
            again += clip == last;
            last = clip;
            round |= 1u << k;
            if (i % n == n - 1) {
                CHECK(round == (1u << n) - 1u, "place %d: %d tricks, round %d shows them all (%x)", place, n, i / n, round);
                round = 0;
            }
        }
    }
    CHECK(!wrong && !again, "each place shows its own (%d wrong), never one twice in a row (%d)", wrong, again);
    memset(&deck, 0, sizeof deck);
    last = -1;
    for (int i = 0; i < 5000; i++) { /* Any order of places: they share clips */
        const int clip = gk_deal(&deck, (gk_place_t)((seed >> 20) % GK_PLACES), seed);
        seed = seed * 1664525u + 1013904223u;
        CHECK(clip >= 0 && clip != last, "%d: clip %d after %d", i, clip, last);
        last = clip;
        if (clip >= 0) seen[clip]++;
    }
    int shown = 0;
    for (int i = 0; i < SP_CLIPS; i++) shown += seen[i] > 0;
    CHECK(shown > 12, "%d different tricks", shown);
    CHECK(gk_deal(&deck, (gk_place_t)99, 1) == -1 && gk_deal(NULL, GK_MID, 1) == -1, "no such place");
}

/* A cable let go somewhere in the arc, high up. Returns the clip, or -1 for no trick */
static int release_at(float arc, float gap, int tricks, int over_edge, ga_style_t style, uint32_t seed) {
    mg_params_t p;
    mg_state_t s;
    ga_state_t a;
    mg_params_defaults(MG_PRESET_FLOW, &p);
    mg_state_init(&s);
    ga_init(&a, seed);
    a.tricks = tricks;
    s.phase = MG_CABLE;
    s.pos[2] = 100.0f;
    s.ground_gap = gap;
    s.vel[1] = 20.0f;
    s.vel[2] = 14.0f;
    s.speed = 24.4f;
    s.hook[0].phase = MG_HOOK_ATTACHED;
    s.hook[0].wants = 1;
    for (int f = 0; f < 60; f++) {
        s.hook[0].events = 0;
        if (f == 30) {
            s.hook[0].phase = MG_HOOK_READY;
            s.hook[0].wants = 0;
            s.hook[0].events = MG_HOOK_RELEASED;
            s.hook[0].release = MG_RELEASE_BUTTON;
            s.phase = MG_AIR;
        }
        if (f <= 30) {
            s.hook[0].anchor[1] = s.pos[1] - 20.0f * sinf(arc / 57.29578f);
            s.hook[0].anchor[2] = s.pos[2] + 1.0f + 20.0f * cosf(arc / 57.29578f);
        }
        a.over_edge = over_edge && f == 30;
        for (int k = 0; k < 3; k++) s.pos[k] += s.vel[k] / 60.0f;
        const mg_state_t before = s;
        ga_step(style, &p, &s, NULL, 0.0f, 1.0f / 60.0f, &a);
        CHECK(!memcmp(&before, &s, sizeof s), "a trick does not touch the flight");
        if (a.mode == GA_FLIP) return a.clip;
    }
    return -1;
}

static void test_tricks(void) {
    static const struct { float arc, gap; gk_place_t place; } where[] = { { -80, 80, GK_START }, { -45, 80, GK_BACK }, { 0, 80, GK_MID }, { 45, 80, GK_HIGH }, { 45, 4, GK_LOW }, { 85, 80, GK_TOP } };
    int often = 0;
    for (int i = 0; i < (int)(sizeof where / sizeof *where); i++) for (uint32_t seed = 1; seed < 12; seed++) {
        const int clip = release_at(where[i].arc, where[i].gap, 1, 0, GA_STYLE_FULL, seed);
        int k = 0;
        while (k < gk_count(where[i].place) && gk_clip(where[i].place, k) != clip) k++;
        CHECK(clip >= 0 && k < gk_count(where[i].place), "let go at %.0f degrees: clip %d is one of place %d", where[i].arc, clip, where[i].place);
        often += release_at(where[i].arc, where[i].gap, 0, 0, GA_STYLE_FULL, seed) >= 0;
    }
    CHECK(often < 60, "turned off, a flip only now and then (%d of 66)", often);
    CHECK(release_at(0, 80, 1, 0, GA_STYLE_CALM, 3) < 0, "calm shows none");
    CHECK(release_at(0, 80, 1, 1, GA_STYLE_FULL, 3) >= 0, "over an edge there is one");
    /* In real flights: nothing jerks, sinks into walls or changes the way */
    static const int pilots[] = { FL_ALTERNATE, FL_GAS, FL_GOOD, FL_HAUL, FL_SWING, FL_AUTO };
    static const float rates[] = { 30.0f, 60.0f, 144.0f };
    int flips = 0;
    for (int preset = 0; preset < MG_PRESET_COUNT; preset++) for (int i = 0; i < 6; i++) {
        seen_t n;
        if (preset == MG_PRESET_CUSTOM) continue;
        memset(&n, 0, sizeof n);
        n.finite = 1;
        n.forward = n.point = 9.0f;
        fly(preset, pilots[i], GA_STYLE_FULL, 1, rates[(i + preset) % 3], 20.0f, &n);
        flips += n.flips;
        CHECK(n.finite && !n.changed, "tricks, preset %d pilot %d: finite %d, movement changed %d", preset, pilots[i], n.finite, n.changed);
        CHECK(n.snap < 34.0f && n.far < 2.2f, "tricks, preset %d pilot %d: a joint moved %.1f m/s in %s", preset, pilots[i], n.snap, ga_mode_name(n.snap_mode));
        CHECK(n.deep < 0.45f && n.buried < 0.15f, "tricks, preset %d pilot %d: %.2f m inside a wall, %.2f s", preset, pilots[i], n.deep, n.buried);
        if (report) printf("tricks preset %d pilot %d: %d, snap %.1f\n", preset, pilots[i], n.flips, n.snap);
    }
    CHECK(flips > 60, "only %d tricks", flips);
    if (report) printf("%d tricks in %d flights\n", flips, 6 * (MG_PRESET_COUNT - 1));
}

int main(int argc, char** argv) {
    static const float rates[] = { 30.0f, 60.0f, 144.0f };
    seen_t all;
    report = argc > 1 && !strcmp(argv[1], "--report");
    world.count = pt_build(world.box);
    test_slash();
    test_deck();
    test_tricks();
    memset(&all, 0, sizeof all);
    all.finite = 1;
    all.point = 9.0f;
    for (int style = GA_STYLE_CALM; style <= GA_STYLE_FULL; style++) for (int preset = 0; preset < MG_PRESET_COUNT; preset++) for (int pilot = 0; pilot < FL_STYLES; pilot++) {
        seen_t n;
        if (preset == MG_PRESET_CUSTOM) continue;
        memset(&n, 0, sizeof n);
        n.finite = 1;
        n.forward = 9.0f;
        n.point = 9.0f;
        fly(preset, pilot, (ga_style_t)style, 0, rates[(pilot + preset) % 3], 30.0f, &n);
        CHECK(n.finite && !n.changed, "style %d preset %d pilot %d: finite %d, movement changed %d", style, preset, pilot, n.finite, n.changed);
        CHECK(n.snap < 34.0f, "style %d preset %d pilot %d: a joint moved %.1f m/s in %s", style, preset, pilot, n.snap, ga_mode_name(n.snap_mode));
        CHECK(n.far < 2.2f, "style %d preset %d pilot %d: a joint %.2f m from the body", style, preset, pilot, n.far);
        CHECK(n.forward > 0.0f, "style %d preset %d pilot %d: reels in feet first (%.2f)", style, preset, pilot, n.forward);
        CHECK(n.hip_off < 0.35f, "the cable starts %.2f m from the hips", n.hip_off);
        CHECK(n.deep < 0.45f && n.buried < 0.15f, "style %d preset %d pilot %d: head or chest %.2f m inside a wall, %.2f s in all", style, preset, pilot, n.deep, n.buried);
        CHECK(style == GA_STYLE_FULL || !n.flips, "calm shows no flips");
        if (report) printf("style %d preset %d pilot %d: snap %.1f (%s) far %.2f deep %.2f point %.2f flips %d\n", style, preset, pilot, n.snap, ga_mode_name(n.snap_mode), n.far, n.deep, n.point, n.flips);
        all.modes |= n.modes;
        all.flips += n.flips;
        all.point = fminf(all.point, n.point);
        all.aiming += n.aiming;
        all.astray += n.astray;
        for (int m = 0; m < GA_MODES; m++) all.seconds[m] += n.seconds[m];
    }
    if (report) for (int m = 0; m < GA_MODES; m++) printf("%-11s %6.1f s\n", ga_mode_name((ga_mode_t)m), all.seconds[m]);
    test_swing_size();
    test_hauled();
    test_brace();
    CHECK(all.flips > 3, "%d flips", all.flips);
    { /* These all come up in ordinary flights */
        static const ga_mode_t often[] = { GA_FOOT, GA_CATCH, GA_REEL, GA_SWING, GA_GAS, GA_RISE, GA_FLOAT, GA_FALL, GA_LEGS_DOWN, GA_WALL_RUN, GA_WALL_CLIMB };
        for (int i = 0; i < (int)(sizeof often / sizeof *often); i++) CHECK(all.modes >> often[i] & 1u, "never shown: %s", ga_mode_name(often[i]));
    }
    { /* Dropped from low and from high, a wall kick, a jump */
        mg_params_t p;
        mg_params_defaults(MG_PRESET_FLOW, &p);
        for (int high = 0; high < 2; high++) {
            mg_state_t s;
            mg_input_t in;
            ga_state_t a;
            ga_near_t around;
            unsigned shown = 0;
            float lowest = 9.0f;
            memset(&in, 0, sizeof in);
            mg_state_init(&s);
            ga_init(&a, 1);
            s.pos[0] = 24.0f;
            s.pos[2] = high ? 14.0f : 4.0f;
            while (fl_inside(&world, s.pos)) s.pos[0] += 1.0f;
            in.raycast = fl_ray;
            in.raycast_ctx = &world;
            in.on_ground = -1;
            in.dt_sec = 1.0f / 60.0f;
            for (int f = 0; f < 240; f++) {
                memcpy(in.pos, s.pos, sizeof in.pos);
                memcpy(in.vel, s.vel, sizeof in.vel);
                in.jump_pressed = f == 200;
                mg_step(&p, &in, &s, &s);
                if (f == 5 && high) { s.events |= MG_EVENT_WALL_HIT; s.wall_speed = 12.0f; s.wall_near = 0.2f; s.wall_normal[0] = 1.0f; }
                if (f == 225) { s.events |= MG_EVENT_WALL_KICK; s.wall_normal[0] = 1.0f; }
                ga_look_around(fl_ray, &world, &s, &around);
                ga_step(GA_STYLE_FULL, &p, &s, &around, 0.0f, in.dt_sec, &a);
                shown |= 1u << a.mode;
                if (s.on_ground) for (int j = 0; j < SP_JOINTS; j++) lowest = fminf(lowest, a.body.pos[j][2] - s.pos[2]);
            }
            CHECK(!high || shown >> GA_WALL_HIT & 1u, "a wall hit is shown");
            CHECK((shown >> GA_LAND & 1u) && (shown >> GA_LEAP & 1u) && (shown >> GA_WALL_KICK & 1u), "drop %d: landing, jump and wall kick are shown (%x)", high, shown);
            CHECK(lowest > -0.05f, "drop %d: a joint %.2f m under the floor", high, -lowest);
        }
    }
    CHECK(all.aiming > 60.0f && all.astray < 0.01f * all.aiming, "the arm that fires points at the wall (%.2f of %.1f s astray, worst %.2f m)", all.astray, all.aiming, all.point);
    { /* Left and right, one at a time, and the odd inputs */
        mg_params_t p;
        mg_state_t s;
        ga_state_t a, copy;
        courier_part_t part[GA_PARTS];
        mg_params_defaults(MG_PRESET_FLOW, &p);
        for (int side = 0; side < 2; side++) {
            mg_state_init(&s);
            ga_init(&a, 3);
            s.phase = MG_CABLE;
            s.pos[2] = 30.0f;
            s.vel[1] = 15.0f;
            s.ground_gap = 30.0f;
            s.hook[side].phase = MG_HOOK_FLYING;
            s.hook[side].events = MG_HOOK_FIRED;
            for (int f = 0; f < 20; f++) {
                s.pos[1] += 0.25f;
                s.hook[side].anchor[0] = side ? 20.0f : -20.0f;
                s.hook[side].anchor[1] = s.pos[1] + 20.0f;
                s.hook[side].anchor[2] = 40.0f;
                ga_step(GA_STYLE_FULL, &p, &s, NULL, 0.0f, 1.0f / 60.0f, &a);
                s.hook[side].events = 0;
            }
            const float mine = (a.body.palm[side][0] - s.pos[0]) * (side ? 1.0f : -1.0f), up = a.body.palm[side][2] - a.body.palm[!side][2];
            CHECK(mine > 0.4f && up > 0.15f, "side %d: only that arm points (out %.2f, higher %.2f)", side, mine, up);
            CHECK((a.hip[1][0] - a.hip[0][0]) > 0.3f, "a cable leaves each hip");
        }
        copy = a;
        ga_step(GA_STYLE_FULL, &p, &s, NULL, 0.0f, 0.0f, &a);
        ga_step(GA_STYLE_FULL, &p, &s, NULL, 0.0f, NAN, &a);
        s.vel[0] = NAN;
        ga_step(GA_STYLE_FULL, &p, &s, NULL, 0.0f, 0.016f, &a);
        CHECK(!memcmp(&copy, &a, sizeof a), "nonsense changes nothing");
        CHECK(ga_gear_parts(&a, part) <= GA_PARTS && ga_gear_parts(&a, part) > 6, "the gear has parts");
    }
    printf("gear_anim: %d passed, %d failed\n", checks - failed, failed);
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
