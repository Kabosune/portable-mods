// SPDX-License-Identifier: MIT
/*
 * practice_course.h - A small obstacle course for tight flying, as a list of boxes, and the rules of a run on it.
 * Used by the tests and by the sandbox, like practice_town.h.
 * Local frame: Z-up meters. You start at the origin facing +Y; it fits in 135 x 85 m.
 *
 * Eight platforms, reached in this order. Each is a place to come back to after a fall:
 *   Start - Slot - Corner - Tunnel - Shaft - Kicks - Rings - Finish
 */
#ifndef PRACTICE_COURSE_H
#define PRACTICE_COURSE_H

#include "practice_town.h"

#include <math.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { PC_SPOTS = 8, PC_MAX_BOXES = 80 };

/* Top of the lava, the one height for all of it: what is drawn, what is solid and what counts as a fall. 20 m below the
   lowest platforms: a hook that catches 0.7 s after the feet left a platform dips up to 16 m. */
#define PC_LAVA  (-20.0f)
#define PC_TOUCH 0.06f /* A shape resting on it stops this close above */

/* Are the feet (z in the local frame) in the lava? */
static inline int pc_in_lava(float feet_z) { return feet_z <= PC_LAVA + PC_TOUCH; }

typedef struct pc_spot {
    float pos[3];      /* Middle of the platform, at its top */
    float half[2];
    float yaw;         /* Facing the way on */
    const char* name;  /* Of the section that ends here */
} pc_spot_t;

#define PC_NORTH 0.0f
#define PC_EAST  (-1.5707963f)
#define PC_WEST  1.5707963f
#define PC_SOUTH 3.1415927f

static const pc_spot_t pc_spots[PC_SPOTS] = {
    {{0.0f, 0.0f, 0.0f}, {4.0f, 4.0f}, PC_NORTH, "Start"},
    {{0.0f, 32.0f, 1.0f}, {2.5f, 2.5f}, PC_NORTH, "Slot"},
    {{20.0f, 53.0f, 2.0f}, {2.5f, 2.5f}, PC_EAST, "Corner"},
    {{45.0f, 53.0f, 2.0f}, {2.5f, 2.5f}, PC_NORTH, "Tunnel"},
    {{45.0f, 64.5f, 16.0f}, {2.5f, 2.5f}, PC_WEST, "Shaft"},
    {{18.0f, 64.5f, 16.0f}, {2.0f, 2.0f}, PC_WEST, "Kicks"},
    {{-81.0f, 64.5f, 18.0f}, {2.0f, 2.0f}, PC_SOUTH, "Rings"},
    {{-81.0f, 34.0f, 9.0f}, {2.5f, 2.5f}, PC_SOUTH, "Finish"},
};

/* What hangs over the way of section 6, to hook: x of each, left and right of the way in turn */
enum { PC_RINGS = 6 };
static const float pc_ring_x[PC_RINGS] = {6.0f, -9.0f, -24.0f, -39.0f, -54.0f, -69.0f};
#define PC_RING_LOW 30.0f
#define PC_RING_Y(i) ((i) & 1 ? 62.0f : 67.0f)

/* A box from corner to corner */
static inline void pc_put(pt_box_t* out, int* n, pt_kind_t kind, int shade, float x0, float x1, float y0, float y1, float z0, float z1) {
    pt_box_t* b;
    if (*n >= PC_MAX_BOXES) return;
    b = &out[(*n)++];
    b->center[0] = 0.5f * (x0 + x1);
    b->center[1] = 0.5f * (y0 + y1);
    b->center[2] = 0.5f * (z0 + z1);
    b->half[0] = 0.5f * (x1 - x0);
    b->half[1] = 0.5f * (y1 - y0);
    b->half[2] = 0.5f * (z1 - z0);
    b->kind = kind;
    b->shade = shade;
}

/* A small platform to step on, `half` wide each way */
static inline void pc_pad(pt_box_t* out, int* n, float x, float y, float top, float half) {
    pc_put(out, n, PT_BRIDGE, 1, x - half, x + half, y - half, y + half, top - 0.8f, top);
}

/* Fills `out` (room for PC_MAX_BOXES) and returns how many there are. */
static inline int pc_build(pt_box_t* out) {
    int n = 0, i;
    const float deep = PC_LAVA - 1.0f; /* Walls and masts stand in it */
    pc_put(out, &n, PT_LAVA, 0, -260.0f, 500.0f, -400.0f, 500.0f, PC_LAVA - 2.0f, PC_LAVA); /* Its edges are out of sight, and it is out of sight of the town */
    for (i = 0; i < PC_SPOTS; ++i) {
        const pc_spot_t* s = &pc_spots[i];
        pc_put(out, &n, PT_START, 0, s->pos[0] - s->half[0], s->pos[0] + s->half[0], s->pos[1] - s->half[1], s->pos[1] + s->half[1], s->pos[2] - 1.0f, s->pos[2]);
    }

    /* 1 Slot: steps, then through a gap 1.8 m wide. Or up the left side and through the window */
    pc_pad(out, &n, 0.0f, 12.0f, 0.0f, 1.3f);
    pc_put(out, &n, PT_TOWER, 0, -12.0f, -0.9f, 19.0f, 20.0f, deep, 4.5f);
    pc_put(out, &n, PT_TOWER, 0, -12.0f, -7.2f, 19.0f, 20.0f, 4.5f, 9.0f);
    pc_put(out, &n, PT_TOWER, 0, -4.2f, -0.9f, 19.0f, 20.0f, 4.5f, 9.0f);
    pc_put(out, &n, PT_TOWER, 0, 0.9f, 12.0f, 19.0f, 20.0f, deep, 9.0f);
    pc_put(out, &n, PT_TOWER, 0, -12.0f, 12.0f, 19.0f, 20.0f, 9.0f, 12.0f);
    pc_pad(out, &n, 0.0f, 22.0f, 0.0f, 1.3f);

    /* 2 Corner: round the end of a long block. A ledge at the turn, posts to hook */
    pc_put(out, &n, PT_TOWER, 2, 4.5f, 14.0f, 30.0f, 48.5f, deep, 14.0f);
    pc_pad(out, &n, 1.0f, 50.0f, 1.0f, 1.6f);
    pc_put(out, &n, PT_MAST, 2, 9.0f, 9.8f, 56.0f, 56.8f, deep, 12.0f);

    /* 3 Tunnel: a low ceiling over two gaps. The roof is the other way */
    pc_put(out, &n, PT_FRAME, 3, 25.5f, 40.0f, 50.6f, 51.0f, deep, 5.6f);
    pc_put(out, &n, PT_FRAME, 3, 25.5f, 40.0f, 55.0f, 55.4f, deep, 5.6f);
    pc_put(out, &n, PT_TRIM, 3, 25.5f, 40.0f, 50.6f, 55.4f, 5.6f, 6.2f);
    pc_put(out, &n, PT_BRIDGE, 1, 27.0f, 30.0f, 51.0f, 55.0f, 1.2f, 2.0f);
    pc_put(out, &n, PT_BRIDGE, 1, 34.5f, 38.5f, 51.0f, 55.0f, 1.2f, 2.0f);

    /* 4 Shaft: in at the bottom, out over the far wall at the top. A ledge over the door, a beam to hook */
    pc_put(out, &n, PT_TOWER, 4, 42.3f, 43.3f, 55.5f, 61.0f, deep, 20.0f);
    pc_put(out, &n, PT_TOWER, 4, 46.7f, 47.7f, 55.5f, 61.0f, deep, 20.0f);
    pc_put(out, &n, PT_TOWER, 4, 43.3f, 46.7f, 55.5f, 56.0f, 6.0f, 20.0f);
    pc_put(out, &n, PT_TOWER, 4, 43.3f, 46.7f, 61.0f, 62.0f, deep, 15.0f);
    pc_put(out, &n, PT_TOWER, 4, 43.3f, 46.7f, 55.5f, 56.0f, deep, 1.2f); /* No pocket under its floor */
    pc_put(out, &n, PT_BRIDGE, 1, 43.3f, 46.7f, 55.5f, 61.0f, 1.2f, 2.0f);
    pc_put(out, &n, PT_BRIDGE, 1, 43.3f, 46.7f, 56.0f, 57.3f, 6.6f, 7.2f);
    pc_put(out, &n, PT_FRAME, 1, 42.3f, 47.7f, 60.0f, 60.8f, 22.0f, 22.8f);

    /* 5 Kicks: two walls and nothing between them */
    pc_put(out, &n, PT_TOWER, 0, 23.0f, 40.5f, 61.4f, 62.4f, 10.0f, 25.0f);
    pc_put(out, &n, PT_TOWER, 0, 23.0f, 40.5f, 66.6f, 67.6f, 10.0f, 25.0f);
    for (i = 0; i < 4; ++i) { /* What they stand on */
        const float x = i & 1 ? 39.5f : 23.0f, y = i & 2 ? 66.6f : 61.4f;
        pc_put(out, &n, PT_MAST, 0, x, x + 1.0f, y, y + 1.0f, deep, 10.0f);
    }

    /* 6 Rings: only hooks lead over: 95 m, more than a full tank of the Nimble preset. Boards high above, left and right
       of the way, too tall to get on top of them */
    for (i = 0; i < PC_RINGS; ++i) {
        const float x = pc_ring_x[i], y = PC_RING_Y(i), out_y = i & 1 ? y - 1.8f : y + 1.0f;
        pc_put(out, &n, PT_FRAME, 1, x, x + 0.8f, y - 1.0f, y + 1.0f, PC_RING_LOW, PC_RING_LOW + 20.0f);
        pc_put(out, &n, PT_MAST, 2, x, x + 0.8f, out_y, out_y + 0.8f, deep, PC_RING_LOW + 20.0f);
    }

    /* 7 Finish: small steps down, or one jump and a hook on the tower */
    pc_pad(out, &n, -84.0f, 55.5f, 16.0f, 1.1f);
    pc_pad(out, &n, -79.0f, 48.0f, 13.5f, 1.1f);
    pc_pad(out, &n, -83.0f, 41.0f, 11.0f, 1.1f);
    pc_put(out, &n, PT_MAST, 4, -89.5f, -88.0f, 44.0f, 45.5f, deep, 24.0f);
    return n;
}

/* ---- A run ------------------------------------------------------------------------------- */

typedef enum pc_event { PC_REACHED = 1 << 0, PC_FELL = 1 << 1, PC_FINISHED = 1 << 2, PC_BEST = 1 << 3 } pc_event_t;

typedef struct pc_run {
    int   at;             /* Last platform reached */
    int   falls;
    int   running;        /* The clock runs: from leaving the start until standing on the finish */
    float time, split;    /* s; split: since the last platform */
    float best;           /* 0 = none yet. Kept by pc_restart() */
} pc_run_t;

static inline void pc_restart(pc_run_t* r) {
    const float best = r->best;
    memset(r, 0, sizeof(*r));
    r->best = best;
}

/* Is a standing player on platform i? Feet in the local frame. */
static inline int pc_on(int i, const float feet[3]) {
    const pc_spot_t* s = &pc_spots[i];
    return fabsf(feet[0] - s->pos[0]) < s->half[0] + 0.4f && fabsf(feet[1] - s->pos[1]) < s->half[1] + 0.4f && fabsf(feet[2] - s->pos[2]) < 0.6f;
}

/* Once per frame, with the lowest the feet have been in it. Platforms count only in their order and only standing on them. After PC_FELL put the player on pc_spots[r->at]. */
static inline int pc_update(pc_run_t* r, const float feet[3], int on_ground, float dt) {
    int events = 0;
    if (r->at == PC_SPOTS - 1) return pc_in_lava(feet[2]) ? PC_FELL : 0; /* Done; pc_restart() begins again */
    if (!r->running && r->at == 0 && r->time <= 0.0f && !pc_on(0, feet)) r->running = 1;
    if (r->running) {
        r->time += dt;
        r->split += dt;
    }
    if (pc_in_lava(feet[2])) {
        r->falls++;
        return PC_FELL;
    }
    if (on_ground && pc_on(r->at + 1, feet)) {
        r->at++;
        r->split = 0.0f;
        events |= PC_REACHED;
        if (r->at == PC_SPOTS - 1) {
            r->running = 0;
            events |= PC_FINISHED;
            if (r->best <= 0.0f || r->time < r->best) {
                r->best = r->time;
                events |= PC_BEST;
            }
        }
    }
    return events;
}

#ifdef __cplusplus
}
#endif

#endif /* PRACTICE_COURSE_H */
