# Touch Controls (Multi-Touch Virtual Sticks, Look Pad & Action Buttons)

Game-agnostic, renderer-agnostic mobile touch controls for **[GAME]** (**[ENGINE / MOD SETUP]** — e.g. SDL3 on Android, C/C++ decomp, source port, Rust recomp, Unity/BepInEx, or Unreal/UE4SS).

- Portable pure-C11 core: [`core/touch_controls.h`](core/touch_controls.h) and [`core/touch_controls.c`](core/touch_controls.c) (zero OS, SDL, Android, or graphics dependencies; C++20-callable via `extern "C"`).
- Unit tests: [`core/test_touch_controls.c`](core/test_touch_controls.c) (11 suites, run by [`scripts/run-tests.ps1`](../../scripts/run-tests.ps1)).
- Designed to drive the other mods directly: stick outputs feed [`quake-movement`](../quake-movement/PORTING.md) wish-move input, `look_dx` / `look_dy` feed camera look, [`weighty-aim`](../weighty-aim/PORTING.md), or [`free-aim`](../free-aim/PORTING.md), and the `FPV_MODE_2` sticks feed [`fpv-drone`](../fpv-drone/PORTING.md) RC channels.

---

## 1. Discovery First (Report Before Writing Code)

Before writing any adapter code, inspect **[GAME]** / **[ENGINE]** and report back:

1. **Touch event source:** Where raw finger events arrive (e.g. SDL3 `SDL_EVENT_FINGER_DOWN/MOTION/UP/CANCELED`, Android `MotionEvent`, Unity `Input.touches`), their pointer ID type, and whether coordinates are already normalized `[0, 1]` or in pixels.
2. **Screen & safe area:** How to query the drawable size in pixels and the display cutout / rounded-corner safe area (e.g. `SDL_GetWindowSafeArea`, Android `WindowInsets`).
3. **Lifecycle:** Which events signal focus loss / backgrounding (`SDL_EVENT_WILL_ENTER_BACKGROUND`, `SDL_EVENT_WINDOW_FOCUS_LOST`, `onPause`) so the adapter can call `tc_reset_all()`.
4. **Input hook sites:** Where the game consumes move axes, look deltas, and button states each frame, and which units its look path expects (radians, degrees, mouse counts).
5. **Overlay renderer:** Which renderer can draw HUD shapes after the 3D scene (Dear ImGui draw list, GLES3 quad batch, `SDL_Renderer`).

---

## 2. Coordinate & Unit Conventions

| Quantity | Convention |
| :--- | :--- |
| Touch input | Normalized `[0, 1]`, `+x` right, `+y` **down** (SDL3 finger events / Android view space). |
| Sizes & radii | **Short-side (ss) units**: fractions of the shorter screen side, so circles stay round on any aspect ratio. `0.10` ss on a 2400x1080 phone = 108 px horizontally *and* vertically. |
| Stick output | `[-1, +1]` per axis, `+x` right, `+y` **up**. |
| Look output | Per-frame delta = finger travel in ss units × sensitivity. `+look_dx` = right, `+look_dy` = up. Default sensitivity (`2.5` / `2.0`) is intended as radians (a full short-side swipe ≈ 143° yaw). |

Call `tc_set_screen(ctx, width_px, height_px)` on startup and on every resize / rotation; aspect-correct hit testing, safe-area clamping, and draw-list pixel coordinates all depend on it.

---

## 3. Features

### 3.1 Multi-Touch Pointer Tracker
- Tracks up to `TC_MAX_POINTERS` (16) simultaneous fingers by arbitrary `int64_t` IDs.
- Each finger is **claimed for life** on `DOWN` by exactly one control, in priority order: **buttons → sticks → look pad**. Dragging off a button keeps it held; a finger that landed on empty space never starts aiming.
- `TC_TOUCH_UP` applies the final position then releases; `TC_TOUCH_CANCEL` releases without applying it.
- Robustness: duplicate `DOWN` for a live ID restarts cleanly, stale `MOVE`/`UP` for unknown IDs are ignored, non-finite coordinates are ignored, out-of-range coordinates are clamped, overflow fingers are ignored.
- `tc_touch()` returns the claim (`TC_CLAIM_NONE` means the host UI may use the touch).
- **`tc_reset_all()`** releases every finger (buttons report `just_released` once, sticks recenter, look accumulators clear, pending sub-frame taps are dropped so nothing fires after resume). Call it on focus loss / backgrounding / preset changes so nothing ever sticks.
- **`tc_reset_latched()`** additionally clears toggle latches and returns non-centering axes (throttle) to `y_rest`.

### 3.2 Virtual Thumbsticks (`tc_stick_cfg_t`)
- **Floating** (`TC_STICK_FLOATING`): base spawns under the finger anywhere in `region`, clamped so the full base stays inside the safe area. Idle sticks are drawn at `center`.
- **Fixed** (`TC_STICK_FIXED`): base stays at `center`; any touch in `region` deflects from it immediately.
- **Radial deadzone & clamp:** `n = clamp((dist / (radius * outer) - deadzone) / (1 - deadzone), 0, 1)`, then `n^curve`, applied along the finger direction so diagonals stay straight. The visual knob is clamped to `radius`.
- **Non-centering Y** (`y_non_centering`, `y_rest`): essential for FPV Mode-2 throttle. Y holds its value on release, and re-grabbing anywhere **continues from the held value** (relative drag, no throttle jump). Throttle Y is linear (no deadzone/curve); X keeps a per-axis deadzone and curve. Floating throttle sticks spawn the base so the knob lands under the finger.
- **Outer ring** (`ring_threshold`, `ring_action`): while `deflection = dist / radius >= ring_threshold`, `ring_action` (e.g. `TC_ACTION_SPRINT`) is held. Values `> 1` mean "push past the rim".
- Outputs (`tc_stick_out_t`): `x`, `y`, `deflection`, `active`, `in_ring`, `anchor[2]`, `knob[2]`.

### 3.3 Touch-Look Pad (`tc_look_cfg_t`)
- Relative-drag aiming inside `region` (one finger at a time), ignoring fingers already claimed by buttons/sticks.
- `sens_x`, `sens_y`, `invert_y`.
- **Acceleration:** `mult = min(1 + accel * speed_ss_per_sec, accel_max)` (`accel = 0` disables).
- **Smoothing:** frame-rate-independent low-pass on look *velocity* with time constant `smoothing` seconds (`0` disables); total travel is preserved.
- Outputs `look_dx`, `look_dy` (consumed each `tc_update()`), `look_active`.

### 3.4 Action Buttons (`tc_button_cfg_t`)
- Normalized `pos`, `radius` (ss), shape `TC_SHAPE_CIRCLE` or `TC_SHAPE_RRECT` (`half_w`, `corner`), `hit_scale` touch slop, `label`.
- `TC_BEHAVIOR_MOMENTARY` (held while touched) or `TC_BEHAVIOR_TOGGLE` (each press flips a latch).
- **Drag-to-aim** (`drag_look`, `drag_scale`): moving a finger that holds the button also emits `look_dx` / `look_dy` using the look-pad sensitivity — hold Fire and keep aiming with the same thumb.
- Per-action `held[]`, `just_pressed[]`, `just_released[]` in `tc_output_t` (also `tc_action_held/pressed/released()`). Several buttons may share one action (OR-combined).
- **Edge semantics:** edges last exactly one `tc_update()`. A tap shorter than one frame is still reported as `held` + `just_pressed` for one frame, then `just_released`. A release + re-press inside one frame while held reports a fresh `just_pressed`. `dt <= 0` (pause) emits no edges and preserves pending ones.
- Overlapping buttons resolve to the one the finger is most inside.

Built-in actions (`tc_action_t`):

| Action | Typical use |
| :--- | :--- |
| `TC_ACTION_JUMP` | Jump; hold-friendly for Quake auto-bhop (`held`). |
| `TC_ACTION_FIRE` | Fire; drag-to-aim in presets. |
| `TC_ACTION_CROUCH` | Crouch / slide. |
| `TC_ACTION_ALT_FIRE` | Alt-fire / ADS (toggle in FPS presets). |
| `TC_ACTION_AIM_TOGGLE` | Free-aim on/off. |
| `TC_ACTION_MODE_SWITCH` | FPS ↔ FPV. |
| `TC_ACTION_ARM` | FPV arm/disarm (momentary — host toggles on `just_pressed` so it never desyncs from crash-disarms). |
| `TC_ACTION_FLIGHT_MODE` | FPV flight-mode cycle. |
| `TC_ACTION_RESET` | Reset / respawn. |
| `TC_ACTION_MENU` | Menu / settings toggle. |
| `TC_ACTION_SPRINT` | Driven by the move stick's outer ring. |
| `TC_ACTION_RELOAD`, `TC_ACTION_USE`, `TC_ACTION_CUSTOM1/2` | Host-defined. |

### 3.5 Layout Presets (`tc_layout_preset()` / `tc_set_preset()`)

| Preset | Layout |
| :--- | :--- |
| `TC_PRESET_FPS_TWO_THUMB` | Left floating move stick (outer ring = Sprint), right-side look pad, drag-to-aim **Fire**, **Jump**, **Crouch**, **ADS** toggle, top bar **Reset / Mode / Menu**. |
| `TC_PRESET_FPS_CLAW` | 3/4-finger claw: move stick + full look pad, **upper-left Fire** (drag-to-aim) + ADS, **upper-right Jump / Crouch**, right-thumb fallback Fire, top bar Reset / Mode / Menu. |
| `TC_PRESET_FPV_MODE_2` | Fixed dual radio sticks: left = non-centering **Throttle Y** (rests at `-1`) + self-centering **Yaw X**; right = self-centering **Pitch Y + Roll X**. **Arm**, **Flight Mode**, Reset / Mode / Menu. No look pad. |
| `TC_PRESET_CUSTOM` | Empty layout; add controls with `tc_layout_add_button()` and the stick/look configs. |

Switching presets (`tc_set_preset` / `tc_set_layout`) releases all fingers and clears latches.

### 3.6 Runtime Customization (`tc_settings_t`)
- `scale` (`0.5..2`, sticks + buttons), `opacity` (`0..1`, draw-list alpha), `left_handed` (horizontal mirror of all positions and regions), `safe_left/right/top/bottom` (fractions of width/height, `0..0.4`).
- Buttons and fixed stick centers are clamped so the **whole shape** stays inside the safe area; floating stick bases clamp at spawn time.
- Per-control overrides on the base layout: `tc_override_button(ctx, index, x, y, radius)` and `tc_override_stick(ctx, index, x, y, radius)` (negative = keep). Or edit `ctx->layout` / `ctx->settings` directly and call `tc_rebuild()`.
- `ctx->layout` is the user-editable base layout; `ctx->eff` is the effective (scaled, mirrored, clamped) layout the runtime uses. Persist `layout` + `settings`, never `eff`.

### 3.7 Draw List (`tc_build_draw_list()`)
Read-only geometry query; never consumes input. Items (`tc_draw_item_t`) in back-to-front order:

| Kind | Meaning |
| :--- | :--- |
| `TC_DRAW_STICK_BASE` | Base ring at the current anchor (idle floating sticks at their rest center). |
| `TC_DRAW_STICK_RING` | Outer-ring threshold circle (only when `ring_threshold > 0`; `active` when in ring). |
| `TC_DRAW_STICK_KNOB` | Thumb knob (45% of base radius). |
| `TC_DRAW_BUTTON` | Circle or rounded rect with `label`; `active` while pressed or toggled on. |
| `TC_DRAW_TOUCH` | Marker under the active look-pad finger. |

Each item carries normalized center/half-extents (`x, y, rx, ry, corner_x, corner_y`) **and** pixel values (`px, py, prx, pry, pcorner`) — for circles `prx == pry`, so they are round on screen — plus `alpha` (opacity applied), `active`, `index`, `action`.

---

## 4. C API Quickstart

```c
#include "touch_controls.h"

static tc_ctx_t g_touch;

void touch_init(int w_px, int h_px) {
    tc_init(&g_touch, TC_PRESET_FPS_TWO_THUMB);
    tc_set_screen(&g_touch, (float)w_px, (float)h_px);

    tc_settings_t s = g_touch.settings;  /* or load from INI */
    s.safe_left = 0.04f;                 /* e.g. camera notch on the left */
    tc_set_settings(&g_touch, &s);
}

/* Per finger event */
tc_touch(&g_touch, TC_TOUCH_DOWN, finger_id, x01, y01);

/* Per frame */
const tc_output_t* o = tc_update(&g_touch, dt_sec);
move_forward = o->stick[0].y;             /* +up = forward */
move_right   = o->stick[0].x;
camera_yaw   += o->look_dx;               /* radians at default sens */
camera_pitch += o->look_dy;
if (o->held[TC_ACTION_JUMP])          { /* Quake: hold to bhop */ }
if (o->just_pressed[TC_ACTION_RESET]) { respawn(); }

/* Render */
tc_draw_list_t dl;
tc_build_draw_list(&g_touch, &dl);
for (int i = 0; i < dl.count; ++i) { /* draw dl.items[i] */ }
```

Mode-2 FPV mapping (`TC_PRESET_FPV_MODE_2`): `throttle = o->stick[0].y` (`-1` idle .. `+1` full; remap to `0..1` if the sim wants that), `yaw = o->stick[0].x`, `pitch = o->stick[1].y`, `roll = o->stick[1].x`.

---

## 5. Integration Notes

### 5.1 SDL3 (Desktop & Android)
```c
case SDL_EVENT_FINGER_DOWN:     tc_touch(&g_touch, TC_TOUCH_DOWN,   (int64_t)e.tfinger.fingerID, e.tfinger.x, e.tfinger.y); break;
case SDL_EVENT_FINGER_MOTION:   tc_touch(&g_touch, TC_TOUCH_MOVE,   (int64_t)e.tfinger.fingerID, e.tfinger.x, e.tfinger.y); break;
case SDL_EVENT_FINGER_UP:       tc_touch(&g_touch, TC_TOUCH_UP,     (int64_t)e.tfinger.fingerID, e.tfinger.x, e.tfinger.y); break;
case SDL_EVENT_FINGER_CANCELED: tc_touch(&g_touch, TC_TOUCH_CANCEL, (int64_t)e.tfinger.fingerID, e.tfinger.x, e.tfinger.y); break;
case SDL_EVENT_WILL_ENTER_BACKGROUND:
case SDL_EVENT_WINDOW_FOCUS_LOST:   tc_reset_all(&g_touch); break;
case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: tc_set_screen(&g_touch, (float)e.window.data1, (float)e.window.data2); break;
```
- SDL finger coordinates are already normalized to the window. If multiple touch devices exist, combine `touchID` and `fingerID` into the `int64_t` ID (or keep one `tc_ctx_t` per device).
- Set `SDL_HINT_TOUCH_MOUSE_EVENTS` to `"0"` (and ignore `SDL_TOUCH_MOUSEID` mouse events) so fingers do not also drive mouse-look.
- Safe area: `SDL_GetWindowSafeArea()` returns a pixel rect; convert to insets as `safe_left = r.x / w`, `safe_right = (w - r.x - r.w) / w`, `safe_top = r.y / h`, `safe_bottom = (h - r.y - r.h) / h`.
- Android: lock to landscape (`android:screenOrientation="sensorLandscape"`) and call `tc_set_screen()` after every rotation.

### 5.2 Dear ImGui Overlay
```c
ImDrawList* d = ImGui::GetForegroundDrawList();
for (int i = 0; i < dl.count; ++i) {
    const tc_draw_item_t* it = &dl.items[i];
    ImU32 col = IM_COL32(255, 255, 255, (int)(it->alpha * 255.0f));
    ImVec2 c(it->px, it->py);  /* scale by io.DisplayFramebufferScale inverse if ImGui uses logical points */
    if (it->kind == TC_DRAW_STICK_BASE || it->kind == TC_DRAW_STICK_RING) d->AddCircle(c, it->prx, col, 48, 3.0f);
    else if (it->shape == TC_SHAPE_RRECT) d->AddRectFilled(ImVec2(c.x - it->prx, c.y - it->pry), ImVec2(c.x + it->prx, c.y + it->pry), col, it->pcorner);
    else d->AddCircleFilled(c, it->prx, col, 48);
    if (it->label[0]) d->AddText(c /* center using CalcTextSize */, IM_COL32(0, 0, 0, 255), it->label);
}
```
Pass the same pixel size to `tc_set_screen()` that the overlay draws in (framebuffer pixels vs. ImGui logical points).

### 5.3 GLES3 / SDL_Renderer
Draw each item as a screen-space quad of half-size `(prx, pry)` centered at `(px, py)` with a fragment shader SDF (circle: `length(p) - r`; rounded rect: standard box SDF with `pcorner`), or approximate circles with a triangle fan. Use `alpha` directly; tint `active` items.

### 5.4 Feeding Other Mods
- **quake-movement:** `stick[0]` → wish-move (forward = `+y`, right = `+x`); `held[TC_ACTION_JUMP]` → jump held (auto-bhop); `held[TC_ACTION_CROUCH]` → crouch/slide; `held[TC_ACTION_SPRINT]` → sprint.
- **weighty-aim / free-aim:** touch look is already relative (like a mouse), so feed `look_dx/look_dy` (converted to degrees) as the **mouse** delta, not the stick input. Map `TC_ACTION_ALT_FIRE` → ADS and `TC_ACTION_AIM_TOGGLE` → free-aim toggle.
- **fpv-drone:** Mode-2 stick mapping above; toggle arming on `just_pressed[TC_ACTION_ARM]`.

---

## 6. Caveats
- One finger drives each stick and the look pad at a time; extra fingers in an occupied region are returned as `TC_CLAIM_NONE`.
- `tc_reset_all()` intentionally keeps toggle latches and the held throttle value; use `tc_reset_latched()` (or the game's reset) when those must return to rest too. Pause the FPV sim while backgrounded.
- Look-pad regions are not clamped by safe-area insets (touches near notches still aim).
- The draw list returns geometry and alpha only; colors, fonts, and icons are up to the host.

---

## Credits
- **Author & Maintainer:** KaboWabo/Kabosune (me :3)
- **AI Assistance:** Claude Opus 5.5
