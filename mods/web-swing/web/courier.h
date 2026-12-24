// SPDX-License-Identifier: GPL-3.0-only
/*
 * courier.h - The test page's own character: how it stands, walks and jumps on its feet (the host's animation, which
 * web_swing_anim blends from and to), and the rounded shapes it is drawn with. Made up for this page.
 */
#ifndef COURIER_H
#define COURIER_H

#include "../anim/web_swing_anim.h"

/* a rounded cone from a to b, drawn by main.js: 16 floats */
typedef struct part {
    float a[3], ra, b[3], rb;
    float side[3], flat;       /* flat: how much wider along side; 1 = round; below 0: the ends are cut off flat */
    float color[3], glow;
} part_t;

enum { COURIER_PARTS = 128, SCARF_POINTS = 8, SCARVES = 2 };

typedef struct courier {
    double phase;              /* of the walk, 0..1 */
    float  speed, air, breath, still, fall, dip, dip_v, lean, lean_v, flutter, fly;
    int    down, scarf_ready;
    float  scarf[SCARVES][SCARF_POINTS][3], scarf_v[SCARVES][SCARF_POINTS][3];
    float  bag[3], bag_v[3], chest[3], chest_v[3];
} courier_t;

void courier_pose(courier_t* c, const wsa_skeleton_t* k, const float vel[3], int on_ground, float ground, float dt, wsa_host_pose_t* out); /* ground: how far below, m */
void courier_scarf(courier_t* c, const wsa_output_t* body, const float vel[3], float dt);
int  courier_parts(const courier_t* c, const wsa_output_t* body, part_t* out); /* at most COURIER_PARTS */

#endif /* COURIER_H */
