/* web_pad_layout: SDL gamepad mapping fallback for browser pads the Gamepad API reports with
 * mapping != "standard" (common in Firefox/Waterfox). SDL3's Emscripten backend then falls back to a
 * generic "default" mapping (sticks on a0..a3), which is wrong for the raw HID (Windows) and
 * joydev (Linux) axis orders Firefox uses. Pure C11, no SDL dependency, unit-tested. */
#ifndef WEB_PAD_LAYOUT_H
#define WEB_PAD_LAYOUT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* SDL3 Emscripten backend OS ids (GUID byte 15, low 7 bits). Bit 0x80 = browser "standard" mapping. */
enum { WPL_OS_UNKNOWN = 0, WPL_OS_ANDROID = 1, WPL_OS_LINUX = 2, WPL_OS_IOS = 3, WPL_OS_MAC = 4, WPL_OS_WINDOWS = 5 };
#define WPL_GUID_STANDARD_BIT 0x80u

typedef enum {
    WPL_LAYOUT_DEFAULT = 0,    /* keep SDL's default mapping (sticks a0/a1 + a2/a3) */
    WPL_LAYOUT_WIN_HID_XINPUT, /* Windows HID usage-indexed, XInput-style: right stick Rx/Ry, shared Z trigger */
    WPL_LAYOUT_WIN_HID_DINPUT, /* Windows HID usage-indexed, DirectInput-style: right stick Z/Rz */
    WPL_LAYOUT_LINUX_XPAD,     /* Linux joydev xpad / Steam Virtual Gamepad: X,Y,Z,RX,RY,RZ,HAT0X,HAT0Y */
    WPL_LAYOUT_LINUX_STEAM,    /* Linux joydev (Firefox < 123) hid-steam Steam Controller / Deck (Steam not running) */
    WPL_LAYOUT_LINUX_EVDEV_STEAM /* Linux evdev (Firefox >= 123) hid-steam: "standard", triggers on hat axes */
} wpl_layout_t;

/* Browser engine reporting the pad (Gamepad.id formats and axis orders differ). */
enum { WPL_BROWSER_OTHER = 0, WPL_BROWSER_GECKO = 1 };

typedef struct {
    uint8_t  guid_byte15; /* SDL_GUID.data[15] for the device */
    uint16_t vendor;
    uint16_t product;
    int      num_axes;
    int      num_buttons;
    int      browser;     /* WPL_BROWSER_* */
} wpl_pad_t;

wpl_layout_t wpl_classify(const wpl_pad_t* pad);

/* Writes "*,<name>,<mapping>" (SDL_SetGamepadMapping format) for non-default layouts.
 * Commas in name are replaced. Returns the layout; writes nothing (out[0]=0) for WPL_LAYOUT_DEFAULT. */
wpl_layout_t wpl_build_mapping(const wpl_pad_t* pad, const char* name, char* out, size_t out_len);

const char* wpl_layout_name(wpl_layout_t layout);

#ifdef __cplusplus
}
#endif

#endif
