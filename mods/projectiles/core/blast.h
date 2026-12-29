/*
 * blast.h - Pure-C11 explosions: damage by distance, cover, push, damage that repeats inside an area, and a pull towards a
 * point. The host lists the bodies and answers whether a line is clear; this file does the arithmetic.
 *
 * Any length unit, seconds. Bodies are boxes along the host's axes. No axis is special.
 *
 * Zero OS or third-party dependencies. Compiles cleanly under C11 with strict warnings.
 */
#ifndef PRJ_BLAST_H
#define PRJ_BLAST_H

#ifdef __cplusplus
extern "C" {
#endif

#define PRJ_MASS 100.0f /* of a body that does not say */

typedef struct prj_blast {
    float damage, damage_armour; /* in the middle. Armoured bodies take the second one */
    float inner, outer;          /* all of it up to inner, none from outer on, a straight line between. Equal: all of it inside */
    float force;                 /* change of velocity = force * share / mass */
} prj_blast;

typedef struct prj_body {
    int   id;
    float mid[3], half[3];       /* the box */
    float eyes[3];
    float mass;                  /* 0 = PRJ_MASS */
    int   armoured;
} prj_body;

typedef struct prj_blast_hit {
    float share;                 /* 0..1 of the damage and the push */
    float distance;              /* from the middle of the blast to the near side of the body, 0 = touching */
    float damage;
    float push[3];               /* to add to the body's velocity, see prj_push() */
} prj_blast_hit;

/* 1 = nothing of the world stands between the two points. id = the body asked about */
typedef int (*prj_clear_fn)(void *user, const float from[3], const float to[3], int id);

float prj_blast_share(const prj_blast *b, float distance);

/*
 * What one body gets from a blast at `at`. All or nothing: a clear line to its near side, or else to its eyes, gives the
 * full amount for the distance. Without one the result is 0 and `out` is all zero. clear may be NULL: nothing covers.
 */
int prj_blast_body(const prj_blast *b, const float at[3], const prj_body *body, prj_clear_fn clear, void *user, prj_blast_hit *out);

/* Adds a push. The new speed is at most max_speed, but never cut below what it was. max_speed 0 = no limit */
void prj_push(float vel[3], const float push[3], float max_speed);

/* Damage that repeats: at first_sec, then every tick_sec, as long as that is before end_sec */
typedef struct prj_area { float first_sec, tick_sec, end_sec; } prj_area;
/* Ticks that are due at this age, when `done` have been dealt before */
int prj_area_due(const prj_area *a, float age_sec, int done);

/* A pull towards a point, which also holds back what is near it */
typedef struct prj_pull {
    float inner, outer;             /* full strength up to inner, none from outer on */
    float brake_inner, brake_outer; /* the same for the braking */
    float accel, top_speed;         /* the pull adds speed towards the point, up to this much */
    float brake;                    /* speed taken away per second at full strength */
    float brake_floor;              /* braking stops at this speed */
} prj_pull;
/* Changes vel. Returns the strength at that place, 0..1 */
float prj_pull_step(const prj_pull *p, const float at[3], const float pos[3], float vel[3], float dt_sec);

#ifdef __cplusplus
}
#endif
#endif /* PRJ_BLAST_H */
