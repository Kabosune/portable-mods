/* Unit tests for the browser non-standard gamepad layout fallback (pure C11). */
#include "web_pad_layout.h"

#include <stdio.h>
#include <string.h>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        g_checks++;                                                        \
        if (!(cond)) {                                                     \
            g_failures++;                                                  \
            printf("  FAIL %s:%d: ", __FILE__, __LINE__);                  \
            printf(__VA_ARGS__);                                           \
            printf("\n");                                                  \
        }                                                                  \
    } while (0)

static wpl_pad_t pad(int os, int standard, unsigned vid, unsigned pid, int axes, int buttons) {
    wpl_pad_t p;
    p.guid_byte15 = (uint8_t)(os | (standard ? WPL_GUID_STANDARD_BIT : 0));
    p.vendor = (uint16_t)vid;
    p.product = (uint16_t)pid;
    p.num_axes = axes;
    p.num_buttons = buttons;
    p.browser = WPL_BROWSER_GECKO;
    return p;
}

int main(void) {
    char buf[512];

    /* Standard-mapped pads (Chrome, most Firefox XInput) keep SDL's default: behaviour unchanged. */
    wpl_pad_t p = pad(WPL_OS_WINDOWS, 1, 0x045e, 0x028e, 4, 17);
    CHECK(wpl_classify(&p) == WPL_LAYOUT_DEFAULT, "standard pad must not be remapped");
    CHECK(wpl_build_mapping(&p, "Xbox", buf, sizeof buf) == WPL_LAYOUT_DEFAULT && buf[0] == '\0', "no mapping text");
    p = pad(WPL_OS_LINUX, 1, 0x28de, 0x11ff, 8, 11);
    CHECK(wpl_classify(&p) == WPL_LAYOUT_DEFAULT, "standard Linux pad must not be remapped");

    /* Windows raw HID, XInput-style (Valve/Microsoft): right stick on Rx/Ry, hat on axis 9. */
    p = pad(WPL_OS_WINDOWS, 0, 0x28de, 0x11ff, 10, 10);
    CHECK(wpl_build_mapping(&p, "Steam, Virtual", buf, sizeof buf) == WPL_LAYOUT_WIN_HID_XINPUT, "win xinput");
    CHECK(strncmp(buf, "*,Steam  Virtual,", 17) == 0, "name sanitized: %s", buf);
    CHECK(strstr(buf, "leftx:a0,lefty:a1,rightx:a3,righty:a4") != NULL, "xinput sticks: %s", buf);
    CHECK(strstr(buf, "dpup:h0.1") != NULL, "hat d-pad when axis 9 exists");
    p.num_axes = 5;
    wpl_build_mapping(&p, "x", buf, sizeof buf);
    CHECK(strstr(buf, "dpup") == NULL, "no hat without axis 9");
    p.num_axes = 2;
    CHECK(wpl_classify(&p) == WPL_LAYOUT_DEFAULT, "too few axes keeps default");

    /* Windows raw HID, DirectInput-style: right stick Z/Rz. */
    p = pad(WPL_OS_WINDOWS, 0, 0x2563, 0x0575, 10, 13);
    CHECK(wpl_build_mapping(&p, "Generic", buf, sizeof buf) == WPL_LAYOUT_WIN_HID_DINPUT, "win dinput");
    CHECK(strstr(buf, "rightx:a2,righty:a5") != NULL, "dinput right stick: %s", buf);

    /* Linux joydev xpad / Steam Virtual Gamepad: triggers sit between the sticks. */
    p = pad(WPL_OS_LINUX, 0, 0x28de, 0x11ff, 8, 11);
    CHECK(wpl_build_mapping(&p, "Steam Virtual Gamepad", buf, sizeof buf) == WPL_LAYOUT_LINUX_XPAD, "linux xpad");
    CHECK(strstr(buf, "leftx:a0,lefty:a1,lefttrigger:a2,rightx:a3,righty:a4,righttrigger:a5") != NULL, "xpad axes");
    CHECK(strstr(buf, "dpup:-a7") != NULL, "xpad d-pad axes");
    p = pad(WPL_OS_LINUX, 0, 0x045e, 0x028e, 8, 11);
    CHECK(wpl_classify(&p) == WPL_LAYOUT_LINUX_XPAD, "Xbox 360 on Linux");
    p = pad(WPL_OS_LINUX, 0, 0x046d, 0xc216, 4, 12);
    CHECK(wpl_classify(&p) == WPL_LAYOUT_DEFAULT, "4-axis DInput pad on Linux already matches default");

    /* Linux hid-steam (Steam not running): Steam Controller 28de:1102/1142. */
    p = pad(WPL_OS_LINUX, 0, 0x28de, 0x1142, 8, 13);
    CHECK(wpl_classify(&p) == WPL_LAYOUT_LINUX_STEAM, "hid-steam");
    /* joydev keys: BTN_THUMB, BTN_THUMB2 precede BTN_A; triggers on HAT2Y (LT) / HAT2X (RT). */
    wpl_build_mapping(&p, "Steam Controller", buf, sizeof buf);
    CHECK(strstr(buf, "a:b2,b:b3,x:b4,y:b5,") != NULL, "joydev SC buttons: %s", buf);
    CHECK(strstr(buf, "leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a7,righttrigger:a6") != NULL, "joydev SC axes: %s", buf);
    p = pad(WPL_OS_LINUX, 0, 0x28de, 0x1205, 10, 24);
    wpl_build_mapping(&p, "Steam Deck", buf, sizeof buf);
    CHECK(strstr(buf, "a:b3,") != NULL && strstr(buf, "lefttrigger:a9,righttrigger:a8") != NULL, "joydev Deck: %s", buf);

    /* Gecko >= 123 evdev (all current Firefox / Waterfox): hid-steam is "standard" with sticks on
     * a0..a3 and the triggers on the remaining hat axes. */
    p = pad(WPL_OS_LINUX, 1, 0x28de, 0x1102, 6, 19);
    CHECK(wpl_build_mapping(&p, "Steam Controller", buf, sizeof buf) == WPL_LAYOUT_LINUX_EVDEV_STEAM, "evdev SC");
    CHECK(strstr(buf, "leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a5,righttrigger:a4") != NULL, "evdev SC axes: %s", buf);
    CHECK(strstr(buf, "a:b0,b:b1,") != NULL && strstr(buf, "dpup:h0.1") != NULL, "evdev SC buttons: %s", buf);
    p = pad(WPL_OS_LINUX, 1, 0x28de, 0x1205, 8, 21);
    wpl_build_mapping(&p, "Steam Deck", buf, sizeof buf);
    CHECK(strstr(buf, "lefttrigger:a7,righttrigger:a6") != NULL, "evdev Deck triggers: %s", buf);
    p = pad(WPL_OS_LINUX, 1, 0x28de, 0x1102, 6, 19);
    p.browser = WPL_BROWSER_OTHER;
    CHECK(wpl_classify(&p) == WPL_LAYOUT_DEFAULT, "Chromium standard Valve pad untouched");
    p = pad(WPL_OS_LINUX, 1, 0x28de, 0x11ff, 6, 17);
    CHECK(wpl_classify(&p) == WPL_LAYOUT_DEFAULT, "evdev Steam Virtual Gamepad already standard");
    p = pad(WPL_OS_WINDOWS, 1, 0x28de, 0x1102, 6, 17);
    CHECK(wpl_classify(&p) == WPL_LAYOUT_DEFAULT, "standard Windows Valve pad untouched");

    /* Invariant: no layout ever moves the left stick off a0/a1 (Valve pads report the stick on
     * ABS_X/ABS_Y or HID X/Y in every Gecko backend), and the right stick never lands on a0/a1. */
    {
        static const unsigned pids[] = {0x1102, 0x1142, 0x1201, 0x1202, 0x1205, 0x11ff, 0x1302, 0x1303, 0x1304, 0x1305};
        static const int oses[] = {WPL_OS_WINDOWS, WPL_OS_LINUX, WPL_OS_MAC, WPL_OS_UNKNOWN};
        for (size_t i = 0; i < sizeof pids / sizeof pids[0]; ++i)
            for (size_t o = 0; o < sizeof oses / sizeof oses[0]; ++o)
                for (int st = 0; st < 2; ++st)
                    for (int br = 0; br < 2; ++br)
                        for (int axes = 0; axes <= 16; ++axes) {
                            p = pad(oses[o], st, 0x28de, pids[i], axes, 20);
                            p.browser = br;
                            if (wpl_build_mapping(&p, "Valve", buf, sizeof buf) == WPL_LAYOUT_DEFAULT) continue;
                            CHECK(strstr(buf, "leftx:a0,lefty:a1,") != NULL, "left stick moved: %04x os%d st%d ax%d %s",
                                  pids[i], oses[o], st, axes, buf);
                            CHECK(strstr(buf, "rightx:a0") == NULL && strstr(buf, "rightx:a1") == NULL &&
                                  strstr(buf, "righty:a0") == NULL && strstr(buf, "righty:a1") == NULL,
                                  "right stick on left axes: %s", buf);
                        }
    }

    /* macOS / unknown OS: leave alone. */
    p = pad(WPL_OS_MAC, 0, 0x045e, 0x028e, 6, 15);
    CHECK(wpl_classify(&p) == WPL_LAYOUT_DEFAULT, "mac untouched");

    /* Truncation never yields a partial mapping. */
    p = pad(WPL_OS_LINUX, 0, 0x28de, 0x11ff, 8, 11);
    CHECK(wpl_build_mapping(&p, "x", buf, 16) == WPL_LAYOUT_DEFAULT && buf[0] == '\0', "truncation guarded");
    CHECK(wpl_build_mapping(NULL, "x", buf, sizeof buf) == WPL_LAYOUT_DEFAULT, "null pad");

    printf("test_web_pad_layout: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
