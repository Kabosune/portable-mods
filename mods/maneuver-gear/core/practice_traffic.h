// SPDX-License-Identifier: MIT
/*
 * practice_traffic.h - Simple traffic for the practice town: cars and vans on four rounds through its streets, to be hooked.
 * Where each one is depends on the time alone, so there is nothing to keep. Same local frame as practice_town.h.
 */
#ifndef PRACTICE_TRAFFIC_H
#define PRACTICE_TRAFFIC_H

#include "gear_moves.h"

#include <math.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { PV_ROUNDS = 4, PV_PER_ROUND = 10, PV_COUNT = PV_ROUNDS * PV_PER_ROUND };

#define PV_SPEED  20.0f   /* m/s, all of them, so that none ever runs into another */
#define PV_NORTH  223.5f  /* Each round goes north, left, south and left again, on the right-hand lane */
#define PV_SOUTH  -229.5f
#define PV_WIDE   120.0f
#define PV_CORNER 14.0f
#define PV_ARC    (1.57079633f * PV_CORNER)
#define PV_LONG   (2.0f * (PV_WIDE + PV_NORTH - PV_SOUTH) - 8.0f * PV_CORNER + 4.0f * PV_ARC) /* m once round */

/* i: 0 to PV_COUNT - 1. t: s, from any start */
static inline void pv_vehicle(int i, float t, gm_vehicle_t* out) {
    const int round = i / PV_PER_ROUND, van = i % 3 == 2;
    const float east = 4.0f + 112.0f * (float)(round - 1); /* Its northbound lane */
    const float up = PV_NORTH - PV_SOUTH - 2.0f * PV_CORNER, left = PV_WIDE - 2.0f * PV_CORNER;
    const float side[4] = {up, left, up, left};
    float at = fmodf(PV_SPEED * fmodf(t, PV_LONG / PV_SPEED) + PV_LONG * ((float)(i % PV_PER_ROUND) / (float)PV_PER_ROUND + 0.05f * (float)(round % 2)), PV_LONG);
    float x = east, y = PV_SOUTH + PV_CORNER, yaw = 0.0f;
    int k;
    if (at < 0.0f) at += PV_LONG;
    for (k = 0; k < 4; ++k) { /* A straight, then a corner to the left */
        const float straight = fminf(at, side[k]), turn = 1.57079633f * (float)k;
        x -= sinf(turn) * straight;
        y += cosf(turn) * straight;
        yaw = turn;
        at -= straight;
        if (at <= 0.0f) break;
        {
            const float arc = fminf(at, PV_ARC) / PV_CORNER;
            x += PV_CORNER * (-cosf(turn) + cosf(turn + arc));
            y += PV_CORNER * (-sinf(turn) + sinf(turn + arc));
            yaw = turn + arc;
            at -= arc * PV_CORNER;
        }
        if (at <= 1e-4f) break;
    }
    memset(out, 0, sizeof(*out));
    out->id = i + 1;
    out->pos[0] = x;
    out->pos[1] = y;
    out->yaw = yaw;
    out->half[0] = van ? 1.05f : 0.95f;
    out->half[1] = van ? 2.9f : 2.2f;
    out->half[2] = van ? 1.25f : 0.75f;
    out->vel[0] = -sinf(yaw) * PV_SPEED;
    out->vel[1] = cosf(yaw) * PV_SPEED;
}

#ifdef __cplusplus
}
#endif

#endif /* PRACTICE_TRAFFIC_H */
