/*
 * projectile.h - Pure-C11 flight of small fast projectiles: a parabola at any frame rate, a lifetime, a hit size that
 * changes with age, and the moment something is hit.
 *
 * It knows nothing about guns, targets or worlds. The host describes the projectile once, launches it, and calls
 * prj_step() every frame with a sweep function: "does anything lie between these two points?". Every piece of the flight
 * is swept once, end to end, so nothing is skipped however fast the projectile is.
 *
 * Units: any length unit, as long as speed, accel, size and the host's world agree. Seconds. No axis is special:
 * gravity is a vector.
 *
 * Zero OS or third-party dependencies. Compiles cleanly under C11 with strict warnings.
 */
#ifndef PROJECTILE_H
#define PROJECTILE_H

#ifdef __cplusplus
extern "C" {
#endif

#define PRJ_MAX_DT    0.25f            /* longer frames are cut to this */
#define PRJ_MAX_PIECE (1.0f / 60.0f)   /* longest piece swept as a straight line */

typedef struct prj_desc {
    float speed;
    float max_speed;       /* of the launch, with the owner's part. 0 = no limit */
    float accel[3];        /* gravity, already scaled for this projectile */
    float inherit;         /* share of the owner's velocity that is added at the launch */
    float life_sec;        /* gone after this. 0 = never */
    /*
     * Hit size (full width) by age: size[0] until grow_sec[0], then size[1] in one jump until grow_sec[1], then in a
     * straight line from size[2] to size[3] at grow_sec[2]. If any of the three times is 0 it stays at size[0].
     */
    float size[4], grow_sec[3];
} prj_desc;

typedef struct prj_state {
    float pos[3], vel[3];
    float age_sec;
    float travelled;       /* length of the path so far */
    int   flying;          /* 0 = hit something, expired, or never launched */
} prj_state;

/* One straight piece of the flight */
typedef struct prj_sweep {
    float from[3], to[3];
    float dir[3], length;  /* the same piece as a unit direction and a length */
    float radius;          /* half of the hit size during this piece */
    float age_sec;         /* at the start of the piece */
    float travelled;       /* at the start of the piece */
} prj_sweep;

/* Returns 1 when something is in the way and writes how far along the piece, 0..length. */
typedef int (*prj_sweep_fn)(void *user, const prj_sweep *sweep, float *hit_at);

enum { PRJ_EV_HIT = 1 << 0, PRJ_EV_EXPIRED = 1 << 1 };

/* dir need not be a unit vector. owner_vel may be NULL. Returns 0 and launches nothing when a number is not finite or dir is zero. */
int prj_launch(const prj_desc *d, const float origin[3], const float dir[3], const float owner_vel[3], prj_state *st);

/*
 * Flies dt_sec further. Returns the events, at most one of them, and stops there: pos, vel, age_sec and travelled are then
 * those of the hit or the end. A projectile that is not flying, or a bad dt, does nothing.
 */
int prj_step(const prj_desc *d, prj_state *st, float dt_sec, prj_sweep_fn sweep, void *user);

/* Turns a flying projectile towards a point: new direction = that of velocity + turn * 60 * dt * direction to the target.
 * The speed is not changed by the turning, only by the last two: it climbs to top_speed */
typedef struct prj_homing {
    float turn;            /* speed units */
    float speedup;         /* speed gained per second, 0 = none */
    float top_speed;
} prj_homing;
/* prj_step() with homing. target NULL = it flies straight on */
int prj_step_homing(const prj_desc *d, const prj_homing *h, prj_state *st, const float target[3], float dt_sec, prj_sweep_fn sweep, void *user);

float prj_size(const prj_desc *d, float age_sec);

#ifdef __cplusplus
}
#endif
#endif /* PROJECTILE_H */
