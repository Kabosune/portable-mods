# Porting Guide: Pogo Action (`pogo_action`)

You are porting a third-person **pogo-bounce action-platformer feel** (gravity shaping, sprint burst and air-stall, dash, dive, pogo bounce, hit-stop, a 3-hit combo, an auto-turning orbit camera and lock-on) into **[GAME]** (**[ENGINE]**: e.g. Godot 4, Unity, Unreal/UE4SS, a C/C++ decomp or a native mod loader).

The behaviour, tuning and quirks come from the owner's Godot 4.5 prototype (a `CharacterBody3D` player script, a damageable enemy script and the project's input map). The core reproduces that prototype by default (`Prototype` preset) and offers a corrected `Fixed` preset.

---

## 1. Two-Layer Architecture

1. **Engine-agnostic core (`core/pogo_action.h` / `core/pogo_action.c`)**
   - Pure C11, zero OS or engine dependencies, covered by `core/test_pogo_action.c`.
   - Compile it directly when **[ENGINE]** can link C (GDExtension, native plugins, FFI). Otherwise translate it 1:1 and port the unit tests first.
   - The core owns velocity shaping, timers, facing, the orbit camera angles, lock-on selection and hit-stop timing. **Collision, move-and-slide, hit detection, damage, animation and effects stay with the host.**
2. **[GAME] adapter (new code you write)**
   - Samples input, runs move-and-slide with the core's `move_vel`, writes the slid velocity back, reports hitbox contacts and lock-on candidates, applies the time scale and drives the camera node, animation and effects from the outputs.

---

## 2. Coordinate & Unit Contract

The core works in **right-handed Y-up meters and seconds** (the same frame as Godot):

- `+Y` is up. Character facing `facing_rad` points along `(sin f, 0, cos f)`; `0` faces `+Z`.
- Camera orbit angles are **degrees** (the tuned values are degrees). `cam_pitch_deg > 0` looks up.
  - Arm basis: `right = (cos y, 0, -sin y)`, `back = (sin y cos p, -sin p, cos y cos p)`, `forward = -back`.
  - Yaw `0`, pitch `0` looks down `-Z`; decreasing yaw turns the view right.
- Move stick: `move[0]` right `+`, `move[1]` forward `+` (Godot's `get_vector(left, right, forward, back)` has forward negative: pass `-y`).
- Look stick: `[0]` right `+`, `[1]` up `+`. Mouse delta: pixels, `[0]` right `+`, `[1]` down `+`.

For a Z-up engine (`+X` right, `+Y` forward, `+Z` up) convert at the boundary: `core = (x, z, -y)`, `engine = (x, -z, y)` (determinant `+1`). With that map the core camera yaw equals a "0 faces `+Y`, `+CCW` around `+Z`" yaw. The sandbox adapter (`sandbox/src/pogo_mode.cpp`) is a working example. Never edit the core to suit one engine's axes.

---

## 3. Stepping Contract

| Call | When | Time base |
| :--- | :--- | :--- |
| `pa_step(params, input, state, out)` | Once per fixed physics tick (the prototype ran at Godot's default **60 Hz**) | Time-scaled `dt` |
| `pa_apply_move_result(state, out, slid_vel)` | Right after the host's move-and-slide | — |
| `pa_camera_step(params, cam_input, state)` | Once per rendered frame | Time-scaled frame `dt` (Godot's `_process` delta) |
| `pa_hitstop_update(params, state, real_dt)` | Once per rendered frame, before the physics ticks | **Real** (unscaled) seconds; returns the time scale to apply |

Per tick:
1. Fill `pa_input_t`: `dt`, `move`, `held` / `pressed` / `released` (`PA_BTN_*`; `pa_button_edges()` derives edges from held masks; latch edges between ticks when the render rate is higher than the tick), `on_floor` from the **last** move, character `pos`, the hitbox contacts since the last tick (`hits`) and the lock-on candidates (`targets`, with stable nonnegative 32-bit ids and finite positions).
2. `pa_step()`; it returns `0` and changes nothing when `dt` is not finite or `<= 0`.
3. Move the character with `out.move_vel` (move-and-slide), then `pa_apply_move_result(state, &out, slid_velocity)`.
4. React to `out.events` (`PA_EV_*`): start the hitbox on `PA_EV_ATTACK` (open while `state.attack_timer > 0`), play combo animations on `PA_EV_COMBO_STEP` (`out.combo_step`), flip the sprite on `PA_EV_POGO`, and so on. `out.anim`, `out.fx_dash_trail` and `out.fx_sprint_ground` mirror the prototype's sprite and particle choices.

Hitbox contacts: report each body once per contact start (`body_entered`), as `pa_hit_t { damageable, pogoable }`. The host applies damage itself (`PA_EV_HIT_CONFIRM` tells you a damageable body was hit). `pa_attack_box()` returns the prototype's hitbox in world space (a `3.78 x 3.75 x 4.07 m` box centred `1.15 m` ahead and `0.38 m` below the origin, yawed by `facing_rad`).

---

## 4. Mechanics and Tick Order

`pa_step()` follows the prototype's `_physics_process` order exactly:

0. **Hits** (signals arrive before the tick). Airborne: pogo. Damageable: request `hit_hitstop`, then (Prototype) pogo again. See quirk 3.
   - **Pogo:** request `pogo_hitstop`, set dive lock, clear both sprint cooldowns, start the pogo rise (`pogo_hold_time` window), `vel.y = max(vel.y, pogo_velocity)`.
1. **Gravity.** `g = gravity`. Falling (`vel.y < 0`): `g *= fall_gravity_mult` and the pogo rise ends. Rising (`vel.y > 0`):
   - Pogo rise: `g *= pogo_gravity_mult`, and `*= low_jump_gravity_mult` unless attack is held inside `pogo_hold_time`.
   - Otherwise: releasing jump starts the jump-cut (`g *= jump_cut_gravity_mult` for `jump_cut_time`); without the cut, `g *= low_jump_gravity_mult` unless jump is held inside `jump_hold_time`.
   - Gravity applies only in the air and not while dashing. **Friction is `ground_friction` (120) on the floor or while dashing, `air_friction` (5) in the air.** On the floor or while dashing the pogo rise and jump-cut reset.
2. **Dash state:** count down; when it ends, decelerate horizontal speed once by friction, then cap it at `dash_exit_speed` keeping its direction (`0` = no cap). (Prototype: this tick moves twice, see quirk 1.)
3. **Timers:** on the floor coyote time refills and both sprint cooldowns clear; in the air coyote time counts down. A lock-on target missing from `targets` unlocks.
4. **Actions:**
   - Jump on press when on the floor or within coyote time: `vel.y = jump_velocity`, start the hold window.
   - Dive lock clears when dive is released or on the floor. Dive (held, airborne, unlocked): `vel.y = -dive_down_speed`; with move input, horizontal velocity = facing × `dive_forward_speed` (steer by turning: facing follows the stick).
   - Dash on press when not dashing: velocity = facing × `dash_speed`, `vel.y = 0`, for `dash_duration`.
   - Attack on press: opens the hitbox window (`attack_window`).
   - Combo on press: sets dive lock, then (if off cooldown and past the per-hit delay) advances the string: `combo_window`, `combo_attack_delay`, horizontal lunge along facing (`combo_lunge_speed`), `vel.y = combo_air_float` in the air; hit `combo_hits` starts `combo_cooldown` and resets the count.
   - Lock-on: toggle (or hold) using `pa_select_lock_target()`: candidates within `lock_range` whose direction has `dot(search_dir, dir_to_target) > lock_min_alignment`, best alignment wins. `search_dir` is the camera-relative stick direction (flattened), or the camera look direction (pitch included) with no stick.
   - Combo timers count down; the count resets when the window expires.
5. **Movement:** the camera-relative direction (`pa_move_direction()`, unit length: stick magnitude is ignored, as in the prototype). Target speed is `max_speed` (× `sprint_multiplier` while sprint is held); acceleration is `acceleration` (× `air_control` in the air), applied **per axis** with `move_toward`.
   - Sprint press with move input: if the burst cooldown is clear, snap horizontal velocity to direction × (sprint speed + `sprint_boost`) and start `sprint_burst_cooldown`; if falling and the stall cooldown is clear, **air-stall** (`vel.y = 0`, `sprint_stall_cooldown`).
   - Facing turns toward the move direction with `lerp_angle(..., facing_turn_rate * dt)` unless locked.
   - No input: per-axis friction toward zero.
   - Locked: facing points at the target (same height).

Camera (`pa_camera_step`, the prototype's `_process`):
- FOV lerps to `sprint_fov_deg` while sprint is held, else `base_fov_deg`, weight `fov_lerp_rate * dt`.
- **Locked:** yaw/pitch `lerp_angle` (weight `lock_cam_lerp_rate * dt`) toward the target point `lock_target_height` above its origin, seen from the arm pivot; pitch clamped to `±lock_pitch_limit_deg`. Mouse and stick look are ignored.
- **Manual:** mouse look (`mouse_deg_per_px`), which sets the `manual_override_time` timer and zeroes the auto-turn speed; then, when the override has run out:
  - **Auto-turn** from side input: wait `turn_delay`, then ramp (`turn_ramp`/s) toward `-move_x * turn_max`, rotating `turn_speed * turn_deg_per_unit` deg/s. A sign flip of the side input resets speed and delay; releasing it ramps the speed back to zero.
  - **Auto-pitch** with any move input: outside the `[pitch_neutral_low_deg, pitch_neutral_high_deg]` safe zone, move back toward the zone at `auto_pitch_speed` deg/s.
- Strafe tilt: roll lerps to `-move_x * tilt_deg` (weight `tilt_lerp_rate * dt`).
- Stick look above `stick_look_threshold_sq`: sets the override, zeroes auto-turn, turns by `stick_look_deg` (per frame or per second, see quirk 6) and clamps pitch to `[pitch_min_deg, pitch_max_deg]`.
- `pa_camera_pose()` gives the pivot (`cam_pivot_offset` from the character origin), the arm end (`cam_distance` along `back`) and the forward vector. Shorten the arm on collision host-side (spring arm).

Hit-stop: every request holds the time scale at `hitstop_time_scale` for its duration in **real** time. The host sets its engine time scale from `pa_hitstop_update()`.

---

## 5. Presets and Prototype Quirks

Both presets share every tuned value except `dash_speed` (`Fixed`: 38.5 m/s, see quirk 1) and `dash_exit_speed` (`Fixed`: 15.5 m/s, see below). `Prototype` keeps each quirk; `Fixed` clears them. Each quirk is also an independent `quirk_*` flag.

| # | Flag | Prototype behaviour (default) | `Fixed` |
| :--- | :--- | :--- | :--- |
| 1 | `quirk_dash_double_move` | While dashing, move-and-slide runs twice per tick, so the dash covers about **6.1 m** (stick held along facing; 2 × 21 m/s × 0.15 s ≈ 6.3 m before friction) instead of about **3.2 m**. Modelled as `out.move_vel = v_before_actions + v_final` with `out.double_move = 1`; `pa_apply_move_result()` rescales the slid velocity per axis so a blocked axis stays blocked. | One move per tick, with `dash_speed = 38.5` so the stick dash keeps today's distance (**6.10 m** vs **6.07 m**). A plain double of 21 (42 m/s) would overshoot to 6.68 m, because the prototype's dash-start tick moves only once and the stick's pull toward run speed slows a faster dash proportionally less; 38.5 is the closest 0.5 m/s step. |
| 2 | `quirk_hitstop_short` | The hit-stop timer ignores time scale and waits `duration × 0.05`, so a 0.1 s hit-stop lasts **5 ms** (about one frame or less); the first expiring request restores time even if newer ones are pending (a damageable hit's three requests end after 2.5 ms). | Full `duration` in real time (pogo 0.05 s, damageable hit 0.1 s); overlapping requests extend it. |
| 3 | `quirk_pogo_any_hit` | Any airborne hitbox contact pogos, including walls and the floor (the hitbox reaches 2.26 m below the feet). | Only `damageable` or `pogoable` contacts pogo. |
| 3b | `quirk_pogo_double_on_damage` | A damageable airborne hit pogos twice (before and after damage): 3 hit-stop requests, one bounce. | One pogo per hit. |
| 4 | `quirk_combo_dive_lock_always` | A combo press sets dive lock even when the combo is on cooldown or delay. | Only a combo hit that fires sets dive lock. |
| 5 | `quirk_move_basis_pitch` | The move (and lock-on) direction is built from the **pitched** camera basis, so diagonals lean toward strafe as the camera pitches (at −60° a 45° diagonal becomes about 63°). | Flattened basis: diagonals stay 45°. |
| 6 | `quirk_stick_look_per_frame` | Stick look turns `stick_look_deg = 2.5°` **per rendered frame** (150°/s at 60 fps, 360°/s at 144 fps). | `stick_look_deg = 150` deg/s, scaled by `dt`. |
| 7 | `quirk_dash_no_input_friction` | A dash with **no stick input** is braked by ground friction (120) every dashing tick, because the no-input branch still runs: about **3.3 m** instead of about 6.1 m. | No friction while dashing without input: about **6.42 m** at 38.5 m/s, close to the stick dash. |

Quirks 5–7 were found while porting; they are kept in `Prototype` for the same reason as the four listed ones. `Fixed` also changes two tuned values: `dash_speed` 21 → 38.5 (see quirk 1) and `dash_exit_speed` 0 → 15.5.

**Dash exit speed.** The faster single-move dash would otherwise end at about 32.7 m/s instead of the Prototype's 15.15 m/s and slide much further. `dash_exit_speed` caps horizontal speed at the point where the dash ends (after the end-of-dash friction, before the tick's steering). 15.5 m/s is the Prototype stick dash's speed at that same point (21 − 10 × 0.35 stick pull − 2.0 end friction), so the Fixed stick dash leaves its end tick at exactly the Prototype's 15.15 m/s.

| Dash from rest, stick held / no stick | Dash distance | Exit speed | Total after 1 s |
| :--- | :--- | :--- | :--- |
| Prototype | 6.07 m / 3.32 m | 15.15 / 0 m/s | 13.81 m / 3.32 m |
| Fixed (`dash_exit_speed` 15.5) | 6.10 m / 6.42 m | 15.15 / 13.5 m/s | 13.58 m / 7.29 m |
| Fixed without the cap | 6.10 m / 6.42 m | 32.65 / 34.5 m/s | 26.16 m / 11.67 m |

The Fixed stick total is 0.23 m shorter only because the Prototype end tick still moves twice. Without the stick, the capped exit is then braked by ground friction (120), so the slide stops within about 0.9 m. Behaviour kept in both presets (not quirk flags, documented so ports do not "fix" them by accident):
- Air dashes are unlimited (one at a time) and hold height (no gravity while dashing); a jump pressed during a dash keeps its full upward speed until the dash ends.
- Any jump release while rising (outside a pogo) starts the jump-cut, including after a combo air float.
- The prototype's sprite never shows its dash animation: the walk/idle/jump calls later in the tick override it. `out.anim` reports what actually plays.

---

## 6. Prototype Constant → Core Parameter

| Prototype constant / literal | Value | Core parameter |
| :--- | :--- | :--- |
| `MAX_SPEED` | 7.0 | `max_speed` |
| `ACCELERATION` | 21.0 | `acceleration` |
| `FRICTION` (declared 20, overwritten every tick) | 120 floor or dashing / 5 air | `ground_friction` / `air_friction` |
| `AIR_CONTROL` | 0.8 | `air_control` |
| `SPRINT_MULTIPLIER` | 2.25 | `sprint_multiplier` |
| `SPRINT_BOOST` | 8.0 | `sprint_boost` |
| `SPRINT_HORIZONTAL_COOLDOWN` | 0.2 | `sprint_burst_cooldown` |
| `SPRINT_VERTICAL_COOLDOWN` | 2.0 | `sprint_stall_cooldown` |
| facing `lerp_angle` weight `12.0 * delta` | 12.0 | `facing_turn_rate` |
| `GRAVITY` | 20.0 | `gravity` |
| `FALL_GRAVITY_MULTIPLIER` | 1.5 | `fall_gravity_mult` |
| `LOW_JUMP_GRAVITY_MULTIPLIER` | 2.0 | `low_jump_gravity_mult` |
| `JUMP_VELOCITY` | 22.0 | `jump_velocity` |
| `JUMP_BOOST_DURATION` | 0.3 | `jump_hold_time` |
| `JUMP_CUT_GRAVITY_MULTIPLIER` | 5.0 | `jump_cut_gravity_mult` |
| `JUMP_CUT_DURATION` | 0.1 | `jump_cut_time` |
| `COYOTE_TIME` | 0.15 | `coyote_time` |
| `DASH_SPEED` (dash) | 21.0 (`Fixed`: 38.5, single move) | `dash_speed` |
| — (no prototype constant; Fixed only) | 0 = off (`Fixed`: 15.5) | `dash_exit_speed` |
| `DASH_SPEED` (dive forward) | 21.0 | `dive_forward_speed` |
| `DASH_DURATION` | 0.15 | `dash_duration` |
| `DIVE_SPEED` | 25.0 | `dive_down_speed` |
| second `move_and_slide()` while dashing | — | `quirk_dash_double_move` |
| no-input friction branch still running while dashing | — | `quirk_dash_no_input_friction` |
| `POGO_FORCE_MAX` | 22.0 | `pogo_velocity` |
| `POGO_GRAVITY_MULTIPLIER` | 1.4 | `pogo_gravity_mult` |
| `POGO_BOOST_DURATION` | 0.135 | `pogo_hold_time` |
| `Engine.time_scale = 0.05` | 0.05 | `hitstop_time_scale` |
| `apply_hit_stop(0.05)` in the pogo | 0.05 | `pogo_hitstop` |
| `apply_hit_stop(0.1)` on a damageable hit | 0.1 | `hit_hitstop` |
| timer `duration * 0.05`, ignore time scale | — | `quirk_hitstop_short` |
| pogo on every airborne contact / second pogo after damage | — | `quirk_pogo_any_hit` / `quirk_pogo_double_on_damage` |
| hitbox `monitoring` timer in the normal attack | 0.1 | `attack_window` |
| hitbox `CollisionShape3D` offset (under the facing node) | (0.033, −0.382, 1.150) | `attack_box_offset` |
| hitbox `BoxShape3D` size | (3.776, 3.754, 4.074) | `attack_box_size` |
| combo animations `combo1..3` | 3 | `combo_hits` |
| `COMBO_WINDOW` | 0.8 | `combo_window` |
| `ATTACK_DELAY` | 0.2 | `combo_attack_delay` |
| `COMBO_COOLDOWN` | 1.0 | `combo_cooldown` |
| `LUNGE_SPEED` | 10.0 | `combo_lunge_speed` |
| `FLOAT_FORCE` | 4.0 | `combo_air_float` |
| `dive_locked = true` before the cooldown check | — | `quirk_combo_dive_lock_always` |
| `BASE_FOV` | 85.0 | `base_fov_deg` (vertical) |
| `SPRINT_FOV` | 95.0 | `sprint_fov_deg` |
| `FOV_CHANGE_SPEED` | 8.0 | `fov_lerp_rate` |
| `CAM_TILT_AMOUNT` | 2.0 | `tilt_deg` |
| tilt lerp weight `delta * 5.0` | 5.0 | `tilt_lerp_rate` |
| `CAM_MAX_TURN_SPEED` | 2.5 | `turn_max` |
| auto-turn `current_turn_speed * 50 * delta` | 50 | `turn_deg_per_unit` |
| `CAM_TURN_DELAY` | 0.2 | `turn_delay` |
| `CAM_TURN_RAMP_UP` | 3.0 | `turn_ramp` |
| `CAM_MANUAL_OVERRIDE` | 0.3 | `manual_override_time` |
| `CAM_AUTO_PITCH_SPEED` | 20.5 | `auto_pitch_speed` |
| `CAM_PITCH_NEUTRAL_LOW` / `HIGH` | −35 / 22 | `pitch_neutral_low_deg` / `pitch_neutral_high_deg` |
| `CAM_PITCH_MIN` / `MAX` | −86 / 86 | `pitch_min_deg` / `pitch_max_deg` |
| `CAM_SENSITIVITY` (mouse, per pixel) | 0.05 | `mouse_deg_per_px` |
| `CAM_SENSITIVITY * 50` (stick, per frame) | 2.5 | `stick_look_deg` + `quirk_stick_look_per_frame` |
| stick `length_squared() > 0.05` | 0.05 | `stick_look_threshold_sq` |
| move direction from the pitched `spring_arm.transform.basis` | — | `quirk_move_basis_pitch` |
| `SpringArm3D` position in the player scene | (0.114, 0.241, 0.403) | `cam_pivot_offset` |
| `SpringArm3D.spring_length` | 6.0 | `cam_distance` |
| `LOCK_ON_DISTANCE` | 20.0 | `lock_range` |
| lock-on `alignment > 0.5` | 0.5 | `lock_min_alignment` |
| `LOCK_ON_IS_TOGGLE` | true | `lock_toggle` |
| `LOCK_ON_PITCH_LIMIT` | 70.0 | `lock_pitch_limit_deg` |
| locked camera lerp weight `delta * 10.0` | 10.0 | `lock_cam_lerp_rate` |
| locked aim point `target_pos.y += 1.0` | 1.0 | `lock_target_height` |
| Godot physics tick (project default) | 60 Hz | host tick (`pa_input_t.dt`) |
| input-map deadzones | 0.2 | host (apply before filling `move` / `look_stick`) |
| pogo flip tween (360° pitch over 0.4 s, cubic out; 35 % chance of an extra yaw spin) | — | host cosmetic on `PA_EV_POGO` |
| enemy `max_health` / white flash 0.1 s | 3 / 0.1 | host (enemy logic) |

---

## 7. Discovery First (Report Before Writing Code)

Inspect **[GAME]** / **[ENGINE]** and report:
1. **Tick hook:** the fixed physics callback (and its rate) where the character's velocity is set before move-and-slide; plus a per-frame callback for the camera.
2. **Character velocity (R/W)** and **position (R)**, and the floor flag after a move.
3. **Move-and-slide:** how to move with a velocity and read the slid velocity back; whether the engine adds its own gravity, floor snapping or air drag (turn those off, or hook after them).
4. **Hit detection:** an overlap volume (or sweep) for the attack hitbox that reports contact starts, and how to tell damageable bodies and pogo surfaces apart.
5. **Time scale:** a global time-scale control and a real-time clock.
6. **Camera rig:** a pivot or spring arm whose yaw/pitch/roll and FOV you can set, with collision.
7. **Inputs:** move/look sticks (with their deadzones), mouse delta, and buttons for jump, sprint, dash, dive, attack, combo and lock-on.
8. **Axes and units:** up axis, handedness and `units_per_meter`.

---

## 8. Safety Guards

- `dt <= 0` or non-finite: `pa_step()` and `pa_camera_step()` do nothing. Non-finite inputs and state are sanitized.
- Skip velocity writes (keep latching button edges) during death, cutscenes, pause menus, loading, vehicles, swimming and scripted traversal. Reset `dashing`, `pogo_boosting` and the hit-stop list when leaving those states, and restore the time scale to 1.
- Map touch and trackpad look in degrees (positive up) to `mouse_px = (dx, -dy) / mouse_deg_per_px` when sensitivity is positive. Keep stick look positive up. Clear held actions on mode changes.
- Keep the mod off by default in an existing game (`start_enabled = false`) with a toggle, and persist the preset and quirk flags.

---

## 9. Godot 4 (GDScript) Port

The core already uses Godot's frame, units and helper semantics (`move_toward`, `lerp_angle`, `lerp`), so a Godot port needs **no axis conversion**. Two routes:

- **A. GDExtension (C):** wrap `pogo_action.c` in a small GDExtension class. Fastest to keep in sync with this repository.
- **B. GDScript translation (recommended for the next worker):** translate `pogo_action.c` 1:1 into `pogo_action_core.gd` (a `RefCounted` holding `params` and `state` as member variables), keeping function names (`step`, `apply_move_result`, `camera_step`, `hitstop_update`, `select_lock_target`, `camera_pose`). GDScript floats are 64-bit; timer edges may land one tick later or earlier than the C core, which is fine. Port `core/test_pogo_action.c` to a headless test script (or GUT) and run it before wiring the scene.

### 9.1 Scene

```
Player (CharacterBody3D, script: player.gd)
├── Visuals (Node3D)                 # rotation.y = state.facing_rad
│   ├── Sprite / model               # animation from out.anim; pogo flip tween on PA_EV_POGO
│   └── Hitbox (Area3D, monitoring off; CollisionShape3D = params.attack_box_offset / attack_box_size)
├── CollisionShape3D (capsule)
└── SpringArm3D                      # position = params.cam_pivot_offset, spring_length = params.cam_distance
    └── Camera3D                     # rotation_degrees.z = state.cam_roll_deg, fov = state.cam_fov_deg
```

Set `SpringArm3D.rotation_degrees = Vector3(state.cam_pitch_deg, state.cam_yaw_deg, 0)` each frame. Keep the SpringArm's own collision (it only moves the camera along the arm). Add the player to the spring arm's excluded objects if its capsule blocks the arm.

### 9.2 Input map

Matches the prototype's project input map (keep its 0.2 deadzones):

| Action | Prototype binding | `PA_BTN_*` |
| :--- | :--- | :--- |
| `move_left/right/forward/back` | WASD, left stick | `move` (`Vector2(x, -y)`) |
| `cam_left/right/up/down` | right stick | `look_stick` (`Vector2(x, -y)`) |
| `jump` | Space, A | `PA_BTN_JUMP` |
| `sprint` | Shift, RT | `PA_BTN_SPRINT` |
| `dash` | RB (no key in the prototype; add one) | `PA_BTN_DASH` |
| `dive` | LT (no key in the prototype; add one) | `PA_BTN_DIVE` |
| `attack` | RMB, Y | `PA_BTN_ATTACK` |
| `special_attack` | LMB, X | `PA_BTN_COMBO` |
| `lock_on` | Ctrl, LB | `PA_BTN_LOCK_ON` |

### 9.3 Player script outline

```gdscript
extends CharacterBody3D

var core := PogoActionCore.new()          # translated pogo_action.c (or the GDExtension class)
var params := core.preset_defaults(PogoActionCore.PRESET_PROTOTYPE)
var state := core.state_init(params, 0.0, 0.0)
var prev_held := 0
var latched_pressed := 0
var latched_released := 0
var pending_hits: Array = []
var mouse_px := Vector2.ZERO
var last_real_usec := Time.get_ticks_usec()

func _held_mask() -> int:
    var m := 0
    if Input.is_action_pressed("jump"): m |= PogoActionCore.BTN_JUMP
    if Input.is_action_pressed("sprint"): m |= PogoActionCore.BTN_SPRINT
    if Input.is_action_pressed("dash"): m |= PogoActionCore.BTN_DASH
    if Input.is_action_pressed("dive"): m |= PogoActionCore.BTN_DIVE
    if Input.is_action_pressed("attack"): m |= PogoActionCore.BTN_ATTACK
    if Input.is_action_pressed("special_attack"): m |= PogoActionCore.BTN_COMBO
    if Input.is_action_pressed("lock_on"): m |= PogoActionCore.BTN_LOCK_ON
    return m

func _input(event):
    if event is InputEventMouseMotion:
        mouse_px += event.relative         # applied once per frame in _process

func _process(delta):
    # Hit-stop on real time, then the camera on the scaled frame delta
    var now := Time.get_ticks_usec()
    Engine.time_scale = core.hitstop_update(params, state, (now - last_real_usec) / 1e6)
    last_real_usec = now
    var held := _held_mask()
    var e := core.button_edges(prev_held, held)   # [pressed, released]
    prev_held = held
    latched_pressed |= e[0]
    latched_released |= e[1]
    var mv := Input.get_vector("move_left", "move_right", "move_forward", "move_back")
    var look := Input.get_vector("cam_left", "cam_right", "cam_up", "cam_down")
    core.camera_step(params, {
        dt = delta, move = Vector2(mv.x, -mv.y), look_stick = Vector2(look.x, -look.y),
        mouse_px = mouse_px, sprint_held = Input.is_action_pressed("sprint"),
        pos = global_position }, state)
    mouse_px = Vector2.ZERO
    $SpringArm3D.rotation_degrees = Vector3(state.cam_pitch_deg, state.cam_yaw_deg, 0.0)
    $SpringArm3D/Camera3D.rotation_degrees.z = state.cam_roll_deg
    $SpringArm3D/Camera3D.fov = state.cam_fov_deg

func _physics_process(delta):
    var mv := Input.get_vector("move_left", "move_right", "move_forward", "move_back")
    var out := core.step(params, {
        dt = delta, move = Vector2(mv.x, -mv.y), held = prev_held,
        pressed = latched_pressed, released = latched_released,
        on_floor = is_on_floor(), pos = global_position,
        hits = pending_hits, targets = _lock_candidates() }, state)
    latched_pressed = 0
    latched_released = 0
    pending_hits.clear()
    velocity = out.move_vel
    move_and_slide()
    core.apply_move_result(state, out, velocity)
    $Visuals.rotation.y = state.facing_rad
    $Visuals/Hitbox.monitoring = state.attack_timer > 0.0
    # out.events -> animations, pogo flip tween, particles (out.fx_*), combo slash, damage feedback

func _on_hitbox_body_entered(body):
    if body == self: return
    pending_hits.append({ damageable = body.has_method("take_damage"),
                          pogoable = body.is_in_group("pogo") })
    if body.has_method("take_damage"): body.take_damage(1)

func _lock_candidates() -> Array:
    var list := []
    for enemy in get_tree().get_nodes_in_group("enemy"):
        list.append({ id = enemy.get_instance_id(), pos = enemy.global_position })
    return list
```

Notes:
- `get_vector` returns forward as negative `y`; the core wants forward positive, hence `-mv.y` (and `-look.y` for look up).
- The hitbox reports bodies already inside when monitoring turns on, as in the prototype; each body counts once per window.
- `move_and_slide()` in Godot scales by its own physics delta, so set `velocity = out.move_vel` and read `velocity` back after the call.
- Pass the time-scaled `delta` Godot gives you (both callbacks) and the real delta only to `hitstop_update`.
- To reproduce the prototype exactly, keep `PRESET_PROTOTYPE`; to compare, switch the preset or a single `quirk_*` flag at runtime.

---

## 10. Behaviour Not Mapped 1:1

- **Dash double move:** the prototype's extra `move_and_slide()` runs before the actions and has its own collision pass and floor check. The core sums both passes into one `move_vel` (exact displacement in open space) and keeps one floor flag per tick.
- **Hit timing:** hitbox contacts are applied at the start of the next tick (where Godot dispatches area signals), using the floor flag from the last move.
- **Mouse look:** the prototype applies and clamps each mouse event; the core applies the frame's summed delta and clamps once. Only extreme pitch flicks differ.
- **Hitbox from animations:** the prototype's binary `attack_logic` animation may also toggle the hitbox; it is not readable as text, so the core models only the scripted 0.1 s window. Combo animations keep the hitbox off.
- **Cosmetics:** sprite animations, the random pogo flip/spin tween, particles and slash meshes are host-side (events and `fx_*` flags drive them).
- **Spring-arm collision, deadzones and enemy logic** are host-side.

---

## 11. Credits

- **Author & Maintainer:** KaboWabo/Kabosune (me :3), from their Godot 4.5 pogo prototype.
- **AI Assistance:** Claude Opus 5.5 (C11 port, tests, sandbox integration and this guide).
