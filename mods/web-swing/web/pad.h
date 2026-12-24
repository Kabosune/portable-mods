// SPDX-License-Identifier: GPL-3.0-only
/*
 * pad.h - From a gamepad's raw axes and buttons to what the page does with them. No browser and no swing in here:
 * main.js hands over the Gamepad API's numbers (standard mapping), page.c fills ws_input_t from the answer.
 * Layout: Web Shooters'. ZR / RT / R2 shoots, L + d-pad right puts them on, L + d-pad left is the swing camera, A jumps.
 */
#ifndef PAD_H
#define PAD_H

enum { PAD_AXES = 4, PAD_BUTTONS = 17 };
enum { /* the standard mapping's numbers */
    PAD_SOUTH = 0, PAD_EAST = 1, PAD_L = 4, PAD_LT = 6, PAD_RT = 7, PAD_BACK = 8, PAD_START = 9,
    PAD_UP = 12, PAD_DOWN = 13, PAD_LEFT = 14, PAD_RIGHT = 15
};

typedef struct pad_raw {
    int   connected;
    int   a_button;            /* where the button marked A is: PAD_SOUTH, or PAD_EAST on Nintendo's */
    float axis[PAD_AXES];      /* left x, y, right x, y; down and right > 0 */
    float button[PAD_BUTTONS]; /* 0..1 */
} pad_raw_t;

typedef struct pad_settings {
    float look_speed;          /* 1 = 200 degrees a second to the side */
    int   invert_y;
} pad_settings_t;

typedef struct pad_state {
    int connected, armed, fire, down;
} pad_state_t;

typedef struct pad_out {
    float stick_right, stick_forward; /* -1..1, for ws_input_t */
    float look_right, look_up;        /* radians, for this frame */
    int   fire;                       /* held */
    int   jump, toggle, camera, menu, restart; /* went down on this frame */
    int   used;                       /* anything beyond the dead zones: the player has the pad in hand */
    int   unplugged;                  /* it was there on the last frame */
} pad_out_t;

float pad_stick_axis(float raw); /* Web Shooters' dead zone: 10 % on each axis, the rest stretched to 0..1 */
void  pad_step(const pad_settings_t* settings, const pad_raw_t* raw, float dt, pad_state_t* state, pad_out_t* out);

#endif /* PAD_H */
