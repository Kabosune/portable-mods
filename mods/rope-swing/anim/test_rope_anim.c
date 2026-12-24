/* test_rope_anim.c - Plays every scene and looks at the body: --report prints what was measured,
 * --session every clip an ordinary session shows, --cost only the time per frame. */
#include "scenes.h"

#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static int checks, failed;
#define CHECK(ok, ...) do { checks++; if (!(ok)) { if (failed++ < 30) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static float gap(const float a[3], const float b[3]) { return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }

/* How far a ball around p is inside something solid */
static float inside(const scene_world_t* w, const float p[3], float r) {
    float deep = fmaxf(0, w->floor + r - p[2]);
    for (int i = 0; i < w->count; i++) {
        const scene_box_t* b = &w->box[i];
        float in = 1e9f;
        for (int a = 0; a < 3; a++) in = fminf(in, fminf(p[a] + r - b->lo[a], b->hi[a] - p[a] + r));
        deep = fmaxf(deep, in);
    }
    return deep;
}
static void beside(const sp_output_t* o, int j, float x, float y, float z, float out[3]) {
    const float *q = o->world[j], tx = 2 * (q[1] * z - q[2] * y), ty = 2 * (q[2] * x - q[0] * z), tz = 2 * (q[0] * y - q[1] * x);
    out[0] = o->pos[j][0] + x + q[3] * tx + q[1] * tz - q[2] * ty;
    out[1] = o->pos[j][1] + y + q[3] * ty + q[2] * tx - q[0] * tz;
    out[2] = o->pos[j][2] + z + q[3] * tz + q[0] * ty - q[1] * tx;
}

static int is_flip(int c) { return (c >= SP_FLIP_BACK_STRAIGHT && c <= SP_BARREL_ROLL_FLAT) || (c >= SP_QUICK_BACK_TUCK && c <= SP_QUICK_SCREW); }

#define NOTE(best, value, note) do { const float v_ = (value); if (v_ > (best)) { (best) = v_; snprintf(note, sizeof note, "%s p%d %.2f s %s", SCENE_NAME[id], preset, (double)c.t, ra_mode_name(a.mode)); } } while (0)

typedef struct seen {
    float ends_in, knees_in, head_in, snap, whirl, turn, off_line, slip_start, slip, jump, wall_slip;
    int   modes, arcs[SP_CLIPS], changes, repeats, flips;
    const char *snap_at, *ends_at;
    char  snap_note[96], ends_note[96], slip_note[96], jump_note[96], wall_note[96], head_note[96];
} seen_t;

static void play_scene(int id, int preset, ra_style_t style, float fps, uint32_t seed, float seconds, seen_t* n) {
    static scene_t c;
    static ra_state_t a;
    static ra_near_t around;
    float before[SP_JOINTS][3], hips[4] = { 0 }, player[3] = { 0 }, foot[2][3] = { { 0 } }, sole[2][3] = { { 0 } }, was_wall[2][3] = { { 0 } };
    int down[2] = { 0, 0 }, clip = -2, arc = -1, held[2] = { 0, 0 };
    const float dt = 1 / fps;
    float steady = 0, was_speed = 0;
    scene_start(&c, (scene_id_t)id, (rs_preset_id_t)preset);
    ra_init(&a, seed);
    for (int f = 0; c.t < seconds; f++) {
        scene_step(&c, dt);
        ra_look_around(scene_ray, &c.world, &c.state, &c.motion, &around);
        ra_step(style, &c.params, &c.state, &c.motion, &around, dt, &a);
        n->modes |= 1 << a.mode;
        steady = fabsf(c.state.speed - was_speed) < 3 * dt && fabsf(c.motion.turn_rate) < 1 ? steady + dt : 0;
        was_speed = c.state.speed;
        const sp_output_t* o = &a.body;
        int sound = 1;
        for (int j = 0; j < SP_JOINTS; j++) {
            const float* q = o->world[j];
            sound &= isfinite(o->pos[j][0] + o->pos[j][1] + o->pos[j][2]) && fabsf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3] - 1) < 1e-2f;
        }
        CHECK(sound, "%s: a sound body", SCENE_NAME[id]);
        CHECK(gap(o->pos[SP_HIPS], c.state.pos) < 1.8f, "%s: the body stays with the player (%.2f m)", SCENE_NAME[id], (double)gap(o->pos[SP_HIPS], c.state.pos));
        /* Changes from frame to frame, seen from the hips */
        if (f > 2) {
            for (int j = 1; j < SP_JOINTS; j++) {
                float at[3];
                for (int i = 0; i < 3; i++) at[i] = o->pos[j][i] - o->pos[SP_HIPS][i];
                const float fast = gap(at, before[j]) * fps;
                if (a.mode == RA_TRICK) n->whirl = fmaxf(n->whirl, fast); /* A quick flip carries hands and feet around */
                else if (fast > n->snap) {
                    n->snap = fast;
                    snprintf(n->snap_note, sizeof n->snap_note, "%s %s p%d %.2f s %s", SCENE_NAME[id], sp_joint_name(j), preset, (double)c.t, ra_mode_name(a.mode));
                }
            }
            const float* q = o->world[SP_HIPS];
            const float same = fabsf(q[0] * hips[0] + q[1] * hips[1] + q[2] * hips[2] + q[3] * hips[3]);
            n->turn = fmaxf(n->turn, 2 * acosf(fminf(same, 1)) * fps);
            float own[3];
            for (int i = 0; i < 3; i++) own[i] = (o->pos[SP_HIPS][i] - c.state.pos[i]) - player[i];
            NOTE(n->jump, sqrtf(own[0] * own[0] + own[1] * own[1] + own[2] * own[2]) * fps, n->jump_note);
        }
        for (int j = 0; j < SP_JOINTS; j++) for (int i = 0; i < 3; i++) before[j][i] = o->pos[j][i] - o->pos[SP_HIPS][i];
        memcpy(hips, o->world[SP_HIPS], sizeof hips);
        for (int i = 0; i < 3; i++) player[i] = o->pos[SP_HIPS][i] - c.state.pos[i];
        /* The hand holds the line */
        if (c.state.line.active && a.hold[a.line_hand] >= 1 && c.motion.since_catch > 0.35f) {
            const float *g = a.grip, *p = c.state.anchor.point, *s = o->pos[SP_UPPER_ARM_L + a.line_hand];
            float along[3], l = gap(g, p), d = 0, from = 0;
            for (int i = 0; i < 3; i++) { along[i] = (p[i] - g[i]) / l; d += along[i] * (g[i] - s[i]); }
            for (int i = 0; i < 3; i++) { const float e = g[i] - s[i] - along[i] * d; from += e * e; }
            n->off_line = fmaxf(n->off_line, sqrtf(from)); /* The shoulder beside the line: a pull through the arm */
            const float* shown = a.grip;
            CHECK(gap(shown, o->palm[a.line_hand]) < 1e-4f, "the line starts in the palm");
            CHECK(o->finger[a.line_hand][2][0] > 0.9f, "%s: the fingers are closed around it", SCENE_NAME[id]);
        }
        /* Nothing goes through ground or walls */
        for (int s = 0; s < 2; s++) {
            float heel[3], toe[3], tip[3];
            beside(o, SP_FOOT_L + s, 0, -.06f, -.08f, heel);
            beside(o, SP_FOOT_L + s, 0, .16f, -.08f, toe);
            beside(o, SP_HAND_L + s, s ? .15f : -.15f, 0, 0, tip);
            const float deep = fmaxf(fmaxf(inside(&c.world, heel, 0), inside(&c.world, toe, 0)), fmaxf(inside(&c.world, o->palm[s], 0), inside(&c.world, tip, 0)));
            if (deep > n->ends_in) {
                n->ends_in = deep;
                snprintf(n->ends_note, sizeof n->ends_note, "%s p%d %.2f s %s", SCENE_NAME[id], preset, (double)c.t, ra_mode_name(a.mode));
            }
            n->knees_in = fmaxf(n->knees_in, fmaxf(inside(&c.world, o->pos[SP_SHIN_L + s], .02f), inside(&c.world, o->pos[SP_FOREARM_L + s], .02f)));
            /* Standing feet do not slide */
            float mid[3];
            beside(o, SP_FOOT_L + s, 0, 0, -.08f, mid);
            const int stands = a.mode == RA_FOOT && a.clip == -1 && a.stand[s] >= 1 && fminf(heel[2], toe[2]) < .02f;
            if (stands && down[s]) {
                const float fast = hypotf(mid[0] - foot[s][0], mid[1] - foot[s][1]) * fps;
                if (steady > .4f) NOTE(n->slip, fast, n->slip_note);
                else n->slip_start = fmaxf(n->slip_start, fast);
            }
            down[s] = stands;
            memcpy(foot[s], mid, sizeof mid);
            /* Feet put on a wall stay on their spot while running along or up it */
            const ra_step_limb_t* l = &a.limb[2 + s];
            const int on = (a.mode == RA_WALL_SIDE || (a.mode == RA_WALL_FRONT && c.state.vel[2] > 1.5f)) && l->down == 1 && l->weight >= 1 && a.mode_time > .25f && !c.state.line.active;
            if (on && held[s] && gap(l->at, was_wall[s]) < 1e-4f) NOTE(n->wall_slip, gap(mid, sole[s]), n->wall_note);
            held[s] = on;
            memcpy(was_wall[s], l->at, sizeof l->at);
            memcpy(sole[s], mid, sizeof mid);
        }
        NOTE(n->head_in, inside(&c.world, o->pos[SP_HEAD], .10f), n->head_note);
        if (a.clip != clip) {
            sp_clip_info_t info;
            n->changes++;
            if (sp_clip_info(a.clip, &info)) {
                n->arcs[a.clip]++;
                n->flips += is_flip(a.clip);
                if (info.kind == SP_CLIP_SWEEP) { n->repeats += a.clip == arc; arc = a.clip; }
            }
            clip = a.clip;
        }
    }
}

static void test_scenes(int report) {
    static const float fps[3] = { 30, 60, 120 };
    int modes = 0;
    for (int r = 0; r < 3; r++) {
        seen_t all;
        memset(&all, 0, sizeof all);
        for (int id = 0; id < SCENES; id++) for (int preset = 0; preset < RS_PRESET_CUSTOM; preset++) for (int style = RA_STYLE_CALM; style <= RA_STYLE_FULL; style++) {
            play_scene(id, preset, (ra_style_t)style, fps[r], (uint32_t)(id * 10 + preset), SCENE_SECONDS[id], &all);
        }
        modes |= all.modes;
        if (report) {
            printf("%3.0f fps: hands and feet at most %.1f cm into ground or wall (%s), knees and elbows %.1f, head %.1f\n", (double)fps[r], (double)all.ends_in * 100, all.ends_note, (double)all.knees_in * 100, (double)all.head_in * 100);
            printf("         fastest joint %.1f m/s (%s), %.1f in a flip, body turns %.1f rad/s, hips against the player %.1f m/s\n", (double)all.snap, all.snap_note, (double)all.whirl, (double)all.turn, (double)all.jump);
            printf("         shoulder at most %.0f cm beside the line, standing foot slides %.2f m/s (%.1f while starting, stopping or turning), a foot on a wall moves %.1f cm\n", (double)all.off_line * 100, (double)all.slip, (double)all.slip_start, (double)all.wall_slip * 100);
            printf("         (hips %s; foot %s; wall foot %s; head %s)\n", all.jump_note, all.slip_note, all.wall_note, all.head_note);
        }
        CHECK(all.ends_in < 0.03f, "hands and feet stay out of ground and walls (%.1f cm, %s)", (double)all.ends_in * 100, all.ends_note);
        CHECK(all.head_in < 0.05f && all.knees_in < 0.07f, "head and knees too (%.1f, %.1f cm)", (double)all.head_in * 100, (double)all.knees_in * 100);
        CHECK(all.snap < 28, "nothing snaps (%.1f m/s, %s)", (double)all.snap, all.snap_note);
        CHECK(all.whirl < 37, "nor in a flip (%.1f m/s)", (double)all.whirl);
        CHECK(all.turn < 22.5f, "the body turns smoothly (%.1f)", (double)all.turn);
        CHECK(all.jump < 12, "the hips stay smooth (%.1f)", (double)all.jump);
        CHECK(all.off_line < 0.35f, "the pull goes through the arm (%.2f)", (double)all.off_line);
        CHECK(all.slip < 0.5f, "standing feet stay (%.2f m/s)", (double)all.slip);
        CHECK(all.wall_slip < 0.12f, "feet on a wall stay (%.3f)", (double)all.wall_slip);
    }
    for (int m = 0; m < RA_MODES; m++) CHECK(modes & 1 << m, "'%s' is shown", ra_mode_name((ra_mode_t)m));
}

static void test_variety(int report) {
    seen_t full, calm;
    memset(&full, 0, sizeof full);
    memset(&calm, 0, sizeof calm);
    play_scene(SC_CITY, 0, RA_STYLE_FULL, 60, 5, 70, &full);
    play_scene(SC_CITY, 0, RA_STYLE_CALM, 60, 5, 70, &calm);
    int arcs = 0, tricks = 0;
    for (int c = SP_HANG_ARCH_KICK; c <= SP_HANG_LEG_FOLDED; c++) arcs += full.arcs[c] > 0;
    for (int c = 0; c < SP_CLIPS; c++) tricks += full.arcs[c] > 0 && (is_flip(c) || (c >= SP_FLIP_BACK_STRAIGHT && c <= SP_HOP_KNEE_UP));
    if (report) printf("70 s of swinging: %d of 8 arcs, %d different releases, %d repeats; calm: %d flips\n", arcs, tricks, full.repeats, calm.flips);
    CHECK(arcs >= 6 && tricks >= 6, "it varies (%d arcs, %d releases)", arcs, tricks);
    CHECK(full.repeats == 0, "never the same arc twice running (%d)", full.repeats);
    CHECK(full.flips > 3 && calm.flips == 0, "flips only in the full style (%d, %d)", full.flips, calm.flips);
}

/* Ordinary play at the settings a new player has: the right thumb on Swing, the left one now and then on Jump.
 * What counts is what was seen: a clip shown long enough, a body that really went over. */
typedef enum leave { BY_LETTING_GO, BY_JUMP, BY_JUMP_HELD, BY_RUN_JUMP, BY_STANDING_JUMP, BY_WALL_KICK, LEAVES } leave_t;
static const char* const LEAVE_NAME[LEAVES] = { "letting go", "jump, then thumb up", "jump, Swing held on", "jump at a run", "jump from standing", "wall kick" };
typedef struct tally { int times, flips, over, kinds, again, shown[SP_CLIPS]; float seen, head_down; } tally_t;

static void end_of(tally_t* t, int clip, int before, float shown, int over) {
    if (clip < 0) return;
    t->times++;
    t->again += clip == before;
    t->flips += is_flip(clip) && shown >= 0.4f;
    t->over += over;
    t->kinds += !t->shown[clip] && is_flip(clip) && shown >= 0.4f;
    t->shown[clip]++;
    t->seen += shown;
}

static void session(ra_style_t style, rs_preset_id_t preset, leave_t way, float seconds, uint32_t seed, int print, tally_t* t) {
    static scene_t c;
    static ra_state_t a;
    ra_near_t around;
    const float dt = 1 / 60.f;
    float free_t = 0, thumb = -1, shown = 0, down = 0;
    int hold = 0, clip = -1, before = -1, over = 0, waiting = 0, frame = 0;
    memset(t, 0, sizeof *t);
    ra_init(&a, seed);
    scene_start(&c, way < BY_RUN_JUMP ? SC_CITY : way == BY_WALL_KICK ? SC_WALL_KICK : SC_JUMP, preset);
    for (float at = 0; at < seconds; at += dt, frame++) {
        rs_input_t* in = &c.in;
        rs_state_t* s = &c.state;
        if (way == BY_WALL_KICK && c.t > 1.6f) { /* Back to the wall, the same body */
            const ra_state_t was = a;
            end_of(t, clip, before, shown, over);
            before = clip;
            clip = -1;
            scene_start(&c, SC_WALL_KICK, preset);
            ra_init(&a, 1);
            a.seed = was.seed;
            a.last_way = was.last_way;
            memcpy(a.recent, was.recent, sizeof a.recent);
        }
        if (way == BY_WALL_KICK) scene_step(&c, dt);
        else {
            const float climb = atan2f(s->vel[2], hypotf(s->vel[0], s->vel[1]));
            in->dt_sec = dt;
            in->jump_pressed = 0;
            in->wish_forward = way != BY_STANDING_JUMP;
            if (way < BY_RUN_JUMP) {
                in->cam_yaw_rad += s->camera_yaw_delta_rad;
                in->cam_yaw_rad += (atan2f(s->pos[0] * 0.03f, 1) + 0.35f * sinf(at * 0.7f) - in->cam_yaw_rad) * 0.05f;
                free_t = s->line.active ? 0 : free_t + dt;
                if (s->line.active && climb > 0.3f && s->swing_time_sec > 0.3f && thumb < 0) {
                    if (way == BY_LETTING_GO) hold = 0;
                    else { in->jump_pressed = 1; thumb = way == BY_JUMP ? 0.1f : 0.2f; }
                }
                if (thumb >= 0 && (thumb -= dt) < 0 && way == BY_JUMP) hold = 0;
                if (!s->line.active && !hold && free_t > 0.35f && s->vel[2] < 1) hold = 1;
                in->swing_held = hold;
            } else in->jump_pressed = s->on_ground && frame % 90 == 60;
            rs_step(&c.params, in, s, s);
            rs_motion_update(&c.params, s, dt, &c.motion);
            memcpy(in->pos, s->pos, sizeof in->pos);
            memcpy(in->vel, s->vel, sizeof in->vel);
            c.t += dt;
        }
        ra_look_around(scene_ray, &c.world, &c.state, &c.motion, &around);
        ra_step(style, &c.params, &c.state, &c.motion, &around, dt, &a);
        const float* q = a.body.world[SP_HIPS];
        const float up = 1 - 2 * (q[0] * q[0] + q[1] * q[1]);
        if (c.motion.since_jump < dt || (way == BY_LETTING_GO && c.motion.since_release < dt)) waiting = 1;
        const int move = a.mode == RA_TRICK || a.mode == RA_LEAP;
        if (clip >= 0 && (!move || a.clip != clip)) {
            const int push = is_flip(a.clip) && move && !is_flip(clip); /* The push before the flip is a part of it */
            if (print) { sp_clip_info_t i; sp_clip_info(clip, &i); printf("  %6.2f s  %-22s %.2f s%s\n", (double)at, i.name, (double)shown, over ? ", went over" : ""); }
            if (!push) { end_of(t, clip, before, shown, over); before = clip; }
            else waiting = 1;
            clip = -1;
        }
        if (waiting && move) { clip = a.clip; shown = 0; over = 0; waiting = 0; }
        if (clip >= 0) { shown += dt; over |= up < -0.2f; }
        down = c.state.line.active && up < 0 ? down + dt : 0;
        t->head_down = fmaxf(t->head_down, down);
    }
}

static void test_session(int report, int print) {
    static const int least[LEAVES] = { 50, 95, 95, 45, 0, 85 }, most[LEAVES] = { 95, 100, 100, 85, 0, 100 }; /* Flips, percent */
    for (int preset = 0; preset < RS_PRESET_CUSTOM; preset++) for (int way = 0; way < LEAVES; way++) {
        tally_t t, calm;
        if (print && preset) return;
        if (print) printf("%s\n", LEAVE_NAME[way]);
        session(RA_STYLE_FULL, (rs_preset_id_t)preset, (leave_t)way, preset ? 60 : 150, 0x5EEDu * 2654435761u + (uint32_t)way, print, &t);
        session(RA_STYLE_CALM, (rs_preset_id_t)preset, (leave_t)way, 40, 1, 0, &calm);
        const int n = t.times ? t.times : 1, share = 100 * t.flips / n;
        if (report) printf("%-8s %-20s %3d times: %3d%% flips, %3d%% head over heels, %2d kinds, %.2f s each, %d repeats, head down on a line at most %.2f s\n", rs_preset_name((rs_preset_id_t)preset), LEAVE_NAME[way], t.times, share, 100 * t.over / n, t.kinds, (double)(t.seen / (float)n), t.again, (double)t.head_down);
        CHECK(t.again == 0, "%s: never the same twice running (%d)", LEAVE_NAME[way], t.again);
        CHECK(t.head_down < 0.25f, "%s: upright soon after a catch (%.2f s)", LEAVE_NAME[way], (double)t.head_down);
        CHECK(calm.times > 5 && calm.flips == 0 && calm.over == 0, "%s: calm stays calm (%d of %d)", LEAVE_NAME[way], calm.flips, calm.times);
        if (preset != RS_PRESET_RELAXED) continue;
        CHECK(t.times >= 30, "%s: enough of them (%d)", LEAVE_NAME[way], t.times);
        CHECK(share >= least[way] && share <= most[way], "%s: %d%% flips", LEAVE_NAME[way], share);
        CHECK(t.kinds >= (way == BY_STANDING_JUMP ? 0 : 5), "%s: %d different flips", LEAVE_NAME[way], t.kinds);
    }
}

/* The same play with the animation on, on at another style, and off */
static void test_movement_untouched(void) {
    static scene_t on, off;
    static ra_state_t a;
    for (int id = 0; id < SCENES; id++) for (int preset = 0; preset < RS_PRESET_CUSTOM; preset++) {
        scene_start(&on, (scene_id_t)id, (rs_preset_id_t)preset);
        scene_start(&off, (scene_id_t)id, (rs_preset_id_t)preset);
        ra_init(&a, 3);
        int same = 1;
        for (int f = 0; f < (int)(SCENE_SECONDS[id] * 60); f++) {
            ra_near_t around;
            scene_step(&on, 1 / 60.f);
            scene_step(&off, 1 / 60.f);
            ra_look_around(scene_ray, &on.world, &on.state, &on.motion, &around);
            ra_step(f % 200 < 100 ? RA_STYLE_FULL : RA_STYLE_CALM, &on.params, &on.state, &on.motion, &around, 1 / 60.f, &a);
            same &= !memcmp(&on.state, &off.state, sizeof on.state) && !memcmp(&on.motion, &off.motion, sizeof on.motion) && !memcmp(&on.params, &off.params, sizeof on.params);
        }
        CHECK(same, "%s, %s: the movement is bit for bit the same with and without a body", SCENE_NAME[id], rs_preset_name((rs_preset_id_t)preset));
    }
}

static void test_bad_input(void) {
    static scene_t c;
    static ra_state_t a, was;
    static const float bad[5] = { 0, -1, NAN, INFINITY, -INFINITY };
    ra_near_t around;
    scene_start(&c, SC_CITY, RS_PRESET_RELAXED);
    ra_init(&a, 1);
    for (int f = 0; f < 400; f++) {
        scene_step(&c, 1 / 60.f);
        ra_look_around(scene_ray, &c.world, &c.state, &c.motion, &around);
        was = a;
        for (int i = 0; i < 5; i++) ra_step(RA_STYLE_FULL, &c.params, &c.state, &c.motion, &around, bad[i], &a);
        CHECK(!memcmp(&a, &was, sizeof a), "a bad time step changes nothing");
        ra_step(RA_STYLE_FULL, &c.params, &c.state, &c.motion, f % 3 ? &around : NULL, f % 50 == 7 ? 0.7f : 1 / 60.f, &a);
        CHECK(isfinite(a.body.pos[SP_HEAD][0] + a.body.pos[SP_HEAD][1] + a.body.pos[SP_HEAD][2]), "long steps and no surroundings are fine");
    }
    rs_state_t broken = c.state;
    broken.vel[1] = NAN;
    was = a;
    ra_step(RA_STYLE_FULL, &c.params, &broken, &c.motion, NULL, 1 / 60.f, &a);
    CHECK(!memcmp(&a, &was, sizeof a), "a broken state is left out");
    ra_step(RA_STYLE_FULL, NULL, NULL, NULL, NULL, 1 / 60.f, NULL);
    /* A teleport: no streak across the map */
    rs_state_t far = c.state;
    far.pos[0] += 300;
    ra_step(RA_STYLE_FULL, &c.params, &far, &c.motion, NULL, 1 / 60.f, &a);
    CHECK(gap(a.body.pos[SP_HIPS], far.pos) < 1.6f, "after a teleport the body is there at once");
    for (int i = 0; i < SCARF_POINTS; i++) CHECK(gap(a.courier.scarf[0][i], a.body.pos[SP_HEAD]) < 1.5f, "and so is the scarf");
}

static void cost(void) {
    static scene_t c;
    static ra_state_t a;
    static rs_state_t s[1800];
    static rs_motion_t m[1800];
    static ra_near_t near_by[1800];
    static courier_part_t part[COURIER_PARTS];
    int parts = 0;
    scene_start(&c, SC_CITY, RS_PRESET_RELAXED);
    for (int f = 0; f < 1800; f++) {
        scene_step(&c, 1 / 60.f);
        s[f] = c.state;
        m[f] = c.motion;
        ra_look_around(scene_ray, &c.world, &s[f], &m[f], &near_by[f]);
    }
    ra_init(&a, 1);
    const clock_t t0 = clock();
    for (int k = 0; k < 20; k++) for (int f = 0; f < 1800; f++) {
        ra_step(RA_STYLE_FULL, &c.params, &s[f], &m[f], &near_by[f], 1 / 60.f, &a);
        parts += courier_parts(&a.courier, &a.body, part);
    }
    const double us = (double)(clock() - t0) * 1e6 / CLOCKS_PER_SEC / 36000;
    printf("one frame of the body with its scarf and shape: %.1f microseconds, %d parts, %d bytes of state\n", us, parts / 36000, (int)sizeof a);
    CHECK(us < 1000, "cheap enough (%.0f)", us);
}

int main(int argc, char** argv) {
    const char* only = argc > 1 ? argv[1] : "";
    const int report = !strcmp(only, "--report");
    if (!strcmp(only, "--cost")) { cost(); return failed != 0; }
    if (!strcmp(only, "--session")) { test_session(1, 1); return failed != 0; }
    test_session(report, 0);
    test_scenes(report);
    test_variety(report);
    test_movement_untouched();
    test_bad_input();
    cost();
    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
