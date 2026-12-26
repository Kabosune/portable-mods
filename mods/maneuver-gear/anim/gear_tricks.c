// SPDX-License-Identifier: MIT
/* gear_tricks.c - see gear_tricks.h. The picking comes from Web Swing (MIT, Copyright (c) 2026 Web Swing contributors). */

#include "gear_tricks.h"
#include "../../swing-poses/core/sp_clips.h"

#include <math.h>
#include <stddef.h>

typedef struct gk_set { int count, clip[6]; } gk_set_t;

static const gk_set_t k_tricks[GK_PLACES] = {
    [GK_START] = { 3, { SP_RECLINE_MIDAIR, SP_QUICK_FRONT_PIKE, SP_QUICK_SIDE_TUCK } },
    [GK_BACK]  = { 2, { SP_QUICK_FRONT_PIKE, SP_QUICK_SIDE_TUCK } },
    [GK_MID]   = { 4, { SP_BARREL_ROLL_FLAT, SP_LEAP_LONG_REACH, SP_SPIN_SHOE_GRAB, SP_QUICK_SCREW } },
    [GK_LOW]   = { 4, { SP_QUICK_BACK_TUCK, SP_QUICK_SIDE_TUCK, SP_QUICK_FRONT_PIKE, SP_QUICK_SCREW } },
    [GK_HIGH]  = { 6, { SP_QUICK_BACK_TUCK, SP_QUICK_BACK_SPLIT, SP_QUICK_BACK_TWIST, SP_QUICK_SCREW, SP_FLIP_FRONT_SCISSOR, SP_CARTWHEEL_SPLIT } },
    [GK_TOP]   = { 4, { SP_FLIP_BACK_STRAIGHT, SP_FLIP_BACK_KICK_TUCK, SP_FLIP_BACK_TWO_TWISTS, SP_FLIP_BACK_DOUBLE_TUCK } },
};

float gk_arc(const float hook[3], const float body[3], const float dir[3]) {
    const float size = hypotf(dir[0], dir[1]);
    const float ahead = size > 1e-4f ? ((hook[0] - body[0]) * dir[0] + (hook[1] - body[1]) * dir[1]) / size : 0.0f;
    const float arc = atan2f(-ahead, hook[2] - body[2]) * 57.2957795f;
    return isfinite(arc) ? arc : 0.0f;
}

gk_place_t gk_place(float arc, float ground_gap) {
    if (arc > 67.0f) return GK_TOP;
    if (arc > 22.0f) return ground_gap < 5.0f ? GK_LOW : GK_HIGH;
    if (arc > -22.0f) return GK_MID;
    if (arc > -67.0f) return GK_BACK;
    return GK_START;
}

int gk_count(gk_place_t place) { return (int)place >= 0 && place < GK_PLACES ? k_tricks[place].count : 0; }
int gk_clip(gk_place_t place, int i) { return i >= 0 && i < gk_count(place) ? k_tricks[place].clip[i] : -1; }

int gk_deal(gk_deck_t* deck, gk_place_t place, uint32_t random) {
    const int n = gk_count(place);
    int round, i, left;
    if (!deck || !n) return -1;
    for (round = 0; round < 2; ++round) {
        int fits = 0;
        left = 0;
        for (i = 0; i < n; ++i) {
            if (deck->dealt[place] >> i & 1u) continue;
            ++left;
            fits += k_tricks[place].clip[i] + 1 != deck->last;
        }
        if (fits) {
            int k = (int)(random % (uint32_t)fits);
            for (i = 0; i < n; ++i) {
                if ((deck->dealt[place] >> i & 1u) || k_tricks[place].clip[i] + 1 == deck->last || k-- > 0) continue;
                deck->dealt[place] |= 1u << i;
                if (left == 1) deck->dealt[place] = 0u; /* The deck is empty: shuffle */
                deck->last = k_tricks[place].clip[i] + 1;
                return k_tricks[place].clip[i];
            }
        }
        deck->dealt[place] = 0u; /* Only the one just shown is left. A fresh deck has others */
    }
    return -1;
}
