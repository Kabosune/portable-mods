// SPDX-License-Identifier: GPL-3.0-only
/*
 * original_host.c - Test only. The stub host around the unmodified Web Shooters 0.1.1 swing core.
 * swing.c is included, not linked, so that its static state can be read.
 */
#if defined(_MSC_VER) && !defined(__clang__)
#include <math.h>
#define __builtin_sqrtf sqrtf
#endif

#include "web-shooters-0.1.1/swing.c"

#include "original_host.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static original_extra_t g_extra;

/* world (X, Y, Z) with Z up -> original (x, y, z) with y up, -z forward */
static V3 in3(const float a[3]) { V3 v; v.x = a[0]; v.y = a[2]; v.z = -a[1]; return v; }
static void out3(float o[3], V3 v) { o[0] = v.x; o[1] = -v.z; o[2] = v.y; }

bool web_ray(V3 from, V3 to, int kind, WebHit* hit) {
    float a[3], b[3];
    ws_raycast_hit_t h;
    memset(&h, 0, sizeof h);
    out3(a, from);
    out3(b, to);
    if (!world_ray(0, a, b, kind, &h)) {
        return false;
    }
    hit->pos = in3(h.point);
    hit->normal = in3(h.normal);
    hit->dist = 0; /* the swing core works it out itself */
    hit->actor = h.actor;
    return true;
}
bool web_actor_to_world(uint64_t actor, V3 local, V3* world) {
    float a[3], b[3];
    out3(a, local);
    if (!world_actor_to_world(actor, a, b)) {
        return false;
    }
    *world = in3(b);
    return true;
}
bool web_actor_to_local(uint64_t actor, V3 world, V3* local) {
    float a[3], b[3];
    out3(a, world);
    if (!world_actor_to_local(actor, a, b)) {
        return false;
    }
    *local = in3(b);
    return true;
}

static void keep_word(char out[32], const char* line, const char* start) {
    size_t n = strlen(start);
    if (strncmp(line, start, n) == 0) {
        const char* end = strchr(line + n, ')');
        size_t len = end ? (size_t)(end - line) - n : 0;
        len = len < 31 ? len : 31;
        memcpy(out, line + n, len);
        out[len] = 0;
    }
}
void web_log(const char* fmt, ...) {
    char line[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof line, fmt, args);
    va_end(args);
    keep_word(g_extra.release, line, "release (");
    keep_word(g_extra.back, line, "back on foot (");
}

int original_clip_count(void) { return WEB_CLIP_COUNT; }

void original_reset(void) {
    memset(&g_extra, 0, sizeof g_extra);
    started = false; /* as on a cold start: swing camera wanted */
    W.seed = 0; /* the choice of tricks starts from the same number as well */
    web_core_reset();
}

void original_step(const ws_params_t* tune, const ws_input_t* in, ws_output_t* out, original_extra_t* extra) {
    WebIn i = { 0 };
    WebOut o;
    web_tune = (WebTune){ tune->scale, tune->range, tune->strength, tune->gravity, tune->wait, tune->camera };
    i.dt = in->dt_sec;
    i.pos = in3(in->pos);
    i.vel = in3(in->vel);
    i.fwd = in3(in->fwd);
    i.body_h = in->body_height_m;
    i.cam_pos = in3(in->cam_pos);
    i.cam_f = in3(in->cam_fwd);
    i.cam_r = in3(in->cam_right);
    i.cam_u = in3(in->cam_up);
    i.cam_fov = in->cam_fov_y_rad;
    i.stick_x = in->stick_right;
    i.stick_y = in->stick_forward;
    i.fire_held = in->fire_held;
    i.jump_pressed = in->jump_pressed;
    i.toggle_pressed = in->toggle_pressed;
    i.camera_toggle_pressed = in->cam_toggle_pressed;
    i.allowed = in->allowed;
    web_core_step(&i, &o);

    memset(out, 0, sizeof *out);
    out->mode = (ws_mode_t)o.mode;
    out->holds_player = o.holds_link;
    out->safe_fall = o.safe_fall;
    out3(out->pos, o.pos);
    out3(out->vel, o.vel);
    out3(out->fwd, o.fwd);
    out3(out->up, o.up);
    out->web_on = o.strand[0].on;
    if (out->web_on) {
        out3(out->web_from, o.strand[0].from);
        out3(out->web_anchor, o.strand[0].to);
        out3(out->web_normal, o.strand[0].normal);
        out->web_hand = o.strand[0].hand;
        out->web_age_sec = o.strand[0].age;
    }
    out->aim_ok = o.aim_ok;
    if (o.aim_ok) {
        out3(out->aim, o.aim);
    }
    out->events = o.events;
    if (o.events) {
        out3(out->event_pos, o.event_pos);
        out3(out->event_normal, o.event_normal);
    }
    out->cam_on = o.cam_on;
    if (o.cam_on) {
        out3(out->cam_offset, o.cam_offset);
        out->cam_fov_offset_rad = o.cam_fov;
    }

    out3(g_extra.center, W.web.c);
    g_extra.rope_m = W.web.r;
    g_extra.deg = W.deg;
    g_extra.ground_m = W.ground;
    g_extra.calm = W.web.calm;
    g_extra.tow = W.web.tow;
    g_extra.gone = W.web.gone;
    g_extra.actor = W.web.actor;
    g_extra.now = W.now;

    static const char* const CLIP[] = {
#define X(id, seconds, loops) #id,
        WEB_CLIPS(X)
#undef X
    };
    g_extra.clip = o.clip;
    g_extra.clip_name = o.clip >= 0 ? CLIP[o.clip] : "";
    g_extra.clip_loop = o.clip_loop;
    g_extra.clip_phase = o.clip_phase;
    g_extra.clip_time = o.clip_time;
    g_extra.clip_blend = o.clip_blend;
    g_extra.loose_on = o.strand[1].on;
    g_extra.loose_hand = o.strand[1].hand;
    g_extra.loose_age = o.strand[1].age;
    out3(g_extra.loose_from, o.strand[1].from);
    out3(g_extra.loose_to, o.strand[1].to);
    out3(g_extra.loose_normal, o.strand[1].normal);
    g_extra.loops[0] = o.loop_vertical;
    g_extra.loops[1] = o.loop_horizontal;
    g_extra.loops[2] = o.loop_rope;
    g_extra.loops[3] = o.loop_speed;
    g_extra.loops[4] = o.loop_lowest;
    g_extra.loops[5] = o.loop_skid;
    *extra = g_extra;
}
