// SPDX-License-Identifier: GPL-3.0-only
/* pad.c - See pad.h. */
#include "pad.h"

#include <math.h>
#include <string.h>

#define LOOK_DEAD 0.12f
#define LOOK_YAW   3.4907f /* rad/s at full tilt */
#define LOOK_PITCH 2.2689f
/* a trigger is a long way: on at one point, off at a lower one, so that a finger that trembles doesn't drop the web */
#define FIRE_ON  0.35f
#define FIRE_OFF 0.20f

static float whole(float v) { return isfinite(v) ? fminf(fmaxf(v, -1), 1) : 0; }

float pad_stick_axis(float raw) {
    float v = whole(raw), a = fabsf(v);
    a = a < 0.1f ? 0 : (a - 0.1f) / 0.9f;
    return v < 0 ? -a : a;
}

void pad_step(const pad_settings_t* set, const pad_raw_t* raw, float dt, pad_state_t* s, pad_out_t* out) {
    memset(out, 0, sizeof *out);
    if (!raw->connected) { /* everything lets go at once: also the web */
        out->unplugged = s->connected;
        memset(s, 0, sizeof *s);
        return;
    }
    float trigger = whole(raw->button[PAD_RT]);
    if (!s->connected) { /* what is held while it is plugged in doesn't count as pressed */
        s->connected = 1;
        s->down = ~0;
    }
    if (trigger < FIRE_OFF) {
        s->armed = 1;
    }
    s->fire = s->armed && trigger >= (s->fire ? FIRE_OFF : FIRE_ON);
    out->fire = s->fire;

    int down = 0;
    for (int i = 0; i < PAD_BUTTONS; i++) {
        down |= whole(raw->button[i]) > 0.5f ? 1 << i : 0;
    }
    int pressed = down & ~s->down, l = down >> PAD_L & 1;
    s->down = down;
    out->jump = pressed >> (raw->a_button == PAD_EAST ? PAD_EAST : PAD_SOUTH) & 1;
    out->toggle = l && pressed >> PAD_RIGHT & 1;
    out->camera = l && pressed >> PAD_LEFT & 1;
    out->menu = pressed >> PAD_START & 1;
    out->restart = pressed >> PAD_BACK & 1;

    out->stick_right = pad_stick_axis(raw->axis[0]);
    out->stick_forward = -pad_stick_axis(raw->axis[1]);

    /* looking: a round dead zone, a finer middle, and an angle for the time that has passed, not for the frame */
    float x = whole(raw->axis[2]), y = whole(raw->axis[3]), l2 = sqrtf(x * x + y * y);
    if (l2 > LOOK_DEAD && isfinite(dt) && dt > 0) {
        float k = fminf((l2 - LOOK_DEAD) / (1 - LOOK_DEAD), 1);
        float speed = k * (0.35f + 0.65f * k) / l2 * (isfinite(set->look_speed) ? set->look_speed : 1) * fminf(dt, 0.1f);
        out->look_right = x * speed * LOOK_YAW;
        out->look_up = (set->invert_y ? y : -y) * speed * LOOK_PITCH;
    }
    out->used = down || out->fire || out->stick_right != 0 || out->stick_forward != 0 || l2 > LOOK_DEAD * 2;
}
