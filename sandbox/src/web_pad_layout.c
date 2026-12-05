#include "web_pad_layout.h"

#include <stdio.h>

#define VID_MICROSOFT 0x045eu
#define VID_VALVE     0x28deu
#define PID_STEAM_VIRTUAL_GAMEPAD 0x11ffu

#define PID_STEAM_DECK 0x1205u

/* Gecko on Linux (Firefox >= 123, all current Waterfox): evdev. Pads with BTN_GAMEPAD are reported
 * "standard" with axes ABS_X, ABS_Y, ABS_RX, ABS_RY, then every other ABS code in ascending order
 * except ABS_HAT0X/Y (those become d-pad buttons). Firefox < 123 read joydev: all ABS codes ascending,
 * mapping "". Keys: joydev / SDL order (BTN_JOYSTICK..KEY_MAX, then BTN_MISC..). Valve pads seen here:
 *   - Steam Virtual Gamepad 28de:11ff (Steam running): X Y Z RX RY RZ HAT0X HAT0Y, xpad buttons.
 *   - hid-steam Steam Controller (Steam not running): X Y (stick) RX RY (right pad) HAT0X HAT0Y (left
 *     pad) HAT2X (RT) HAT2Y (LT); the Steam Deck adds HAT1X HAT1Y (right pad), RX RY = right stick.
 * The left stick is ABS_X/ABS_Y (axes 0/1) in every case, so no layout may move leftx/lefty.
 * On Windows Gecko reports XInput pads (incl. Steam's virtual pad) as id "xinput", "standard". */
wpl_layout_t wpl_classify(const wpl_pad_t* pad) {
    if (!pad) return WPL_LAYOUT_DEFAULT;
    const int os = pad->guid_byte15 & 0x7f;
    const int axes = pad->num_axes;

    if (pad->guid_byte15 & WPL_GUID_STANDARD_BIT) {
        /* Gecko evdev hid-steam: sticks already right, triggers land on a4/a5 (SC) or a6/a7 (Deck). */
        if (os == WPL_OS_LINUX && pad->browser == WPL_BROWSER_GECKO && pad->vendor == VID_VALVE &&
            pad->product != PID_STEAM_VIRTUAL_GAMEPAD && (axes == 6 || axes == 8)) {
            return WPL_LAYOUT_LINUX_EVDEV_STEAM;
        }
        return WPL_LAYOUT_DEFAULT;
    }

    if (os == WPL_OS_WINDOWS) {
        /* Firefox on Windows indexes axes by HID usage - 0x30 (X=0 Y=1 Z=2 Rx=3 Ry=4 Rz=5 .. hat=9). */
        if (pad->vendor == VID_MICROSOFT || pad->vendor == VID_VALVE) {
            return axes >= 5 ? WPL_LAYOUT_WIN_HID_XINPUT : WPL_LAYOUT_DEFAULT;
        }
        return axes >= 6 ? WPL_LAYOUT_WIN_HID_DINPUT : WPL_LAYOUT_DEFAULT;
    }
    if (os == WPL_OS_LINUX) {
        /* joydev order = ascending ABS codes present on the device. */
        if (pad->vendor == VID_VALVE && pad->product != PID_STEAM_VIRTUAL_GAMEPAD) {
            return axes >= 4 ? WPL_LAYOUT_LINUX_STEAM : WPL_LAYOUT_DEFAULT;
        }
        if (axes == 8 && pad->num_buttons >= 11) return WPL_LAYOUT_LINUX_XPAD;
    }
    return WPL_LAYOUT_DEFAULT;
}

static const char* wpl_body(wpl_layout_t layout, int num_axes, uint16_t product) {
    const int deck = product == PID_STEAM_DECK;
    switch (layout) {
    case WPL_LAYOUT_WIN_HID_XINPUT:
        return num_axes >= 10
            ? "a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,back:b6,start:b7,leftstick:b8,rightstick:b9,"
              "leftx:a0,lefty:a1,rightx:a3,righty:a4,lefttrigger:+a2,righttrigger:-a2,"
              "dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
            : "a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,back:b6,start:b7,leftstick:b8,rightstick:b9,"
              "leftx:a0,lefty:a1,rightx:a3,righty:a4,lefttrigger:+a2,righttrigger:-a2,";
    case WPL_LAYOUT_WIN_HID_DINPUT:
        return num_axes >= 10
            ? "a:b1,b:b2,x:b0,y:b3,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,back:b8,start:b9,"
              "leftstick:b10,rightstick:b11,leftx:a0,lefty:a1,rightx:a2,righty:a5,"
              "dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
            : "a:b1,b:b2,x:b0,y:b3,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,back:b8,start:b9,"
              "leftstick:b10,rightstick:b11,leftx:a0,lefty:a1,rightx:a2,righty:a5,";
    case WPL_LAYOUT_LINUX_XPAD:
        return "a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,back:b6,start:b7,guide:b8,leftstick:b9,rightstick:b10,"
               "leftx:a0,lefty:a1,lefttrigger:a2,rightx:a3,righty:a4,righttrigger:a5,"
               "dpleft:-a6,dpright:+a6,dpup:-a7,dpdown:+a7,";
    case WPL_LAYOUT_LINUX_STEAM:
        /* joydev hid-steam (same as SDL's Linux gamecontrollerdb entries for 28de:1102 / 28de:1205):
         * BTN_THUMB, BTN_THUMB2 (and BTN_BASE on the Deck) come before BTN_A. */
        if (deck) {
            return num_axes >= 10
                ? "a:b3,b:b4,x:b5,y:b6,leftshoulder:b7,rightshoulder:b8,back:b11,start:b12,guide:b13,leftstick:b14,"
                  "rightstick:b15,dpup:b16,dpdown:b17,dpleft:b18,dpright:b19,"
                  "leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a9,righttrigger:a8,"
                : "a:b3,b:b4,x:b5,y:b6,leftshoulder:b7,rightshoulder:b8,back:b11,start:b12,guide:b13,leftstick:b14,"
                  "rightstick:b15,dpup:b16,dpdown:b17,dpleft:b18,dpright:b19,leftx:a0,lefty:a1,rightx:a2,righty:a3,";
        }
        return num_axes >= 8
            ? "a:b2,b:b3,x:b4,y:b5,leftshoulder:b6,rightshoulder:b7,back:b10,start:b11,guide:b12,leftstick:b13,"
              "rightstick:b14,leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a7,righttrigger:a6,"
              "dpleft:-a4,dpright:+a4,dpup:-a5,dpdown:+a5,"
            : "a:b2,b:b3,x:b4,y:b5,leftshoulder:b6,rightshoulder:b7,back:b10,start:b11,guide:b12,leftstick:b13,"
              "rightstick:b14,leftx:a0,lefty:a1,rightx:a2,righty:a3,";
    case WPL_LAYOUT_LINUX_EVDEV_STEAM:
        /* SDL's Emscripten "standard" button order (d-pad -> hat, digital triggers dropped), Gecko axes. */
        return num_axes >= 8
            ? "a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,back:b6,start:b7,leftstick:b8,rightstick:b9,"
              "guide:b10,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
              "leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a7,righttrigger:a6,"
            : "a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,back:b6,start:b7,leftstick:b8,rightstick:b9,"
              "guide:b10,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
              "leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a5,righttrigger:a4,";
    default:
        return NULL;
    }
}

wpl_layout_t wpl_build_mapping(const wpl_pad_t* pad, const char* name, char* out, size_t out_len) {
    if (!out || out_len == 0) return WPL_LAYOUT_DEFAULT;
    out[0] = '\0';
    const wpl_layout_t layout = wpl_classify(pad);
    const char* body = wpl_body(layout, pad ? pad->num_axes : 0, pad ? pad->product : 0);
    if (!body) return WPL_LAYOUT_DEFAULT;

    char safe[96];
    size_t i = 0;
    for (const char* s = name ? name : "Gamepad"; *s && i + 1 < sizeof(safe); ++s) safe[i++] = (*s == ',') ? ' ' : *s;
    safe[i] = '\0';
    if (i == 0) snprintf(safe, sizeof(safe), "Gamepad");

    const int n = snprintf(out, out_len, "*,%s,%s", safe, body);
    if (n < 0 || (size_t)n >= out_len) {
        out[0] = '\0';
        return WPL_LAYOUT_DEFAULT;
    }
    return layout;
}

const char* wpl_layout_name(wpl_layout_t layout) {
    switch (layout) {
    case WPL_LAYOUT_WIN_HID_XINPUT: return "Windows HID (XInput-style)";
    case WPL_LAYOUT_WIN_HID_DINPUT: return "Windows HID (DirectInput-style)";
    case WPL_LAYOUT_LINUX_XPAD:     return "Linux xpad";
    case WPL_LAYOUT_LINUX_STEAM:    return "Linux joydev Steam Controller";
    case WPL_LAYOUT_LINUX_EVDEV_STEAM: return "Linux evdev Steam Controller";
    default:                        return "default";
    }
}
