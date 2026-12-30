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

static int hat_bits(float v) { /* a d-pad on one axis: eight steps clockwise from up at -1; anything else is "not pressed" */
    static const int BITS[8] = { 1, 1 | 8, 8, 8 | 2, 2, 2 | 4, 4, 4 | 1 };
    return isfinite(v) && v >= -1.01f && v <= 1.01f && v != 0 ? BITS[(int)((fminf(fmaxf(v, -1), 1) + 1) * 3.5f + 0.5f) & 7] : 0;
}

void pad_read(const pad_report_t* r, pad_raw_t* out) {
    memset(out, 0, sizeof *out);
    out->connected = r->connected != 0;
    out->a_button = r->nintendo ? PAD_EAST : PAD_SOUTH;
    int axes = r->axes < 0 ? 0 : r->axes > 12 ? 12 : r->axes, buttons = r->buttons < 0 ? 0 : r->buttons > 20 ? 20 : r->buttons;
    int hat = 0;
    if (r->layout == PAD_XPAD && axes >= 8) {
        static const int AXIS[4] = { 0, 1, 3, 4 }, BUTTON[8] = { 0, 1, 2, 3, PAD_L, 5, PAD_BACK, PAD_START };
        for (int i = 0; i < 4; i++) {
            out->axis[i] = r->axis[AXIS[i]];
        }
        for (int i = 0; i < 8 && i < buttons; i++) {
            out->button[BUTTON[i]] = r->button[i];
        }
        out->button[PAD_LT] = (whole(r->axis[2]) + 1) / 2; /* half way until it is touched for the first time: pad_step waits */
        out->button[PAD_RT] = (whole(r->axis[5]) + 1) / 2;
        hat = (r->axis[7] < -0.5f ? 1 : 0) | (r->axis[7] > 0.5f ? 2 : 0) | (r->axis[6] < -0.5f ? 4 : 0) | (r->axis[6] > 0.5f ? 8 : 0);
    } else if (r->layout == PAD_SONY && axes >= 6) {
        static const int AXIS[4] = { 0, 1, 2, 5 }, BUTTON[4] = { 2, 0, 1, 3 };
        for (int i = 0; i < 4; i++) {
            out->axis[i] = r->axis[AXIS[i]];
        }
        for (int i = 0; i < 10 && i < buttons; i++) {
            out->button[i < 4 ? BUTTON[i] : i] = r->button[i];
        }
        hat = axes > 9 ? hat_bits(r->axis[9]) : 0;
    } else {
        for (int i = 0; i < PAD_AXES && i < axes; i++) {
            out->axis[i] = r->axis[i];
        }
        for (int i = 0; i < PAD_BUTTONS && i < buttons; i++) {
            out->button[i] = r->button[i];
        }
    }
    for (int i = 0; i < 4; i++) {
        if (hat >> i & 1) {
            out->button[PAD_UP + i] = 1;
        }
    }
}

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
    if (isfinite(raw->button[PAD_RT]) && trigger < FIRE_OFF) {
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
    out->confirm = out->jump = pressed >> (raw->a_button == PAD_EAST ? PAD_EAST : PAD_SOUTH) & 1;
    out->cancel = pressed >> (raw->a_button == PAD_EAST ? PAD_SOUTH : PAD_EAST) & 1;
    out->toggle = l && pressed >> PAD_RIGHT & 1;
    out->camera = l && pressed >> PAD_LEFT & 1;
    out->menu = pressed >> PAD_START & 1;
    out->restart = pressed >> PAD_BACK & 1;

    out->stick_right = pad_stick_axis(raw->axis[0]);
    out->stick_forward = -pad_stick_axis(raw->axis[1]);

    int nav = (down >> PAD_UP & 15) | (out->stick_forward > 0.5f ? 1 : 0) | (out->stick_forward < -0.5f ? 2 : 0) |
              (out->stick_right < -0.5f ? 4 : 0) | (out->stick_right > 0.5f ? 8 : 0);
    s->held = nav && nav == s->nav && isfinite(dt) ? s->held + fminf(fmaxf(dt, 0), 0.1f) : 0;
    out->nav = nav & ~s->nav;
    if (s->held > 0.45f) {
        out->nav = nav;
        s->held -= 0.09f;
    }
    s->nav = nav;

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
