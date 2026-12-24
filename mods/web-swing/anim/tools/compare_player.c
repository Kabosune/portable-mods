// SPDX-License-Identifier: GPL-3.0-only
/* compare_player.c - Half of compare_player.py: the original's anim.c in its own test harness, fed with our flights. */
#include HARNESS

#include <math.h>
#include <stdlib.h>

#include "../web_swing_anim.h"

static const float AT[WEB_JOINTS][3] = { /* wsa_skeleton_default at 1.8 m in x left, y up, z forward */
    { 0, .95f, 0 }, { 0, .06f, 0 }, { 0, .20f, 0 }, { 0, .27f, 0 }, { 0, .10f, .01f }, { 0, 0, 0 }, { .03f, .235f, 0 }, { -.03f, .235f, 0 },
    { .16f, .02f, 0 }, { -.16f, .02f, 0 }, { .29f, 0, 0 }, { -.29f, 0, 0 }, { .26f, 0, 0 }, { -.26f, 0, 0 }, { .095f, -.02f, 0 }, { -.095f, -.02f, 0 },
    { 0, -.43f, 0 }, { 0, -.43f, 0 }, { 0, -.42f, 0 }, { 0, -.42f, 0 } };
static Mtx rest[WEB_JOINTS + 1];
static double worst, sum;
static long steps, off;
static int skip;

static void report(void) {
    printf("  against the original's player: %ld poses, joints %.4f mm apart on average, %.2f mm at most, %ld poses by more than 5 mm\n", steps, sum / (double)(steps ? steps : 1) * 1000, worst * 1000, off);
}
void compare_player_reset(void) {
    static int started;
    if (!started) {
        started = 1;
        atexit(report);
        t_init();
        t_bone(0, 0, "Root", -1);
        rest[0] = mmake(ONE, (V3){ 0, 0, 0 });
        for (int j = 0; j < WEB_JOINTS; j++) {
            Quat q = ONE;
            t_bone(0, j + 1, web_anim_joint[j], web_anim_parent[j] + 1);
            if (j == J_ARM1_L || j == J_ARM1_R) q = turn_about((V3){ 0, 0, 1 }, j == J_ARM1_L ? -1.36f : 1.36f);
            if (j == J_ARM2_L || j == J_ARM2_R) q = turn_about((V3){ 0, 1, 0 }, j == J_ARM2_L ? -.26f : .26f);
            rest[j + 1] = mmake(q, (V3){ AT[j][0], AT[j][1], AT[j][2] });
        }
        t_use(0, 1);
    }
    memset(&play, 0, sizeof play);
    play.clip = -1, play.look.wait = 3, play.look.cut = 1, play.f.lean = ONE;
    minimal = false, newest = -1, skip = 0;
    if (body) body->arm.set = false;
}
void compare_player(const ws_input_t* in, const ws_output_t* o, int clip, const wsa_output_t* pose, int style, int ran) {
    static const WebOut nothing = { .mode = WEB_OFF, .clip = -1 };
    WebOut w = nothing;
    if (!ran || in->body_height_m != 1.8f || !(in->dt_sec > 1e-4f) || skip) { /* it was never called without time, and has one size */
        skip |= !(in->dt_sec > 1e-4f) || in->body_height_m != 1.8f;
        return;
    }
#define IN3(a) (V3){ (a)[0], (a)[2], -(a)[1] }
    if (style != 0) {
        w.mode = (WebMode)o->mode, w.holds_link = o->holds_player, w.clip = clip, w.clip_phase = pose->clip_phase, w.clip_time = pose->clip_time;
        w.clip_blend = pose->clip_blend, w.events = o->events;
        w.strand[0].on = o->web_on, w.strand[0].hand = style == 2 ? 0 : o->web_hand, w.strand[0].to = IN3(o->web_anchor);
    }
    w.pos = IN3(o->pos), w.vel = IN3(o->vel), w.fwd = IN3(o->fwd), w.up = IN3(o->up);
    memcpy(units[0].local, rest, sizeof rest);
    test_tick += (uint64_t)((double)(in->dt_sec < .1f ? in->dt_sec : .1f) * 31250000. + .5);
    web_anim_minimal(style == 2);
    if (style == 1) web_anim_camera(IN3(in->cam_pos)); else play.look.known = false;
    web_anim_apply((uint64_t)(uintptr_t)&actor, &w);
    V3 f = unit3((V3){ w.fwd.x, 0, w.fwd.z }, (V3){ 0, 0, -1 }), l = cross((V3){ 0, 1, 0 }, f);
    Mtx root = { { { l.x, 0, f.x, w.pos.x }, { l.y, 1, f.y, w.pos.y }, { l.z, 0, f.z, w.pos.z } } };
    t_calc(0, (const float*)&root, 1);
    double far = 0;
    for (int j = 0; j < WEB_JOINTS; j++) {
        V3 a = mpos(&units[0].world[j + 1]), b = IN3(pose->world_pos[j]), d = sub(a, b);
        double g = sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        far = g > far ? g : far;
    }
    if (getenv("SHOW") && far > .005) printf("%ld clip %d %s style %d: %.1f mm\n", steps, clip, pose->clip_name, style, far * 1000);
    steps++, sum += far, off += far > .005;
    worst = far > worst ? far : worst;
}
