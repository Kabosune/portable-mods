// SPDX-License-Identifier: MIT
/*
 * courier.h - A character to show the poses on, and to use: a courier in a round helmet, with a scarf and a parcel bag.
 * Its own movement on foot (standing, walking, running, short jumps), a scarf and a bag that swing, and its shape as a
 * list of rounded cones, so that any renderer can draw it. Axes and units: ../core/swing_poses.h.
 */
#ifndef COURIER_H
#define COURIER_H

#include "../core/swing_poses.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A rounded cone from a to b. */
typedef struct courier_part {
    float a[3], ra, b[3], rb;
    float side[3], flat;       /* flat: how many times wider along side than it is thick; 1 = round */
    float color[3], glow;
} courier_part_t;

enum { COURIER_PARTS = 128, SCARF_POINTS = 8, SCARVES = 2 };

/* Plain data without pointers. */
typedef struct courier {
    double phase;              /* of the walk, 0..1 */
    float  speed, air, breath, still, fall, dip, dip_v, lean, lean_v, flutter, fly;
    int    down, scarf_ready;
    float  scarf[SCARVES][SCARF_POINTS][3], scarf_v[SCARVES][SCARF_POINTS][3];
    float  bag[3], bag_v[3], chest[3], chest_v[3];
    sp_pose_t last;
} courier_t;

void courier_init(courier_t* courier);

/* On its feet: good as sp_input_t.base. ground: how far the ground is below the feet. A dt that is not a positive number gives
 * the last pose again. */
void courier_pose(courier_t* courier, const sp_skeleton_t* skeleton, const float velocity[3], int on_ground, float ground, float dt_sec, sp_pose_t* out);

/* The scarf and the bag, after sp_step(). */
void courier_scarf(courier_t* courier, const sp_output_t* body, const float velocity[3], float dt_sec);

int  courier_parts(const courier_t* courier, const sp_output_t* body, courier_part_t* out); /* how many; at most COURIER_PARTS */

#ifdef __cplusplus
}
#endif

#endif /* COURIER_H */
