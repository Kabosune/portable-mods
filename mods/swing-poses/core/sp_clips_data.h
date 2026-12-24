// SPDX-License-Identifier: MIT
/* sp_clips_data.h - The baked clips. Private to swing_poses.c. */
#ifndef SP_CLIPS_DATA_H
#define SP_CLIPS_DATA_H

#include "swing_poses.h"

#include <stdint.h>

/* per key: x y z w of every joint (/ 32767), the hips' move x y z and the grip left, right (/ 8192) */
enum { SP_KEY_VALUES = SP_JOINTS * 4 + 5 };

typedef struct sp_clip_data {
    const char* name;
    float seconds;
    sp_clip_kind_t kind;
    int holds, floor, first, keys;
} sp_clip_data_t;

extern const sp_clip_data_t sp_clip_data[SP_CLIPS];
extern const int16_t sp_clip_key[][SP_KEY_VALUES];

#endif /* SP_CLIPS_DATA_H */
