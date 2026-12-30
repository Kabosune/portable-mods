// SPDX-License-Identifier: GPL-3.0-only
/*
 * wsa_clips.h - Every clip of the animation layer, from src/clips.h of Web Shooters (see SOURCE.txt).
 * The ids are those of dreddsy's GTA-6-Webshooters; the movement is Web Shooters' own (tools/poses.py).
 * X(id, length in seconds, loops). Private: hosts read web_swing_anim.h.
 */
#ifndef WSA_CLIPS_H
#define WSA_CLIPS_H

#include <stdint.h>

#define WSA_CLIPS(X) \
    /* One hand, arc places 1 to 5 (start, going down, bottom, going up, end); l / r = leaning left / right. The performance is 4.2 s, as in the script */ \
    X(a1, 4.2f, 1) X(a2, 4.2f, 1) X(a3, 4.2f, 1) X(a4, 4.2f, 1) X(a5, 4.2f, 1) \
    X(a1l, 4.2f, 1) X(a2l, 4.2f, 1) X(a3l, 4.2f, 1) X(a4l, 4.2f, 1) X(a5l, 4.2f, 1) \
    X(a1r, 4.2f, 1) X(a2r, 4.2f, 1) X(a3r, 4.2f, 1) X(a4r, 4.2f, 1) X(a5r, 4.2f, 1) \
    /* Two hands, 3.7 s */ \
    X(b1, 3.7f, 1) X(b2, 3.7f, 1) X(b3, 3.7f, 1) X(b4, 3.7f, 1) X(b5, 3.7f, 1) \
    X(b1l, 3.7f, 1) X(b2l, 3.7f, 1) X(b3l, 3.7f, 1) X(b4l, 3.7f, 1) X(b5l, 3.7f, 1) \
    X(b1r, 3.7f, 1) X(b2r, 3.7f, 1) X(b3r, 3.7f, 1) X(b4r, 3.7f, 1) X(b5r, 3.7f, 1) \
    /* Throwing the web: up / down, one hand / two; castskid = thrown while sliding; equip = putting the web shooters on */ \
    X(up1, 0.5f, 0) X(down1, 0.5f, 0) X(up2, 0.5f, 0) X(down2, 0.5f, 0) X(castskid, 0.8f, 0) \
    X(equip, 1.4f, 0) \
    /* Low over the ground: flat with the legs up; hanging still; ground arcs, web on the left / right */ \
    X(low, 4.2f, 1) X(hang, 3.2f, 1) X(gl1, 1.0f, 1) X(gl2, 1.0f, 1) X(gl3, 1.0f, 1) \
    X(gl4, 1.0f, 1) X(gr1, 1.0f, 1) X(gr2, 1.0f, 1) X(gr3, 1.0f, 1) X(gr4, 1.0f, 1) \
    /* Letting go, by the place on the arc: 0, -45, -90, on the ground, 45 (three), 90 (two) */ \
    X(r0, 1.3f, 0) X(rm45, 1.2f, 0) X(rm90, 1.2f, 0) X(rground, 1.1f, 0) X(r45, 1.4f, 0) \
    X(r45b, 1.5f, 0) X(r45c, 1.5f, 0) X(r90, 1.6f, 0) X(r90b, 1.6f, 0) \
    /* In the air */ \
    X(fallinto, 1.1f, 0) X(fallloop, 2.4f, 1) X(freefall, 1.6f, 1) X(wall, 0.6f, 0) \
    /* Sliding on the ground, by the direction of the slide; ...t = with a twist. f_ = the original's second set, for bodies under 1.45 m */ \
    X(m_fast, 1.0f, 0) X(m_left, 1.0f, 0) X(m_right, 1.0f, 0) X(m_back, 1.0f, 0) X(m_leftt, 1.0f, 0) \
    X(m_rightt, 1.0f, 0) X(f_fast, 1.0f, 0) X(f_left, 1.0f, 0) X(f_right, 1.0f, 0) X(f_back, 1.0f, 0) \
    X(f_leftt, 1.0f, 0) X(f_rightt, 1.0f, 0) \
    /* The one pose of Animations: Minimal. The swing never asks for it; the player puts it in place of all the others */ \
    X(calm, 4.0f, 1)

typedef enum wsa_clip {
#define X(id, seconds, loops) WSA_CLIP_##id,
    WSA_CLIPS(X)
#undef X
    WSA_CLIP_COUNT
} wsa_clip_t;

/* joints * 4 (x, y, z, w; 32767 = 1), the hips' offset in hip heights, the fists left and right (8192 = 1) */
#define WSA_KEY_VALUES (20 * 4 + 3 + 2)
typedef struct wsa_clip_data { uint16_t first, keys; uint8_t loops, upper; } wsa_clip_data_t;

extern const wsa_clip_data_t wsa_clip_data[WSA_CLIP_COUNT];
extern const int16_t wsa_clip_key[][WSA_KEY_VALUES];

#endif /* WSA_CLIPS_H */
