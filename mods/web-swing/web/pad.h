// SPDX-License-Identifier: GPL-3.0-only
/*
 * pad.h - From a gamepad's raw axes and buttons to what the page does with them. No browser and no swing in here:
 * main.js hands over the Gamepad API's numbers, pad_read() puts them in the standard mapping's order, and page.c fills
 * ws_input_t from what pad_step() answers.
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

/* What the browser reports. Most say "standard"; Firefox passes some pads through as their driver numbers them. */
typedef enum pad_layout {
    PAD_STANDARD,
    PAD_XPAD,       /* Linux' xpad driver: 8 axes (triggers 2 and 5 from -1 to 1, d-pad 6 and 7), 11 buttons */
    PAD_SONY,       /* DualShock 4 / DualSense as plain HID: right stick 2 and 5, d-pad on axis 9, square first */
    PAD_UNKNOWN     /* read like the standard one, without a guess at triggers on axes */
} pad_layout_t;
typedef struct pad_report {
    int   connected, layout, nintendo, axes, buttons;
    float axis[12];
    float button[20];
} pad_report_t;

typedef struct pad_settings {
    float look_speed;          /* 1 = 200 degrees a second to the side */
    int   invert_y;
} pad_settings_t;

typedef struct pad_state {
    int   connected, armed, fire, down, nav;
    float held;                /* seconds the menu direction has been held */
} pad_state_t;

typedef struct pad_out {
    float stick_right, stick_forward; /* -1..1, for ws_input_t */
    float look_right, look_up;        /* radians, for this frame */
    int   fire;                       /* held */
    int   jump, toggle, camera, menu, restart; /* went down on this frame */
    int   confirm, cancel;     /* the same buttons, for the settings */
    int   nav;                 /* 1 up, 2 down, 4 left, 8 right: on the press, then repeating */
    int   used;                       /* anything beyond the dead zones: the player has the pad in hand */
    int   unplugged;                  /* it was there on the last frame */
} pad_out_t;

void  pad_read(const pad_report_t* report, pad_raw_t* out);
float pad_stick_axis(float raw); /* Web Shooters' dead zone: 10 % on each axis, the rest stretched to 0..1 */
void  pad_step(const pad_settings_t* settings, const pad_raw_t* raw, float dt, pad_state_t* state, pad_out_t* out);

#endif /* PAD_H */
