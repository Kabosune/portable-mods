/*
 * parkour_gen.c - see parkour_gen.h.
 *
 * The route is planned as one point moving through the course: position, heading and speed after each move. Every
 * piece is placed where that point will be, so a move's exit is always the next move's entry. A phrase is drafted
 * first, checked against the recent course (overlap, clear flight, clear sight) and only then committed.
 *
 * Identical courses on every platform: only + - * / sqrt and floor on doubles, own sine, no contraction into
 * fused multiply-adds, and the route is rounded to 1/1024 m after every move so nothing accumulates.
 */
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#elif defined(__GNUC__)
#pragma GCC optimize("fp-contract=off")
#elif defined(_MSC_VER)
#pragma fp_contract(off)
#endif

#include "parkour_gen.h"

#include <math.h>
#include <string.h>

#define PKG_PI          3.14159265358979323846
#define PKG_DEG         (PKG_PI / 180.0)
#define DRAFT_MAX       20
#define PATH_MAX_POINTS 640
#define HISTORY         28    /* earlier pieces a new phrase is checked against */
#define TRIES           24
#define MAX_HEADING     (58.0 * PKG_DEG) /* off +Y: the course always gains ground, so it cannot meet itself */
#define EDGE_INSET      0.30  /* planned take-off, this far before the edge */
#define WALL_THICK      0.30  /* half extent */
#define VOID_DROP       9.0
#define CLIMB_DROP      6.0   /* PKG_STYLE_CLIMB: one piece down can be saved, more is a loss */
#define CLIMB_HISTORY   72    /* two turns of the tower */
#define CLIMB_RADIUS    24.0
#define CLIMB_HEADROOM  7.0   /* clear height over every piece the tower passes above */
#define RECHARGE_SEC    (25.0f / 3.0f) /* default refill of one grapple use */
#define FAST_PLAYER     0.80  /* charges are counted for someone this much quicker than planned; slower players have more */

typedef PkgVec3d V3;

/* ---- deterministic maths ---------------------------------------------------------------------------------- */

static double dmin(double a, double b) { return a < b ? a : b; }
static double dmax(double a, double b) { return a > b ? a : b; }
static double dclamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static double mix(double a, double b, double t) { return a + (b - a) * t; }
static double quant(double v) { return floor(v * 1024.0 + 0.5) / 1024.0; }
static double quant_angle(double v) { return floor(v * 8192.0 + 0.5) / 8192.0; }

static double sin_det(double x) { /* |x| stays below a few turns */
    x -= floor(x / (2.0 * PKG_PI) + 0.5) * (2.0 * PKG_PI);
    if (x > 0.5 * PKG_PI) x = PKG_PI - x;
    if (x < -0.5 * PKG_PI) x = -PKG_PI - x;
    const double q = x * x;
    return x * (1.0 - q / 6.0 * (1.0 - q / 20.0 * (1.0 - q / 42.0 * (1.0 - q / 72.0 * (1.0 - q / 110.0 *
           (1.0 - q / 156.0 * (1.0 - q / 210.0)))))));
}
static double cos_det(double x) { return sin_det(x + 0.5 * PKG_PI); }
static double atan_det(double t) { /* t >= 0; Newton on sin/cos */
    double a = t / (1.0 + t);
    for (int i = 0; i < 8; ++i) {
        const double s = sin_det(a), c = cos_det(a);
        a -= (s - t * c) * c;
    }
    return a;
}

static V3 v3(double x, double y, double z) { V3 v = { x, y, z }; return v; }
static V3 add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static V3 sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static V3 scale(V3 a, double s) { return v3(a.x * s, a.y * s, a.z * s); }
static double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static double flat_len(V3 a) { return sqrt(a.x * a.x + a.y * a.y); }
static V3 fwd_of(double yaw) { return v3(-sin_det(yaw), cos_det(yaw), 0); }
static V3 right_of(double yaw) { return v3(cos_det(yaw), sin_det(yaw), 0); }

/* splitmix64, restarted for every phrase so one phrase never shifts the numbers of the next */
typedef struct Rng { uint64_t s; } Rng;
static uint64_t rng_next(Rng* r) {
    uint64_t z = (r->s += UINT64_C(0x9E3779B97F4A7C15));
    z = (z ^ (z >> 30)) * UINT64_C(0xBF58476D1CE4E5B9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94D049BB133111EB);
    return z ^ (z >> 31);
}
static uint64_t rng_mix(uint64_t v) { Rng r = { v }; return rng_next(&r); }
static double rng01(Rng* r) { return (double)(rng_next(r) >> 11) * (1.0 / 9007199254740992.0); }
static double rrange(Rng* r, double lo, double hi) { const double u = rng01(r); return lo + (hi - lo) * u; }
static int rint_in(Rng* r, int lo, int hi) { return lo + (int)(rng01(r) * (double)(hi - lo + 1)); }

/* ---- difficulty -------------------------------------------------------------------------------------------- */

typedef struct Tune {
    double jump, dbl, slide; /* gap as a share of the longest possible one, per kind of jump */
    double width, len;       /* landing platforms */
    double rest_len, rest_width;
    double wall_slack;       /* spare wall past the planned take-off */
    double wall_drop;        /* spare wall below the planned run */
    double turn;             /* largest turn per platform, radians */
    double kick_gap;         /* between facing walls */
} Tune;

/* At the start of a tier and at its cap. A gap share of 0.80 leaves 20 % of the longest jump as margin. */
static const Tune k_tune[PKG_DIFFICULTY_COUNT][2] = {
    { { 0.36, 0.30, 0.34, 7.0, 8.5, 10.0, 8.0, 5.0, 3.0, 0.20, 4.0 },
      { 0.52, 0.42, 0.46, 5.6, 7.0,  9.0, 7.0, 4.5, 3.0, 0.26, 4.0 } },
    { { 0.50, 0.46, 0.46, 5.0, 7.0,  8.5, 6.0, 3.6, 2.8, 0.26, 4.0 },
      { 0.64, 0.57, 0.57, 4.0, 6.0,  7.5, 5.0, 3.0, 2.6, 0.32, 4.2 } },
    { { 0.82, 0.84, 0.87, 1.5, 2.3,  4.0, 1.8, 0.9, 1.7, 0.38, 5.6 },
      { 0.87, 0.88, 0.91, 1.25, 2.0, 3.6, 1.5, 0.7, 1.5, 0.42, 6.3 } },
    { { 0.90, 0.92, 0.94, 0.92, 1.5, 3.0, 1.0, 0.3, 1.2, 0.42, 6.6 },
      { 0.94, 0.95, 0.95, 0.8, 1.3,  2.8, 0.9, 0.25, 1.1, 0.46, 7.4 } },
};

static double level_at(double distance) { /* 0 at the end of the opening, towards 1 over a few kilometres */
    const double d = dmax(0.0, distance - 60.0);
    return d / (d + 900.0);
}

static Tune tune_at(PkgDifficulty diff, double distance) {
    const double t = level_at(distance);
    const double* a = (const double*)&k_tune[diff][0];
    const double* b = (const double*)&k_tune[diff][1];
    Tune out;
    double* o = (double*)&out;
    for (size_t i = 0; i < sizeof(Tune) / sizeof(double); ++i) o[i] = mix(a[i], b[i], t);
    /* The first seconds: the same moves with shorter gaps and wider landings */
    const double ease = dclamp((60.0 - distance) / 60.0, 0.0, 1.0);
    out.jump *= 1.0 - 0.30 * ease;
    out.dbl *= 1.0 - 0.30 * ease;
    out.slide *= 1.0 - 0.30 * ease;
    out.width *= 1.0 + 0.8 * ease;
    out.len *= 1.0 + 0.4 * ease;
    return out;
}

/* ---- drafting ---------------------------------------------------------------------------------------------- */

typedef struct Box { V3 c, r, f, u; double h[3]; } Box;

typedef struct Draft {
    PkgPieceKind kind;
    V3 c, in, out;
    double h[3], yaw, pitch, dist, speed;
    PkgMove move;
    int double_jump, optional;
    int strip;               /* 1 = panel of a corridor: the next one on this side follows without a gap */
    int anchor;              /* draft index of the grapple target, -1 = none */
    Box box;
} Draft;

typedef struct Phrase {
    const PkgMoveLimits* m;
    Tune t;
    Rng rng;
    Draft d[DRAFT_MAX];
    int n;
    int ok;
    int hard;                /* tier is medium or above */

    V3 pos;                  /* planned feet at the coming take-off */
    double heading, speed, distance, slide_clock;
    const PkgGrappleLimits* g;
    PkgDifficulty diff;
    int free;                /* grapple-free course */
    double recharge, need, charge, refill_wait, since_grapple;
    double run;              /* metres of ground before that take-off */
    int slid;                /* leaves the ground out of a slide */
    double spin;             /* PKG_STYLE_CLIMB only, else 0 */
    double carry;            /* the most speed a player could still have from the pieces before */

    /* Flight between the last route piece and the next one, for the clearance check */
    V3 path[PATH_MAX_POINTS];
    signed char path_to[PATH_MAX_POINTS]; /* draft index this point flies to */
    int np;
} Phrase;

static void make_box(Box* b, V3 c, const double h[3], double yaw, double pitch) {
    const V3 f = fwd_of(yaw);
    const double sp = sin_det(pitch), cp = cos_det(pitch);
    b->c = c;
    b->r = right_of(yaw);
    b->f = v3(f.x * cp, f.y * cp, sp);
    b->u = v3(-f.x * sp, -f.y * sp, cp);
    for (int i = 0; i < 3; ++i) b->h[i] = h[i];
}

static int boxes_touch(const Box* a, const Box* b, double gap) { /* separating axes; 1 = closer than gap */
    const V3 d = sub(b->c, a->c);
    const V3 ax[6] = { a->r, a->f, a->u, b->r, b->f, b->u };
    for (int i = 0; i < 15; ++i) {
        V3 n;
        if (i < 6) {
            n = ax[i];
        } else {
            n = cross(ax[(i - 6) / 3], ax[3 + (i - 6) % 3]);
            const double len = sqrt(dot(n, n));
            if (len < 1e-6) continue;
            n = scale(n, 1.0 / len);
        }
        double reach = gap;
        for (int k = 0; k < 3; ++k) reach += a->h[k] * fabs(dot(ax[k], n)) + b->h[k] * fabs(dot(ax[3 + k], n));
        if (fabs(dot(d, n)) >= reach) return 0;
    }
    return 1;
}

static int segment_hits(const Box* b, V3 from, V3 to) {
    const V3 o = sub(from, b->c), d = sub(to, from);
    const V3 ax[3] = { b->r, b->f, b->u };
    double lo = 0.0, hi = 1.0;
    for (int i = 0; i < 3; ++i) {
        const double p = dot(o, ax[i]), v = dot(d, ax[i]);
        if (fabs(v) < 1e-9) {
            if (fabs(p) > b->h[i]) return 0;
            continue;
        }
        const double t1 = (-b->h[i] - p) / v, t2 = (b->h[i] - p) / v;
        lo = dmax(lo, dmin(t1, t2));
        hi = dmin(hi, dmax(t1, t2));
        if (lo > hi) return 0;
    }
    return 1;
}

static Draft* push(Phrase* p, PkgPieceKind kind, V3 c, double hx, double hy, double hz, double yaw, double pitch) {
    if (p->n >= DRAFT_MAX) {
        p->ok = 0;
        return &p->d[DRAFT_MAX - 1];
    }
    Draft* d = &p->d[p->n++];
    memset(d, 0, sizeof(*d));
    d->kind = kind;
    d->c = v3(quant(c.x), quant(c.y), quant(c.z));
    d->h[0] = quant(hx);
    d->h[1] = quant(hy);
    d->h[2] = quant(hz);
    d->yaw = quant_angle(yaw);
    d->pitch = quant_angle(pitch);
    d->speed = p->speed;
    d->anchor = -1;
    make_box(&d->box, d->c, d->h, d->yaw, d->pitch);
    return d;
}

static void path_add(Phrase* p, V3 feet) {
    if (p->np < PATH_MAX_POINTS) {
        p->path_to[p->np] = (signed char)p->n;
        p->path[p->np++] = feet;
    }
}

/* Route bookkeeping when the planned point reaches a piece and later leaves it */
/* Sliding on keeps most of the speed; after a hook let go early it can be anything up to the pull */
static double carry_on(double carry, PkgMove move, double speed, int hard) {
    /* The hard tiers leave no ground to lose speed on after a wall or a slide */
    const int kept = hard && (move == PKG_MOVE_SLIDE_JUMP || move == PKG_MOVE_WALL_RUN || move == PKG_MOVE_WALL_KICK);
    return dmax((kept ? 0.96 : 0.7) * carry, move == PKG_MOVE_GRAPPLE ? 16.0 : speed + 1.5);
}

static void arrive(Phrase* p, Draft* d, V3 in, V3 out) {
    p->carry = carry_on(p->carry, d->move, d->speed, p->hard);
    d->in = v3(quant(in.x), quant(in.y), quant(in.z));
    d->out = v3(quant(out.x), quant(out.y), quant(out.z));
    p->distance += flat_len(sub(d->in, p->pos));
    d->dist = p->distance;
    p->run = flat_len(sub(d->out, d->in));
    p->distance += p->run;
    p->pos = d->out;
}

/* Planned time goes by: slide boost and grapple recover */
static void pass(Phrase* p, double sec) {
    p->slide_clock += sec;
    p->since_grapple += sec;
    sec *= FAST_PLAYER;
    const double waited = dmin(sec, p->refill_wait);
    p->refill_wait -= waited;
    if (p->recharge > 0.0) p->charge = dmin((double)p->g->uses, p->charge + (sec - waited) / p->recharge);
}

static void set_heading(Phrase* p, double h) {
    if (p->spin == 0.0 && (h > MAX_HEADING || h < -MAX_HEADING)) p->ok = 0;
    p->heading = quant_angle(h);
}

/* ---- ballistics -------------------------------------------------------------------------------------------- */

static double fall_time(double g, double vz, double dz) { /* time until dz above the start, on the way down */
    const double q = vz * vz - 2.0 * g * dz;
    return q <= 0.0 ? -1.0 : (vz + sqrt(q)) / g;
}
static double height_at(double g, double vz, double t) { return vz * t - 0.5 * g * t * t; }
static double dbl_time(const PkgMoveLimits* m, double vz, double at, double dz) { /* double jump at time `at` */
    const double t2 = fall_time(m->gravity, m->air_jump_speed, dz - height_at(m->gravity, vz, at));
    return t2 < 0.0 ? -1.0 : at + t2;
}
static double longest(const PkgMoveLimits* m, double vz, double dz, int dbl, double* out_at) {
    if (!dbl) return fall_time(m->gravity, vz, dz);
    double best = -1.0;
    for (int i = 4; i <= 32; ++i) {
        const double at = i * 0.05, t = dbl_time(m, vz, at, dz);
        if (t > best) {
            best = t;
            if (out_at) *out_at = at;
        }
    }
    return best;
}
static double launch_of(const Phrase* p) { return p->slid ? p->m->slide_jump_speed : p->m->jump_speed; }

/* Samples a flight of `time` seconds; with a double jump its moment is picked so that the flight fits. */
static void fly(Phrase* p, V3 from, V3 vel, double vz, double time, double dz, int dbl) {
    double at = 1e9;
    if (dbl) {
        double lo = 0.2, hi = 0.2;
        longest(p->m, vz, dz, 1, &hi);
        for (int i = 0; i < 24; ++i) {
            const double mid = 0.5 * (lo + hi), t = dbl_time(p->m, vz, mid, dz);
            if (t < time) lo = mid; else hi = mid;
        }
        at = lo;
    }
    for (double t = 0.0; t < time; t += 0.08) {
        double z = t < at ? height_at(p->m->gravity, vz, t)
                          : height_at(p->m->gravity, vz, at) + height_at(p->m->gravity, p->m->air_jump_speed, t - at);
        path_add(p, v3(from.x + vel.x * t, from.y + vel.y * t, from.z + z));
    }
}

/* Feet height gained by running along a wall for `time` more seconds: rising at `v` and `since` seconds after contact now */
static double wall_height(const PkgMoveLimits* m, double v, double since, double time, double* out_v) {
    const double dt = 1.0 / 120.0;
    double z = 0.0;
    for (double t = 0.0; t < time; t += dt) {
        const double grip = m->wall_gravity_ramp > 0.0f ? dmin(1.0, (since + t) / m->wall_gravity_ramp) : 1.0;
        const double lift = v < 0.65 * 5.715 ? m->wall_climb_accel : 0.0;
        v = (v + (lift - m->gravity * grip) * dt) / (1.0 + m->wall_friction * dt);
        z += v * dt;
    }
    if (out_v) *out_v = v;
    return z;
}

/* ---- moves ------------------------------------------------------------------------------------------------- */

/* Speed left after sliding `run` metres, and the raise a slide jump gives. */
static double slide_exit(Phrase* p, double run) {
    double v = p->speed;
    if (p->slide_clock > 2.2) {
        v = dmax(v, 1.14 * p->m->slide_speed);
        p->slide_clock = 0.0;
        run = dmax(run, 0.4 * v); /* leaving sooner gives the boost back */
    }
    for (double s = 0.0; s < run && v > 1.0; s += 0.1) v -= (1.27 + 0.357 * v) * 0.1 / v;
    if (v > 0.87 * p->m->slide_speed) v = dmax(v, p->m->slide_speed);
    return v;
}

/* How the ground just reached is left: running, or in a slide that keeps the speed */
static void ground(Phrase* p, int slide) {
    p->slid = 0;
    if (slide) {
        const double v = slide_exit(p, p->run);
        if (v > p->m->run_speed + 0.6) {
            p->speed = v;
            p->slid = 1;
        }
    }
    if (!p->slid) p->speed = p->m->run_speed;
    pass(p, p->run / p->speed);
}

static double pick_turn(Phrase* p, double amount) { /* readable: gentle, and back towards +Y the further it is off */
    const double bias = 0.5 + 0.5 * p->heading / MAX_HEADING;
    return rng01(&p->rng) < bias ? -amount : amount;
}
static double pick_step(Phrase* p, double down, double up) { /* height change, drawn back to z = 0 over time */
    const double pull = dclamp(p->pos.z / 30.0, -1.0, 1.0);
    const double u = dclamp(rng01(&p->rng) - 0.35 * pull, 0.0, 1.0);
    return mix(-down, up, u);
}

/* Jump, slide jump or double jump to a platform. share = gap as a part of the longest possible flight. */
static void hop(Phrase* p, PkgPieceKind kind, double share, double dz, int dbl, double turn, double len, double width) {
    const double vz = launch_of(p), v = p->speed;
    const double most = longest(p->m, vz, dz, dbl, NULL);
    if (most < 0.0) {
        p->ok = 0;
        return;
    }
    const double reach = v * most;
    const double gap = share * reach + EDGE_INSET;
    /* A single jump always flies its whole arc; a double jump is timed to land on the front part. */
    double land = dbl ? dmin(gap + dmin(0.35 * len, 1.8), 0.97 * reach) : reach;
    if (!dbl) len = dmax(len, land - gap + (p->hard ? 1.3 : 2.5));
    /* Whoever comes in with all the speed, and jumps as soon as there is ground, must not fly over the landing */
    if (!dbl && p->hard) len = dmax(len, p->carry * most - gap - p->run + 0.5);
    const V3 f = fwd_of(p->heading);
    fly(p, p->pos, scale(f, v), vz, land / v, dz, dbl);
    pass(p, land / v);

    const double yaw = p->heading + turn;
    const V3 nf = fwd_of(yaw);
    V3 edge = add(p->pos, scale(f, gap));
    edge.z += dz;
    V3 c = add(edge, scale(nf, 0.5 * len));
    const double hz = kind == PKG_FINISH ? 0.6 : 0.5;
    c.z -= hz;
    Draft* d = push(p, kind, c, 0.5 * width, 0.5 * len, hz, yaw, 0.0);
    d->move = dbl && !p->slid ? PKG_MOVE_DOUBLE_JUMP : p->slid ? PKG_MOVE_SLIDE_JUMP : PKG_MOVE_JUMP;
    d->double_jump = dbl;
    const V3 in = add(edge, scale(nf, land - gap));
    const V3 out = add(edge, scale(nf, dmax(len - EDGE_INSET, land - gap)));
    set_heading(p, yaw);
    arrive(p, d, in, out);
}

/* Jump onto a downhill ramp, landing in a slide */
static void ramp(Phrase* p, double share, double len, double width, double angle) {
    const double vz = launch_of(p), v = p->speed, dz = -0.6;
    const double reach = v * longest(p->m, vz, dz, 0, NULL);
    const double gap = share * reach + EDGE_INSET;
    const V3 f = fwd_of(p->heading);
    const double sa = sin_det(angle), ca = cos_det(angle), slope = sa / ca;
    /* As in hop: whoever comes in with all the speed still lands on it, with some ramp left to slide */
    if (p->hard) len = dmax(len, (1.25 * p->carry * longest(p->m, vz, dz, 0, NULL) - gap - p->run + 3.0) / ca);
    double t = 0.3;
    while (t < 3.0 && height_at(p->m->gravity, vz, t) > dz - dmax(0.0, v * t - gap) * slope) t += 0.02;
    const double land = v * t, along = land - gap;
    if (along < 0.0 || along > 0.6 * len * ca) {
        p->ok = 0;
        return;
    }
    fly(p, p->pos, scale(f, v), vz, t, dz - along * slope, 0);
    V3 edge = add(p->pos, scale(f, gap));
    edge.z += dz;
    /* centre = top edge + half the length down the slope - half the thickness along the normal */
    const double hz = 0.4;
    V3 c = add(edge, v3(f.x * (0.5 * len * ca - hz * sa), f.y * (0.5 * len * ca - hz * sa), -0.5 * len * sa - hz * ca));
    Draft* d = push(p, PKG_SLIDE_RAMP, c, 0.5 * width, 0.5 * len, hz, p->heading, -angle);
    d->move = p->slid ? PKG_MOVE_SLIDE_JUMP : PKG_MOVE_JUMP;
    const double end = len * ca - EDGE_INSET;
    V3 in = add(edge, scale(f, along)), out = add(edge, scale(f, end));
    in.z -= along * slope;
    out.z -= end * slope;
    pass(p, t);
    arrive(p, d, in, out);
    p->speed = dmax(p->speed, 1.08 * p->m->slide_speed);
    p->slid = 1;
    p->slide_clock = 0.0;
    pass(p, p->run / p->speed);
}

typedef struct WallRun { double yaw; int side; V3 leave; double speed, rise, sec; int piece; } WallRun; /* side +1 = wall on the right */

/* Places the wall for a run that touches it at `touch` with this speed along it, and moves the route to its end. */
static WallRun wall_from(Phrase* p, V3 touch, double yaw, int side, double speed, double rise, double since, double time,
                         double back, double slack, PkgMove move) {
    const PkgMoveLimits* m = p->m;
    WallRun w;
    const V3 f = fwd_of(yaw), r = right_of(yaw);
    double v = speed, s = 0.0;
    double lo = touch.z, hi = touch.z;
    for (double t = 0.0; t < time; t += 0.02) {
        v = m->wall_run_speed + (v - m->wall_run_speed) * (1.0 - 0.02 * m->wall_friction);
        s += v * 0.02;
        const double z = touch.z + wall_height(m, rise, since, t, NULL);
        lo = dmin(lo, z);
        hi = dmax(hi, z);
        if ((int)(t / 0.02 + 0.5) % 4 == 0) path_add(p, v3(touch.x + f.x * s, touch.y + f.y * s, z));
    }
    const V3 leave = v3(touch.x + f.x * s, touch.y + f.y * s, touch.z + wall_height(m, rise, since, time, &w.rise));
    const double front = s + slack;
    const double off = m->hull_radius + 0.5 * m->wall_reach + WALL_THICK;
    const double bottom = lo - p->t.wall_drop, top = hi + m->hull_height + 1.4;
    V3 c = add(touch, add(scale(f, 0.5 * (front - back)), scale(r, side * off)));
    c.z = 0.5 * (bottom + top);
    Draft* d = push(p, PKG_WALL, c, WALL_THICK, 0.5 * (front + back), 0.5 * (top - bottom), yaw, 0.0);
    d->move = move;
    d->speed = speed;
    set_heading(p, yaw);
    arrive(p, d, touch, leave);
    w.yaw = yaw;
    w.side = side;
    w.leave = d->out;
    w.speed = v;
    w.sec = since + time;
    w.piece = (int)(d - p->d);
    p->speed = v;
    p->slid = 0;
    pass(p, time);
    return w;
}
static WallRun wall(Phrase* p, V3 touch, double yaw, int side, double speed, double time, double back, PkgMove move) {
    return wall_from(p, touch, yaw, side, speed, p->m->wall_lift, 0.0, time, back, p->t.wall_slack, move);
}

/* From the ground onto a wall that takes the straight line and bends it by `angle` */
static WallRun wall_entry(Phrase* p, int side, double angle, double time) {
    const double v = p->speed, vz = launch_of(p);
    const double t = p->hard ? rrange(&p->rng, 0.50, 0.68) : rrange(&p->rng, 0.42, 0.52);
    const V3 f = fwd_of(p->heading);
    const double yaw = p->heading + side * angle;
    V3 touch = add(p->pos, scale(f, v * t));
    touch.z += height_at(p->m->gravity, vz, t);
    fly(p, p->pos, scale(f, v), vz, t, 0.0, 0);
    pass(p, t);
    const double back = dclamp(v * t - 1.3, 0.8, 2.6);
    return wall(p, touch, yaw, side, v * cos_det(angle), time, back, PKG_MOVE_WALL_RUN);
}

/* From one wall to the facing one */
static WallRun wall_kick(Phrase* p, WallRun from, double gap, double time) {
    const PkgMoveLimits* m = p->m;
    const double cross_m = gap - 2.0 * (m->hull_radius + 0.5 * m->wall_reach);
    const double t = cross_m / m->wall_jump_out, v = from.speed + m->wall_jump_forward;
    const V3 vel = add(scale(fwd_of(from.yaw), v), scale(right_of(from.yaw), -from.side * m->wall_jump_out));
    V3 touch = add(from.leave, scale(vel, t));
    touch.z += height_at(m->gravity, m->wall_jump_up, t);
    fly(p, from.leave, vel, m->wall_jump_up, t, 0.0, 0);
    pass(p, t);
    return wall(p, touch, from.yaw, -from.side, v, time, p->hard ? 1.8 : 2.6, PKG_MOVE_WALL_KICK);
}

/* Off a wall to the ground, on the line the kick gives */
static void kick_off(Phrase* p, WallRun from, double dz, int dbl, double len, double width) {
    const PkgMoveLimits* m = p->m;
    const double v = from.speed + m->wall_jump_forward;
    const V3 vel = add(scale(fwd_of(from.yaw), v), scale(right_of(from.yaw), -from.side * m->wall_jump_out));
    const double bend = atan_det(m->wall_jump_out / v), yaw = from.yaw + from.side * bend;
    const double most = longest(m, m->wall_jump_up, dz, dbl, NULL);
    if (most < 0.0) {
        p->ok = 0;
        return;
    }
    const double speed = flat_len(vel);
    const double t = dbl ? most * dmin(0.95, p->t.dbl + 0.08) : most;
    fly(p, from.leave, vel, m->wall_jump_up, t, dz, dbl);
    pass(p, t);
    const V3 f = fwd_of(yaw);
    V3 in = add(from.leave, scale(vel, t));
    in.z = from.leave.z + dz;
    const double before = dmin(0.42 * len, 2.6);
    V3 c = add(in, scale(f, 0.5 * len - before));
    c.z -= 0.5;
    p->speed = speed;
    Draft* d = push(p, PKG_PLATFORM, c, 0.5 * width, 0.5 * len, 0.5, yaw, 0.0);
    d->move = PKG_MOVE_WALL_KICK;
    d->double_jump = dbl;
    set_heading(p, yaw);
    arrive(p, d, in, add(in, scale(f, len - before - EDGE_INSET)));
}

/* ---- longer wall lines: not in PKG_STYLE_MIXED, whose courses are pinned ---- */

/* Wall before the planned touch: less of it catches fewer early kicks. And the share of the usual wall past the kick. */
static const double k_wall_back[PKG_DIFFICULTY_COUNT] = { 2.6, 2.6, 1.0, 0.8 };
static const double k_wall_slack[PKG_DIFFICULTY_COUNT] = { 1.0, 1.0, 0.15, 0.0 };

static double wall_reach_m(const Phrase* p) { return p->m->hull_radius + 0.5 * p->m->wall_reach; } /* route to wall face */

/* Moves the ends of a drafted wall: metres along it from its middle, and heights */
static void reshape(Draft* d, double back, double front, double bottom, double top) {
    const V3 f = fwd_of(d->yaw);
    V3 c = add(d->c, scale(f, 0.5 * (back + front)));
    c.z = 0.5 * (bottom + top);
    d->c = v3(quant(c.x), quant(c.y), quant(c.z));
    d->h[1] = quant(0.5 * (front - back));
    d->h[2] = quant(0.5 * (top - bottom));
    make_box(&d->box, d->c, d->h, d->yaw, d->pitch);
}
static void end_wall_at(Phrase* p, const WallRun* w, double past) { /* this far beyond the end of the planned run */
    Draft* d = &p->d[w->piece];
    reshape(d, -d->h[1], dot(sub(w->leave, d->c), fwd_of(d->yaw)) + past, d->c.z - d->h[2], d->c.z + d->h[2]);
}

/* Walls reached high up, or run for long, are where a slightly low arrival adds up */
static void lower_wall(Phrase* p, const WallRun* w) {
    Draft* d = &p->d[w->piece];
    /* A climb's second high wall in a row, or one after a bend, reaches further down. The first does not: caught that low,
       nobody gets up the second. */
    const int again = w->piece > 0 && (p->d[w->piece - 1].double_jump || p->d[w->piece - 1].move == PKG_MOVE_WALL_ON);
    const double more = p->spin != 0.0 ? (again ? 1.4 : 0.6) : p->diff == PKG_HARD ? 0.8 : 0.0;
    if (more > 0.0) reshape(d, -d->h[1], d->h[1], d->c.z - d->h[2] - more, d->c.z + d->h[2]);
}

/* The wall goes on in `segs` more pieces, each turned by `angle` against the one before; one run all the way */
static WallRun wall_curve(Phrase* p, WallRun w, int segs, double angle, double time) {
    const int first = w.piece;
    const double off = wall_reach_m(p);
    for (int i = 0; i < segs; ++i) {
        /* Both faces end where they meet, on the line halving the bend */
        const double yaw = quant_angle(w.yaw + angle), edge = w.side * off / (1.0 + cos_det(angle));
        const V3 corner = scale(add(right_of(w.yaw), right_of(yaw)), edge);
        /* The next piece's edge is buried in this one: level with the surface it would trip the player. Bending away, this
           one reaches over it; bending around the player, the next one starts further back. */
        const double over = w.side * angle < 0.0 ? 0.4 : 0.0, under = 0.4 - 2.0 * over;
        end_wall_at(p, &w, dot(corner, fwd_of(w.yaw)) + over);
        w = wall_from(p, w.leave, yaw, w.side, w.speed, w.rise, w.sec, time, -dot(corner, fwd_of(yaw)) + under, p->t.wall_slack, PKG_MOVE_WALL_ON);
    }
    lower_wall(p, &w);
    double lo = 1e9, hi = -1e9;
    for (int i = first; i <= w.piece; ++i) {
        lo = dmin(lo, p->d[i].c.z - p->d[i].h[2]);
        hi = dmax(hi, p->d[i].c.z + p->d[i].h[2]);
    }
    for (int i = first; i <= w.piece; ++i) reshape(&p->d[i], -p->d[i].h[1], p->d[i].h[1], lo, hi);
    return w;
}

/* The wall ends; the next one on the same side stands across the way. Facing alike, it only takes the player from lower
   down than the first let go, so the plan falls for `fall` seconds in between. */
static WallRun wall_step(Phrase* p, WallRun w, double fall, double angle, double time) {
    const double g = p->m->gravity;
    end_wall_at(p, &w, 0.1);
    const V3 vel = scale(fwd_of(w.yaw), w.speed);
    V3 touch = add(w.leave, scale(vel, fall));
    const double drop = height_at(g, w.rise, fall);
    if (drop > -0.6) p->ok = 0;
    touch.z += drop;
    fly(p, w.leave, vel, w.rise, fall, 0.0, 0);
    pass(p, fall);
    return wall_from(p, touch, w.yaw + w.side * angle, w.side, w.speed * cos_det(angle), p->m->wall_lift + dmin(0.0, w.rise - g * fall),
                     0.0, time, 1.3, p->t.wall_slack, PKG_MOVE_WALL_ON);
}

/* Off one wall to the facing one, which may be turned by `turn` and, with a double jump, stand higher and further off */
static WallRun wall_over(Phrase* p, WallRun w, double gap, int dbl, double turn, double time) {
    const PkgMoveLimits* m = p->m;
    const double g = m->gravity, t = (gap - 2.0 * wall_reach_m(p)) / m->wall_jump_out;
    const V3 vel = add(scale(fwd_of(w.yaw), w.speed + m->wall_jump_forward), scale(right_of(w.yaw), -w.side * m->wall_jump_out));
    const double yaw = w.yaw + turn, at = dclamp(0.55 * t, 0.2, 0.42);
    double z = height_at(g, m->wall_jump_up, t), rise = m->wall_jump_up - g * t;
    if (dbl) {
        z = height_at(g, m->wall_jump_up, at) + height_at(g, m->air_jump_speed, t - at);
        rise = m->air_jump_speed - g * (t - at);
    }
    V3 touch = add(w.leave, scale(vel, t));
    if (dot(vel, right_of(yaw)) * -w.side < 1.2) p->ok = 0; /* must still come at it */
    for (double s = 0.0; s < t; s += 0.08) {
        V3 q = add(w.leave, scale(vel, s));
        q.z += dbl && s > at ? height_at(g, m->wall_jump_up, at) + height_at(g, m->air_jump_speed, s - at) : height_at(g, m->wall_jump_up, s);
        path_add(p, q);
    }
    touch.z += z;
    pass(p, t);
    const WallRun next = wall_from(p, touch, yaw, -w.side, dot(vel, fwd_of(yaw)), m->wall_lift + dmin(0.0, rise), 0.0, time,
                                   k_wall_back[p->diff], p->t.wall_slack * k_wall_slack[p->diff], PKG_MOVE_WALL_KICK);
    p->d[next.piece].double_jump = dbl;
    if (dbl) lower_wall(p, &next);
    return next;
}

/* Off a wall onto a downhill ramp, landing in a slide */
static void kick_ramp(Phrase* p, WallRun w, double drop, double len, double width, double angle) {
    const PkgMoveLimits* m = p->m;
    const double v = w.speed + m->wall_jump_forward;
    const V3 vel = add(scale(fwd_of(w.yaw), v), scale(right_of(w.yaw), -w.side * m->wall_jump_out));
    const double yaw = w.yaw + w.side * atan_det(m->wall_jump_out / v), t = longest(m, m->wall_jump_up, -drop, 0, NULL);
    const double sa = sin_det(angle), ca = cos_det(angle), hz = 0.4, before = 2.6, speed = flat_len(vel);
    const V3 f = fwd_of(yaw);
    if (p->hard) len = dmax(len, (1.1 * p->carry * t - speed * t + before + 3.0) / ca);
    fly(p, w.leave, vel, m->wall_jump_up, t, -drop, 0);
    pass(p, t);
    V3 in = add(w.leave, scale(vel, t));
    in.z = w.leave.z - drop;
    V3 edge = add(in, scale(f, -before));
    edge.z += before * sa / ca;
    V3 c = add(edge, v3(f.x * (0.5 * len * ca - hz * sa), f.y * (0.5 * len * ca - hz * sa), -0.5 * len * sa - hz * ca));
    p->speed = speed;
    Draft* d = push(p, PKG_SLIDE_RAMP, c, 0.5 * width, 0.5 * len, hz, yaw, -angle);
    d->move = PKG_MOVE_WALL_KICK;
    const double end = len * ca - EDGE_INSET;
    V3 out = add(edge, scale(f, end));
    out.z -= end * sa / ca;
    set_heading(p, yaw);
    arrive(p, d, in, out);
    p->speed = dmax(p->speed, 1.08 * m->slide_speed);
    p->slid = 1;
    p->slide_clock = 0.0;
    pass(p, p->run / p->speed);
}

/* A block too tall to jump on: jump at its face and mantle */
static void ledge(Phrase* p, double gap, double rise, double len, double width) {
    const V3 f = fwd_of(p->heading);
    const double v = p->speed, vz = launch_of(p);
    fly(p, p->pos, scale(f, v), vz, dmax(0.0, (gap - p->m->hull_radius) / v), 0.0, 0);
    V3 edge = add(p->pos, scale(f, gap + EDGE_INSET));
    edge.z += rise;
    V3 c = add(edge, scale(f, 0.5 * len));
    const double hz = 0.5 * (rise + 2.2);
    c.z -= hz;
    Draft* d = push(p, PKG_LEDGE, c, 0.5 * width, 0.5 * len, hz, p->heading, 0.0);
    d->move = PKG_MOVE_MANTLE;
    p->speed = p->m->run_speed;
    pass(p, 1.0);
    arrive(p, d, add(edge, scale(f, 0.55)), add(edge, scale(f, len - EDGE_INSET)));
}

/* ---- grapple moves: only in PKG_COURSE_GRAPPLE ---- */

static const double k_need[PKG_DIFFICULTY_COUNT] = { 2.0, 2.0, 1.5, 1.1 };   /* uses in hand before one is asked for */
static const double k_rest_sec[PKG_DIFFICULTY_COUNT] = { 17.0, 15.0, 9.0, 7.0 }; /* and time since the last one */
static const double k_reach[PKG_DIFFICULTY_COUNT] = { 0.86, 0.88, 0.90, 0.92 }; /* share of the hook's range */
static const double k_target[PKG_DIFFICULTY_COUNT][2] = { { 2.0, 1.00 }, { 1.9, 1.00 }, { 0.9, 0.55 }, { 0.6, 0.40 } };

static double need_now(const PkgConfig* c) { return dmin(k_need[c->difficulty], (double)c->grapple.uses); }

static int spend(Phrase* p, double need) {
    if (p->charge < need) return 0;
    p->charge -= 1.0;
    p->refill_wait = p->g->recharge_delay;
    p->since_grapple = 0.0;
    return 1;
}

static int target(Phrase* p, V3 at, double yaw) {
    const int i = p->n;
    push(p, PKG_ANCHOR, at, k_target[p->diff][0], 0.25, k_target[p->diff][1], yaw, 0.0);
    return i;
}

/* The shortest gap nobody can jump: slide speed at least, the best double jump, a mantle at the end, and a take-off
 * from the corner nearest to a landing that lies round a bend. 0 when the rise alone is too much. */
static double beyond_jump(const Phrase* p, double turn, double rise) {
    const double most = longest(p->m, p->m->jump_speed, rise - p->m->mantle_height, 1, NULL);
    if (most < 0.0) return 0.0;
    const double corner = 0.5 * p->t.width * sin_det(turn < 0.0 ? -turn : turn);
    return dmax(p->carry, p->m->slide_speed + 0.8) * most + p->m->hull_radius + corner + 0.8;
}

/* Hook a target high over the far part of the gap. It has to lift the player early: falling is left to gravity, so a
 * target over the landing itself drags anyone who hooks late or looks down under it. The landing is long because the
 * player comes in fast. `extra` is the gap beyond what can be jumped, `least` the smallest gap. */
static void grapple_gap(Phrase* p, double turn, double least, double extra, double rise, double len, double width, double need) {
    len += p->diff == PKG_MEDIUM ? 8.0 : 6.0; /* Medium's gaps are the short ones for its speed: a rope held to the end carries further */
    if (p->hard) width = dmax(width, p->diff == PKG_HARD ? 1.7 : 2.6); /* the end of a swing is only roughly aimed */
    const int climbing = p->spin != 0.0;
    if (climbing) len += p->hard ? 2.0 : 4.0; /* a steep pull lets go sooner or later with the least difference: room for both */
    const double lead = 0.35, over = dmin(3.0, 0.5 * len), up = climbing ? 8.0 : 10.0;
    const double yaw = p->heading + turn;
    const V3 f = fwd_of(yaw), from = p->pos, vel = scale(fwd_of(p->heading), p->speed);
    const double vz = p->m->jump_speed;
    const double reach = k_reach[p->diff] * p->g->range;
    double gap = dmax(least, beyond_jump(p, turn, rise) + extra);
    if (0.36 * gap * gap + (rise + up - 1.6) * (rise + up - 1.6) > reach * reach) {
        /* Too fast for any gap the hook could span: go up instead, higher than a double jump and a mantle */
        rise = p->m->mantle_height + (p->m->jump_speed * p->m->jump_speed + p->m->air_jump_speed * p->m->air_jump_speed) /
                                     (2.0 * p->m->gravity) + 0.4 + 0.3 * extra;
        gap = 11.0 + extra;
    }
    if (p->hard && rise > 4.0) len += 2.0; /* a held rope comes over a steep climb last and flattest */
    if (!spend(p, need)) p->ok = 0;
    V3 edge = add(from, scale(f, gap + EDGE_INSET));
    edge.z += rise;
    V3 hook = add(edge, scale(f, -0.4 * gap));
    hook.z += up;
    /* In range from the take-off itself, with room to spare */
    const V3 span = sub(hook, v3(from.x, from.y, from.z + 1.6));
    if (dot(span, span) > reach * reach) p->ok = 0;

    const int anchor = target(p, hook, yaw);
    const double hook_time = lead + sqrt(dot(span, span)) / p->g->hook_speed + p->g->pull_delay;
    fly(p, from, vel, vz, hook_time, 0.0, 0);
    const V3 a = v3(from.x + vel.x * hook_time, from.y + vel.y * hook_time, from.z + height_at(p->m->gravity, vz, hook_time));
    const V3 b = add(hook, v3(-1.6 * f.x, -1.6 * f.y, -1.5));
    for (int i = 0; i <= 12; ++i) path_add(p, add(a, scale(sub(b, a), i / 12.0)));
    const V3 down = add(edge, scale(f, over));
    for (int i = 1; i <= 8; ++i) path_add(p, add(b, scale(sub(down, b), i / 8.0)));
    pass(p, hook_time + flat_len(sub(b, a)) / 9.0 + 0.5);

    p->speed = 1.1 * p->m->run_speed;
    V3 c = add(edge, scale(f, 0.5 * len));
    c.z -= 0.5;
    Draft* d = push(p, PKG_PLATFORM, c, 0.5 * width, 0.5 * len, 0.5, yaw, 0.0);
    d->move = PKG_MOVE_GRAPPLE;
    d->anchor = anchor;
    set_heading(p, yaw);
    arrive(p, d, add(edge, scale(f, over)), add(edge, scale(f, dmax(len - EDGE_INSET, over))));
    p->d[anchor].in = p->d[anchor].out = d->in;
    p->d[anchor].dist = d->dist;
}

/* A wall beside the last gap: never needed, just there to be tried */
static void extra_wall(Phrase* p, V3 from, double yaw, double width) {
    const int side = rng01(&p->rng) < 0.5 ? 1 : -1;
    const V3 f = fwd_of(yaw), r = right_of(yaw);
    V3 c = add(from, add(scale(f, 3.6), scale(r, side * (0.5 * width + 0.9))));
    c.z += 1.6;
    const V3 at = add(from, scale(f, 1.0));
    Draft* d = push(p, PKG_WALL, c, WALL_THICK, 5.5, 3.4, yaw, 0.0);
    d->optional = 1;
    d->in = d->out = v3(quant(at.x), quant(at.y), quant(at.z));
    d->dist = p->n > 1 ? p->d[p->n - 2].dist : p->distance;
}

/* ---- phrases ----------------------------------------------------------------------------------------------- */

typedef enum PhraseId {
    PH_REST = 0, PH_HOPS, PH_STEPS, PH_DOUBLE, PH_SLIDE, PH_RAMP, PH_WALL, PH_LEDGE,
    PH_CHAIN, PH_WALL_SLIDE, PH_RUSH, PH_SPLIT,
    PH_G_GAP, PH_G_CLIMB, PH_G_BEND, PH_G_KICK, PH_G_PAIR, PH_COUNT
} PhraseId;

static const signed char k_weight[PKG_DIFFICULTY_COUNT][PH_COUNT] = {
    /* rest hops steps dbl slide ramp wall ledge chain wall+slide rush split | grapple: gap climb bend kick pair */
    { 0, 5, 4, 0, 0, 3, 0, 0, 0, 0, 0, 0,   5, 3, 0, 0, 0 },
    { 0, 2, 2, 3, 3, 3, 4, 2, 0, 0, 0, 0,   4, 3, 3, 0, 0 },
    { 0, 0, 0, 0, 1, 1, 0, 1, 6, 6, 5, 4,   1, 2, 3, 5, 0 },
    { 0, 0, 0, 0, 1, 0, 0, 0, 6, 7, 5, 4,   1, 2, 3, 5, 4 },
};

static int inward(Phrase* p) { /* wall side that bends the route back towards +Y */
    if (p->heading > 0.12) return -1;
    if (p->heading < -0.12) return 1;
    return rng01(&p->rng) < 0.5 ? -1 : 1;
}
static double turn_some(Phrase* p) { return pick_turn(p, rrange(&p->rng, 0.35, 1.0) * p->t.turn); }

static void runway(Phrase* p, double len) { /* a platform long enough to start a slide */
    const double dz = pick_step(p, 0.8, 0.4);
    const double turn = turn_some(p);
    hop(p, PKG_PLATFORM, 0.9 * p->t.jump, dz, 0, turn,
        p->speed * 0.55 + len, 1.15 * p->t.width);
}

/* Off the last wall, down onto a small platform and straight on: sliding through it carries the speed over the next gap.
   Hard often strings two of those together. */
static void flow_out(Phrase* p, WallRun from, double drop) {
    const Tune* t = &p->t;
    const int expert = p->diff == PKG_HARD;
    kick_off(p, from, -drop, 1, t->len, t->width + (expert ? 0.0 : 0.3));
    const int hops = expert && rng01(&p->rng) < 0.75 ? 2 : 1;
    for (int i = 0; i < hops; ++i) {
        ground(p, 1);
        const double dz = pick_step(p, 0.9, 0.5);
        const double turn = turn_some(p);
        hop(p, PKG_PLATFORM, t->slide, dz, 1, 0.4 * turn, t->len, t->width);
    }
    ground(p, 0);
}

static void draft_phrase(Phrase* p, PhraseId id, PkgDifficulty diff) {
    Rng* r = &p->rng;
    const Tune* t = &p->t;
    const int hard = p->hard, expert = diff == PKG_HARD;
    /* One random draw per statement: C leaves the order of draws inside a call to the compiler */
    double a, b, c, dz, turn;
    int side;
    switch (id) {
    case PH_REST:
        dz = pick_step(p, 0.7, 0.3);
        turn = turn_some(p);
        hop(p, PKG_PLATFORM, 0.75 * t->jump, dz, 0, 0.6 * turn, t->rest_len, t->rest_width);
        ground(p, 0);
        break;
    case PH_HOPS: { /* level jumps that wind gently; sometimes with a wall to try */
        const int k = rint_in(r, 2, 3);
        const int extra = rng01(r) < 0.5 ? rint_in(r, 0, k - 1) : -1;
        for (int i = 0; i < k; ++i) {
            const V3 from = p->pos;
            const double yaw = p->heading;
            a = rrange(r, 0.85, 1.0);
            dz = pick_step(p, 0.6, 0.35);
            turn = turn_some(p);
            hop(p, PKG_PLATFORM, t->jump * a, dz, 0, turn, t->len, t->width);
            ground(p, 0);
            if (i == extra) extra_wall(p, from, yaw, dmax(t->width, 6.0) + 1.4);
        }
        break;
    }
    case PH_STEPS: { /* a staircase, up or down */
        const int k = rint_in(r, 3, 4);
        dz = pick_step(p, 1.0, 1.0) > 0.0 ? rrange(r, 0.4, 0.75) : -rrange(r, 0.6, 1.1);
        turn = 0.5 * turn_some(p);
        for (int i = 0; i < k; ++i) {
            hop(p, PKG_PLATFORM, t->jump * 0.9, dz, 0, turn, 0.85 * t->len, t->width);
            ground(p, 0);
        }
        break;
    }
    case PH_DOUBLE:
        dz = pick_step(p, 0.8, 0.8);
        turn = turn_some(p);
        hop(p, PKG_PLATFORM, t->dbl, dz, 1, turn, t->len, t->width);
        ground(p, 0);
        if (hard) {
            a = rrange(r, 1.0, 1.8);
            turn = turn_some(p);
            hop(p, PKG_PLATFORM, t->dbl, a, 1, turn, t->len, t->width);
            ground(p, 0);
        }
        break;
    case PH_SLIDE:
        runway(p, 5.4);
        ground(p, 1);
        dz = pick_step(p, 1.0, 0.5);
        turn = turn_some(p);
        hop(p, PKG_PLATFORM, hard ? t->slide : t->jump, dz, hard, 0.5 * turn,
            t->len, t->width);
        ground(p, 0);
        break;
    case PH_RAMP:
        a = rrange(r, 10.0, 13.0);
        b = rrange(r, 17.0, 24.0);
        ramp(p, 0.55 * t->jump, a, 1.2 * t->width, b * PKG_DEG);
        dz = pick_step(p, 0.8, 0.8);
        turn = turn_some(p);
        hop(p, PKG_PLATFORM, hard ? t->slide : t->jump * 0.95, diff == PKG_VERY_EASY ? -0.8 : dz, hard,
            0.5 * turn, t->len + 1.0, t->width);
        ground(p, 0);
        break;
    case PH_WALL: {
        side = inward(p);
        a = rrange(r, 9.0, 15.0);
        b = rrange(r, 0.65, 1.0);
        const WallRun w = wall_entry(p, side, a * PKG_DEG, b);
        kick_off(p, w, -rrange(r, 0.8, 1.6), hard, t->len + (hard ? 0.0 : 1.5), t->width + (hard ? 0.0 : 1.0));
        ground(p, 0);
        break;
    }
    case PH_LEDGE:
        a = rrange(r, 2.0, 2.8);
        b = rrange(r, 2.3, 2.9);
        ledge(p, a, b, t->len + 1.0, t->width + 0.8);
        ground(p, 0);
        a = rrange(r, 0.8, 1.6);
        turn = turn_some(p);
        hop(p, PKG_PLATFORM, 0.9 * t->jump, -a, 0, turn, t->len, t->width);
        ground(p, 0);
        break;
    case PH_CHAIN: { /* the core of the harder tiers: wall to wall without touching ground */
        const int longer = (int)((expert ? 3.0 : 2.0) * level_at(p->distance) + 0.5);
        const int k = expert ? rint_in(r, 3, 4 + longer) : rint_in(r, 3, 3 + longer);
        side = inward(p);
        a = rrange(r, 10.0, 17.0);
        b = rrange(r, 0.5, 0.85);
        WallRun w = wall_entry(p, side, a * PKG_DEG, b);
        for (int i = 1; i < k; ++i) {
            a = rrange(r, 0.88, 1.0);
            b = rrange(r, 0.42, expert ? 0.7 : 0.8);
            w = wall_kick(p, w, t->kick_gap * a, b);
        }
        a = rrange(r, 0.6, 1.8);
        flow_out(p, w, a);
        break;
    }
    case PH_WALL_SLIDE: { /* land from a wall at speed, slide through the landing, jump on */
        side = inward(p);
        a = rrange(r, 9.0, 15.0);
        b = rrange(r, 0.55, 0.9);
        const WallRun w = wall_entry(p, side, a * PKG_DEG, b);
        kick_off(p, w, -rrange(r, 0.8, 1.6), 0, t->len, t->width + 0.4);
        ground(p, 1);
        dz = pick_step(p, 0.9, 0.5);
        turn = turn_some(p);
        hop(p, PKG_PLATFORM, t->slide, dz, 1, 0.4 * turn, t->len, t->width);
        ground(p, 0);
        break;
    }
    case PH_RUSH: { /* slide off a runway straight into a wall, over to the next, and out */
        runway(p, 5.0);
        ground(p, 1);
        side = inward(p);
        a = rrange(r, 10.0, 15.0);
        b = rrange(r, 0.45, 0.7);
        WallRun w = wall_entry(p, side, a * PKG_DEG, b);
        a = rrange(r, 0.88, 1.0);
        b = rrange(r, 0.45, 0.75);
        w = wall_kick(p, w, t->kick_gap * a, b);
        a = rrange(r, 0.6, 1.6);
        flow_out(p, w, a);
        break;
    }
    case PH_SPLIT: { /* wall, small pad, wall on the other side */
        side = inward(p);
        a = rrange(r, 8.0, 13.0);
        b = rrange(r, 0.5, 0.8);
        WallRun w = wall_entry(p, side, a * PKG_DEG, b);
        kick_off(p, w, -rrange(r, 0.6, 1.4), 0, 0.9 * t->len, t->width);
        ground(p, 0);
        a = rrange(r, 9.0, 15.0);
        b = rrange(r, 0.55, 0.85);
        w = wall_entry(p, -side, a * PKG_DEG, b);
        kick_off(p, w, -rrange(r, 0.6, 1.6), 1, t->len, t->width + 0.3);
        ground(p, 0);
        break;
    }
    /* The gaps below are longer, or the landings higher, than any jump reaches: see beyond_jump */
    case PH_G_GAP:
        turn = turn_some(p);
        a = rrange(r, 0.0, 1.0);
        b = rrange(r, 1.8, 3.0);
        grapple_gap(p, 0.5 * turn, 14.0, a, b,
                    dmax(t->len + 1.5, 5.0), 1.3 * t->width, p->need);
        ground(p, 0);
        break;
    case PH_G_CLIMB: /* up to a high platform, then down again at speed */
        turn = turn_some(p);
        a = rrange(r, 9.0, 11.0);
        b = rrange(r, 5.2, 5.6);
        grapple_gap(p, 0.5 * turn, a + diff, 0.0, b,
                    dmax(t->len + 1.0, 5.0), 1.3 * t->width, p->need);
        ground(p, 0);
        a = rrange(r, 1.5, 2.5);
        turn = turn_some(p);
        hop(p, PKG_PLATFORM, t->jump, -a, 0, turn, t->len, 1.1 * t->width);
        ground(p, 0);
        break;
    case PH_G_BEND: /* the hook turns the route further than a jump could */
        side = inward(p);
        a = rrange(r, 22.0, 38.0);
        b = rrange(r, 0.0, 0.8);
        c = rrange(r, 1.8, 3.0);
        grapple_gap(p, side * a * PKG_DEG, 14.0, b, c, dmax(t->len + 1.2, 5.0), 1.4 * t->width, p->need);
        ground(p, 0);
        break;
    case PH_G_KICK: { /* off a wall onto a pad, and up from there with all that speed */
        side = inward(p);
        a = rrange(r, 9.0, 15.0);
        b = rrange(r, 0.5, 0.8);
        const WallRun w = wall_entry(p, side, a * PKG_DEG, b);
        dz = -rrange(r, 0.4, 1.2);
        kick_off(p, w, dz, 0, t->len, t->width);
        ground(p, 0);
        a = rrange(r, 10.0, 20.0);
        b = rrange(r, 0.0, 0.8);
        c = rrange(r, 1.8, 3.0);
        grapple_gap(p, side * a * PKG_DEG, 14.0, b, c, dmax(t->len + 1.0, 4.4), 1.4 * t->width, p->need);
        ground(p, 0);
        break;
    }
    case PH_G_PAIR: { /* both uses, one after the other, over a small pad */
        turn = 0.8 * turn_some(p);
        a = rrange(r, 0.0, 1.0);
        b = rrange(r, 1.6, 2.8);
        grapple_gap(p, turn, 14.0, a, b, 5.0, 1.5 * t->width, dmin(1.9, p->need + 0.8));
        ground(p, 0);
        a = rrange(r, 0.0, 1.0);
        b = rrange(r, 1.6, 2.8);
        grapple_gap(p, -turn, 14.0, a, b, 5.0, 1.5 * t->width, 1.0);
        ground(p, 0);
        break;
    }
    case PH_COUNT:
        break;
    }
}

/* ---- PKG_STYLE_WALLS: wall to wall, with ground as the exception ---- */

typedef enum WallPhraseId {
    WP_REST = 0, WP_RUN, WP_BEND, WP_LINK, WP_STEP, WP_RISE, WP_HALL, WP_RAMP, WP_PAD, WP_WIDE, WP_G_KICK, WP_G_HIGH, WP_COUNT
} WallPhraseId;

static const signed char k_wall_weight[PKG_DIFFICULTY_COUNT][WP_COUNT] = {
    /* rest run bend link step rise hall ramp pad wide | grapple: kick high */
    { 0, 4, 5, 4, 2, 0, 0, 1, 4, 0,   4, 3 },
    { 0, 1, 4, 4, 4, 3, 2, 3, 3, 1,   4, 3 },
    { 0, 0, 4, 4, 4, 4, 4, 3, 3, 3,   4, 3 },
    { 0, 0, 4, 4, 4, 4, 4, 3, 3, 4,   4, 3 },
};

/* Drop to the next floor: more of it the higher the walls have carried the route */
static double wall_drop(Phrase* p, double lo, double hi) {
    const double d = rrange(&p->rng, lo, hi);
    return d + dclamp(0.22 * (p->pos.z - 1.0), -0.9, 2.0);
}

/* Off a wall onto a floor that, on the easy tiers, reaches back towards the wall for whoever comes off it slowly */
static void kick_down(Phrase* p, WallRun w, double drop, double len, double width) {
    kick_off(p, w, -drop, 0, len, width);
    Draft* d = &p->d[p->n - 1];
    if (!p->hard) reshape(d, -d->h[1] - (p->diff == PKG_VERY_EASY ? 3.4 : 1.6), d->h[1], d->c.z - d->h[2], d->c.z + d->h[2]);
}

/* Out of the walls: wide floor on the easy tiers, a pad to land on and slide off on the others */
static void walls_out(Phrase* p, WallRun w) {
    const Tune* t = &p->t;
    const double drop = wall_drop(p, 0.6, 1.7);
    if (!p->hard) {
        kick_down(p, w, drop, t->len + 1.5, t->width + 1.0);
        ground(p, 0);
        return;
    }
    const double share = p->t.dbl;
    if (p->diff == PKG_HARD) p->t.dbl = dmin(share, 0.82); /* off a high wall the longest jump is very long: leave a little more room */
    kick_off(p, w, -drop, 1, t->len, t->width + (p->diff == PKG_HARD ? 0.0 : 0.1));
    p->t.dbl = share;
    if (rng01(&p->rng) < (p->diff == PKG_HARD ? 0.9 : 0.8)) {
        ground(p, 1);
        const double dz = pick_step(p, 0.9, 0.5);
        const double turn = turn_some(p);
        hop(p, PKG_PLATFORM, t->slide, dz, 1, 0.4 * turn, t->len, t->width);
        /* Hard without the grapple: often a second slide jump right after, on the speed of the first */
        if (p->diff == PKG_HARD && p->free && rng01(&p->rng) < 0.7) {
            ground(p, 1);
            const double rise = pick_step(p, 0.9, 0.5);
            const double bend = turn_some(p);
            hop(p, PKG_PLATFORM, dmin(t->slide, 0.90), rise, 1, 0.4 * bend, t->len, t->width);
        }
    }
    ground(p, 0);
}

static WallRun wall_in(Phrase* p, int side, double lo, double hi) { /* onto the first wall, for lo to hi seconds */
    const double a = rrange(&p->rng, 9.0, p->hard ? 16.0 : 14.0);
    const double b = rrange(&p->rng, lo, hi);
    return wall_entry(p, side, a * PKG_DEG, b);
}

/* Joins the panels of a corridor, made of kicks between parallel walls, into two long walls */
static void close_hall(Phrase* p, int first, int last) {
    double lo = 1e9, hi = -1e9;
    for (int i = first; i <= last; ++i) {
        lo = dmin(lo, p->d[i].c.z - p->d[i].h[2]);
        hi = dmax(hi, p->d[i].c.z + p->d[i].h[2]);
    }
    const V3 f = fwd_of(p->d[first].yaw);
    for (int i = first; i <= last; ++i) {
        Draft* d = &p->d[i];
        double front = d->h[1];
        if (i + 2 <= last) front = dmax(front, dot(sub(p->d[i + 2].c, d->c), f) - p->d[i + 2].h[1] - 0.3);
        reshape(d, -d->h[1], front, lo, hi);
        d->strip = 1;
        if (i - first >= 2) { /* each panel a little behind the one before: no edge to trip over */
            const V3 r = right_of(d->yaw);
            d->c = add(d->c, scale(r, (dot(sub(d->c, d->in), r) > 0.0 ? 0.04 : -0.04) * ((i - first) / 2)));
            d->c = v3(quant(d->c.x), quant(d->c.y), quant(d->c.z));
            make_box(&d->box, d->c, d->h, d->yaw, d->pitch);
        }
    }
}

/* The last wall sets the way out, a good 20 degrees towards its own side: begin so that this leads back to +Y */
static int start_side(Phrase* p, int walls) {
    const int side = inward(p);
    return walls % 2 ? side : -side;
}
/* To the facing wall: closer or further by tier, always near enough to arrive no lower than it was left */
static double across(Phrase* p) {
    static const double k_gap[PKG_DIFFICULTY_COUNT][2] = { { 3.2, 4.0 }, { 3.2, 4.4 }, { 3.4, 5.2 }, { 3.6, 5.6 } };
    return rrange(&p->rng, k_gap[p->diff][0], k_gap[p->diff][1]);
}
static WallRun wall_next(Phrase* p, WallRun w, double lo, double hi) {
    const double gap = across(p);
    const double sec = rrange(&p->rng, lo, hi);
    return wall_over(p, w, gap, 0, 0.0, sec);
}
/* Further off and higher: a double jump up */
static WallRun wall_up(Phrase* p, WallRun w, double turn, double lo, double hi) {
    const double gap = rrange(&p->rng, p->hard ? 5.2 : 4.8, p->hard ? 6.8 : 5.6);
    const double sec = rrange(&p->rng, lo, hi);
    return wall_over(p, w, gap, 1, turn, sec);
}

static void draft_walls(Phrase* p, WallPhraseId id) {
    Rng* r = &p->rng;
    const Tune* t = &p->t;
    const int hard = p->hard, expert = p->diff == PKG_HARD;
    const double fast = 14.2; /* walls can bring more speed to a gap than carry_on expects */
    double a, b, c;
    int side, k;
    WallRun w;
    switch (id) {
    case WP_REST:
        a = pick_step(p, 0.7, 0.3);
        b = turn_some(p);
        hop(p, PKG_PLATFORM, 0.75 * t->jump, a, 0, 0.6 * b, t->rest_len, t->rest_width);
        ground(p, 0);
        break;
    case WP_RUN: /* one long run, and over to the facing wall */
        side = start_side(p, 2);
        w = wall_in(p, side, 0.8, 1.15);
        w = wall_next(p, w, 0.5, 0.8);
        walls_out(p, w);
        break;
    case WP_BEND: /* a long wall that curves: mostly around the player, sometimes away */
        c = rng01(r) < 0.7 ? 1.0 : -0.8;
        side = c > 0.0 ? inward(p) : -inward(p);
        w = wall_in(p, side, 0.35, 0.5);
        k = rint_in(r, 2, hard ? 4 : 3);
        a = rrange(r, 8.0, hard ? 15.0 : 12.0);
        b = rrange(r, 0.24, 0.30);
        w = wall_curve(p, w, k, side * c * a * PKG_DEG, b);
        if (hard || rng01(r) < 0.5) w = wall_next(p, w, 0.4, 0.7);
        walls_out(p, w);
        break;
    case WP_LINK: /* wall to wall, each a little different in length, gap and direction; now and then up to a higher one */
        k = hard ? rint_in(r, 3, expert ? 6 : 5) : rint_in(r, 2, 3);
        side = start_side(p, k);
        w = wall_in(p, side, 0.5, hard ? 0.8 : 1.0);
        for (int i = 1; i < k; ++i) {
            const int up = hard && rng01(r) < 0.25 - 0.04 * p->pos.z;
            a = across(p);
            b = rrange(r, hard ? 0.35 : 0.5, hard ? 0.85 : 0.95);
            c = rrange(r, -7.0, 7.0);
            if (up) w = wall_up(p, w, c * PKG_DEG, 0.5, 0.9);
            else    w = wall_over(p, w, a, 0, c * PKG_DEG, b);
        }
        walls_out(p, w);
        break;
    case WP_STEP: { /* off the end of a wall, down onto the next one on the same side */
        k = hard ? rint_in(r, 1, 2) : 1;
        const int over = hard || rng01(r) < 0.4;
        side = start_side(p, over ? 2 : 1);
        w = wall_in(p, side, 0.6, 0.9);
        for (int i = 0; i < k; ++i) {
            a = rrange(r, 0.36, hard ? 0.50 : 0.42);
            b = rrange(r, 8.0, 14.0);
            c = rrange(r, 0.5, 0.8);
            w = wall_step(p, w, a, b * PKG_DEG, c);
        }
        if (over) w = wall_next(p, w, 0.4, 0.7);
        walls_out(p, w);
        break;
    }
    case WP_RISE: /* kick and double jump up to a high wall, run it long, and down across */
        side = start_side(p, hard ? 3 : 2);
        w = wall_in(p, side, 0.4, 0.6);
        w = wall_up(p, w, 0.0, 0.7, 1.1);
        if (hard) w = wall_next(p, w, 0.6, 1.0);
        walls_out(p, w);
        break;
    case WP_HALL: { /* a corridor: quick kicks from side to side */
        k = hard ? rint_in(r, 4, 6) : 3;
        side = start_side(p, k);
        w = wall_in(p, side, 0.3, 0.45);
        const int first = w.piece;
        a = rrange(r, 3.2, 4.3);
        for (int i = 1; i < k; ++i) {
            b = rrange(r, 0.28, 0.42);
            w = wall_over(p, w, a, 0, 0.0, b);
        }
        close_hall(p, first, w.piece);
        walls_out(p, w);
        break;
    }
    case WP_RAMP: /* off the wall into a slide, and with that speed onto the next wall */
        side = inward(p);
        w = wall_in(p, side, 0.55, 0.9);
        a = wall_drop(p, 0.9, 1.6);
        b = rrange(r, 8.0, 11.0);
        c = rrange(r, 14.0, 20.0);
        kick_ramp(p, w, a, b, 1.2 * t->width + 0.6, c * PKG_DEG);
        side = start_side(p, hard ? 2 : 1);
        w = wall_in(p, side, 0.5, 0.8);
        if (hard) w = wall_next(p, w, 0.45, 0.75);
        walls_out(p, w);
        break;
    case WP_PAD: /* wall, pad, wall on the other side */
        side = inward(p);
        w = wall_in(p, side, 0.55, 0.9);
        a = wall_drop(p, 0.5, 1.4);
        kick_down(p, w, a, hard ? 0.9 * t->len : t->len, t->width);
        ground(p, 0);
        side = start_side(p, 2);
        w = wall_in(p, side, 0.55, 0.95);
        w = wall_next(p, w, 0.45, 0.8);
        walls_out(p, w);
        break;
    case WP_WIDE: /* far apart: a double jump from wall to wall and back */
        k = expert ? rint_in(r, 2, 3) : hard ? 2 : 1;
        side = start_side(p, k + 1);
        w = wall_in(p, side, 0.45, 0.7);
        for (int i = 0; i < k; ++i) {
            c = rrange(r, 0.0, 6.0);
            w = wall_up(p, w, -w.side * c * PKG_DEG, 0.6, 1.0);
        }
        walls_out(p, w);
        break;
    case WP_G_KICK: /* walls, a pad, and up from there with the hook */
        side = start_side(p, 2);
        w = wall_in(p, side, 0.5, 0.8);
        w = wall_next(p, w, 0.45, 0.8);
        a = wall_drop(p, 0.4, 1.2);
        kick_down(p, w, a, t->len, t->width);
        ground(p, 0);
        side = inward(p);
        a = rrange(r, 6.0, 20.0);
        b = rrange(r, 0.0, 0.8);
        c = rrange(r, 1.8, 3.0);
        if (hard) p->carry = dmax(p->carry, fast);
        grapple_gap(p, side * a * PKG_DEG, 14.0, b, c, dmax(t->len + 1.0, 4.4), 1.4 * t->width, p->need);
        ground(p, 0);
        break;
    case WP_G_HIGH: /* the hook leads straight into the next walls */
        a = 0.5 * turn_some(p);
        b = rrange(r, 0.0, 0.8);
        c = rrange(r, 2.4, 4.0);
        if (hard) p->carry = dmax(p->carry, fast);
        grapple_gap(p, a, 14.0, b, c, dmax(t->len + 1.0, 4.4), 1.4 * t->width, p->need);
        ground(p, 0);
        side = start_side(p, 2);
        w = wall_in(p, side, 0.5, 0.9);
        w = wall_next(p, w, 0.5, 0.8);
        walls_out(p, w);
        break;
    case WP_COUNT:
        break;
    }
}

/* ---- PKG_STYLE_CLIMB: a tower ---- */

/* Turn that follows the tower: along its tangent at the point `ahead` metres on, and back in when too far out */
static double steer(const Phrase* p, double ahead, double most) {
    const V3 f = fwd_of(p->heading), q = add(p->pos, scale(f, ahead));
    const V3 out = v3(q.x + p->spin * CLIMB_RADIUS, q.y, 0.0); /* from the axis, which stands beside the start */
    const double far = dmax(flat_len(out), 1.0), lean = dclamp((far - CLIMB_RADIUS) / 18.0, -0.9, 0.9);
    const V3 along = v3(-p->spin * out.y / far, p->spin * out.x / far, 0.0);
    const V3 want = add(along, scale(out, -lean / far));
    const double c = f.x * want.x + f.y * want.y, s = f.x * want.y - f.y * want.x;
    double turn = c > 0.05 ? atan_det(fabs(s) / c) : 2.0;
    if (turn > most) turn = most;
    return s < 0.0 ? -turn : turn;
}

typedef enum ClimbPhraseId {
    CP_REST = 0, CP_STAIR, CP_LEDGE, CP_WALL, CP_SHAFT, CP_CURVE, CP_ZIG, CP_VAULT, CP_G_PULL, CP_G_WALL, CP_COUNT
} ClimbPhraseId;

static const signed char k_climb_weight[PKG_DIFFICULTY_COUNT][CP_COUNT] = {
    /* rest stair ledge wall shaft curve zig vault | grapple: pull, pull into walls */
    { 0, 5, 3, 4, 2, 2, 0, 0,   4, 3 },
    { 0, 4, 2, 4, 4, 3, 1, 2,   4, 3 },
    { 0, 3, 0, 3, 5, 4, 5, 3,   4, 4 },
    { 0, 2, 0, 2, 5, 4, 6, 3,   4, 4 },
};

/* Up onto the next platform, around the tower */
static void step_up(Phrase* p, double dz, int dbl, double len, double width) {
    const double turn = steer(p, 7.0, 0.5);
    hop(p, PKG_PLATFORM, dbl ? p->t.dbl : p->t.jump, dz, dbl, turn, len, width);
    ground(p, 0);
}

/* Off the wall to a platform: on the easy tiers level with the end of the run, else a double jump further up */
static void climb_out(Phrase* p, WallRun w) {
    const Tune* t = &p->t;
    if (p->diff == PKG_VERY_EASY) {
        const double dz = rrange(&p->rng, -0.2, 0.3);
        kick_off(p, w, dz, 0, t->len + 1.5, t->width + 1.0);
    } else {
        double dz = rrange(&p->rng, p->hard ? 0.7 : 0.4, p->hard ? 1.5 : 1.1);
        if (p->d[w.piece].double_jump) dz -= p->hard ? 0.8 : 0.4; /* a late double jump onto the wall costs the most height */
        const double share = p->t.dbl;
        p->t.dbl = dmin(share, 0.80); /* whoever came onto the wall low must still get up there */
        kick_off(p, w, dz, 1, t->len + (p->hard ? 0.0 : 1.5), t->width + (p->hard ? 0.2 : 1.0));
        p->t.dbl = share;
    }
    ground(p, 0);
}

/* Walls stand outside and inside the way round. Beginning and ending on the outer one turns the route with the tower. */
static WallRun climb_wall(Phrase* p, double lo, double hi) {
    const double a = rrange(&p->rng, 9.0, 16.0);
    const double b = rrange(&p->rng, lo, hi);
    return wall_entry(p, p->spin > 0.0 ? 1 : -1, a * PKG_DEG, b);
}
static WallRun climb_kick(Phrase* p, WallRun w, int dbl, double lo, double hi) {
    const int outward = w.side * p->spin < 0.0; /* now on the inner wall */
    const double turn = rrange(&p->rng, outward ? 10.0 : 3.0, outward ? 20.0 : 11.0);
    const double gap = dbl ? rrange(&p->rng, p->hard ? 5.2 : 4.6, p->hard ? 6.6 : 5.4) : rrange(&p->rng, 3.0, p->hard ? 4.2 : 3.8);
    const double sec = rrange(&p->rng, lo, hi);
    return wall_over(p, w, gap, dbl, p->spin * turn * PKG_DEG, sec);
}

/* A block above any plain jump: double jump at its face, then the hands do the rest */
static void vault(Phrase* p, double gap, double rise, double len, double width) {
    const int first = p->n;
    ledge(p, gap, rise, len, width);
    if (p->n > first) {
        p->d[first].double_jump = 1;
        reshape(&p->d[first], -p->d[first].h[1], p->d[first].h[1], p->d[first].c.z + p->d[first].h[2] - 3.0, p->d[first].c.z + p->d[first].h[2]);
    }
}

static void climb_rest(Phrase* p, double dz) { /* wide and turned: far enough off that the corners stay clear */
    const double turn = steer(p, 7.0, p->hard ? 0.5 : 0.3);
    hop(p, PKG_PLATFORM, (p->hard ? 0.7 : 1.05) * p->t.jump, dz, 0, turn, p->t.rest_len, p->t.rest_width);
    ground(p, 0);
}

static void draft_climb(Phrase* p, ClimbPhraseId id) {
    Rng* r = &p->rng;
    const Tune* t = &p->t;
    const int hard = p->hard, expert = p->diff == PKG_HARD;
    double a, b, turn;
    int k;
    WallRun w;
    if (hard) { /* every jump here also has to gain height: a little less far, onto a little more */
        p->t.dbl = dmin(p->t.dbl, 0.88);
        if (expert) p->t.len += 0.6;
        if (expert) p->t.width += 0.4;
    }
    switch (id) {
    case CP_REST:
        a = rrange(r, 0.4, 0.8);
        climb_rest(p, a);
        break;
    case CP_STAIR: /* from step to step, single jumps first and double jumps from Easy on */
        k = rint_in(r, 2, 3);
        for (int i = 0; i < k; ++i) {
            const int dbl = hard || (p->diff == PKG_EASY && i % 2 == 0);
            a = dbl ? rrange(r, hard ? 1.6 : 1.4, hard ? 2.4 : 2.0) : rrange(r, 0.8, 1.2);
            step_up(p, a, dbl, hard ? t->len + 0.5 : 0.9 * t->len, t->width);
        }
        break;
    case CP_LEDGE:
        a = rrange(r, 2.0, 2.8);
        b = rrange(r, 2.3, 2.9);
        ledge(p, a, b, t->len + 1.0, t->width + 0.8);
        ground(p, 0);
        a = rrange(r, 0.8, 1.2);
        step_up(p, a, 0, t->len, t->width);
        break;
    case CP_WALL:
        w = climb_wall(p, 0.4, 0.6);
        climb_out(p, w);
        break;
    case CP_SHAFT: /* kicks from side to side, a storey with every one */
        k = expert ? rint_in(r, 2, 3) : hard ? 2 : 1;
        w = climb_wall(p, 0.32, 0.45);
        for (int i = 0; i < 2 * k; ++i) w = climb_kick(p, w, 0, 0.32, 0.45);
        climb_out(p, w);
        break;
    case CP_CURVE: /* around the outside, then in and out again and up */
        w = climb_wall(p, 0.28, 0.36);
        k = rint_in(r, 1, 3);
        a = rrange(r, 8.0, 11.5);
        b = rrange(r, 0.22, 0.28);
        w = wall_curve(p, w, k, p->spin * a * PKG_DEG, b);
        if (p->diff != PKG_VERY_EASY) {
            w = climb_kick(p, w, 1, 0.32, 0.5);
            w = climb_kick(p, w, 0, 0.32, 0.5);
        }
        climb_out(p, w);
        break;
    case CP_ZIG: /* a double jump with every kick */
        w = climb_wall(p, 0.32, 0.5);
        for (int i = 0; i < 2; ++i) w = climb_kick(p, w, 1, 0.32, 0.5);
        climb_out(p, w);
        break;
    case CP_VAULT:
        a = rrange(r, 3.6, 4.6);
        b = rrange(r, hard ? 3.9 : 3.6, hard ? 4.5 : 4.2);
        vault(p, a, b, t->len + 1.0, t->width + 0.6);
        ground(p, 0);
        a = rrange(r, hard ? 1.6 : 0.8, hard ? 2.2 : 1.2);
        step_up(p, a, hard, t->len + (hard ? 0.5 : 0.0), t->width);
        break;
    case CP_G_PULL:
        turn = steer(p, 12.0, 0.45);
        a = rrange(r, 6.4, 9.0);
        grapple_gap(p, turn, 14.0, 0.0, a, dmax(t->len + 1.0, 5.0), 1.4 * t->width, p->need);
        ground(p, 0);
        a = rrange(r, hard ? 1.6 : 0.8, hard ? 2.2 : 1.2);
        step_up(p, a, hard, t->len + (hard ? 0.5 : 0.0), t->width);
        break;
    case CP_G_WALL:
        turn = steer(p, 12.0, 0.45);
        a = rrange(r, 6.2, 8.0);
        grapple_gap(p, turn, 14.0, 0.0, a, dmax(t->len + 1.0, 5.0), 1.4 * t->width, p->need);
        ground(p, 0);
        w = climb_wall(p, 0.36, 0.5);
        if (hard) {
            w = climb_kick(p, w, 0, 0.32, 0.45);
            w = climb_kick(p, w, 0, 0.32, 0.45);
        }
        climb_out(p, w);
        break;
    case CP_COUNT:
        break;
    }
}

/* ---- checking and committing ------------------------------------------------------------------------------- */

static int slot_of(uint32_t id) { return (int)(id % PKG_MAX_PIECES); }

static void stored_box(const PkgCourse* c, uint32_t id, Box* b) {
    const PkgPiece* q = &c->pieces[slot_of(id)];
    const double h[3] = { q->half[0], q->half[1], q->half[2] };
    make_box(b, c->centers[slot_of(id)], h, q->yaw, q->pitch);
}

static int body_hits(const Box* b, V3 feet, double radius, double height) {
    for (int i = 0; i < 3; ++i) {
        const V3 o = sub(v3(feet.x, feet.y, feet.z + 0.15 + 0.5 * i * (height - 0.15)), b->c);
        if (fabs(dot(o, b->r)) < b->h[0] + radius && fabs(dot(o, b->f)) < b->h[1] + radius &&
            fabs(dot(o, b->u)) < b->h[2] + (i == 1 ? 0.3 * height : 0.0)) {
            return 1;
        }
    }
    return 0;
}

/* Two pieces of a bent wall share the corner the route bends at; a wall further on does not */
static int boxes_meet(const Draft* a, const Draft* b) {
    const V3 gap = sub(b->in, a->out);
    return dot(gap, gap) < 1e-4;
}

static int off_route(const Draft* d) { return d->optional || d->kind == PKG_ANCHOR; }

/* A tower passes above itself: new pieces leave headroom over every old piece and over the ways between them, the next
   target is never straight overhead */
static int tower_fits(const PkgCourse* c, const Phrase* p) {
    uint32_t id = c->next_id;
    int recent = 0;
    V3 next = c->pos;
    for (int n = 0; n < CLIMB_HISTORY && id > 0; ++n) {
        const int s = slot_of(--id);
        const PkgPiece* q = &c->pieces[s];
        const V3 from = c->exits[s];
        Box room;
        stored_box(c, id, &room);
        if (q->kind != PKG_ANCHOR && recent++ < 3) { /* close behind: the ordinary checks look after these */
            next = c->entries[s];
            continue;
        }
        room.c.z += 0.5 * CLIMB_HEADROOM;
        room.h[2] += 0.5 * CLIMB_HEADROOM;
        for (int i = 0; i < p->n; ++i) {
            if (boxes_touch(&p->d[i].box, &room, 1.0)) return 0;
            for (int k = 0; k <= 8; ++k)
                if (body_hits(&p->d[i].box, add(from, scale(sub(next, from), k / 8.0)), 1.0, CLIMB_HEADROOM)) return 0;
        }
        if (q->kind != PKG_ANCHOR) next = c->entries[s];
    }
    V3 at = c->pos;
    for (int i = 0; i < p->n; ++i) {
        const V3 to = sub(p->d[i].kind == PKG_ANCHOR ? p->d[i].c : p->d[i].in, v3(at.x, at.y, at.z + 1.6));
        if (to.z > (p->d[i].kind == PKG_ANCHOR ? 2.1 : 1.0) * flat_len(to)) return 0;
        if (p->d[i].kind != PKG_ANCHOR) at = p->d[i].out;
    }
    return 1;
}

static int phrase_fits(const PkgCourse* c, const Phrase* p) {
    if (!p->ok || p->n == 0 || p->np >= PATH_MAX_POINTS) return 0;
    if (p->spin != 0.0 && !tower_fits(c, p)) return 0;
    Box old[HISTORY];
    int olds = 0, on_old = -1;
    uint32_t id = c->next_id;
    while (olds < HISTORY && id > 0) {
        --id;
        stored_box(c, id, &old[olds]);
        if (on_old < 0 && !c->pieces[slot_of(id)].optional && c->pieces[slot_of(id)].kind != PKG_ANCHOR) on_old = olds; /* where the phrase starts */
        ++olds;
    }
    for (int i = 0; i < p->n; ++i) {
        for (int k = 0; k < olds; ++k)
            if (boxes_touch(&p->d[i].box, &old[k], 0.25)) return 0;
        for (int k = 0; k < i; ++k) {
            if (k == i - 1 && p->d[i].move == PKG_MOVE_WALL_ON && boxes_meet(&p->d[k], &p->d[i])) continue; /* one bent wall */
            if (boxes_touch(&p->d[i].box, &p->d[k].box, 0.25)) return 0;
        }
    }
    /* Flight: nothing but the pieces it links may come near the planned line */
    const double radius = p->m->hull_radius + 0.30, height = p->m->hull_height + 0.2;
    for (int i = 0; i < p->np; ++i) {
        const int to = p->path_to[i];
        int from = to - 1;
        while (from >= 0 && off_route(&p->d[from])) --from;
        for (int k = 0; k < olds; ++k)
            if (!(from < 0 && k == on_old) && body_hits(&old[k], p->path[i], radius, height)) return 0;
        for (int k = 0; k < p->n; ++k)
            if (k != to && k != from && !(to < p->n && p->d[k].strip && p->d[to].strip) && !(k == to + 1 && k < p->n && p->d[k].move == PKG_MOVE_WALL_ON) && !(to < p->n && k == p->d[to].anchor) && body_hits(&p->d[k].box, p->path[i], radius, height)) return 0;
    }
    /* Sight: on reaching a piece, the spot to go to next is in view */
    int prev = -1;
    for (int i = 0; i < p->n; ++i) {
        if (off_route(&p->d[i])) continue;
        const V3 eye0 = prev >= 0 ? p->d[prev].in : on_old >= 0 ? c->entries[slot_of(c->next_id - 1 - (uint32_t)on_old)] : p->d[i].in;
        const V3 eye = v3(eye0.x, eye0.y, eye0.z + 1.6), spot = v3(p->d[i].in.x, p->d[i].in.y, p->d[i].in.z + 0.8);
        for (int k = 0; k < olds; ++k)
            if (segment_hits(&old[k], eye, spot)) return 0;
        for (int k = 0; k < p->n; ++k)
            if (k != i && k != p->d[i].anchor && segment_hits(&p->d[k].box, eye, spot)) return 0;
        if (p->d[i].anchor >= 0) { /* the hook has a clear line from the take-off, and is seen on arrival before it */
            const V3 hook = p->d[p->d[i].anchor].c, out = prev >= 0 ? p->d[prev].out : c->pos;
            const V3 aim[2] = { eye, v3(out.x, out.y, out.z + 1.6) };
            for (int e = 0; e < 2; ++e) {
                for (int k = 0; k < olds; ++k)
                    if (segment_hits(&old[k], aim[e], hook)) return 0;
                for (int k = 0; k < p->n; ++k)
                    if (k != p->d[i].anchor && segment_hits(&p->d[k].box, aim[e], hook)) return 0;
            }
        }
        prev = i;
    }
    return 1;
}

static void place_float(PkgCourse* c, int s) { /* world doubles to origin-relative floats */
    PkgPiece* q = &c->pieces[s];
    const V3 a = sub(c->centers[s], c->origin), b = sub(c->entries[s], c->origin), e = sub(c->exits[s], c->origin);
    q->center[0] = (float)a.x; q->center[1] = (float)a.y; q->center[2] = (float)a.z;
    q->entry[0] = (float)b.x;  q->entry[1] = (float)b.y;  q->entry[2] = (float)b.z;
    q->exit[0] = (float)e.x;   q->exit[1] = (float)e.y;   q->exit[2] = (float)e.z;
    q->void_y = (float)(c->voids[s] - c->origin.z);
}

static void commit(PkgCourse* c, const Phrase* p, int breather) {
    const uint32_t first = c->next_id;
    double low = c->next_id > 0 ? c->pos.z : p->d[0].in.z;
    for (int i = 0; i < p->n; ++i) {
        const Draft* d = &p->d[i];
        const int s = slot_of(c->next_id);
        PkgPiece* q = &c->pieces[s];
        memset(q, 0, sizeof(*q));
        q->id = c->next_id++;
        q->kind = d->kind;
        for (int k = 0; k < 3; ++k) q->half[k] = (float)d->h[k];
        q->yaw = (float)d->yaw;
        q->pitch = (float)d->pitch;
        q->distance = (float)d->dist;
        q->section = c->section;
        q->move = d->move;
        q->double_jump = d->double_jump;
        q->optional = d->optional;
        q->anchor_id = d->anchor >= 0 ? first + (uint32_t)d->anchor : 0;
        q->breather = breather;
        q->speed = (float)d->speed;
        c->centers[s] = d->c;
        c->entries[s] = d->in;
        c->exits[s] = d->out;
        double here = dmin(d->in.z, d->out.z), next = here;
        if (i + 1 < p->n) next = dmin(p->d[i + 1].in.z, p->d[i + 1].out.z);
        c->voids[s] = dmin(low, dmin(here, next)) - (c->config.style == PKG_STYLE_CLIMB ? CLIMB_DROP : VOID_DROP);
        c->top = dmax(c->top, dmax(d->in.z, d->out.z));
        q->climbed = (float)c->top;
        low = here;
        place_float(c, s);
        if (c->count < PKG_MAX_PIECES) ++c->count;
    }
    c->pos = p->pos;
    c->heading = p->heading;
    c->speed = p->speed;
    c->distance = p->distance;
    c->slide_clock = p->slide_clock;
    c->charge = p->charge;
    c->refill_wait = p->refill_wait;
    c->since_grapple = p->since_grapple;
    ++c->section;
}

static void begin_phrase(const PkgCourse* c, Phrase* p, int attempt) {
    memset(p, 0, sizeof(*p));
    p->m = &c->config.limits;
    p->t = tune_at(c->config.difficulty, c->distance);
    p->rng.s = c->config.seed ^ (UINT64_C(0xD1B54A32D192ED03) * ((uint64_t)c->section + 1)) ^
               (UINT64_C(0xA24BAED4963EE407) * ((uint64_t)attempt + 1 + 64 * (uint64_t)c->config.difficulty)) ^
               (UINT64_C(0x8CB92BA72F3D8DD7) * (uint64_t)c->config.style);
    rng_next(&p->rng);
    p->ok = 1;
    p->hard = c->config.difficulty >= PKG_MEDIUM;
    p->pos = c->pos;
    p->heading = c->heading;
    p->speed = c->speed;
    p->distance = c->distance;
    p->slide_clock = c->slide_clock;
    p->g = &c->config.grapple;
    p->diff = c->config.difficulty;
    p->recharge = c->config.course_type == PKG_COURSE_GRAPPLE ? (double)pkg_layout_recharge(&c->config) : 0.0;
    p->need = need_now(&c->config);
    p->charge = c->charge;
    p->refill_wait = c->refill_wait;
    p->since_grapple = c->since_grapple;
    p->spin = c->spin;
    p->free = c->config.course_type == PKG_COURSE_GRAPPLE_FREE;
    if (p->spin != 0.0) p->heading -= floor(p->heading / (2.0 * PKG_PI) + 0.5) * (2.0 * PKG_PI);
    for (int i = c->count < 6 ? c->count : 6; i > 0; --i) {
        const PkgPiece* q = &c->pieces[slot_of(c->next_id - (uint32_t)i)];
        if (!q->optional && q->kind != PKG_ANCHOR) p->carry = carry_on(p->carry, q->move, (double)q->speed, p->hard);
    }
}

static int first_grapple(PkgCourseStyle style) {
    return style == PKG_STYLE_WALLS ? (int)WP_G_KICK : style == PKG_STYLE_CLIMB ? (int)CP_G_PULL : (int)PH_G_GAP;
}

static int pick_phrase(const PkgCourse* c, Rng* r) {
    const PkgCourseStyle style = c->config.style;
    const int hooks = first_grapple(style);
    const int count = style == PKG_STYLE_WALLS ? (int)WP_COUNT : style == PKG_STYLE_CLIMB ? (int)CP_COUNT : (int)PH_COUNT;
    const signed char* weight = style == PKG_STYLE_WALLS ? k_wall_weight[c->config.difficulty]
                              : style == PKG_STYLE_CLIMB ? k_climb_weight[c->config.difficulty] : k_weight[c->config.difficulty];
    int w[24], total = 0;
    /* A grapple phrase comes as soon as the charge for it is certain */
    const int grapple = c->config.course_type == PKG_COURSE_GRAPPLE && c->distance > 60.0 &&
                        c->charge >= need_now(&c->config) && c->since_grapple >= k_rest_sec[c->config.difficulty];
    for (int i = 0; i < count; ++i) {
        w[i] = (i >= hooks) == grapple ? weight[i] : 0;
        if (i == (i >= hooks ? c->recent[2] : c->recent[0])) w[i] = 0;
        else if (i == c->recent[1]) w[i] = (w[i] + 1) / 3;
        total += w[i];
    }
    int at = rint_in(r, 0, total - 1);
    for (int i = 0; i < count; ++i) {
        at -= w[i];
        if (at < 0) return i;
    }
    return PH_REST;
}

static void add_finish(PkgCourse* c) {
    Phrase p;
    for (int attempt = 0; attempt < TRIES; ++attempt) {
        begin_phrase(c, &p, attempt);
        if (p.spin != 0.0) hop(&p, PKG_FINISH, 0.7 * p.t.jump, dmax(0.3, (double)c->config.length + 0.1 - p.pos.z), 0, steer(&p, 7.0, 0.5), 12.0, dmax(6.0, p.t.width));
        else hop(&p, PKG_FINISH, 0.7 * p.t.jump, -0.3, 0, 0.0, 14.0, dmax(6.0, p.t.width));
        if (phrase_fits(c, &p)) break;
    }
    commit(c, &p, 1);
    c->done = 1;
}

static void add_phrase(PkgCourse* c) {
    static const int k_hard_run[PKG_DIFFICULTY_COUNT] = { 1, 1, 3, 5 }; /* phrases between breathers */
    static const int k_wall_run[PKG_DIFFICULTY_COUNT] = { 2, 2, 4, 6 };
    const int* hard_run = c->config.style != PKG_STYLE_MIXED ? k_wall_run : k_hard_run;
    const int climb = c->config.style == PKG_STYLE_CLIMB;
    if (c->config.length > 0.0f && (climb ? c->pos.z >= (double)c->config.length - 1.3 : c->distance >= (double)c->config.length - 14.0)) {
        add_finish(c);
        return;
    }
    const int opening = c->distance < 25.0;
    const int rest = opening || c->tension >= hard_run[c->config.difficulty];
    Phrase p;
    for (int attempt = 0; attempt < TRIES; ++attempt) {
        begin_phrase(c, &p, attempt);
        const int id = rest ? PH_REST : pick_phrase(c, &p.rng);
        if (c->config.style == PKG_STYLE_WALLS) draft_walls(&p, (WallPhraseId)id);
        else if (climb) draft_climb(&p, (ClimbPhraseId)id);
        else draft_phrase(&p, (PhraseId)id, c->config.difficulty);
        if (!phrase_fits(c, &p)) continue;
        /* The long phrases of the hard tiers must not carry a fixed course far past its length */
        if (climb ? c->config.length > 0.0f && p.pos.z > (double)c->config.length + 0.5
                  : p.hard && c->config.length > 0.0f && p.distance > (double)c->config.length + 30.0) continue;
        if (!rest) {
            if (id >= first_grapple(c->config.style)) {
                c->recent[2] = id; /* the last grapple phrase */
            } else {
                c->recent[1] = c->recent[0];
                c->recent[0] = id;
            }
        }
        c->tension = rest ? 0 : c->tension + 1;
        commit(c, &p, rest);
        return;
    }
    /* Straight on always has room, because the route never doubles back */
    begin_phrase(c, &p, TRIES);
    if (climb) {
        climb_rest(&p, 0.7);
    } else {
        hop(&p, PKG_PLATFORM, 0.7 * p.t.jump, -0.5, 0, c->config.style == PKG_STYLE_MIXED ? 0.0 : -0.4 * p.heading, p.t.rest_len, p.t.rest_width);
        ground(&p, 0);
    }
    commit(c, &p, 1);
    ++c->fallbacks;
    c->tension = 0;
}

/* ---- public ------------------------------------------------------------------------------------------------ */

PkgMoveLimits pkg_titanfall2_limits(void) {
    const float hu = 0.0254f; /* Source unit; numbers from mods/quake-movement/TITANFALL_INTEGRATION.md */
    PkgMoveLimits m;
    memset(&m, 0, sizeof(m));
    m.gravity = 750.0f * 0.80f * hu;
    m.jump_speed = 300.0f * hu;
    m.air_jump_speed = 300.0f * hu;
    m.slide_jump_speed = 273.9f * hu;
    m.run_speed = 260.0f * hu;
    m.slide_speed = 350.0f * hu;
    m.wall_run_speed = 375.0f * hu;
    m.wall_run_time = 1.75f;
    m.wall_lift = 250.0f * hu;
    m.wall_climb_accel = 0.65f * 360.0f * hu;
    m.wall_friction = 4.0f;
    m.wall_gravity_ramp = 0.70f;
    m.wall_jump_out = 205.0f * hu;
    m.wall_jump_up = 230.0f * hu;
    m.wall_jump_forward = 80.0f * hu;
    m.wall_reach = 13.0f * hu;
    m.mantle_height = 80.0f * hu;
    m.hull_radius = 0.35f;
    m.hull_height = 1.80f;
    return m;
}

PkgGrappleLimits pkg_titanfall2_grapple(void) {
    const float hu = 0.0254f;
    PkgGrappleLimits g;
    memset(&g, 0, sizeof(g));
    g.range = 1100.0f * hu;
    g.hook_speed = 3000.0f * hu;
    g.pull_delay = 0.2f;
    g.pull_speed_min = 50.0f * hu;
    g.pull_speed_max = 800.0f * hu;
    g.pull_ramp_sec = 1.5f;
    g.pull_gravity = 0.25f;
    g.arrive_boost = 300.0f * hu;
    g.uses = 2;
    g.recharge_sec = RECHARGE_SEC;
    g.recharge_delay = 3.0f;
    return g;
}

float pkg_layout_recharge(const PkgConfig* config) {
    if (!config || config->course_type != PKG_COURSE_GRAPPLE || !(config->grapple.recharge_sec > RECHARGE_SEC)) return RECHARGE_SEC;
    return ceilf(config->grapple.recharge_sec * 2.0f) * 0.5f; /* half-second steps */
}

const char* pkg_course_type_name(PkgCourseType type) {
    return type == PKG_COURSE_GRAPPLE ? "Grapple" : "Grapple-free";
}

const char* pkg_style_name(PkgCourseStyle style) {
    return style == PKG_STYLE_WALLS ? "Walls" : style == PKG_STYLE_CLIMB ? "Climb" : "Mixed";
}

const char* pkg_difficulty_name(PkgDifficulty difficulty) {
    switch (difficulty) {
    case PKG_VERY_EASY: return "Very easy";
    case PKG_EASY:      return "Easy";
    case PKG_MEDIUM:    return "Medium";
    case PKG_HARD:      return "Hard";
    default:            return "Unknown";
    }
}

static int limits_ok(const PkgMoveLimits* m) {
    const float need[] = { m->gravity, m->jump_speed, m->air_jump_speed, m->slide_jump_speed, m->run_speed, m->slide_speed,
                           m->wall_run_speed, m->wall_run_time, m->wall_lift, m->wall_jump_out, m->wall_jump_up,
                           m->hull_radius, m->hull_height };
    const float rest[] = { m->wall_climb_accel, m->wall_friction, m->wall_gravity_ramp, m->wall_jump_forward,
                           m->wall_reach, m->mantle_height };
    for (size_t i = 0; i < sizeof(need) / sizeof(need[0]); ++i)
        if (!(need[i] > 0.01f && need[i] < 1000.0f)) return 0;
    for (size_t i = 0; i < sizeof(rest) / sizeof(rest[0]); ++i)
        if (!(rest[i] >= 0.0f && rest[i] < 1000.0f)) return 0;
    return 1;
}

static int grapple_ok(const PkgGrappleLimits* g) {
    return g->uses >= 1 && g->uses <= 100 && g->range >= 20.0f && g->range < 1000.0f && g->hook_speed > 5.0f &&
           g->pull_delay >= 0.0f && g->pull_delay < 5.0f && g->recharge_delay >= 0.0f && g->recharge_delay < 600.0f &&
           !(g->recharge_sec < 0.0f) && g->recharge_sec < 600.0f;
}

int pkg_init(PkgCourse* c, const PkgConfig* config) {
    if (!c) return 0;
    memset(c, 0, sizeof(*c));
    if (!config || (int)config->difficulty < 0 || config->difficulty >= PKG_DIFFICULTY_COUNT ||
        !(config->length >= 0.0f && config->length <= 1.0e6f) || !limits_ok(&config->limits) ||
        (int)config->style < 0 || config->style >= PKG_STYLE_COUNT || (int)config->course_type < 0 || config->course_type >= PKG_COURSE_TYPE_COUNT ||
        (config->course_type == PKG_COURSE_GRAPPLE && !grapple_ok(&config->grapple))) {
        c->done = 1;
        return 0;
    }
    c->config = *config;
    c->recent[0] = c->recent[1] = c->recent[2] = -1;
    c->slide_clock = 10.0;
    c->charge = config->course_type == PKG_COURSE_GRAPPLE ? config->grapple.uses : 0;
    c->since_grapple = 100.0;
    c->speed = config->limits.run_speed;
    if (config->style == PKG_STYLE_CLIMB) c->spin = (rng_mix(config->seed) & 1) ? 1.0 : -1.0;
    Phrase p;
    begin_phrase(c, &p, 0);
    Draft* d = push(&p, PKG_START, v3(0, 4.0, -0.5), 4.0, 6.0, 0.5, 0.0, 0.0);
    arrive(&p, d, v3(0, 0, 0), v3(0, 10.0 - EDGE_INSET, 0));
    commit(c, &p, 1);
    pkg_advance(c, 0.0f);
    return 1;
}

int pkg_advance(PkgCourse* c, float player_distance) {
    if (!c || !isfinite(player_distance) || c->count == 0) return 0;
    const uint32_t before = c->next_id;
    const int live = c->count;
    if (player_distance > c->reached) c->reached = player_distance;
    /* Retire first, so a full ring only ever drops pieces the player has passed */
    for (;;) {
        while (c->count > 1) {
            const PkgPiece* next = &c->pieces[slot_of(c->next_id - (uint32_t)c->count + 1)];
            if (next->distance >= player_distance - PKG_BEHIND_M) break;
            --c->count;
        }
        if (c->done || c->distance >= (double)player_distance + PKG_AHEAD_M) break;
        add_phrase(c);
    }
    return c->next_id != before || c->count != live;
}

int pkg_piece_count(const PkgCourse* c) { return c ? c->count : 0; }

const PkgPiece* pkg_piece_at(const PkgCourse* c, int index) {
    if (!c || index < 0 || index >= c->count) return NULL;
    return &c->pieces[slot_of(c->next_id - (uint32_t)c->count + (uint32_t)index)];
}

void pkg_spawn(const PkgCourse* c, float out_feet[3], float* out_yaw) {
    if (out_feet) {
        out_feet[0] = c ? (float)-c->origin.x : 0.0f;
        out_feet[1] = c ? (float)-c->origin.y : 0.0f;
        out_feet[2] = c ? (float)-c->origin.z : 0.0f;
    }
    if (out_yaw) *out_yaw = 0.0f;
}

/* Closest point of the route (entry to exit to next entry), seen from above */
static const PkgPiece* locate(const PkgCourse* c, const float feet[3], float* out_distance, const PkgPiece** out_next) {
    const PkgPiece* best = NULL;
    const PkgPiece* best_next = NULL;
    float best_d2 = 0.0f, best_s = 0.0f;
    const int climb = c->config.style == PKG_STYLE_CLIMB;
    const PkgPiece* cur = NULL;
    const int n = pkg_piece_count(c);
    for (int i = 0; i <= n; ++i) {
        const PkgPiece* next = i < n ? pkg_piece_at(c, i) : NULL;
        if (next && (next->optional || next->kind == PKG_ANCHOR)) continue;
        if (cur) {
            const float* a = cur->entry;
            float s = cur->distance;
            for (int part = 0; part < 2; ++part) {
                const float* b = part == 0 ? cur->exit : next ? next->entry : NULL;
                if (!b) break;
                const float dx = b[0] - a[0], dy = b[1] - a[1], len2 = dx * dx + dy * dy;
                float t = len2 > 1e-8f ? ((feet[0] - a[0]) * dx + (feet[1] - a[1]) * dy) / len2 : 0.0f;
                t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
                const float ex = a[0] + dx * t - feet[0], ey = a[1] + dy * t - feet[1];
                const float ez = climb ? a[2] + (b[2] - a[2]) * t - feet[2] : 0.0f, d2 = ex * ex + ey * ey + ez * ez;
                /* On a tower the next turn passes overhead: it only counts for a player who is really there */
                const int there = !climb || (s + sqrtf(len2) * t < c->reached + 45.0f ? s + sqrtf(len2) * t > c->reached - 45.0f : d2 < 4.0f);
                if (there && (!best || d2 < best_d2)) {
                    best = cur;
                    best_next = next;
                    best_d2 = d2;
                    best_s = s + sqrtf(len2) * t;
                }
                s += sqrtf(len2);
                a = b;
            }
        }
        cur = next;
    }
    if (out_distance) *out_distance = best_s;
    if (out_next) *out_next = best_next;
    return best;
}

float pkg_progress(const PkgCourse* c, const float feet[3]) {
    float s = 0.0f;
    if (c && feet) locate(c, feet, &s, NULL);
    return s;
}

float pkg_void_y(const PkgCourse* c, const float feet[3]) {
    const PkgPiece* next = NULL;
    const PkgPiece* here = NULL;
    if (c && c->config.style == PKG_STYLE_CLIMB) { /* follows the player up, whatever is below by then */
        for (int i = 0; i < pkg_piece_count(c); ++i) {
            const PkgPiece* q = pkg_piece_at(c, i);
            if (q->optional || q->kind == PKG_ANCHOR || (here && q->distance > c->reached + 0.05f)) continue;
            here = q;
        }
        return here ? here->void_y : -1.0e9f;
    }
    here = c && feet ? locate(c, feet, NULL, &next) : NULL;
    if (!here) return -1.0e9f;
    return next && next->void_y < here->void_y ? next->void_y : here->void_y;
}

float pkg_score(const PkgCourse* c, float distance) {
    if (!c || c->config.style != PKG_STYLE_CLIMB) return distance;
    const PkgPiece* last = NULL;
    for (int i = 0; i < pkg_piece_count(c); ++i) {
        const PkgPiece* q = pkg_piece_at(c, i);
        if (q->kind == PKG_ANCHOR) continue;
        if (q->distance > distance) {
            const float from = last ? last->distance : 0.0f, low = last ? last->climbed : 0.0f, gap = q->distance - from;
            return gap > 1e-3f ? low + (q->climbed - low) * fmaxf(0.0f, distance - from) / gap : low;
        }
        last = q;
    }
    return last ? last->climbed : 0.0f;
}

int pkg_finish_distance(const PkgCourse* c, float* out) {
    const PkgPiece* last = c ? pkg_piece_at(c, c->count - 1) : NULL;
    if (!last || last->kind != PKG_FINISH) return 0;
    if (out) *out = last->distance;
    return 1;
}

int pkg_finished(const PkgCourse* c, const float feet[3]) {
    const PkgPiece* q = c && feet ? pkg_piece_at(c, c->count - 1) : NULL;
    if (!q || q->kind != PKG_FINISH) return 0;
    const float dx = feet[0] - q->center[0], dy = feet[1] - q->center[1], up = feet[2] - (q->center[2] + q->half[2]);
    float r[3], f[3], u[3];
    pkg_piece_axes(q, r, f, u);
    return fabsf(dx * r[0] + dy * r[1]) <= q->half[0] + 0.4f && fabsf(dx * f[0] + dy * f[1]) <= q->half[1] + 0.4f &&
           up > -0.3f && up < 0.6f;
}

void pkg_piece_axes(const PkgPiece* q, float right[3], float forward[3], float up[3]) {
    Box b;
    const double h[3] = { 0, 0, 0 };
    make_box(&b, v3(0, 0, 0), h, q->yaw, q->pitch);
    if (right)   { right[0] = (float)b.r.x;   right[1] = (float)b.r.y;   right[2] = (float)b.r.z; }
    if (forward) { forward[0] = (float)b.f.x; forward[1] = (float)b.f.y; forward[2] = (float)b.f.z; }
    if (up)      { up[0] = (float)b.u.x;      up[1] = (float)b.u.y;      up[2] = (float)b.u.z; }
}

void pkg_rebase(PkgCourse* c, const float feet[3], float out_shift[3]) {
    float shift[3] = { 0, 0, 0 };
    if (c && feet && isfinite(feet[0]) && isfinite(feet[1]) && isfinite(feet[2])) {
        /* Whole metres: exact in float, so nothing in the scene moves against anything else */
        for (int i = 0; i < 3; ++i) shift[i] = floorf(feet[i] + 0.5f);
        c->origin = add(c->origin, v3(shift[0], shift[1], shift[2]));
        for (int i = 0; i < c->count; ++i) place_float(c, slot_of(c->next_id - 1 - (uint32_t)i));
    }
    if (out_shift) {
        for (int i = 0; i < 3; ++i) out_shift[i] = shift[i];
    }
}
