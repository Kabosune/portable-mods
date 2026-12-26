/*
 * qm_stick.h - Tells a deliberate new stick direction from a held or wandering stick (header-only, pure C11).
 *
 * A keyboard lurch needs a fresh key press. qm_stick_press_step() gives an analog stick the same event: it returns
 * 1 on the sample where the player flicks out from the centre, or snaps to a clearly different direction. Feed that
 * into qm_input_t.move_press (+1, and -1 on every other tick) with the stick as the wish; the lurch itself is unchanged.
 *
 * Call it once per input sample, on the raw stick. Zero the state to start over: the first sample is then only adopted.
 */
#ifndef QM_STICK_H
#define QM_STICK_H

#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

#define QM_STICK_PRESS      0.60f  /* Tilt that counts as pressed */
#define QM_STICK_RELEASE    0.30f  /* Back inside this, the next push is a new press */
#define QM_STICK_SNAP_RAD   0.785f /* 45 degrees away from the followed direction starts a snap */
#define QM_STICK_FOLLOW     6.283f /* rad/s: turning slower than one turn per second is never a snap */
#define QM_STICK_STILL_RAD  0.175f /* A snap has arrived once it stays within 10 degrees... */
#define QM_STICK_STILL_SEC  0.012f /* ...for this long */
#define QM_STICK_SWING_SEC  0.050f /* ...or has been swinging for this long */

typedef struct qm_stick_press {
    int   known;      /* 0 = the next sample is adopted without a press */
    int   pressed;
    int   snapping;
    float dir;        /* Followed direction (rad); trails the stick at QM_STICK_FOLLOW */
    float still_dir;
    float still_sec;
    float swing_sec;
} qm_stick_press_t;

static inline float qm_stick_angle(float from, float to) {
    float d = to - from;
    if (d > 3.14159265f) d -= 6.28318531f;
    if (d < -3.14159265f) d += 6.28318531f;
    return d;
}

static inline int qm_stick_press_step(qm_stick_press_t* s, float x, float y, float dt) {
    const float tilt = hypotf(x, y);
    if (!isfinite(tilt) || !(dt > 0.0f)) return 0;
    const float now = tilt > 0.0f ? atan2f(y, x) : 0.0f;

    if (!s->known || tilt <= QM_STICK_RELEASE) {
        s->pressed = !s->known && tilt > QM_STICK_RELEASE;
        s->known = 1;
        s->snapping = 0;
        s->dir = now;
        return 0;
    }
    if (!s->pressed) {
        if (tilt < QM_STICK_PRESS) return 0;
        s->pressed = 1;
        s->dir = now;
        return 1;
    }

    if (!s->snapping) {
        const float off = qm_stick_angle(s->dir, now);
        const float follow = QM_STICK_FOLLOW * dt;
        s->dir = fabsf(off) <= follow ? now : qm_stick_angle(0.0f, s->dir + (off > 0.0f ? follow : -follow));
    }
    if (tilt < QM_STICK_PRESS || fabsf(qm_stick_angle(s->dir, now)) < QM_STICK_SNAP_RAD) {
        s->snapping = 0;
        return 0;
    }
    if (!s->snapping) {
        s->snapping = 1;
        s->still_dir = now;
        s->still_sec = s->swing_sec = 0.0f;
        return 0;
    }
    /* Wait for the stick to arrive, so the lurch goes where the snap ends and not where it was first noticed */
    s->swing_sec += dt;
    if (fabsf(qm_stick_angle(s->still_dir, now)) > QM_STICK_STILL_RAD) {
        s->still_dir = now;
        s->still_sec = 0.0f;
    } else {
        s->still_sec += dt;
    }
    if (s->still_sec < QM_STICK_STILL_SEC && s->swing_sec < QM_STICK_SWING_SEC) return 0;
    s->snapping = 0;
    s->dir = now;
    return 1;
}

#ifdef __cplusplus
}
#endif

#endif /* QM_STICK_H */
