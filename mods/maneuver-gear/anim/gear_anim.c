// SPDX-License-Identifier: MIT
/* gear_anim.c - see gear_anim.h */

#include "gear_anim.h"

#include <math.h>
#include <string.h>

#define PI   3.14159265358979323846f
#define HIPS 0.95f /* Hips above the feet, m (default skeleton) */

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float ease(float a, float b, float v) { v = clampf((v - a) / (b - a), 0.0f, 1.0f); return v * v * (3.0f - 2.0f * v); }
static float follow(float rate, float dt) { return 1.0f - expf(-rate * dt); }
static float wrap(float a) { return atan2f(sinf(a), cosf(a)); }
static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float len(const float a[3]) { return sqrtf(dot(a, a)); }
static void  set(float o[3], float x, float y, float z) { o[0] = x; o[1] = y; o[2] = z; }
static void  copy(float o[3], const float a[3]) { memmove(o, a, 3 * sizeof *o); }
static void  add(float o[3], const float a[3], const float b[3], float k) { for (int i = 0; i < 3; i++) o[i] = a[i] + b[i] * k; }
static void  toward(float v[3], const float to[3], float share) { for (int i = 0; i < 3; i++) v[i] += (to[i] - v[i]) * share; }
static void  unit(float a[3], float x, float y, float z) {
    const float l = len(a);
    if (l > 1e-4f) set(a, a[0] / l, a[1] / l, a[2] / l);
    else           set(a, x, y, z);
}

/* A place on a joint, in the world */
static void at(const sp_output_t* b, int joint, float x, float y, float z, float out[3]) {
    const float* q = b->world[joint];
    const float tx = 2.0f * (q[1] * z - q[2] * y), ty = 2.0f * (q[2] * x - q[0] * z), tz = 2.0f * (q[0] * y - q[1] * x);
    out[0] = b->pos[joint][0] + x + q[3] * tx + q[1] * tz - q[2] * ty;
    out[1] = b->pos[joint][1] + y + q[3] * ty + q[2] * tx - q[0] * tz;
    out[2] = b->pos[joint][2] + z + q[3] * tz + q[0] * ty - q[1] * tx;
}

static uint32_t roll(ga_state_t* a, uint32_t n) {
    a->seed = a->seed * 1664525u + 1013904223u;
    return (a->seed >> 12) % n;
}

static void play(ga_state_t* a, ga_mode_t mode, int clip, float fade, float rate, int mirrored) {
    sp_track_play(&a->track, clip, fade, rate, mirrored);
    a->clip = clip;
    a->mode = mode;
    a->mode_time = 0.0f;
}

/* One of `n` clips, not the same twice running */
static int pick(ga_state_t* a, const int* clips, int n) {
    int c = clips[roll(a, (uint32_t)n)];
    for (int i = 0; c == a->last_clip && n > 1 && i < 8; i++) c = clips[roll(a, (uint32_t)n)];
    a->last_clip = c;
    return c;
}

void ga_init(ga_state_t* a, uint32_t seed) {
    if (!a) return;
    memset(a, 0, sizeof *a);
    a->seed = seed * 2654435761u + 97u;
    a->last_clip = -1;
    ga_cut(a);
}

#define SLASH 0.44f /* s from the button to the blade being away again; the cut itself is the first half */

void ga_slash(ga_state_t* a) {
    if (!a) return;
    a->slash_back = !a->slash_back;
    a->slash = SLASH;
    a->slash_arm = a->hold[1] > 0.3f && a->hold[0] < 0.1f ? 0 : 1;
}

void ga_cut(ga_state_t* a) {
    if (!a) return;
    a->ready = 0;
    a->clip = -1;
    a->mode = GA_FOOT;
    a->mode_time = 0.0f;
    sp_track_init(&a->track);
    sp_state_init(&a->pose);
    courier_init(&a->courier);
    set(a->up, 0.0f, 0.0f, 1.0f);
    set(a->offset, 0.0f, 0.0f, 0.0f);
    a->lean = a->turn = a->loose = 0.0f;
    a->place = 0.5f;
    a->since_flip = 0.0f;
    a->hold[0] = a->hold[1] = 0.0f;
    a->effort = a->climb = a->arc = a->drive = a->tug = a->brace = 0.0f;
    a->slash = a->blade = a->trick_wait = 0.0f;
    a->lines = 0;
}

const char* ga_mode_name(ga_mode_t m) {
    static const char* const k[GA_MODES] = { "on foot", "landing", "slide", "catch", "reel", "swing", "gas", "leap", "flip", "rise", "float", "fall", "dive",
        "legs down", "wall hit", "wall run", "wall climb", "wall hold", "wall kick" };
    return (int)m >= 0 && m < GA_MODES ? k[m] : "?";
}

void ga_look_around(mg_raycast_fn_t raycast, void* ctx, const mg_state_t* s, ga_near_t* out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    if (!raycast || !s) return;
    const float flat = hypotf(s->vel[0], s->vel[1]);
    const float fx = flat > 0.5f ? s->vel[0] / flat : 0.0f, fy = flat > 0.5f ? s->vel[1] / flat : 1.0f;
    const float o[3] = { s->pos[0], s->pos[1], s->pos[2] + 0.9f };
    for (int i = 0; i < 6 && out->planes < GA_PLANES; i++) {
        float d[3] = { 0.0f, 0.0f, -1.0f };
        mg_ray_hit_t h;
        if (i == 1) { /* A wall being touched is asked for first, straight on */
            if (s->wall_near <= 0.0f) continue;
            set(d, -s->wall_normal[0], -s->wall_normal[1], 0.0f);
            unit(d, fx, fy, 0.0f);
        } else if (i > 1) {
            const float f = i == 2 ? 1.0f : i == 3 ? -1.0f : 0.0f, r = i == 4 ? 1.0f : i == 5 ? -1.0f : 0.0f;
            set(d, fx * f + fy * r, fy * f - fx * r, 0.0f);
        }
        memset(&h, 0, sizeof h);
        if (!raycast(o, d, i ? 1.5f : 2.6f, &h, ctx) || !isfinite(len(h.point) + len(h.normal)) || len(h.normal) < 0.5f) continue;
        if (i == 0 ? h.normal[2] < 0.5f : fabsf(h.normal[2]) > 0.3f) continue;
        int known = 0;
        for (int k = 0; k < out->planes; k++) known |= dot(h.normal, out->plane[k].normal) > 0.98f;
        if (known) continue;
        copy(out->plane[out->planes].pos, h.point);
        copy(out->plane[out->planes++].normal, h.normal);
    }
}

/* ---- Choosing ------------------------------------------------------------------------------------ */

/* 1 = feet down, -1 = head down in the flip being shown */
static float flip_up(const ga_state_t* a) {
    sp_pose_t now;
    sp_clip_sample(a->clip, a->track.layer[0].time, a->track.layer[0].mirrored, &now);
    return 1.0f - 2.0f * (now.rot[SP_HIPS][0] * now.rot[SP_HIPS][0] + now.rot[SP_HIPS][1] * now.rot[SP_HIPS][1]);
}

static void choose_air(ga_state_t* a, const mg_state_t* s, float land) {
    const float up = s->vel[2], flat = hypotf(s->vel[0], s->vel[1]);
    ga_mode_t want = GA_FALL;
    const int was = a->mode >= GA_RISE && a->mode <= GA_LEGS_DOWN;
    if (up < -1.0f && land < 0.45f) want = GA_LEGS_DOWN;
    else if (up > (a->mode == GA_RISE ? 0.8f : 2.0f)) want = GA_RISE;
    else if (up > (a->mode == GA_FLOAT ? -7.0f : -6.0f)) want = GA_FLOAT;
    else if (land > (a->mode == GA_DIVE ? 0.0f : 1.0f) && flat > 9.0f && -up > 0.5f * flat) want = GA_DIVE;
    if (was && (want == a->mode || (a->mode_time < 0.22f && want != GA_LEGS_DOWN))) return;
    switch (want) {
    case GA_RISE:      play(a, want, SP_AIR_RISE, 0.28f, 1.0f, (int)roll(a, 2)); break;
    case GA_FLOAT:     play(a, want, SP_AIR_FLOAT, 0.35f, 1.0f, (int)roll(a, 2)); break;
    case GA_DIVE:      play(a, want, SP_DIVE_ARMS_AHEAD, 0.40f, 1.0f, 0); break;
    case GA_LEGS_DOWN: play(a, want, SP_AIR_LEGS_DOWN, 0.18f, 1.0f, (int)roll(a, 2)); break;
    default:           play(a, want, s->fall_speed > 22.0f ? SP_FALL_SPREAD : roll(a, 2) ? SP_FALL_PEDAL : SP_FALL_SIDE_ON, 0.35f, 1.0f, (int)roll(a, 2)); break;
    }
}

/* The player let go of the last cable: remember where in the arc */
static void feel_release(ga_state_t* a, ga_style_t style, const mg_params_t* p, const mg_state_t* s, float dt) {
    const float body[3] = { s->pos[0], s->pos[1], s->pos[2] + MG_BODY_HEIGHT };
    int lines = 0;
    a->trick_wait = fmaxf(0.0f, a->trick_wait - dt);
    for (int k = 0; k < 2; k++) {
        const mg_hook_t* h = &s->hook[k];
        if (h->phase == MG_HOOK_ATTACHED) lines |= 1 << k;
        if (!(h->events & MG_HOOK_RELEASED) || h->release != MG_RELEASE_BUTTON || h->wants || s->auto_flying) continue;
        if (!(a->lines >> k & 1) && !(h->events & MG_HOOK_CAUGHT)) continue; /* It never held */
        const float flat = hypotf(s->vel[0], s->vel[1]), way[3] = { -sinf(a->yaw), cosf(a->yaw), 0.0f };
        a->trick_at = gk_place(gk_arc(h->anchor, body, flat > 5.0f ? s->vel : way), s->ground_gap);
        a->trick_wait = 0.3f;
        a->trick_air = 99.0f;
    }
    if (a->over_edge) {
        a->trick_at = GK_TOP;
        a->trick_wait = 0.3f;
        a->trick_air = s->vel[2] / fmaxf(p->gravity, 1.0f) + 0.25f; /* The roof is just under the end of the climb */
    }
    if (lines || s->on_ground || !a->tricks || style != GA_STYLE_FULL) a->trick_wait = 0.0f;
    a->lines = lines;
}

/* Only what can be finished in the air that is left */
static int show_trick(ga_state_t* a, const mg_params_t* p, const mg_state_t* s) {
    const float g = fmaxf(p->gravity, 1.0f), up = s->vel[2], gap = clampf(s->ground_gap, 0.0f, 60.0f);
    const float air = fminf(a->trick_air, (up + sqrtf(fmaxf(0.0f, up * up + 2.0f * g * gap))) / g);
    if (a->trick_wait <= 0.0f || air < 0.9f || s->speed < 5.0f) return 0;
    a->trick_wait = 0.0f;
    if (air < (a->trick_at == GK_TOP ? 1.8f : 1.5f) && a->trick_at != GK_BACK) a->trick_at = GK_LOW;
    a->last_clip = gk_deal(&a->deck, a->trick_at, roll(a, 65536u));
    play(a, GA_FLIP, a->last_clip, 0.10f, 1.05f, (int)roll(a, 2));
    a->since_flip = 0.0f;
    return 1;
}

static void choose(ga_state_t* a, ga_style_t style, const mg_params_t* p, const mg_state_t* s) {
    static const int flips[] = { SP_QUICK_BACK_TUCK, SP_QUICK_BACK_SPLIT, SP_QUICK_BACK_TWIST, SP_QUICK_FRONT_PIKE, SP_QUICK_SIDE_TUCK, SP_QUICK_SCREW };
    static const int arcs[] = { SP_HANG_LEGS_AHEAD, SP_HANG_ARCH_KICK, SP_HANG_LEG_FOLDED, SP_HANG_SPLIT_LEAP };
    const float flat = hypotf(s->vel[0], s->vel[1]), down = fmaxf(-s->vel[2], 0.0f);
    const float land = down > 0.5f ? s->ground_gap / down : 9.0f;
    const int l = s->hook[0].phase == MG_HOOK_ATTACHED, r = s->hook[1].phase == MG_HOOK_ATTACHED;
    const uint32_t both = s->hook[0].events | s->hook[1].events;
    const int hooked = l || r;
    const int ending = sp_track_done(&a->track, 0.12f);

    if (s->events & MG_EVENT_WALL_KICK) {
        copy(a->wall_n, s->wall_normal);
        play(a, GA_WALL_KICK, SP_WALL_KICK_OFF, 0.06f, 1.7f, (int)roll(a, 2));
        a->track.layer[0].time = 0.22f; /* The push itself: the game does not wait for the wind-up */
        return;
    }
    if (s->phase == MG_SLIDE) {
        if (a->mode != GA_SLIDE) play(a, GA_SLIDE, SP_SLIDE_LOW, 0.12f, 1.0f, (int)roll(a, 2));
        return;
    }
    if (s->phase == MG_GROUND || (s->on_ground && (s->events & MG_EVENT_LANDED) && flat < 10.0f)) { /* Touching down at the very end of a frame counts */
        if ((s->events & MG_EVENT_LANDED) && s->impact_speed > 4.0f) {
            if (s->impact_speed > 13.0f && flat > 7.0f) play(a, GA_LAND, SP_LAND_ROLL, 0.06f, 1.2f, (int)roll(a, 2));
            else if (s->impact_speed > 13.0f)           play(a, GA_LAND, SP_LAND_KNEEL, 0.06f, 1.1f, (int)roll(a, 2));
            else                                        play(a, GA_LAND, SP_LAND_SOFT, 0.06f, 1.1f, 0);
            return;
        }
        if (a->mode == GA_LAND && !ending && !(a->clip != SP_LAND_ROLL && flat > 5.0f && a->mode_time > 0.25f)) return;
        if (a->mode != GA_FOOT) play(a, GA_FOOT, -1, 0.16f, 1.0f, 0);
        return;
    }
    if ((s->events & MG_EVENT_WALL_HIT) && s->wall_speed > 4.0f && a->mode != GA_FLIP) {
        copy(a->wall_n, s->wall_normal);
        play(a, GA_WALL_HIT, s->wall_speed > 16.0f ? SP_WALL_SLAM : SP_WALL_BRACE, 0.06f, s->wall_speed > 16.0f ? 1.3f : 1.1f, 0);
        return;
    }
    if (a->mode == GA_WALL_KICK && a->mode_time < 0.32f) return;
    if (a->mode == GA_WALL_HIT && a->mode_time < 0.28f && s->wall_near > 0.0f) return;
    if (a->mode == GA_FLIP && !ending) { /* A flip that is upside down is finished, only faster */
        if (!hooked && land > 0.45f) return;
        if (flip_up(a) < 0.5f) { a->track.rate[0] = 1.35f; return; }
    }
    if (s->wall_near > 0.0f && s->ground_gap > 0.6f) { /* The feet take the wall, whatever the cables do */
        ga_mode_t want = s->speed < 4.0f ? GA_WALL_HOLD : s->vel[2] > 1.2f * flat ? GA_WALL_CLIMB : GA_WALL_RUN;
        copy(a->wall_n, s->wall_normal);
        if (want == a->mode || (a->mode >= GA_WALL_RUN && a->mode <= GA_WALL_HOLD && a->mode_time < 0.25f)) return;
        const float right = s->vel[1] * a->wall_n[0] - s->vel[0] * a->wall_n[1]; /* > 0: the wall is on the left */
        play(a, want, want == GA_WALL_HOLD ? SP_WALL_HOLD : want == GA_WALL_CLIMB ? SP_WALL_CLIMB : SP_WALL_RUN_BESIDE, 0.12f, 1.0f, want == GA_WALL_RUN && right > 0.0f);
        return;
    }
    if (hooked) {
        const int reeling = s->hook[0].reeling || s->hook[1].reeling;
        const int first = a->mode < GA_CATCH || a->mode > GA_SWING;
        if (l != r) a->side = r;
        if (first && (both & MG_HOOK_CAUGHT)) {
            if (l && r) play(a, GA_CATCH, SP_LINE_HAUL_UP, 0.10f, 1.5f, 0);
            else        play(a, GA_CATCH, SP_HOP_KNEE_UP, 0.10f, 1.5f, !a->side);
            return;
        }
        if (a->mode == GA_CATCH && a->mode_time < 0.30f) return;
        if (a->mode >= GA_REEL && a->mode <= GA_SWING && a->mode_time < 0.25f) return;
        if (reeling && a->mode != GA_REEL) play(a, GA_REEL, SP_AIR_RISE, 0.22f, 0.8f, a->side);
        if (!reeling && a->mode != GA_SWING) play(a, GA_SWING, pick(a, arcs, style == GA_STYLE_FULL ? 4 : 3), 0.30f, 1.0f, !a->side);
        return;
    }
    if (s->events & MG_EVENT_JUMPED) {
        play(a, GA_LEAP, SP_LEAP_OFF_GROUND, 0.06f, 1.3f, (int)roll(a, 2));
        return;
    }
    if (s->events & MG_EVENT_GAS_BURST) {
        play(a, GA_GAS, SP_LEAP_LONG_REACH, 0.12f, 1.3f, (int)roll(a, 2));
        return;
    }
    if (show_trick(a, p, s)) return;
    if ((both & MG_HOOK_RELEASED) && !a->tricks && style == GA_STYLE_FULL && !s->hook[0].wants && !s->hook[1].wants && a->since_flip > 2.5f &&
        s->speed > 14.0f && s->vel[2] > 2.0f && s->ground_gap > 6.0f && roll(a, 5) < 3) { /* Only for a player who let go on purpose */
        play(a, GA_FLIP, pick(a, flips, 6), 0.10f, 1.05f, (int)roll(a, 2));
        a->since_flip = 0.0f;
        return;
    }
    if ((a->mode == GA_LEAP || a->mode == GA_GAS) && !ending && land > 0.4f) return;
    if (s->gas_on && land > 0.4f) {
        if (a->mode != GA_GAS || a->clip != SP_AIR_RISE) play(a, GA_GAS, SP_AIR_RISE, 0.20f, 1.0f, (int)roll(a, 2));
        return;
    }
    if (a->mode >= GA_CATCH && a->mode <= GA_SWING && a->mode_time < 0.18f) return;
    choose_air(a, s, land);
}

/* ---- One frame --------------------------------------------------------------------------------------- */

static void turn_body(ga_state_t* a, ga_style_t style, const mg_params_t* p, const mg_state_t* s, float aim_yaw, float dt, float forward[3]) {
    const float flat = hypotf(s->vel[0], s->vel[1]), full = style == GA_STYLE_FULL ? 1.0f : 0.65f;
    const float heading = flat > 0.5f ? atan2f(-s->vel[0], s->vel[1]) : a->last_yaw;
    float yaw = flat > 1.5f ? heading : s->on_ground ? a->yaw : aim_yaw, rate = 12.0f, up[3] = { 0.0f, 0.0f, 1.0f };
    const int wall_ahead = a->mode == GA_WALL_CLIMB || a->mode == GA_WALL_HOLD || a->mode == GA_WALL_HIT;
    if (wall_ahead) yaw = atan2f(a->wall_n[0], -a->wall_n[1]);
    if (a->mode == GA_WALL_KICK) { yaw = atan2f(-a->wall_n[0], a->wall_n[1]); rate = 22.0f; }
    if (!a->ready) a->yaw = flat > 1.5f ? yaw : aim_yaw;
    a->yaw = wrap(a->yaw + clampf(wrap(yaw - a->yaw) * follow(rate, dt), -14.0f * dt, 14.0f * dt));
    set(forward, -sinf(a->yaw), cosf(a->yaw), 0.0f);

    /* Leaning into turns */
    const float turn = a->ready && flat > 3.0f ? clampf(wrap(heading - a->last_yaw) / dt, -6.0f, 6.0f) : 0.0f;
    a->last_yaw = heading;
    a->turn += (turn - a->turn) * follow(8.0f, dt);
    const float most = s->on_ground ? 0.3f : 0.75f;
    float lean = clampf(a->turn * flat / fmaxf(p->gravity, 1.0f) * 0.4f * full, -most, most);
    if (a->mode >= GA_WALL_HIT || a->mode == GA_LAND || a->mode == GA_SLIDE) lean = 0.0f;
    a->lean += (lean - a->lean) * follow(7.0f, dt);

    if (!s->on_ground && a->mode < GA_WALL_HIT && a->mode != GA_LEGS_DOWN && a->mode != GA_FLIP && a->mode != GA_DIVE) {
        float pull[3] = { 0.0f, 0.0f, 0.0f }, way[3];
        for (int k = 0; k < 2; k++) {
            float d[3];
            if (s->hook[k].phase != MG_HOOK_ATTACHED) continue;
            add(d, s->hook[k].anchor, s->pos, -1.0f);
            d[2] -= MG_BODY_HEIGHT;
            unit(d, 0.0f, 0.0f, 1.0f);
            add(pull, pull, d, 1.0f);
        }
        unit(pull, 0.0f, 0.0f, 0.0f);
        copy(way, s->vel);
        way[2] = fmaxf(way[2], -(0.25f + 0.35f * fmaxf(-a->effort, 0.0f)) * flat); /* Never head first by accident: that is the dive */
        unit(way, 0.0f, 0.0f, 1.0f);
        const float rush = ease(6.0f, 38.0f, s->speed);
        if (a->mode == GA_REEL || a->mode == GA_CATCH) {
            add(up, up, way, (1.5f - 0.7f * a->tug) * rush * full); /* Drawn along the line, not swimming ahead of it */
            add(up, up, pull, (0.6f + 1.1f * a->tug) * full);
        } else if (a->mode == GA_SWING) {
            add(up, up, pull, 0.9f * full);
        } else if (s->gas_on) {
            add(up, up, way, (0.5f + 0.7f * rush) * full);
        } else {
            add(up, up, way, 0.6f * rush * full);
        }
        up[2] = fmaxf(up[2], 0.25f);
    } else if (a->mode == GA_DIVE) {
        const float steep = clampf(atan2f(-s->vel[2], fmaxf(flat, 1.0f)) - 0.6f, -0.25f, 0.75f);
        set(up, forward[0] * sinf(steep), forward[1] * sinf(steep), cosf(steep));
    }
    const float right[3] = { cosf(a->yaw), sinf(a->yaw), 0.0f };
    add(up, up, right, -sinf(a->lean));
    if (a->mode == GA_WALL_RUN) add(up, up, a->wall_n, 0.36f);
    unit(up, 0.0f, 0.0f, 1.0f);
    toward(a->up, up, follow(a->mode >= GA_WALL_HIT ? 16.0f : 9.0f, dt));
    unit(a->up, 0.0f, 0.0f, 1.0f);
}

/* How big the body swings. It follows what the flight does: a height that keeps growing under a pulling cable, or that is
   given up. The camera only adds a little, so a glance does not move the body. */
static void feel_effort(ga_state_t* a, const mg_params_t* p, const mg_state_t* s, float dt) {
    float pull = 0.0f, want = 0.0f, part = 0.0f;
    for (int k = 0; k < 2; k++) if (s->hook[k].phase == MG_HOOK_ATTACHED) pull = fmaxf(pull, s->hook[k].tension / fmaxf(p->reel_power, 1.0f));
    a->climb += (clampf(s->vel[2], -30.0f, 30.0f) - a->climb) * follow(1.5f, dt);
    if (!s->on_ground) {
        want = clampf(a->climb / 9.0f, -1.0f, 1.0f);
        if (want > 0.0f) want *= 0.65f + 0.35f * clampf(pull, 0.0f, 1.0f);
        want = clampf(0.9f * want + (s->auto_flying ? 0.2f : 0.08f) * clampf(isfinite(s->look_climb) ? s->look_climb : 0.0f, -1.0f, 1.0f), -1.0f, 1.0f);
    }
    a->effort += (want - a->effort) * follow(4.0f, dt);
    float tug = 0.0f;
    for (int k = 0; k < 2; k++) {
        const mg_hook_t* h = &s->hook[k];
        if (h->phase == MG_HOOK_ATTACHED && h->reeling && !s->on_ground) tug = fmaxf(tug, clampf(h->tension / fmaxf(p->reel_power, 1.0f), 0.0f, 1.0f) * (0.3f + 0.7f * expf(-h->load / 0.35f)));
    }
    a->tug += (tug - a->tug) * follow(tug > a->tug ? 14.0f : 7.0f, dt);
    float brace = 0.0f; /* While the line comes tight: gathered for a moment, before the haul stretches it out */
    for (int k = 0; k < 2; k++) {
        const mg_hook_t* h = &s->hook[k];
        if (h->phase == MG_HOOK_ATTACHED && h->reeling && !s->on_ground) brace = fmaxf(brace, clampf(1.5f * h->tension / fmaxf(p->reel_power, 1.0f), 0.0f, 1.0f) * (1.0f - ease(0.10f, 0.20f, h->load)));
    }
    a->brace += (brace - a->brace) * follow(brace > a->brace ? 26.0f : 9.0f, dt);
    if (a->mode == GA_REEL || a->mode == GA_SWING) part = 1.0f;
    else if (a->mode == GA_RISE || a->mode == GA_FLOAT || a->mode == GA_FALL || (a->mode == GA_GAS && a->clip == SP_AIR_RISE)) part = 0.6f;
    part *= 1.0f - fmaxf(a->point[0], a->point[1]); /* An arm that aims needs a steady body */
    a->drive += (part * 0.8f * ease(0.12f, 0.85f, fabsf(a->effort)) - a->drive) * follow(6.0f, dt);
    const float arc = clampf(atan2f(s->vel[2], fmaxf(hypotf(s->vel[0], s->vel[1]), 4.0f)), -0.9f, 0.9f);
    a->arc += (arc - a->arc) * follow(7.0f, dt);
    a->lead += ((a->side ? 1.0f : 0.0f) - a->lead) * follow(5.0f, dt);
}

static void bend(sp_pose_t* q, int joint, float angle) { set(q->rot[joint], sinf(0.5f * angle), 0.0f, 0.0f); q->rot[joint][3] = cosf(0.5f * angle); }

/* Mixes our legs and back into the pose under the clips and makes room for it. Climbing: the legs hang back on the way
   down, drive through the bottom, and trail behind a stretched body on the way up. Descending: tucked and still. */
static void swing_body(const ga_state_t* a, ga_style_t style, sp_layer_t layer[SP_TRACK_LAYERS], sp_pose_t* base) {
    /*                               thigh: lead, other   shin: lead, other   back    foot */
    static const float back[6]  = { -0.35f, -0.60f,      -0.70f, -0.95f,      0.10f, -0.5f };
    static const float drive[6] = {  1.25f,  0.75f,      -0.85f, -0.35f,     -0.16f, -0.2f };
    static const float open[6]  = { -0.10f, -0.50f,      -0.15f, -0.45f,      0.17f, -0.6f };
    static const float haul[6]  = { -0.40f, -0.65f,      -0.45f, -0.80f,      0.14f, -0.6f }; /* The belt goes first, the rest hangs behind it */
    static const float ready[6] = {  0.85f,  0.55f,      -1.25f, -1.10f,     -0.15f, -0.3f }; /* Knees up, back round */
    static const float tuck[6]  = {  1.40f,  1.20f,      -2.05f, -2.15f,     -0.20f, -0.6f };
    const float hauled = a->mode == GA_REEL || a->mode == GA_CATCH ? a->tug * (1.0f - fmaxf(a->point[0], a->point[1])) * (1.0f - clampf(1.5f * fabsf(a->effort), 0.0f, 1.0f)) : 0.0f; /* Climbing and dropping have their own shapes */
    const float braced = a->mode == GA_REEL || a->mode == GA_CATCH ? a->brace : 0.0f;
    const float mine = fmaxf(a->drive, 0.75f * fmaxf(hauled, braced)) * (style == GA_STYLE_FULL ? 1.0f : 0.65f);
    float weight = 0.0f, q[6];
    sp_pose_t own;
    if (mine < 0.002f || !a->track.count) return;
    for (int i = 0; i < a->track.count; i++) weight += layer[i].weight;
    if (weight < 0.01f) return;
    const float through = ease(-0.40f, 0.02f, a->arc), up = ease(0.12f, 0.62f, a->arc), down = ease(0.15f, -0.15f, a->effort);
    for (int i = 0; i < 6; i++) {
        const float big = (back[i] + (drive[i] - back[i]) * through) * (1.0f - up) + open[i] * up;
        q[i] = big + (tuck[i] - big) * down;
        q[i] += (haul[i] - q[i]) * 0.7f * hauled;
        q[i] += (ready[i] - q[i]) * 0.8f * braced;
    }
    sp_clip_sample(layer[0].clip, layer[0].time, layer[0].mirrored, &own); /* The arms stay those of the clip */
    for (int k = 0; k < 2; k++) {
        const float front = k ? a->lead : 1.0f - a->lead;
        bend(&own, SP_THIGH_L + k, q[1] + (q[0] - q[1]) * front);
        bend(&own, SP_SHIN_L + k, q[3] + (q[2] - q[3]) * front);
    }
    bend(&own, SP_SPINE, q[4]);
    bend(&own, SP_CHEST, q[4]);
    bend(&own, SP_FOOT_L, q[5]);
    bend(&own, SP_FOOT_R, q[5]);
    /* The layers keep 1 - mine of their weight; what they leave is the base, ours and the old one in the right shares */
    const float all = fminf(weight, 1.0f), rest = 1.0f - all * (1.0f - mine);
    sp_pose_blend(base, &own, clampf(all * mine / fmaxf(rest, 1e-4f), 0.0f, 1.0f));
    for (int i = 0; i < a->track.count; i++) layer[i].weight *= all / weight * (1.0f - mine);
}

/* The arm on a hook's side points while it flies, then the hand comes down to steady the cable beside the hip. */
static void hold_cables(ga_state_t* a, const mg_state_t* s, const float hips[3], const float forward[3], float dt, sp_input_t* in) {
    float right[3] = { forward[1] * a->up[2] - forward[2] * a->up[1], forward[2] * a->up[0] - forward[0] * a->up[2], forward[0] * a->up[1] - forward[1] * a->up[0] };
    unit(right, 1.0f, 0.0f, 0.0f);
    for (int k = 0; k < 2; k++) {
        const mg_hook_t* h = &s->hook[k];
        const float sx = k ? 1.0f : -1.0f;
        const int out = h->phase != MG_HOOK_READY && a->mode != GA_FLIP && a->mode != GA_LAND;
        const int fired = (h->events & MG_HOOK_FIRED) != 0;
        if (fired) a->point[k] = 1.0f;
        if (h->phase == MG_HOOK_ATTACHED && h->time > 0.10f) a->point[k] = fmaxf(0.0f, a->point[k] - dt / 0.28f);
        const float want = !out ? 0.0f : 0.35f + 0.65f * a->point[k]; /* A light hand: the belt takes the load */
        a->hold[k] += clampf(want - a->hold[k], -dt / 0.16f, dt / 0.08f);
        if (out) {
            float shoulder[3], hip[3], d[3], high[3], low[3];
            add(shoulder, hips, a->up, 0.46f);
            add(shoulder, shoulder, right, 0.17f * sx);
            add(hip, hips, right, 0.24f * sx);
            add(d, h->anchor, shoulder, -1.0f);
            unit(d, forward[0], forward[1], forward[2]);
            add(high, shoulder, d, 0.56f);
            add(low, hip, d, 0.24f);
            const float up = ease(0.0f, 1.0f, a->point[k]);
            for (int i = 0; i < 3; i++) a->hand[k][i] = low[i] + (high[i] - low[i]) * up - hips[i];
            copy(a->dir[k], d);
        }
        if (a->hold[k] <= 0.0f) continue;
        in->hand[k].kind = SP_HOLD_LINE;
        add(in->hand[k].pos, hips, a->hand[k], 1.0f);
        copy(in->hand[k].dir, a->dir[k]);
        in->hand[k].weight = ease(0.0f, 1.0f, a->hold[k]);
    }
}

/* One arm draws a wide arc round the body and the shoulders go with it. */
static void swing_blade(ga_state_t* a, const float hips[3], const float forward[3], float dt, sp_input_t* in) {
    const int k = a->slash_arm;
    const float side = k ? 1.0f : -1.0f;
    float right[3] = { forward[1] * a->up[2] - forward[2] * a->up[1], forward[2] * a->up[0] - forward[0] * a->up[2], forward[0] * a->up[1] - forward[1] * a->up[0] }, ahead[3], out[3], shoulder[3];
    a->slash = fmaxf(0.0f, a->slash - dt);
    if (a->slash <= 0.0f) { a->blade = 0.0f; return; }
    unit(right, 1.0f, 0.0f, 0.0f);
    set(ahead, a->up[1] * right[2] - a->up[2] * right[1], a->up[2] * right[0] - a->up[0] * right[2], a->up[0] * right[1] - a->up[1] * right[0]);
    const float t = SLASH - a->slash, go = ease(0.02f, 0.22f, t), way = a->slash_back ? 1.0f - go : go;
    const float turn = 1.95f - 3.0f * way; /* rad from straight ahead, > 0 = to the arm's own side */
    const float high = a->slash_back ? 0.22f * go - 0.10f : 0.30f - 0.42f * go;
    a->blade = ease(0.0f, 0.05f, t) * ease(0.0f, 0.12f, a->slash);
    for (int i = 0; i < 3; i++) out[i] = right[i] * side * sinf(turn) + ahead[i] * cosf(turn) + a->up[i] * high;
    unit(out, 0.0f, 1.0f, 0.0f);
    add(shoulder, hips, a->up, 0.44f);
    add(shoulder, shoulder, right, 0.17f * side);
    in->hand[k].kind = SP_HOLD_LINE;
    add(in->hand[k].pos, shoulder, out, 0.54f);
    copy(in->hand[k].dir, out);
    in->hand[k].weight = fmaxf(in->hand[k].weight, a->blade);
    const float twist = 0.45f * side * (1.0f - 2.0f * way) * a->blade; /* The chest leads the arm */
    for (int i = 0; i < 3; i++) in->forward[i] = forward[i] * cosf(twist) + right[i] * sinf(twist);
}

/* Heads and knees stay out of walls: the whole body gives way. */
static void make_room(const ga_state_t* a, const ga_near_t* around, const float hips[3], float room[3], int* crowded) {
    static const struct { int joint; float r; } part[] = { { SP_HIPS, 0.20f }, { SP_HEAD, 0.18f }, { SP_CHEST, 0.17f }, { SP_SHIN_L, 0.10f }, { SP_SHIN_R, 0.10f }, { SP_FOREARM_L, 0.08f }, { SP_FOREARM_R, 0.08f } };
    for (int i = 0; around && i < around->planes && i < GA_PLANES; i++) {
        const sp_plane_t* w = &around->plane[i];
        float need = 0.0f, off[3];
        if (w->normal[2] > 0.5f) continue;
        add(off, hips, w->pos, -1.0f);
        const float have = dot(off, w->normal);
        for (int k = 0; k < (int)(sizeof part / sizeof *part); k++) {
            float arm[3];
            add(arm, a->body.pos[part[k].joint], a->body.pos[SP_HIPS], -1.0f);
            need = fmaxf(need, part[k].r - (have + dot(arm, w->normal)));
        }
        const float already = dot(room, w->normal);
        if (need > already) {
            add(room, room, w->normal, fminf(need, 0.6f) - already);
            *crowded = 1;
        }
    }
}

/* A wall flown past at 40 m/s is suddenly there. Its plane comes up from behind, so that no limb jumps. */
static void solids(ga_state_t* a, const ga_near_t* around, float dt, sp_input_t* in) {
    ga_near_t now;
    float behind[GA_PLANES] = { 0.0f };
    memset(&now, 0, sizeof now);
    if (around) now = *around;
    now.planes = now.planes < GA_PLANES ? now.planes : GA_PLANES;
    for (int i = 0; i < now.planes; i++) {
        behind[i] = 0.9f;
        for (int k = 0; k < a->seen.planes; k++) {
            float off[3];
            add(off, now.plane[i].pos, a->seen.plane[k].pos, -1.0f);
            if (dot(now.plane[i].normal, a->seen.plane[k].normal) < 0.95f || fabsf(dot(off, now.plane[i].normal)) > 0.3f) continue;
            behind[i] = fmaxf(0.0f, a->behind[k] - (now.plane[i].normal[2] > 0.5f ? 20.0f : 7.0f) * dt);
        }
        if (!a->ready) behind[i] = 0.0f;
        in->solid[i] = now.plane[i];
        add(in->solid[i].pos, now.plane[i].pos, now.plane[i].normal, -behind[i]);
    }
    in->solids = now.planes;
    a->seen = now;
    memcpy(a->behind, behind, sizeof behind);
}

void ga_step(ga_style_t style, const mg_params_t* p, const mg_state_t* s, const ga_near_t* around, float aim_yaw, float dt, ga_state_t* a) {
    sp_input_t in;
    sp_params_t feel;
    sp_skeleton_t k;
    sp_pose_t foot;
    sp_layer_t layer[SP_TRACK_LAYERS];
    float hips[3], forward[3], moved[3], room[3] = { 0.0f, 0.0f, 0.0f };
    int crowded = 0;
    if (!p || !s || !a || !isfinite(dt) || dt <= 0.0f || !isfinite(len(s->pos)) || !isfinite(len(s->vel))) return;
    if (!isfinite(aim_yaw)) aim_yaw = a->yaw;
    dt = fminf(dt, 0.1f);
    add(moved, s->pos, a->pos, -1.0f);
    if (a->ready && len(moved) > 2.0f + 2.0f * len(s->vel) * dt) ga_cut(a); /* A teleport */
    copy(a->pos, s->pos);
    a->mode_time += dt;
    a->since_flip += dt;

    feel_release(a, style, p, s, dt);
    choose(a, style, p, s);
    feel_effort(a, p, s, dt);
    turn_body(a, style, p, s, aim_yaw, dt, forward);
    if (a->mode == GA_SWING) { /* Sweeps follow the arc: down, along, up */
        const float climb = atan2f(s->vel[2], fmaxf(hypotf(s->vel[0], s->vel[1]), 1.0f));
        a->place += clampf((clampf(0.5f + 0.5f * climb / 0.9f, 0.0f, 1.0f) - a->place) * follow(10.0f, dt), -2.2f * dt, 2.2f * dt);
        sp_track_place(&a->track, a->place);
    } else {
        a->place = 0.3f;
    }
    if (a->mode == GA_WALL_CLIMB || a->mode == GA_WALL_RUN) a->track.rate[0] = clampf(0.62f * s->speed / (1.35f + 0.17f * s->speed), 0.5f, 2.6f);
    sp_track_step(&a->track, dt);

    sp_skeleton_default(&k, 1.8f);
    memset(&in, 0, sizeof in);
    memcpy(layer, a->track.layer, sizeof layer);
    in.layer = layer;
    in.layers = a->track.count;
    float walk[3];
    copy(walk, s->vel);
    if (a->mode == GA_SLIDE || a->mode == GA_LAND) walk[0] = walk[1] = 0.0f;
    courier_pose(&a->courier, &k, walk, s->on_ground, s->on_ground ? 0.0f : clampf(s->ground_gap, 0.0f, 100.0f), dt, &foot);
    swing_body(a, style, layer, &foot);
    in.base = &foot;
    copy(in.forward, forward);
    copy(in.up, a->up);
    copy(in.velocity, s->vel);

    copy(hips, s->pos);
    hips[2] += HIPS;
    if (a->ready) make_room(a, around, hips, room, &crowded);
    toward(a->offset, room, follow(crowded ? 45.0f : 6.0f, dt));
    add(hips, hips, a->offset, 1.0f);
    copy(in.hips, hips);
    hold_cables(a, s, hips, forward, dt, &in);
    if (a->slash > 0.0f) swing_blade(a, hips, forward, dt, &in);
    solids(a, around, dt, &in);
    if (!s->on_ground && a->mode != GA_FLIP && a->mode < GA_WALL_HIT && s->speed > 4.0f) { /* The eyes go ahead of the flight */
        add(in.look, s->pos, s->vel, 0.7f);
        in.look[2] += 2.0f;
        in.look_weight = 0.6f;
    }

    sp_params_default(&feel);
    feel.gravity = fmaxf(p->gravity, 1.0f);
    feel.pull = 0.0f;
    feel.turn_rate = a->mode == GA_FLIP ? 21.0f : 14.0f;
    const float loose = a->mode == GA_FOOT ? 1.0f - 0.95f * ease(1.0f, 6.0f, s->speed) : 1.0f; /* Quick steps leave the joints no time to lag */
    a->loose = a->ready ? a->loose + (loose - a->loose) * follow(9.0f, dt) : loose;
    feel.looseness = (style == GA_STYLE_FULL ? 1.0f : 0.6f) * a->loose * (1.0f - 0.5f * fmaxf(-a->effort, 0.0f));
    feel.joint_rate = 17.0f + 23.0f * (1.0f - a->loose);
    sp_step(&feel, &k, &in, dt, &a->pose, &a->body);
    courier_scarf(&a->courier, &a->body, s->vel, dt);
    at(&a->body, SP_HIPS, -0.215f, 0.075f, 0.045f, a->hip[0]);
    at(&a->body, SP_HIPS, 0.215f, 0.075f, 0.045f, a->hip[1]);
    at(&a->body, SP_HIPS, 0.0f, -0.20f, -0.02f, a->back);
    if (a->blade > 0.0f) { /* It goes on from the arm as it really is */
        float arm[3], up[3];
        const int k = a->slash_arm;
        add(arm, a->body.palm[k], a->body.pos[SP_UPPER_ARM_L + k], -1.0f);
        unit(arm, 0.0f, 1.0f, 0.0f);
        copy(up, a->up);
        add(up, up, arm, -dot(up, arm));
        unit(up, 0.0f, 0.0f, 1.0f);
        const float way = (k ? 1.0f : -1.0f) * (a->slash_back ? 1.0f : -1.0f);
        copy(a->blade_hand, a->body.palm[k]);
        add(a->blade_tip, a->blade_hand, arm, 0.25f + 0.75f * a->blade);
        set(a->blade_edge, (arm[1] * up[2] - arm[2] * up[1]) * way, (arm[2] * up[0] - arm[0] * up[2]) * way, (arm[0] * up[1] - arm[1] * up[0]) * way); /* The way it cuts */
    }
    a->ready = 1;
}

/* A crescent: thick in the middle, its tips swept back, a bright edge ahead */
int ga_blade_parts(const ga_state_t* a, courier_part_t* out) {
    static const float STEEL[3] = { 0.66f, 0.72f, 0.76f }, BRASS[3] = { 0.72f, 0.56f, 0.26f }, EDGE[3] = { 0.80f, 1.00f, 0.90f };
    float along[3], p[5][3];
    int n = 0;
    if (!a || !out || a->blade < 0.05f) return 0;
    add(along, a->blade_tip, a->blade_hand, -1.0f);
    for (int i = 0; i < 5; i++) {
        const float t = 0.25f * (float)i, bow = 0.17f * a->blade * (1.0f - (2.0f * t - 1.0f) * (2.0f * t - 1.0f));
        add(p[i], a->blade_hand, along, 0.12f + 0.88f * t);
        add(p[i], p[i], a->blade_edge, bow);
    }
    for (int i = 0; i < 4; i++) {
        static const float thick[5] = { 0.020f, 0.034f, 0.038f, 0.028f, 0.006f };
        courier_part_t* q = &out[n++];
        copy(q->a, p[i]); q->ra = thick[i];
        copy(q->b, p[i + 1]); q->rb = thick[i + 1];
        copy(q->side, a->blade_edge); q->flat = 2.2f; q->glow = 0.0f;
        copy(q->color, STEEL);
    }
    for (int i = 0; i < 3; i++) {
        courier_part_t* q = &out[n++];
        if (i == 2) { /* The arm it folds out on */
            add(q->a, a->blade_hand, along, -0.10f); add(q->b, a->blade_hand, along, 0.14f);
            q->ra = q->rb = 0.024f; copy(q->color, BRASS); q->glow = 0.0f;
        } else {
            add(q->a, p[i + 1], a->blade_edge, 0.075f); add(q->b, p[i + 2], a->blade_edge, 0.070f);
            q->ra = q->rb = 0.012f; copy(q->color, EDGE); q->glow = 1.0f;
        }
        copy(q->side, a->blade_edge); q->flat = 1.0f;
    }
    return n;
}

/* ---- The gear ------------------------------------------------------------------------------------------ */

int ga_gear_parts(const ga_state_t* a, courier_part_t* out) {
    static const float STEEL[3] = { 0.58f, 0.62f, 0.68f }, DARK[3] = { 0.20f, 0.22f, 0.26f };
    static const float LAMP[2][3] = { { 0.25f, 0.85f, 1.00f }, { 1.00f, 0.62f, 0.20f } }; /* Left and right, as the aim marks */
    int n = 0;
    float o[3], wide[3];
    if (!a || !out) return 0;
    at(&a->body, SP_HIPS, 0, 0, 0, o);
    at(&a->body, SP_HIPS, 1, 0, 0, wide);
#define PART(x0, y0, z0, r0, x1, y1, z1, r1, c, g) do { \
        courier_part_t* q_ = &out[n++]; \
        at(&a->body, SP_HIPS, x0, y0, z0, q_->a); q_->ra = r0; \
        at(&a->body, SP_HIPS, x1, y1, z1, q_->b); q_->rb = r1; \
        add(q_->side, wide, o, -1.0f); copy(q_->color, c); q_->flat = 1.0f; q_->glow = g; } while (0)
    for (int right = 0; right < 2; right++) {
        const float s = right ? 1.0f : -1.0f;
        PART(s * .195f, -.060f, .045f, .042f, s * .205f, .040f, .045f, .042f, DARK, 0);   /* the drum the cable runs from */
        PART(s * .213f, .030f, .045f, .022f, s * .215f, .080f, .045f, .017f, STEEL, 0);   /* its muzzle */
        PART(s * .238f, -.035f, .045f, .014f, s * .240f, .012f, .045f, .014f, LAMP[right], 0.8f);
        PART(s * .080f, -.165f, -.030f, .036f, s * .200f, -.150f, -.030f, .036f, STEEL, 0); /* a gas bottle across the small of the back */
        PART(s * .040f, -.170f, -.030f, .020f, s * .070f, -.168f, -.030f, .024f, DARK, 0);
    }
#undef PART
    return n;
}
