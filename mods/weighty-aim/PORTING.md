# Porting Guide: Weighty Aim (Stick Response, Look Acceleration, Gyro Aim & Flick Stick)

You are porting the stick/camera response system, Look Acceleration, GyroWiki-style gyro aim, and the optional Flick Stick into **[GAME]** (**[ENGINE / MOD SETUP]** — e.g. C/C++ decomp, source port, Rust recomp, Unity/BepInEx, or Unreal/UE4SS).

Reference implementation (public, MIT):
- `https://github.com/Kabosune/perfect_dark_weighty_aim` (branch `weighty-aim`) — see `WEIGHTY_AIM_DESIGN.md`, `port/src/weightyaim.c`, and `port/src/weightyaimmenu.c`.
- Portable pure-C11 core in this repository: [`core/weighty_aim.h`](core/weighty_aim.h) and [`core/weighty_aim.c`](core/weighty_aim.c) (port the behavior, not N64-specific plumbing).
- Looking for the unlocked free-aim / dynamic reticle system? It lives separately in [`mods/free-aim/PORTING.md`](../free-aim/PORTING.md) so games can adopt input conditioning, free-aim, or both together.

---

## 1. Discovery First (Report Before Writing Code)

Before writing any code, inspect **[GAME]** / **[ENGINE]** and report back:
1. **Look-stick hook site:** Where **[GAME]** reads the look stick and turns it into camera rotation (yaw/pitch), plus its native response curve, built-in deadzone, and max turn speed.
2. **Hidden engine/input deadzones:** Check whether the engine or input backend (SDL, XInput, Steam Input, Unity InputSystem, etc.) applies its own deadzone before the game sees the stick, and report it.
3. **Motion sensor access:** How (or whether) **[ENGINE]** exposes controller gyro + accelerometer data (e.g. SDL gamepad sensors, Steam Input, DualSense/Switch HID, or engine input API). If there is no native sensor access, report the available options instead of guessing.

---

## 2. Core Features to Build (Per-Player If Split-Screen Exists)

If **[ENGINE]** supports C/C++ or C FFI, compile `core/weighty_aim.c` directly; otherwise mirror its logic 1:1 and match [`core/test_weighty_aim.c`](core/test_weighty_aim.c).

### 2.1 Stick Curves (Applied After Deadzones)
- **Classic** (`WA_CURVE_CLASSIC`, default unless specified otherwise): **[GAME]**'s own native response untouched (sensitivity and Look Acceleration still apply).
- **Linear** (`WA_CURVE_LINEAR`): `out = n`
- **Balanced** (`WA_CURVE_BALANCED`): cubic Bezier `(0.16, 0.00, 1.00, 0.84)` — an ease-in with a steep edge (flat start, vertical tangent at full deflection; the slope readout flags both).
- **Steady** (`WA_CURVE_STEADY`): `out = n^1.5` (halfway between linear and squared).
- **Glide presets** (cubic Beziers with a gentle, never-flat start and a quick but bounded edge; the slope readout raises no warnings for any of them):

  | Curve | Enum | Points `(x1, y1, x2, y2)` | Start → edge slope |
  | :--- | :--- | :--- | :--- |
  | Glide Precise | `WA_CURVE_GLIDE_PRECISE` (7) | `(0.40, 0.16, 0.70, 0.40)` | `0.40×` → `2.00×` |
  | Glide | `WA_CURVE_GLIDE` (8) | `(0.30, 0.12, 0.70, 0.45)` | `0.40×` → `1.83×` |
  | Glide Balanced | `WA_CURVE_GLIDE_BALANCED` (9) | `(0.22, 0.08, 0.81, 0.60)` | `0.36×` → `2.11×` |
  | Glide Responsive | `WA_CURVE_GLIDE_RESPONSIVE` (10) | `(0.25, 0.15, 0.70, 0.60)` | `0.60×` → `1.33×` |

  Reference values (normalized curve, after the deadzone rescale): Glide `0.10/0.25/0.50/0.75/0.90 → 0.046/0.136/0.339/0.616/0.830`; Glide Balanced `0.10/0.30/0.50/0.70/0.90 → 0.051/0.194/0.369/0.575/0.828`. The Glide presets were designed alongside the DSZ Bezier curve work ([MaximumFreak/dsz#79](https://github.com/MaximumFreak/dsz/pull/79)).
- **Custom 1–3** (`WA_CURVE_CUSTOM1..3`): Cubic Bezier from `(0, 0)` to `(1, 1)` with control points `(x1, y1), (x2, y2)` in `[0, 1]` (DS4Windows style). Solve `x(t) = n` for `t` and return `y(t)`: `wa_bezier_eval` uses Newton-Raphson kept inside a shrinking `[lo, hi]` bracket, falling back to a bisection step where `dx/dt` is flat or a Newton step would leave the bracket (a plain 24-step bisection gives the same result within `1e-4` if you need something simpler). New configs seed every slot with Glide `(0.30, 0.12, 0.70, 0.45)`; older versions seeded `(0.40, 0.00, 0.75, 1.00)`, which starts flat and levels off near the top. Only the default changed, so points a player already saved are kept. Each custom slot remembers its own points.
- **Saved values:** `wa_curve_t` values are stable integers; new curves are only ever appended before `WA_CURVE_COUNT`, so a saved curve index keeps meaning the same curve. Clamp loaded values to `0..WA_CURVE_COUNT - 1`.

### 2.2 Radial Deadzones (Non-Classic Curves)
- Use **radial** deadzones (never per-axis) so diagonals track straight lines:
  - `mag = length(stick)`
  - `n = clamp((mag - inner) / (outer - inner), 0, 1)`
  - `out_dir = (stick / mag) * curve(n)`
- **Inner deadzone:** `0%–40%` (default `1%`).
- **Outer deadzone:** `10%–100%` (default `95%`), always clamped so `outer >= inner + 5%`.
- **Anti-deadzone** (`anti_deadzone`, `0%–40%` of output, default `0%` = off): for non-Classic curves, output just past the inner deadzone starts at this value and the curve is scaled into `[anti_deadzone, 1]`: `out = ad + (1 - ad) * curve(n)` for `n > 0`, and `0` inside the inner deadzone. Full deflection still reads `1 × sensitivity`. Use it to cancel a hidden deadzone that **[GAME]** applies *after* this mod (report it in Discovery); leave it at `0` otherwise, since a step at the inner deadzone makes tiny corrections harder. Never applied to Classic (the game's native response). The graph shows the step as a vertical rise at the inner deadzone (`wa_curve_graph_t.anti_deadzone_y`). Reset Stick Response clears it.
- **Game's Built-In Deadzone** toggle (`game_builtin_deadzone`): when **[GAME]** applies its own deadzone, expose a toggle so players can bypass it and let only this mod's deadzones apply.

### 2.3 Sensitivity
- **Sensitivity:** `0.25x–2.5x` (default `1.0x`).
- **Vertical Sensitivity:** `25%–200%` of horizontal (default `80%`).
- **ADS Sensitivity (controller):** `10%–200%` (default `75%`, `ads_sensitivity`). Look-stick multiplier while aiming down sights / scoped: `wa_stick_ads_multiplier(cfg, ads_amount)` = `1` at the hip, `ads_sensitivity` at full ADS, linear in the host's ADS blend in between (or use `wa_process_stick_ads()`, which runs `wa_process_stick()` and applies it). It stacks on top of the game's own zoom / FOV sensitivity scaling (e.g. `mods/zoom-sens` focal-length scaling). Stick only: mouse, gyro and Flick Stick are never scaled by it. Force Original Aim returns the unscaled pass-through. Reset Stick Response restores `75%`.

### 2.4 Look Acceleration
- **Modes:** `Off` / `Instant` / `Ramped` (default `Ramped`).
- Once deflection `>= threshold` (`0.3–1.0`, default `0.9`):
  - **Instant:** full acceleration (`level = 1.0`) immediately.
  - **Ramped:** wait `delay` (default `0.1s`), then ramp `0 -> 1` over `boost_time` (default `0.25s`) with smoothstep `t^2 * (3 - 2t)`.
- Acceleration level only rises while held past the threshold; on release it falls smoothly over `~0.1s` (never in a single frame).
- **Multiplier:** `1 + (amount - 1) * level`, `amount` in `1x–4x` (default `2.0x`).
- **Vertical Acceleration (`boost_vertical`):** vertical axis receives only `boost_vertical` of the extra speed (default `35%`).

### 2.5 Live Curve Graph in the Settings Menu
Use `wa_build_curve_graph()` to drive the menu widget:
- Axes: `x = stick deflection (0..1)`, `y = turn speed` scaled to `max(sensitivity, 1.0)`.
- Draw:
  1. Background box and border.
  2. Tinted band for the inner deadzone and a distinct tinted band past the outer deadzone (non-Classic).
  3. Subtle `25% / 50% / 75%` grid lines.
  4. Dotted linear reference line.
  5. Live curve (updating immediately as sliders move).
  6. For Custom 1–3, both Bezier control points and their handle lines to `(inner, anti_deadzone)` and `(outer, sens)`.
  7. With an anti-deadzone, a vertical step at the inner deadzone from `0` up to `anti_deadzone_y`.
  8. Optional live stick deflection marker.
- **Slope readout** (`start_slope`, `end_slope`, `peak_slope`, in units of the linear slope, of the unit curve before deadzones, anti-deadzone and sensitivity):
  - Bezier curves (Balanced, Glide, Custom): `start = y1 / x1`, `end = (1 - y2) / (1 - x2)`; a vertical tangent (`x1 = 0` with `y1 > 0`, or `x2 = 1` with `y2 < 1`) reports `WA_SLOPE_INFINITE` (`1e6`). `peak_slope` is the steepest chord over 256 steps (always finite).
  - Linear `1 / 1 / 1`; Steady `0 / 1.5 / 1.5`; Classic all `0` with no warnings (the game's native response is unknown to the core).
  - Show it as a plain line under the graph, e.g. *"Gentle start (0.40×) → quick edge (1.83×)"*.
- **Warnings:** `warn_dead_start` (start slope `< 0.2`): *"The first part of travel will feel dead"*. `warn_steep_edge` (end slope `> 2.6` or `x2 = 1`): *"Very steep at the edge: small shakes become big turns"*. Balanced correctly shows both; the Glide presets show neither.

### 2.6 Separate Reset Actions
- **Reset Stick Response** (`wa_reset_stick_response`): resets curve, inner/outer deadzones, sensitivity, vertical sensitivity, and built-in deadzone toggle. Leaves Look Acceleration and saved Custom 1–3 Bezier points intact.
- **Reset Look Acceleration** (`wa_reset_boost`): resets Look Acceleration settings only.
- **Reset Gyro Settings** (`wa_reset_gyro`): restores every gyro tuning default (vertical 75%, accel None, smoothing 3, tightening 2.5, relax 1.41, inverts off, button mode Always On, Player space) while **keeping the current gyro mode** (resetting tuning must not switch gyro off). Hosts with a per-device default space re-apply it afterwards.

### 2.7 Gyro Aim (JibbSmart's GyroWiki Pipeline)
- **Not a stick:** Gyro never passes through stick curves, stick deadzones, or Look Acceleration. Treat it like mouse look — real degrees in, in-game degrees out — added to the mouse look path so ADS sensitivity or free-aim applies automatically.
- **No hard deadzone** (tightening and smoothing replace a deadzone). Flick Stick (2.8) is an optional right-stick mode that pairs with gyro.
- **Mode:** `Off` / `Always On` / `While Aiming` (core default `Off`; the testing sandbox defaults to `Always On` so gyro controllers aim with gyro out of the box, keeping a phone's own gyro behind a separate opt-in). This is the master enable that predates the Gyro Button Mode; new ports should expose `Off` / `Always On` and use the button mode for ratcheting.
- **Sensitivity (natural units):** `0.0–20.0` in-game degrees per real degree (`1.0` = turning the device 1° turns the camera 1°; default `2.5`; menu slider `0–10`, typed values up to `20`). This is also the *slow* sensitivity when acceleration is on.
- **Vertical %:** `0%–200%` of horizontal (default `75%`; multiplies pitch only, on top of sensitivity and acceleration).
- **Gyro Acceleration (simple mode):** `None` (default) / `Low` / `Standard` / `High` / `Custom`. `Low` / `Standard` / `High` give fast sensitivity = `1.5x` / `2x` / `3x` slow, Start At `0`, Full At `75 deg/s`. `Custom` uses the raw values below (`wa_gyro_set_accel_preset` seeds them from the current curve, or fast = 2x slow / Start `0` / Full `75` when coming from `None`).
- **Auto-Calibrate When Still:** default ON, switchable (see Calibration).
- **Pause While Using Look Stick:** default OFF; gyro output is ignored while the look stick is deflected (host passes `stick_moving`). With Flick Stick on, pass `wa_flick_is_flicking()` instead so gyro pauses only during the flick itself (see 2.8).
- **Gyro Button Mode:** `Always On` (default) / `Off While Held` / `On While Held`. The host binds any face, shoulder or trigger button (no D-pad) and passes `button_held` to `wa_process_gyro` every frame, so the change takes effect on the frame the button is pressed or released.
- **Invert X / Invert Y:** flip the final horizontal / vertical output (default off). Advanced: **Invert Source Yaw / Roll** (`invert_yaw` / `invert_roll`) negate that controller axis (after bias removal) *before* the Gyro Space mapping, so they compose with every space.
- **Gyro Space:** `Local (Yaw)` / `Local (Roll)` / `Local (Yaw + Roll)` / `Player (Auto)` / `World`. The core default is `Player`; hosts pick per device: **Local on handheld/phone, Player with a controller or on desktop** (the sandbox does this per build).
  - **Player (Auto):** yaw from both turning and leaning the controller, regardless of hold angle. Maintain a smoothed unit gravity vector from the accelerometer (exponential smoothing, `tau = 0.1s`):
    - `worldyaw = dot((yaw, roll), (grav_y, grav_z))`
    - `yaw = sign(worldyaw) * min(|worldyaw| * relax, length(yaw, roll))`
    - **Relax factor** (Advanced, `1.0–2.0`, default `1.41` ≈ 45° buffer; `1.0` = strict world yaw).
    - `pitch` is always the controller's local pitch.
  - **World:** yaw is rotation about world up (`dot(rate, grav)`), pitch is rotation about the controller's X axis projected onto the horizontal plane (`p = normalize(x - grav * grav_x)`, `pitch = dot(rate, p)`), so aiming is the same however the device is held. With no accelerometer (no gravity estimate yet) World falls back to Player, which itself falls back to local yaw; hosts should say so in the UI (`wa_gyro_has_gravity`).
  - **Local (Yaw):** `yaw` = controller's local yaw axis (`rate[1]`) only; ignores roll and gravity.
  - **Local (Roll):** `yaw` = controller's local roll axis (`rate[2]`) only (steering-wheel style); ignores yaw and gravity.
  - **Local (Yaw + Roll):** combined `sum = rate[1] + rate[2]`, clamped in magnitude to `length(rate[1], rate[2])`, giving full sensitivity on pure yaw or pure roll without double-counting; ignores gravity.
- **Calibration:**
  - **Calibrate Now** button: averages raw gyro samples over `1.0s` while held still and stores the bias; output is `0` while calibrating.
  - **Auto-Calibrate When Still** (default ON): collects a `~1.0s` window of samples that stay within `2 deg/s` of the window mean (and, with an accelerometer, keep gravity within ~1.4°). A full window replaces the bias with its **average**, never a single sample. Any motion restarts the window, and a window mean above `10 deg/s` is treated as real rotation, not drift.
  - **Do not learn slow pans as drift:** a steady deliberate turn about gravity (e.g. 1–3 deg/s) passes every stillness test, because the samples are steady and the accelerometer can't see yaw. Once calibrated, a still window may move the bias by at most `0.3 deg/s` at once. A larger change applies only after `5` consecutive windows agree (~5 s), which real drift does and a pan doesn't. Otherwise the learned "bias" drags the aim back the opposite way at the pan's speed as soon as the hand stops. The first calibration and Calibrate Now still apply immediately.
  - **First-play prompt:** when gyro aim is on, a gyro is present, and no calibration has settled yet, prompt the player once to calibrate. Persist that it was answered; any settled calibration (manual or auto) also answers it.
  - Subtract bias from every sample.
- **Menu Tick While Paused:** Keep sampling and calibrating while the gyro menu pages are open even though gameplay is paused (`wa_gyro_menu_tick` uses real wall-clock `dt`, falling back to `1/60s` when `dt <= 0` or `dt > 0.25s`).
- **Exact Status Line Strings (`wa_gyro_status_text`):**
  - `"No gyro found on this controller"`
  - `"Calibrating... keep the controller still"`
  - `"Gyro ready (calibrated)"`
  - `"Gyro found - calibrate for best results"`
- **Per-Frame Processing Order** (deg/s after bias subtraction and space mapping; `speed = length(yaw, pitch)`):
  1. **Tightening** (Advanced, `0–30 deg/s`, default `2.5`): below the threshold, scale `(yaw, pitch)` by `speed / threshold` (steadies tiny movements with no hard cutoff).
  2. **Soft-Tiered Smoothing** (Advanced, single threshold `T`, `0–30 deg/s`, default `3`, `0` = off): the lower tier is `T/2`. Direct weight `w = clamp((speed - T/2) / (T - T/2), 0, 1)`; output `= input * w + smoothed(input * (1 - w))`, where `smoothed` is an exponential average (`tau = 0.1s`). Fully smoothed below `T/2`, blended up to `T`, untouched at or above `T`, so flicks are never delayed.
  3. **Acceleration** (JibbSmart; Advanced raw values: Slow Sensitivity, Fast Sensitivity `0–40`, Accel Start At `0–495 deg/s`, Accel Full At `5–500 deg/s`; Start is kept at least `5 deg/s` below Full by `wa_gyro_sanitize_accel`): `sens = lerp(slow, fast, clamp((speed - start) / (full - start), 0, 1))`.
  4. **Output Degrees:** `out_yaw = -yaw * sens * dt * (invert_x ? -1 : 1)`, `out_pitch = pitch * sens * vertical * dt * (invert_y ? -1 : 1)`. Verify sign conventions against **[GAME]**'s camera (SDL convention: `x = pitch`, `y = yaw` where `+` turns left, `z = roll`).
- **Smoothing State Reset:** Reset the smoothing filter state whenever gyro is off, forced original, paused by stick, blocked by the gyro button, calibrating, or set to `While Aiming` while not aiming.

### 2.8 Flick Stick (JibbSmart's GyroWiki, Optional)
Reference: JibbSmart, *Good Gyro Controls Part 2: The Flick Stick* (GyroWiki). Core API: `wa_flick_cfg_t`, `wa_flick_state_t`, `wa_process_flick()`.
- **Optional, default OFF** (`enabled`). When off, the look stick is the normal rate stick (curves, deadzones, Look Acceleration). When on, the host stops feeding the look stick into `wa_process_stick()` (feed `(0, 0)` so Look Acceleration decays) and adds the yaw from `wa_process_flick()` instead. Stick **pitch is ignored**; gyro handles pitch and fine aim.
- **Stick angle:** `angle = atan2(x, y)` — measured from up/forward, clockwise positive (up `0°`, right `+90°`, down `180°`, left `-90°`).
- **Flick:** when `|stick|` reaches **Flick Threshold** (`0.5–1.0`, default `0.9`) from inside, start a flick of `flick_size = snap(angle)`. Apply it as a **relative yaw delta** (never an absolute target, so gyro and mouse keep applying during the flick) over **Flick Time** (`0–0.5s`, default `0.1s`; `0` = instant) with ease-out `e(t) = 1 - (1 - t)^2`: each frame adds `(e(t_now) - e(t_last)) * flick_size`, so the deltas sum to exactly the flick angle. The flick keeps playing after the stick is released. If a new flick starts before the previous one finished, the unfinished remainder is applied at once first so every flick lands exactly.
- **Turn:** while held past the threshold, add the per-frame change in stick angle, wrapped to `[-π, π)` (shortest way round, so rotating across straight-down never jumps 360°), applied immediately through soft-tiered smoothing.
- **Turn Smoothing** (`0–0.5 rad`, default `0.1`, `0` = off): GyroWiki tiered smoothing of the angle change with threshold `T` and lower tier `T/2`: `w = clamp((|Δ| - T/2) / (T - T/2), 0, 1)`, output `= Δ * w + average(buffer of Δ * (1 - w))` (8-sample ring buffer). `T` is per 60 Hz frame and is scaled by `dt / (1/60)` so it behaves the same at any frame rate. The buffer is **cleared on release** (a turn never continues after the stick lets go).
- **Hysteresis:** engage at `threshold`, release only below `threshold - 0.05` (`WA_FLICK_RELEASE_MARGIN`), so stick noise at the rim cannot re-trigger flicks.
- **Flick Snap** (`None` default / `4-Way` / `8-Way`): rounds the flick angle to the nearest `90°` / `45°`; turning while held stays continuous.
- **Gyro interaction (Pause While Using Look Stick):** in flick mode, pass `wa_flick_is_flicking()` as `stick_moving`, so gyro pauses only during the short flick animation (when that option is on) and is never paused while turning with the held stick or resting at the rim. Gyro is otherwise unaffected and keeps doing fine aim and pitch.
- **Composition with free-aim:** apply the flick yaw directly to the camera rather than through a free-aim reticle (a 90–180° step would only slam the reticle into its deadzone edge).
- **Reset Flick Tuning** (`wa_reset_flick`) restores threshold/time/smoothing/snap and keeps the on/off switch. **Force Original Aim** (`force_original_aim`) returns `0` and clears flick state so the stick is back to 1:1 rate look. When paused (`dt <= 0`), output is `0` and state is preserved.

### 2.9 Global "Force Original Aim" Switch
- Provide a global **Force Original Aim** toggle (for fair / tournament play) that makes look input 1:1 with the unmodded game — native curve, native deadzone, no Look Acceleration, no gyro — **without overwriting any saved settings**, so disabling it restores every player's tuning immediately.

---

## 3. Recommended Menu Layout

- **Stick Response**
  - Look Curve (`Classic`, `Linear`, `Balanced`, `Steady`, `Glide Precise`, `Glide`, `Glide Balanced`, `Glide Responsive`, `Custom 1–3`)
  - Live Curve Graph + slope readout line and warnings
  - Sensitivity (`0.25x–2.5x`)
  - Vertical Sensitivity (`25%–200%`)
  - Inner Deadzone (`0%–40%`)
  - Outer Deadzone (`10%–100%`)
  - Anti-Deadzone (`0%–40%`, default `0%`)
  - Custom Curve `X1`, `Y1`, `X2`, `Y2` (`0.0–1.0`)
  - Game's Built-In Deadzone (checkbox)
  - Reset Stick Response
- **Look Acceleration**
  - Mode (`Off`, `Instant`, `Ramped`)
  - Acceleration Speed (`1x–4x`)
  - Stick Threshold (`30%–100%`)
  - Acceleration Delay (`0–0.5s`)
  - Ramp-Up Time (`0–1.0s`)
  - Vertical Acceleration (`0%–100%`)
  - Reset Look Acceleration
- **Gyro Aim**
  - Status line (`wa_gyro_status_text`) and first-play calibration prompt
  - Gyro Aim (`Off`, `Always On`, `While Aiming`)
  - Sensitivity (`0–10`, natural units) + Vertical % (`0%–200%`, default `75%`)
  - Gyro Acceleration (`None`, `Low`, `Standard`, `High`, `Custom`)
  - Auto-Calibrate When Still (default ON)
  - Pause While Using Look Stick (default OFF)
  - Gyro Space (`Local (Yaw)`, `Local (Roll)`, `Local (Yaw + Roll)`, `Player (Auto)`, `World`)
  - Gyro Button Mode (`Always On`, `Off While Held`, `On While Held`) + bound button (face / shoulder / trigger)
  - Invert X / Invert Y
  - Calibrate Now (hold still ~1s)
  - Reset Gyro Settings
  - Advanced (collapsed by default)
    - Smoothing Threshold (`0–30 deg/s`, default `3`)
    - Tightening (`0–30 deg/s`, default `2.5`)
    - Slow / Fast Sensitivity, Accel Start At, Accel Full At (editing switches the preset to `Custom`)
    - Player Relax Factor (`1.0–2.0`, default `1.41`)
    - Invert Source Yaw / Roll
- **Flick Stick** (with Gyro Aim; default OFF)
  - Flick Stick (on/off)
  - Flick Threshold (`0.5–1.0`, default `0.9`)
  - Flick Time (`0–0.5s`, default `0.1s`)
  - Turn Smoothing (`0–0.5 rad`, default `0.1`)
  - Flick Snap (`None`, `4-Way`, `8-Way`)
  - Reset Flick Tuning

---

## 4. Porting Rules

- **Frame-rate independent:** Always pass real `dt_sec`. When paused (`dt_sec <= 0`), return zero output and preserve runtime state.
- **Minimal upstream footprint:** Keep edits in **[GAME]**'s own files to tiny hook calls; put all mod logic in its own source file(s).
- **Persist every setting:** Save all stick, Look Acceleration, custom Bezier profile, gyro, Flick Stick, and global Force Original settings in **[GAME]**'s / the mod's config file.
- **Non-destructive additions:** When adding a new option later, keep existing defaults and behavior unchanged unless explicitly requested.
- **Confirm before expensive loops:** Before running token-expensive in-game screenshot loops or long build/debug cycles, ask and wait for confirmation.
- **Credits & commit hygiene:** Follow [`docs/PORTING_CONVENTIONS.md`](../../docs/PORTING_CONVENTIONS.md) — no AI mentions in source code comments/headers, credits only in docs/README, `Co-Authored-By:` trailer in AI-assisted commits, and never include session/conversation links.
