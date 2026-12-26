/*
 * parkour_bot.h - test only. Plays generated courses through the real quake-movement solver at 60 Hz.
 *
 * Collision is a standing hull against the course's boxes. For each piece the bot tries many take-off and
 * double-jump moments in the real solver, takes the middle of the largest group that works, and then plays it,
 * optionally with a mistimed press and a wrong aim. The size of that group is the timing window a player has.
 */
#ifndef PARKOUR_BOT_H
#define PARKOUR_BOT_H

#include "grapple_physics.h"
#include "parkour_gen.h"
#include "qm_physics.h"
#include "qm_traversal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define BOT_EYE     1.62f
#define BOT_DT      (1.0f / 60.0f)
#define BOT_R       0.35f
#define BOT_H       1.80f
#define BOT_BOXES   24
#define BOT_JUMPS   48
#define BOT_DOUBLES 24
#define BOT_NO_JUMP 100000 /* plan->jump for PKG_MOVE_WALL_ON: just keep running */
#define BOT_DSTEP   4  /* ticks between tried double-jump moments */

typedef struct BotBox { float c[3], r[3], f[3], u[3], h[3], rad; const PkgPiece* p; } BotBox;
typedef struct BotWorld { BotBox b[BOT_BOXES]; int n; int wall_hit; } BotWorld;

typedef struct BotBody {
    qm_state_t q;
    qt_state_t qt;
    gr_state_t gr;
    float slope[3];
    int   grounded;
    int   on;       /* box index stood on, or run along; -1 in the air */
    int   scraped;  /* came against an edge in the air, or landed with only part of the foot on */
    int   bumped;   /* ran head-on into something, or pulled itself up over an edge */
} BotBody;

typedef struct BotInput { float yaw, strafe, let_go; int jump, crouch; float pitch; int hook, unhook; } BotInput;

static float bot_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float bot_dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void bot_world_add(BotWorld* w, const PkgPiece* p) {
    if (w->n >= BOT_BOXES) return;
    BotBox* b = &w->b[w->n++];
    b->p = p;
    for (int i = 0; i < 3; ++i) { b->c[i] = p->center[i]; b->h[i] = p->half[i]; }
    b->rad = sqrtf(bot_dot(b->h, b->h));
    pkg_piece_axes(p, b->r, b->f, b->u);
}

/* Height of the top face above (x, y); 0 when outside it */
static int bot_top_at(const BotBox* b, float x, float y, float* z) {
    const float dx = x - b->c[0], dy = y - b->c[1];
    const float side = dx * b->r[0] + dy * b->r[1];
    const float cp = b->u[2];
    const float flat = dx * b->f[0] / cp + dy * b->f[1] / cp; /* along the heading, seen from above */
    const float top0 = flat + b->h[2] * b->f[2];              /* the top face is shifted by the tilt */
    if (fabsf(side) > b->h[0] || fabsf(top0) > b->h[1] * cp) return 0;
    *z = b->c[2] + b->h[2] * cp + top0 * b->f[2] / cp;
    return 1;
}

/* Where the round foot of the capsule rests: it stays on, a little lower, until its middle is well past an edge */
#define BOT_FOOT 0.26f
static int bot_floor_at(const BotBox* b, float x, float y, float* z) {
    if (bot_top_at(b, x, y, z)) return 1;
    if (b->p->pitch != 0.0f || fabsf(x - b->c[0]) > b->rad + 1.0f || fabsf(y - b->c[1]) > b->rad + 1.0f) return 0;
    const float dx = x - b->c[0], dy = y - b->c[1];
    const float r = dx * b->r[0] + dy * b->r[1], f = dx * b->f[0] + dy * b->f[1];
    const float d = hypotf(r - bot_clamp(r, -b->h[0], b->h[0]), f - bot_clamp(f, -b->h[1], b->h[1]));
    if (d > BOT_FOOT) return 0;
    *z = b->c[2] + b->h[2] - (BOT_R - sqrtf(BOT_R * BOT_R - d * d));
    return 1;
}

static int bot_probe(const float pos[3], const float dir[3], float reach, qm_wall_probe_result_t* out, void* ctx) {
    BotWorld* w = (BotWorld*)ctx;
    const float from[3] = { pos[0], pos[1], pos[2] + 0.95f };
    const float range = reach + BOT_R;
    float best = range;
    out->hit = 0;
    for (int i = 0; i < w->n; ++i) {
        const BotBox* b = &w->b[i];
        const float o[3] = { from[0] - b->c[0], from[1] - b->c[1], from[2] - b->c[2] };
        const float* ax[3] = { b->r, b->f, b->u };
        if (bot_dot(o, o) > (b->rad + range) * (b->rad + range)) continue;
        float lo = 0.0f, hi = best;
        int axis = -1, hit = 1;
        for (int k = 0; k < 3; ++k) {
            const float p = bot_dot(o, ax[k]), v = bot_dot(dir, ax[k]);
            if (fabsf(v) < 1e-7f) {
                if (fabsf(p) > b->h[k]) { hit = 0; break; }
                continue;
            }
            const float a = ((v > 0 ? -b->h[k] : b->h[k]) - p) / v, z = ((v > 0 ? b->h[k] : -b->h[k]) - p) / v;
            if (a > lo) { lo = a; axis = k; }
            if (z < hi) hi = z;
            if (lo > hi) { hit = 0; break; }
        }
        if (!hit || axis < 0 || lo >= best) continue;
        const float s = bot_dot(dir, ax[axis]) > 0 ? -1.0f : 1.0f;
        if (fabsf(ax[axis][2]) > 0.35f) continue;
        best = lo;
        out->hit = 1;
        for (int k = 0; k < 3; ++k) out->normal[k] = ax[axis][k] * s;
        out->distance_m = fmaxf(0.0f, lo - BOT_R);
        w->wall_hit = i;
    }
    return out->hit;
}

/* Sides of the boxes push the hull out and stop the velocity into them */
/* Upright capsule against the boxes. Sides push away, an underside pushes down (a rope can pull you under a platform),
 * and in the air the round foot slips off top edges it only grazes. */
static void bot_push_out(const BotWorld* w, BotBody* s) {
    for (int i = 0; i < w->n; ++i) {
        const BotBox* b = &w->b[i];
        if (fabsf(s->q.pos[0] - b->c[0]) > b->rad + 1.0f || fabsf(s->q.pos[1] - b->c[1]) > b->rad + 1.0f) continue;
        const float reach = b->h[2] * b->u[2] + b->h[1] * fabsf(b->f[2]);
        float lo = b->c[2] - reach, hi = b->c[2] + reach;
        if (b->p->pitch != 0.0f) {
            if (!bot_top_at(b, s->q.pos[0], s->q.pos[1], &hi)) continue;
            lo = hi - 2.0f * b->h[2] / b->u[2];
        }
        const float shin = s->q.pos[2] + BOT_R, neck = s->q.pos[2] + BOT_H - BOT_R; /* middles of the round ends */
        const int graze = !s->grounded && b->p->pitch == 0.0f;
        if (neck + BOT_R < lo || (graze ? s->q.pos[2] : shin) > hi) continue;
        const float fl = hypotf(b->f[0], b->f[1]), f[2] = { b->f[0] / fl, b->f[1] / fl };
        const float dx = s->q.pos[0] - b->c[0], dy = s->q.pos[1] - b->c[1];
        const float x = dx * b->r[0] + dy * b->r[1], y = dx * f[0] + dy * f[1];
        const float qx = bot_clamp(x, -b->h[0], b->h[0]), qy = bot_clamp(y, -b->h[1], b->h[1]);
        const float below = neck < lo ? lo - neck : shin > hi ? hi - shin : 0.0f; /* < 0: above it */
        float nx = x - qx, ny = y - qy, nz = 0.0f, push;
        const float d = sqrtf(nx * nx + ny * ny + below * below);
        const int edge = below != 0.0f ? nx != 0.0f || ny != 0.0f : nx != 0.0f && ny != 0.0f; /* level, or upright */
        if (edge && !s->grounded && !s->q.wall_running && d < BOT_R + 0.08f) s->scraped = 1;
        if (d >= BOT_R || (below < 0.0f && hypotf(nx, ny) <= BOT_FOOT)) continue; /* standing is the floor's job */
        if (d > 1e-5f) {
            nx /= d; ny /= d; nz = -below / d; push = BOT_R - d;
        } else if (b->h[0] - fabsf(x) < b->h[1] - fabsf(y)) {
            nx = x < 0 ? -1.0f : 1.0f; ny = 0; push = b->h[0] - fabsf(x) + BOT_R;
        } else {
            nx = 0; ny = y < 0 ? -1.0f : 1.0f; push = b->h[1] - fabsf(y) + BOT_R;
        }
        const float n[3] = { nx * b->r[0] + ny * f[0], nx * b->r[1] + ny * f[1], nz };
        const float vn = bot_dot(s->q.vel, n);
        for (int k = 0; k < 3; ++k) {
            s->q.pos[k] += n[k] * push;
            if (vn < 0) s->q.vel[k] -= vn * n[k];
        }
    }
}

/* The sandbox's Titanfall 2 mantle: in the air, looking at a ledge within reach, pushing forward */
static void bot_try_mantle(const BotWorld* w, BotBody* s, float yaw) {
    const float view[2] = { -sinf(yaw), cosf(yaw) };
    for (int i = 0; i < w->n; ++i) {
        const BotBox* b = &w->b[i];
        if (b->p->pitch != 0.0f) continue;
        if (fabsf(s->q.pos[0] - b->c[0]) > b->rad + 1.0f || fabsf(s->q.pos[1] - b->c[1]) > b->rad + 1.0f) continue;
        const float top = b->c[2] + b->h[2], rise = top - s->q.pos[2];
        if (rise <= 0.35f || rise > 80.0f * 0.0254f || s->q.pos[2] + 1.5f < b->c[2] - b->h[2]) continue;
        const float dx = s->q.pos[0] - b->c[0], dy = s->q.pos[1] - b->c[1];
        const float x = dx * b->r[0] + dy * b->r[1], y = dx * b->f[0] + dy * b->f[1];
        float nx = 0, ny = 0, gap;
        if (fabsf(x) < b->h[0] - 0.1f && fabsf(y) >= b->h[1]) { ny = y < 0 ? -1.0f : 1.0f; gap = fabsf(y) - b->h[1]; }
        else if (fabsf(y) < b->h[1] - 0.1f && fabsf(x) >= b->h[0]) { nx = x < 0 ? -1.0f : 1.0f; gap = fabsf(x) - b->h[0]; }
        else continue;
        const float n[2] = { nx * b->r[0] + ny * b->f[0], nx * b->r[1] + ny * b->f[1] };
        if (gap > BOT_R + 0.25f || -(view[0] * n[0] + view[1] * n[1]) < 0.94f) continue; /* 20 degrees */
        if (b->h[0] * fabsf(nx) + b->h[1] * fabsf(ny) < 0.45f) continue;               /* too thin to stand on */
        qt_params_t p = qt_defaults();
        p.max_rise = 80.0f * 0.0254f;
        p.climb_speed = 5.0f;
        p.pull_sec = 0.25f;
        qt_path_t path;
        for (int k = 0; k < 3; ++k) path.start[k] = s->q.pos[k];
        path.lip[0] = s->q.pos[0]; path.lip[1] = s->q.pos[1]; path.lip[2] = top;
        path.top[0] = s->q.pos[0] - n[0] * (gap + 0.55f); path.top[1] = s->q.pos[1] - n[1] * (gap + 0.55f); path.top[2] = top;
        if (qt_begin(&s->qt, &p, path)) {
            s->q.wall_running = 0;
            s->gr.phase = GR_IDLE;
            s->bumped = 1;
            return;
        }
    }
}

/* First box along a ray, any face: what a hook hits */
static int bot_ray(const float from[3], const float dir[3], float reach, gr_raycast_hit_t* out, void* ctx) {
    const BotWorld* w = (const BotWorld*)ctx;
    float best = reach;
    out->hit = 0;
    for (int i = 0; i < w->n; ++i) {
        const BotBox* b = &w->b[i];
        const float o[3] = { from[0] - b->c[0], from[1] - b->c[1], from[2] - b->c[2] };
        const float* ax[3] = { b->r, b->f, b->u };
        float lo = 0.0f, hi = best;
        int axis = -1, hit = 1;
        for (int k = 0; k < 3 && hit; ++k) {
            const float p = bot_dot(o, ax[k]), v = bot_dot(dir, ax[k]);
            if (fabsf(v) < 1e-7f) { hit = fabsf(p) <= b->h[k]; continue; }
            const float a = ((v > 0 ? -b->h[k] : b->h[k]) - p) / v, z = ((v > 0 ? b->h[k] : -b->h[k]) - p) / v;
            if (a > lo) { lo = a; axis = k; }
            if (z < hi) hi = z;
            hit = lo <= hi;
        }
        if (!hit || axis < 0) continue;
        best = lo;
        out->hit = 1;
        out->distance_m = lo;
        for (int k = 0; k < 3; ++k) {
            out->point[k] = from[k] + dir[k] * lo;
            out->normal[k] = ax[axis][k] * (bot_dot(dir, ax[axis]) > 0 ? -1.0f : 1.0f);
        }
    }
    return out->hit;
}

/* One tick of the host's grapple step. Returns the movement parameters to use. */
static const qm_params_t* bot_grapple(BotWorld* w, const qm_params_t* prm, const gr_params_t* gp, BotBody* s, BotInput in,
                                      qm_input_t* q, qm_params_t* reeling) {
    gr_input_t g;
    memset(&g, 0, sizeof(g));
    g.dt_sec = BOT_DT;
    for (int k = 0; k < 3; ++k) { g.pos[k] = s->q.pos[k]; g.vel[k] = s->q.vel[k]; }
    g.wish_forward = q->wish_forward;
    g.wish_right = q->wish_right;
    g.cam_yaw_rad = in.yaw;
    g.cam_pitch_rad = in.pitch;
    g.eye_height_m = BOT_EYE;
    g.qm_gravity = prm->gravity;
    g.qm_jump_speed = prm->jump_speed;
    g.on_ground = s->grounded;
    g.grapple_pressed = in.hook;
    g.jump_pressed = in.jump;
    g.crouch_pressed = in.unhook;
    g.raycast = bot_ray;
    g.raycast_ctx = w;
    g.wall_running = s->q.wall_running;
    gr_step(gp, &g, &s->gr, &s->gr);
    if (s->gr.vel_modified) for (int k = 0; k < 3; ++k) s->q.vel[k] = s->gr.vel[k];
    if (s->gr.release_ground) q->on_ground = 0;
    if (s->gr.just_detached && s->gr.last_detach_reason == GR_DETACH_ARRIVAL) q->leave_wall = 1;
    if (!gr_is_reeling(gp, &s->gr)) return prm;
    const float dx = s->gr.pull_target[0] - s->q.pos[0], dy = s->gr.pull_target[1] - s->q.pos[1];
    const float len = sqrtf(dx * dx + dy * dy + (s->gr.pull_target[2] - s->q.pos[2] - BOT_EYE) * (s->gr.pull_target[2] - s->q.pos[2] - BOT_EYE));
    if (s->q.wall_running && len > 0.01f && (dx * s->q.wall_normal[0] + dy * s->q.wall_normal[1]) / len > 0.15f) q->leave_wall = 1;
    *reeling = *prm;
    reeling->gravity *= s->gr.gravity_frac;
    reeling->air_wish_cap = gp->reel_air_speed;
    reeling->air_accel_abs = gp->reel_air_accel;
    return reeling;
}

static void bot_tick(BotWorld* w, const qm_params_t* prm, const gr_params_t* gp, BotBody* s, BotInput in) {
    if (s->qt.active) {
        qt_params_t p = qt_defaults();
        p.max_rise = 80.0f * 0.0254f; p.climb_speed = 5.0f; p.pull_sec = 0.25f;
        if (gp) { s->gr.since_pull_sec += BOT_DT; } /* the recharge itself is left out here: slightly pessimistic */
        qt_input_t qi;
        memset(&qi, 0, sizeof(qi));
        qi.dt = BOT_DT;
        const qt_event_t ev = qt_step(&s->qt, &p, qi);
        for (int k = 0; k < 3; ++k) { s->q.pos[k] = s->qt.pos[k]; s->q.vel[k] = s->qt.vel[k]; }
        s->grounded = 0;
        s->on = -1;
        if (ev != QT_FINISH) return;
        s->q.vel[2] = 0;
    } else {
        if (in.jump) in.strafe = in.let_go = 0.0f; /* a double jump pushes toward the stick: point it at the target */
        qm_input_t q;
        memset(&q, 0, sizeof(q));
        q.dt_sec = BOT_DT;
        q.wish_forward = 1.0f - in.let_go; /* air strafing only bites with forward released */
        q.wish_right = in.strafe;
        q.cam_yaw_rad = in.yaw;
        q.jump_pressed = q.jump_held = in.jump;
        q.crouch_held = in.crouch;
        q.sprint_held = 1;
        q.move_press = -1; /* no lurches */
        q.on_ground = s->grounded;
        for (int k = 0; k < 3; ++k) q.slope_normal[k] = s->slope[k];
        q.wall_probe = bot_probe;
        q.wall_probe_ctx = w;
        w->wall_hit = -1;
        qm_params_t reeling;
        const qm_params_t* use = gp ? bot_grapple(w, prm, gp, s, in, &q, &reeling) : prm;
        const int was_running = s->q.wall_running, was_on = s->on;
        const float was_fast = hypotf(s->q.vel[0], s->q.vel[1]);
        qm_step(use, &q, &s->q, &s->q);
        if (s->q.wall_running) {
            if (!was_running || w->wall_hit >= 0) s->on = w->wall_hit;
            else s->on = was_on;
        } else {
            s->on = -1;
        }
        bot_push_out(w, s);
        if (!s->grounded && !was_running && !s->q.wall_running && use == prm && hypotf(s->q.vel[0], s->q.vel[1]) < was_fast - 1.0f) s->bumped = 1;
        if (!s->grounded && !s->q.wall_running && !in.crouch) bot_try_mantle(w, s, in.yaw);
        if (s->qt.active) return;
    }
    /* Floor */
    const int held = s->grounded && !s->q.jumped;
    s->grounded = 0;
    s->slope[0] = s->slope[1] = 0; s->slope[2] = 1;
    if (s->q.vel[2] > 0.01f || s->q.wall_running) return;
    for (int i = 0; i < w->n; ++i) {
        float z;
        if (!bot_floor_at(&w->b[i], s->q.pos[0], s->q.pos[1], &z)) continue;
        const float over = s->q.pos[2] - z;
        if (over > (held ? 0.35f : 0.0f) || over < -0.6f) continue;
        s->q.pos[2] = z;
        s->grounded = 1;
        s->on = i;
        float top;
        /* Landed past the edge, or rolling off it: the real ground lets go, or holds on, a little later than this one */
        if (!bot_top_at(&w->b[i], s->q.pos[0], s->q.pos[1], &top) && (!held || w->b[i].c[2] + w->b[i].h[2] - z > 0.02f)) s->scraped = 1;
        for (int k = 0; k < 3; ++k) s->slope[k] = w->b[i].u[k];
        return;
    }
    if (held) s->scraped = 1; /* walked off: a jump from here on hangs on when exactly the ground let go */
}

/* ---- playing ----------------------------------------------------------------------------------------------- */

typedef struct BotError { float timing_sec, aim_rad; } BotError; /* largest error, either way */

typedef struct BotPlan {
    int   crouch;       /* 0 run, 1 slide at once, 2 slide late */
    int   jump, dbl;    /* ticks after contact; ticks after the jump, 0 = none */
    float bias;         /* sideways aim at the target, m */
    int   window;       /* ticks of take-off that work with this double jump */
    int   hook, hold;   /* grapple: ticks after the jump, ticks until letting go (0 = hold on) */
    int   works;        /* how many combinations work at all */
} BotPlan;

typedef struct BotRun {
    PkgCourse* course;
    qm_params_t prm;
    gr_params_t gr_prm;
    const gr_params_t* gp;  /* NULL = no grapple */
    float     rebase_at;    /* > 0: move the origin whenever the player is this far from it */
    int       rebases;
    int       grapples, min_charges, dry; /* hooks needed; fewest charges in hand then; hooks asked for with none */
    BotWorld  world;
    BotBody   body;
    uint32_t  target;      /* id of the next route piece */
    int       only_jump;   /* newcomer: no slide, no double jump */
    int       any_line;    /* searching: 0 = clean lines only, see bot_clean */
    int       hold_on;     /* never lets go of the hook early */
    int       look;        /* while pulled: 0 = level, 1 = down at the landing (pulls lower, as in the game), 2 = at the hook, 3 = 6 degrees down */
    int       no_hook;     /* looks for a way over grapple gaps without the hook */
    uint64_t  rng;
    float     distance;
    int       pieces;
    int       air_streak, max_air_streak; /* walls in a row without ground */
    int       ticks;
    uint32_t  landed;      /* the piece another one was missed for */
    int       recovered;
    /* failure report */
    PkgPiece  from, to;
    int       no_plan;
} BotRun;

static const PkgPiece* bot_by_id(const PkgCourse* c, uint32_t id) {
    const PkgPiece* first = pkg_piece_at(c, 0);
    return first && id >= first->id ? pkg_piece_at(c, (int)(id - first->id)) : NULL;
}
static uint32_t bot_next_route(const PkgCourse* c, uint32_t id) { /* 0 when the course has ended */
    const PkgPiece* p;
    while ((p = bot_by_id(c, ++id)) != NULL)
        if (!p->optional && p->kind != PKG_ANCHOR) return id;
    return 0;
}

static void bot_load_world(BotRun* b, uint32_t around) {
    b->world.n = 0;
    for (int i = 0; i < pkg_piece_count(b->course); ++i) {
        const PkgPiece* p = pkg_piece_at(b->course, i);
        if (p->id + 6 >= around && p->id <= around + 5) bot_world_add(&b->world, p);
    }
}
static int bot_box_of(const BotWorld* w, uint32_t id) {
    for (int i = 0; i < w->n; ++i) if (w->b[i].p->id == id) return i;
    return -1;
}

/* Input for one tick: follow the planned line on the ground, steer at the target in the air */
static BotInput bot_drive(const BotBody* s, const PkgPiece* from, const PkgPiece* to, const BotPlan* plan, float aim_error) {
    BotInput in;
    memset(&in, 0, sizeof(in));
    float gx = to->entry[0] + cosf(to->yaw) * plan->bias, gy = to->entry[1] + sinf(to->yaw) * plan->bias;
    if (s->q.wall_running) {
        in.yaw = from->yaw + aim_error;
        return in;
    }
    if (s->grounded) {
        const float ex = from->exit[0] - from->entry[0], ey = from->exit[1] - from->entry[1], len = hypotf(ex, ey);
        if (len > 0.1f) {
            const float t = ((s->q.pos[0] - from->entry[0]) * ex + (s->q.pos[1] - from->entry[1]) * ey) / (len * len);
            const float ahead = t * len + 2.5f;
            if (ahead < len) { gx = from->entry[0] + ex * ahead / len; gy = from->entry[1] + ey * ahead / len; }
        }
    }
    else {
        /* Near and past the planned landing, look on along the target instead of back at the spot */
        const float fx = -sinf(to->yaw), fy = cosf(to->yaw);
        const float past = (s->q.pos[0] - gx) * fx + (s->q.pos[1] - gy) * fy + 2.5f;
        if (past > 0.0f) { gx += fx * past; gy += fy * past; }
    }
    const float dx = gx - s->q.pos[0], dy = gy - s->q.pos[1];
    in.yaw = atan2f(-dx, dy) + aim_error;
    if (!s->grounded && to->kind == PKG_WALL) {
        /* Beside the wall: look along it and press into it */
        const float rx = cosf(to->yaw), ry = sinf(to->yaw), wx = s->q.pos[0] - to->center[0], wy = s->q.pos[1] - to->center[1];
        const float across = wx * rx + wy * ry, along = -wx * ry + wy * rx;
        if (fabsf(along) < to->half[1] && fabsf(across) < 2.2f && fabsf(across) > 0.2f) {
            in.yaw = to->yaw + aim_error;
            in.strafe = across > 0 ? -1.0f : 1.0f;
            in.let_go = 0.5f;
            return in;
        }
    }
    if (!s->grounded) {
        /* Cancel sideways drift relative to the line to the target */
        const float d = hypotf(dx, dy);
        if (d > 0.8f) {
            const float side = (s->q.vel[0] * dy - s->q.vel[1] * dx) / d; /* > 0 = drifting right of it */
            in.strafe = bot_clamp(-side * 1.5f, -1.0f, 1.0f);
            in.let_go = fabsf(in.strafe);
        }
    }
    return in;
}

static int bot_crouches(const BotPlan* plan, const BotBody* s, int tick, int jump_tick) {
    if (!s->q.sliding && hypotf(s->q.vel[0], s->q.vel[1]) < 5.3f) return 0; /* too slow to slide */
    return plan->crouch == 1 || (plan->crouch == 2 && tick >= jump_tick - 26);
}

typedef enum BotEnd { BOT_FLYING = 0, BOT_REACHED, BOT_LOST } BotEnd;
static BotEnd bot_check(const BotRun* b, const BotBody* s, int from_box, int to_box, const PkgPiece* to, int air) {
    if (s->on >= 0 && s->q.wall_running && b->world.b[s->on].p->kind != PKG_WALL) return BOT_FLYING; /* brushing a side */
    if (s->on == to_box) {
        if (to->kind == PKG_WALL) { /* must leave some wall to run */
            const BotBox* w = &b->world.b[to_box];
            const float along = (s->q.pos[0] - w->c[0]) * w->f[0] + (s->q.pos[1] - w->c[1]) * w->f[1];
            const float v = s->q.vel[0] * w->f[0] + s->q.vel[1] * w->f[1];
            return along < w->h[1] - 1.5f && v > 3.0f ? BOT_REACHED : BOT_LOST;
        }
        return BOT_REACHED;
    }
    if (s->on >= 0 && (s->on != from_box || air > 12)) return BOT_LOST; /* back where it jumped from */
    const float low = fminf(fminf(to->entry[2], to->exit[2]), fminf(b->world.b[from_box].p->entry[2], b->world.b[from_box].p->exit[2]));
    return s->on < 0 && s->q.pos[2] < low - 4.0f ? BOT_LOST : BOT_FLYING;
}

/* Nobody picks a line that clips the top or the near end of a wall, runs into it, lands on half a foot or saves a short jump by its
   fingertips while a better one exists: a centimetre decides those */
static int bot_clean(const BotRun* b, const BotBody* s, const PkgPiece* to) {
    if (b->any_line == 2) return 1;
    if (b->any_line == 1) return !s->bumped || to->move == PKG_MOVE_MANTLE; /* at least comes down on it, not up over its edge */
    if (to->kind == PKG_WALL && s->on >= 0) {
        const BotBox* w = &b->world.b[s->on];
        if ((s->q.pos[0] - w->c[0]) * w->f[0] + (s->q.pos[1] - w->c[1]) * w->f[1] < 0.6f - w->h[1]) return 0;
    }
    return !s->scraped && (!s->bumped || to->move == PKG_MOVE_MANTLE);
}

static BotEnd bot_fly(BotRun* b, BotBody* s, int from_box, int to_box, const BotPlan* plan, int air_tick, int stop_tick) {
    const PkgPiece *from = b->world.b[from_box].p, *to = b->world.b[to_box].p;
    BotEnd end = BOT_FLYING;
    for (int t = air_tick; t < stop_tick && end == BOT_FLYING; ++t) {
        BotInput in = bot_drive(s, from, to, plan, 0.0f);
        in.jump = plan->dbl > 0 && t == plan->dbl;
        in.crouch = to->kind == PKG_SLIDE_RAMP;
        bot_tick(&b->world, &b->prm, b->gp, s, in);
        end = bot_check(b, s, from_box, to_box, to, t);
    }
    return end;
}

/* Input `air` ticks after leaving the ground on a grapple move. `off` is the aim error of the shot. */
static BotInput bot_swing(const BotRun* b, const BotBody* s, const PkgPiece* from, const PkgPiece* to, const BotPlan* plan,
                          int air, float aim, float off) {
    BotInput in = bot_drive(s, from, to, plan, aim);
    const PkgPiece* a = bot_by_id(b->course, to->anchor_id);
    in.jump = air == 0;
    if (a && s->gr.phase == GR_IDLE && air >= plan->hook && air < plan->hook + 50 && s->gr.since_pull_sec > (float)air * BOT_DT && (air - plan->hook) % 12 == 0) {
        const float dx = a->center[0] - s->q.pos[0], dy = a->center[1] - s->q.pos[1], dz = a->center[2] - s->q.pos[2] - BOT_EYE;
        in.yaw = atan2f(-dx, dy) + aim;
        in.pitch = atan2f(dz, hypotf(dx, dy)) + off;
        in.hook = 1;
    }
    if (gr_is_attached(&s->gr)) {
        in.strafe = in.let_go = 0.0f;
        if (b->look) {
            const float* p = b->look == 2 && a ? a->center : to->entry;
            in.pitch = atan2f(p[2] - s->q.pos[2] - BOT_EYE, fmaxf(hypotf(p[0] - s->q.pos[0], p[1] - s->q.pos[1]), 1.0f));
            if (b->look == 3) in.pitch = -0.1f;
        }
        in.unhook = plan->hold > 0 && air == plan->hook + plan->hold;
    } else if (plan->hold > 0 && plan->dbl > 0 && air == plan->hook + plan->hold + plan->dbl) {
        in.jump = 1;
    }
    return in;
}

static int bot_search_grapple(BotRun* b, const BotBody* start, int from_box, int to_box, int any, BotPlan* best) {
    static const int hooks[3] = { 3, 14, 28 }, holds[7] = { 0, 40, 50, 60, 70, 82, 96 }, dbls[3] = { 0, 12, 40 };
    const PkgPiece *from = b->world.b[from_box].p, *to = b->world.b[to_box].p;
    float best_score = -100.0f;
    BotBody s = *start;
    s.scraped = s.bumped = 0;
    BotPlan plan;
    memset(&plan, 0, sizeof(plan));
    int last = 0;
    for (; last < 200; ++last) {
        bot_tick(&b->world, &b->prm, b->gp, &s, bot_drive(&s, from, to, &plan, 0.0f));
        if (s.on != from_box) break;
    }
    const int first = last > 58 ? last - 58 : 1;
    static BotBody at[20];
    int rows = 0, total = 0;
    s = *start;
    s.scraped = s.bumped = 0;
    for (int t = 0; rows < 20 && t <= last + 2; ++t) {
        if (t >= first && (t - first) % 3 == 0) at[rows++] = s;
        bot_tick(&b->world, &b->prm, b->gp, &s, bot_drive(&s, from, to, &plan, 0.0f));
    }
    for (int h = 0; h < 3; ++h) {
        for (int l = 0; l < (b->hold_on ? 1 : 7); ++l) {
            for (int d = 0; d < (l ? 3 : 1) && best_score < 7.5f; ++d) { /* 7.5: roomy enough, stop looking */
                plan.hook = hooks[h];
                plan.hold = holds[l];
                plan.dbl = dbls[d];
                int run = 0;
                for (int r = 0; r <= rows; ++r) {
                    int good = 0;
                    if (r < rows && (!any || r % 3 == 0)) {
                        good = 1;
                        /* A timed release must also work when it comes early or late */
                        for (int slip = l && !any ? -9 : 0; slip <= (l && !any ? 9 : 0) && good; slip += 9) {
                            BotPlan late = plan;
                            late.hold += slip;
                            BotBody f = at[r];
                            BotEnd end = BOT_FLYING;
                            for (int air = 0; air < 260 && end == BOT_FLYING; ++air) {
                                bot_tick(&b->world, &b->prm, b->gp, &f, bot_swing(b, &f, from, to, &late, air, 0.0f, 0.0f));
                                end = bot_check(b, &f, from_box, to_box, to, air);
                            }
                            good = end == BOT_REACHED && bot_clean(b, &f, to);
                        }
                    }
                    if (good) {
                        if (any) return 1;
                        ++run;
                        ++total;
                        continue;
                    }
                    if (run > 0) {
                        const float score = fminf((float)run, 8.0f) + 0.02f * (float)run - 0.004f * (float)plan.hold;
                        if (score > best_score) {
                            best_score = score;
                            *best = plan;
                            best->jump = first + 3 * (r - 1 - run / 2);
                            best->window = 3 * run;
                        }
                    }
                    run = 0;
                }
            }
        }
    }
    best->works = total;
    return total > 0;
}

/* Tries every take-off and a grid of double jumps. Returns 1 and the most forgiving plan. */
static int bot_search_lines(BotRun* b, const BotBody* start, int from_box, int to_box, const BotPlan* skip, int skips, int any, BotPlan* best) {
    const PkgPiece *from = b->world.b[from_box].p, *to = b->world.b[to_box].p;
    if (to->move == PKG_MOVE_WALL_ON) {
        BotBody s = *start;
        BotEnd end = BOT_FLYING;
        BotPlan on;
        memset(&on, 0, sizeof(on));
        on.jump = BOT_NO_JUMP;
        on.window = on.works = 1;
        s.scraped = s.bumped = 0;
        for (int t = 0; t < 200 && end == BOT_FLYING; ++t) {
            bot_tick(&b->world, &b->prm, b->gp, &s, bot_drive(&s, from, to, &on, 0.0f));
            end = bot_check(b, &s, from_box, to_box, to, -1);
        }
        if (best) *best = on;
        return skips == 0 && end == BOT_REACHED && bot_clean(b, &s, to);
    }
    if (to->move == PKG_MOVE_GRAPPLE && !b->no_hook) return skips == 0 && bot_search_grapple(b, start, from_box, to_box, any, best);
    static unsigned char ok[BOT_JUMPS][BOT_DOUBLES];
    static const float biases[3] = { 0.0f, 0.7f, -0.7f };
    float best_score = -100.0f;
    int total = 0;
    const int modes = b->only_jump || (to->move != PKG_MOVE_SLIDE_JUMP && to->move != PKG_MOVE_GRAPPLE) ? 1 : 3;
    for (int pass = 0; pass < 2 && best_score < 11.0f; ++pass) /* without a double jump first: enough when that is roomy */
    for (int mode = 0; mode < modes; ++mode) {
        const int crouch = from->kind == PKG_SLIDE_RAMP && !b->only_jump ? 1 : mode;
        if (from->kind == PKG_SLIDE_RAMP && mode > 0) break;
        for (int bi = 0; bi < 3; ++bi) {
            if (bi > 0 && best_score >= 5.0f) break; /* plenty of room already */
            BotPlan plan;
            memset(&plan, 0, sizeof(plan));
            plan.crouch = crouch;
            plan.bias = biases[bi];
            /* Run the support phase once to learn how long it lasts */
            BotBody s = *start;
            int last = 0;
            for (; last < 200; ++last) {
                BotInput in = bot_drive(&s, from, to, &plan, 0.0f);
                in.crouch = plan.crouch == 1 && from->kind != PKG_WALL && bot_crouches(&plan, &s, 0, 0);
                bot_tick(&b->world, &b->prm, b->gp, &s, in);
                if (s.on != from_box) break;
            }
            const int first = last > BOT_JUMPS * 2 - 2 ? last - (BOT_JUMPS * 2 - 2) : 1;
            memset(ok, 0, sizeof(ok));
            int rows = 0;
            s = *start;
            s.scraped = s.bumped = 0;
            int tick = 0;
            for (int j = first; j <= last + 6 && rows < BOT_JUMPS; j += 2, ++rows) {
                BotBody a;
                if (plan.crouch == 2) { s = *start; s.scraped = s.bumped = tick = 0; } /* the slide starts relative to the jump */
                for (; tick < j; ++tick) {
                    BotInput in = bot_drive(&s, from, to, &plan, 0.0f);
                    in.crouch = from->kind != PKG_WALL && bot_crouches(&plan, &s, tick, j);
                    bot_tick(&b->world, &b->prm, b->gp, &s, in);
                }
                if (s.on >= 0 && s.on != from_box) break;
                a = s;
                /* On the last step before the edge the real ground may already be gone */
                float z;
                if (from->kind != PKG_WALL && s.grounded &&
                    !bot_top_at(&b->world.b[from_box], s.q.pos[0] + 1.5f * BOT_DT * s.q.vel[0], s.q.pos[1] + 1.5f * BOT_DT * s.q.vel[1], &z)) a.scraped = 1;
                BotInput in = bot_drive(&a, from, to, &plan, 0.0f);
                in.jump = 1;
                in.crouch = from->kind != PKG_WALL && bot_crouches(&plan, &a, j, j);
                bot_tick(&b->world, &b->prm, b->gp, &a, in);
                BotEnd end = bot_check(b, &a, from_box, to_box, to, 0);
                int air = 1;
                for (int d = 0; d < BOT_DOUBLES; ++d) {
                    /* column 0 = no double jump, else at d * BOT_DSTEP ticks */
                    if (d > 0 && (b->only_jump || pass == 0)) break;
                    plan.dbl = d * BOT_DSTEP;
                    BotBody f = a;
                    if (d == 0) {
                        if (any && rows % 2) continue;
                        const BotEnd one = end == BOT_FLYING ? bot_fly(b, &f, from_box, to_box, &plan, air, 200) : end;
                        ok[rows][0] = one == BOT_REACHED && bot_clean(b, &f, to);
                        continue;
                    }
                    if (end != BOT_FLYING) break;
                    BotPlan none = plan;
                    none.dbl = 0;
                    end = bot_fly(b, &a, from_box, to_box, &none, air, plan.dbl);
                    air = plan.dbl;
                    if (end != BOT_FLYING || a.q.wall_running) break;
                    if (any && (rows % 2 || d % 3)) continue;
                    f = a;
                    ok[rows][d] = bot_fly(b, &f, from_box, to_box, &plan, air, 220) == BOT_REACHED && bot_clean(b, &f, to);
                }
            }
            if (any) {
                for (int r = 0; r < rows; ++r)
                    for (int d = 0; d < BOT_DOUBLES; ++d)
                        if (ok[r][d]) return 1;
                continue;
            }
            for (int r = 0; r < rows; ++r) {
                for (int d = 0; d < BOT_DOUBLES; ++d) {
                    if (!ok[r][d]) continue;
                    ++total;
                    int up = 0, down = 0, left = 0, right = 0;
                    while (r + up + 1 < rows && ok[r + up + 1][d]) ++up;
                    while (r - down - 1 >= 0 && ok[r - down - 1][d]) ++down;
                    const int window = 2 * (up + down + 1);
                    float room = fminf((float)(up < down ? up : down), 11.0f);
                    if (d > 0) {
                        while (d + right + 1 < BOT_DOUBLES && ok[r][d + right + 1]) ++right;
                        while (d - left - 1 > 0 && ok[r][d - left - 1]) ++left;
                        room = fminf(room, 2.0f * (float)(left < right ? left : right));
                    }
                    const float score = 1.0f + room + 0.02f * (float)window - (d > 0 ? 0.3f : 0.0f) - 0.1f * (float)bi -
                                        0.01f * (float)(first + 2 * r);
                    int skipped = 0;
                    for (int k = 0; k < skips; ++k)
                        skipped |= skip[k].crouch == plan.crouch && skip[k].dbl == d * BOT_DSTEP && skip[k].bias == plan.bias &&
                                   abs(skip[k].jump - (first + 2 * r)) < 4;
                    if (!skipped && score > best_score) {
                        best_score = score;
                        *best = plan;
                        best->jump = first + 2 * r;
                        best->dbl = d * BOT_DSTEP;
                        best->window = window;
                    }
                }
            }
        }
    }
    if (total > 0) best->works = total;
    return best_score > -100.0f;
}

static int bot_search(BotRun* b, const BotBody* start, int from_box, int to_box, const BotPlan* skip, int skips, int any, BotPlan* best) {
    b->any_line = 0;
    if (bot_search_lines(b, start, from_box, to_box, skip, skips, any, best)) return 1;
    b->any_line = 1;
    if (bot_search_lines(b, start, from_box, to_box, skip, skips, any, best)) return 1;
    b->any_line = 2;
    return bot_search_lines(b, start, from_box, to_box, skip, skips, any, best);
}

static float bot_rand(BotRun* b) { /* -1 .. 1 */
    b->rng = b->rng * UINT64_C(6364136223846793005) + UINT64_C(1442695040888963407);
    return (float)((b->rng >> 40) & 0xFFFFFF) / 8388607.5f - 1.0f;
}

/* Plays one plan for real. Returns 1 when the target was reached, 2 when it came down where it took off, 3 on `landed`. */
static int bot_play(BotRun* b, BotBody* s, int from_box, int to_box, const BotPlan* plan, BotError err, int* ticks) {
    const PkgPiece *from = b->world.b[from_box].p, *to = b->world.b[to_box].p;
    float aim = 0.0f; /* wanders: a new error four times a second */
    int jump = plan->jump + (int)lroundf(err.timing_sec * bot_rand(b) / BOT_DT);
    int dbl = plan->dbl > 0 ? plan->dbl + (int)lroundf(err.timing_sec * bot_rand(b) / BOT_DT) : 0;
    if (jump < 1) jump = 1;
    if (plan->dbl > 0 && dbl < 2) dbl = 2;
    BotPlan swing = *plan;
    float off = 0.0f;
    if (to->move == PKG_MOVE_GRAPPLE) {
        dbl = 0;
        swing.hook += (int)lroundf(err.timing_sec * bot_rand(b) / BOT_DT);
        if (swing.hook < 1) swing.hook = 1;
        if (swing.hold > 0) swing.hold += (int)lroundf(err.timing_sec * bot_rand(b) / BOT_DT);
    }
    BotEnd end = BOT_FLYING;
    for (int t = 0; t < 420 && end == BOT_FLYING; ++t) {
        if (t % 15 == 0) aim = err.aim_rad * bot_rand(b);
        BotInput in = bot_drive(s, from, to, plan, aim);
        if (t % 12 == 0) off = 0.25f * err.aim_rad * bot_rand(b); /* a shot is aimed with more care than a run */
        if (to->move == PKG_MOVE_GRAPPLE && t >= jump) in = bot_swing(b, s, from, to, &swing, t - jump, 0.25f * aim, off);
        else in.jump = t == jump || (dbl > 0 && t == jump + dbl);
        in.crouch = t <= jump ? from->kind != PKG_WALL && bot_crouches(plan, s, t, jump) : to->kind == PKG_SLIDE_RAMP;
        bot_tick(&b->world, &b->prm, b->gp, s, in);
        ++*ticks;
        end = bot_check(b, s, from_box, to_box, to, t - jump);
    }
    if (end == BOT_LOST && s->grounded && s->on == from_box) return 2;
    /* Among many walls a mistake often ends on another piece of the route: carry on from there */
    b->landed = 0;
    if (end == BOT_LOST && s->on >= 0 && b->course->config.style != PKG_STYLE_MIXED && !b->world.b[s->on].p->optional &&
        b->world.b[s->on].p->kind != PKG_ANCHOR && (b->world.b[s->on].p->kind == PKG_WALL || s->grounded)) {
        b->landed = b->world.b[s->on].p->id;
        return 3;
    }
    return end == BOT_REACHED;
}

static void bot_start(BotRun* b, PkgCourse* course, const qm_params_t* prm, uint64_t seed) {
    memset(b, 0, sizeof(*b));
    b->course = course;
    b->prm = *prm;
    b->rng = seed * 2 + 1;
    qm_state_init(&b->body.q, prm);
    gr_params_defaults(GR_PRESET_TITANFALL2, &b->gr_prm);
    b->gr_prm.cooldown_scale = 0.5f; /* parkour's default */
    gr_state_init(&b->body.gr, &b->gr_prm);
    b->min_charges = 99;
    if (course->config.course_type == PKG_COURSE_GRAPPLE) b->gp = &b->gr_prm;
    pkg_spawn(course, b->body.q.pos, NULL);
    b->body.slope[2] = 1;
    b->body.grounded = 1;
    b->body.on = 0;
}

/* The most forgiving plan whose landing leads on: best to a clean line, else to any. after_box < 0: nothing comes after. */
static int bot_choose(BotRun* b, const BotBody* start, int from_box, int to_box, int after_box, BotPlan* plan) {
    const BotError none = { 0, 0 };
    BotPlan tried[6], then, rough;
    int have_rough = 0;
    for (int tries = 0; tries < 6; ++tries) {
        if (!bot_search(b, start, from_box, to_box, tried, tries, 0, &tried[tries])) {
            if (tries == 0) return 0;
            break;
        }
        *plan = tried[tries];
        if (after_box < 0) return 1;
        BotBody ghost = *start;
        int t = 0;
        if (bot_play(b, &ghost, from_box, to_box, plan, none, &t) != 1) continue;
        b->any_line = 0;
        if (bot_search_lines(b, &ghost, to_box, after_box, NULL, 0, 1, &then)) return 1;
        b->any_line = 2;
        if (!have_rough && bot_search_lines(b, &ghost, to_box, after_box, NULL, 0, 1, &then)) {
            rough = *plan;
            have_rough = 1;
        }
    }
    *plan = have_rough ? rough : tried[0];
    return 1;
}

typedef void (*BotStat)(void* ctx, const PkgPiece* from, const PkgPiece* to, const BotPlan* plan, const BotBody* before);

/* Plays until `goal` metres, the finish (goal reached early) or a fall. Returns 1 on success. */
static int bot_run(BotRun* b, float goal, BotError err, BotStat stat, void* ctx) {
    uint32_t here = 0;
    int again = 0;
    for (;;) {
        pkg_advance(b->course, b->distance);
        if (b->rebase_at > 0.0f && hypotf(b->body.q.pos[0], b->body.q.pos[1]) > b->rebase_at) {
            float shift[3];
            pkg_rebase(b->course, b->body.q.pos, shift);
            for (int k = 0; k < 3; ++k) b->body.q.pos[k] -= shift[k];
            b->body.q.last_wall_z -= shift[2];
            b->body.gr.phase = GR_IDLE;
            ++b->rebases;
        }
        const PkgPiece* from = bot_by_id(b->course, here);
        if (b->distance >= goal || from->kind == PKG_FINISH) return 1;
        const uint32_t next = bot_next_route(b->course, here), after = bot_next_route(b->course, next);
        bot_load_world(b, next);
        const int from_box = bot_box_of(&b->world, here), to_box = bot_box_of(&b->world, next);
        const int after_box = after ? bot_box_of(&b->world, after) : -1;
        BotPlan plan;
        const int found = bot_choose(b, &b->body, from_box, to_box, after_box, &plan);
        b->from = *from;
        b->to = *b->world.b[to_box].p;
        if (!found) {
            b->no_plan = 1;
            return 0;
        }
        if (b->to.move == PKG_MOVE_GRAPPLE && again == 0) {
            const int have = gr_charges(b->gp, &b->body.gr);
            ++b->grapples;
            if (have < b->min_charges) b->min_charges = have;
            b->dry += have < 1;
        }
        if (stat) stat(ctx, &b->from, &b->to, &plan, &b->body);
        const int result = bot_play(b, &b->body, from_box, to_box, &plan, err, &b->ticks);
        if (result == 2 && ++again < 4) continue; /* still standing: have another go */
        if (result == 3 && ++again < 6) {
            here = b->landed;
            ++b->recovered;
            const float at = bot_by_id(b->course, here)->distance;
            if (at > b->distance) b->distance = at;
            continue;
        }
        if (result != 1) return 0;
        again = 0;
        ++b->pieces;
        b->air_streak = b->to.kind == PKG_WALL ? b->air_streak + 1 : 0;
        if (b->air_streak > b->max_air_streak) b->max_air_streak = b->air_streak;
        here = next;
        b->distance = b->to.distance;
    }
}

#endif /* PARKOUR_BOT_H */
