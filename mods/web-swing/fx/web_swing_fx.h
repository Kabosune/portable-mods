// SPDX-License-Identifier: GPL-3.0-only
/*
 * web_swing_fx.h - What web_swing looks like in the world: webs, the threads that stay on a wall, the aim marker,
 * dust, wrist cuffs, and how loud each sound loop is. Pure C11, no allocation, no drawing: it hands out places,
 * lines and sizes, the host draws them. Optional: web_swing.c neither needs nor knows it.
 *
 * Ported from src/strand.c of Web Shooters and the loops() of its swing.c (see SOURCE.txt), which took the look from
 * webs/meshes.py and webWorld() of dreddsy's GTA-6-Webshooters (GPL-3.0). It casts no rays and changes nothing.
 * Right-handed Z-up in meters, like web_swing.h.
 */
#ifndef WEB_SWING_FX_H
#define WEB_SWING_FX_H

#include "../core/web_swing.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    WSF_POINTS = 25,          /* along a web, closer together at the hand */
    WSF_SPLATS = 3,
    WSF_PUFFS = 48,
    WSF_STRAND_LINES = 1600,  /* the most wsf_strand_lines() ever wants */
    WSF_SPLAT_LINES = 72,
    WSF_CUFF_LINES = 4
};

typedef struct wsf_params {
    int webs;   /* draw them; swinging works without */
    int aim_marker;
    int dust;
    int cuffs;  /* off by default, as in Web Shooters */
} wsf_params_t;

typedef struct wsf_strand {
    int   on, loose;
    float p[WSF_POINTS][3];   /* from the hand (or the free end) to the wall */
    float thin;               /* 1 = full, 0 = gone */
} wsf_strand_t;

typedef struct wsf_splat {    /* a fan of threads on the wall; stays 4 s after the web */
    int      on;
    float    at[3], out[3];
    uint32_t seed;
    float    grown, fade;
} wsf_splat_t;

typedef struct wsf_puff { float at[3], size, alpha; } wsf_puff_t;

typedef struct wsf_scene {
    wsf_strand_t strand[2];   /* the live web, the one just let go */
    wsf_splat_t  splat[WSF_SPLATS];
    wsf_puff_t   puff[WSF_PUFFS];
    int          puffs;
    int          aim_on;
    float        aim[3];
    int          cuffs_on;
    float        loop[6];     /* 0..1: air rushing down, along, the rope, speed, the lowest point, skid (web_swing_sound.h) */
} wsf_scene_t;

typedef enum wsf_part { WSF_THREAD, WSF_LEATHER, WSF_BRASS } wsf_part_t;

/* A piece of thread, or a barrel of a cuff. */
typedef struct wsf_line {
    float a[3], b[3], ra, rb; /* radius at each end */
    float shade;              /* 0..1 */
    wsf_part_t part;
} wsf_line_t;

typedef struct wsf_state {
    int   ready;
    float rope;               /* how long the web is thought to be */
    int   loose_on, was_on;
    float scale;
    struct { int on, held; ws_vec3_t p, out; uint32_t seed; float age; } fan[WSF_SPLATS];
    int   fan_next;
    uint32_t seed, dice;
    struct { ws_vec3_t p, v; float age, life, size; } puff[WSF_PUFFS];
    int   puff_next;
    float skid_dust;
} wsf_state_t;

void wsf_params_defaults(wsf_params_t* out_params); /* webs, marker and dust on, cuffs off */
void wsf_state_init(wsf_state_t* state);

/*
 * One frame, right after ws_step(). hands: right and left, where a web leaves them (wsa_output_t.web_hand),
 * or NULL to start webs at web_from. params may be NULL.
 */
void wsf_step(const wsf_params_t* params, const ws_input_t* swing_input, const ws_state_t* swing_state, const ws_output_t* swing,
              const float (*hands)[3], wsf_state_t* state, wsf_scene_t* out);

/* Lines to draw, at most max; the count comes back. Near the eye a web is four wound threads, farther away one. */
int wsf_strand_lines(const wsf_strand_t* strand, const float eye[3], wsf_line_t* out, int max);
int wsf_splat_lines(const wsf_splat_t* splat, wsf_line_t* out, int max);
/* A leather cuff between two brass rings with a small spool of thread on top. top: a direction, the back of the hand. */
int wsf_cuff_lines(const float hand[3], const float elbow[3], const float top[3], wsf_line_t* out, int max);

#ifdef __cplusplus
}
#endif

#endif /* WEB_SWING_FX_H */
