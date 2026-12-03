# trackpad-aim

Controller-trackpad aiming: DualSense / DualShock 4 touchpad, Steam Deck trackpads, and any gamepad
touchpad SDL3 reports. Swipes turn the view like a mouse ("trackpad as mouse"), with the same
velocity acceleration as `touch-controls`' look pad and optional trackball inertia.

- Pure-C11 core: [`core/trackpad_aim.h`](core/trackpad_aim.h) / [`core/trackpad_aim.c`](core/trackpad_aim.c),
  plus the shared curve [`../touch-controls/core/tc_look_accel.c`](../touch-controls/core/tc_look_accel.c)
  (add `mods/touch-controls/core` to the include path). No OS / SDL / engine dependencies.
- Unit tests: [`core/test_trackpad_aim.c`](core/test_trackpad_aim.c) (run by `scripts/run-tests.ps1`).

## Host wiring (SDL3)

```c
tpa_ctx_t tp;
tpa_init(&tp);                                   /* defaults: on, 100 deg / pad height, accel on */
/* on gamepad open */
int n = SDL_GetNumGamepadTouchpads(gp);
tpa_set_device(&tp, n, n == 1 ? TPA_ASPECT_DUALSHOCK : TPA_ASPECT_SQUARE);
/* SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN / MOTION / UP */
tpa_touch(&tp, e.gtouchpad.touchpad, e.gtouchpad.finger, phase, e.gtouchpad.x, e.gtouchpad.y);
/* per frame */
const tpa_output_t* o = tpa_update(&tp, dt);    /* o->dx / o->dy in degrees (+right, +up) */
if (o->any_down || o->rolling) { /* drop OS-mouse motion this frame (pad may also drive the cursor) */ }
```

Feed `o->dx / o->dy` wherever mouse degrees go (after zoom-sens scaling, into free-aim's mouse input).

## Settings

| Field | Default | Notes |
|---|---|---|
| `enabled` | on | |
| `sens_x` / `sens_y` | 100 | Output per pad height of swipe (x travel is scaled by the pad's aspect) |
| `accel` | `TPA_ACCEL_RECOMMENDED` (0.04), threshold 3 pad-h/s, cap 2.5x | Shared `tc_accel_params_t`; `accel = 0` is linear |
| `inertia` / `friction` | off / 3 per s | Trackball: a flick keeps rolling and decays; touching the pad catches it |
| `single_pad_area` | Whole pad | DualSense / DS4: `TPA_AREA_RIGHT_HALF` leaves the left half free |
| `multi_pad` | Right pad | Steam Deck: SDL pad 1 is the right pad |

## Platform notes (SDL 3.4.18 as vendored)

- **DualSense / DS4:** reported through the HIDAPI PS4 / PS5 drivers (USB and Bluetooth on desktop).
- **Steam Deck:** the HIDAPI Steam Deck driver reports both trackpads (pad 0 left, pad 1 right) and turns
  lizard mode off while open. Under Steam Input the game sees a virtual pad with no touchpads and the
  trackpad arrives as mouse motion instead (the mouse path covers it, no double counting).
- **Android:** SDL's Android HIDAPI backend covers USB and Bluetooth LE Steam controllers only. A DualSense
  over (classic) Bluetooth goes through Android's InputDevice joystick path, which has no touchpad API,
  so trackpad aim needs the controller on USB there.
