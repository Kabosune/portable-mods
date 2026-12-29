// SPDX-License-Identifier: GPL-3.0-only
// Every clip the web shooters can play. The ids are those of dreddsy's GTA-6-Webshooters (converter/clips.py, commit 59bf974,
// GPL-3.0); the movement is our own (tools/anim/poses.py). X(id, length in s, loops). The lengths are ours too, except the
// two swing performances (4.2 and 3.7 s), which the original's script writes down. WebOut.clip_loop has the last word on looping.
#pragma once

#define WEB_CLIPS(X) \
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
    /* Sliding on the ground, by the direction of the slide; ...t = with a twist. f_ = the original's second set */ \
    X(m_fast, 1.0f, 0) X(m_left, 1.0f, 0) X(m_right, 1.0f, 0) X(m_back, 1.0f, 0) X(m_leftt, 1.0f, 0) \
    X(m_rightt, 1.0f, 0) X(f_fast, 1.0f, 0) X(f_left, 1.0f, 0) X(f_right, 1.0f, 0) X(f_back, 1.0f, 0) \
    X(f_leftt, 1.0f, 0) X(f_rightt, 1.0f, 0)

typedef enum {
#define X(id, seconds, loops) WEB_CLIP_##id,
    WEB_CLIPS(X)
#undef X
    WEB_CLIP_COUNT
} WebClip;
