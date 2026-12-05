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
