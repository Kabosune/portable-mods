# Porting Guide: Quake Movement (`qm_physics`)

You are porting a standalone, toggleable arena/movement-shooter locomotion mod into **[GAME]** (**[ENGINE]** â€” e.g. C/C++ decomp, Rust recomp, Unity/BepInEx, Unreal/UE4SS, or native DLL mod loader).

---

## 1. Two-Layer Architecture

Keep the mod strictly split into two layers:

1. **Engine-Agnostic Physics Solver (`core/qm_physics.h` / `core/qm_physics.c`)**
   - Pure C11, zero OS or engine dependencies.
   - If **[ENGINE]**'s mod loader supports C/C++ (or FFI to a compiled static/dynamic C library), compile `qm_physics.c` directly instead of rewriting it. Otherwise translate `qm_step()` 1:1 into the target language and mirror the unit tests in `core/test_qm_physics.c`.
   - Deterministic single-tick step:
     ```c
     qm_step(const qm_params_t* params, const qm_input_t* input,
             const qm_state_t* in_state, qm_state_t* out_state);
     ```

2. **[GAME] Engine Adapter (new code you write)**
   - Hooks **[GAME]**'s per-frame or per-physics-tick update.
   - Translates **[GAME]**'s coordinate system, world units, camera orientation, analog/digital inputs, and character state flags into `qm_input_t` and `qm_state_t`.
   - Writes `out_state.vel` back to the player character only when all safety guards pass.
   - Provides a toggle hotkey/chord, preset switcher, config persistence, and optional tuning UI/overlay.

---

## 2. Coordinate System & Unit-Conversion Contract (Critical)

`qm_physics` operates in **right-handed Z-up meters**:
- `+X` = Right (at `cam_yaw_rad = 0`)
- `+Y` = Forward (at `cam_yaw_rad = 0`)
- `+Z` = Up
- `cam_yaw_rad = 0` faces `+Y`; positive yaw rotates counter-clockwise around `+Z`:
  - `forward = (-sin(yaw), cos(yaw), 0)`
  - `right   = ( cos(yaw), sin(yaw), 0)`
  - Given a world horizontal forward vector `(fx, fy)` in Z-up space, `cam_yaw_rad = atan2f(-fx, fy)`.

**Before calling `qm_step()`:**
1. Convert **[GAME]**'s player velocity, position, and floor `slope_normal` into **Z-up meters** using an explicit axis remap and a single `UNIT_SCALE` constant (for example, if **[ENGINE]** is Y-up, map vertical `Y -> Z` while preserving handedness, and divide positions/velocities by `UNITS_PER_METER`).
2. Convert `out_state.vel` back into **[GAME]**'s native axes and units before writing it to the player.
3. Never modify `qm_physics.c` to match a single game's axes or units â€” keeping the core in Z-up meters ensures all 8 presets remain valid across every port.

---

## 3. Presets & Solver Execution Order

The solver ships with 9 live-switchable presets. **(estimate)** means made from public knowledge and tuned by feel, not
checked against the game's own code. `qm_preset_label()` gives the name with that mark for menus, `qm_preset_is_estimate()`
tells which presets have it, and names, keys and saved values stay without it:

| Preset | Key (`qm_preset_key`) | Key Mechanics |
| :--- | :--- | :--- |
| **Quake VQ3 (estimate)** | `quake_vq3` | Classic Q3A `PM_Friction` + `PM_Accelerate` + uncapped `PM_AirAccelerate` strafe-jumping, auto-bhop (`max_speed=9.5`, `ground_accel=10`, `air_accel=1`, `air_wish_cap=9.5`, `friction=6`, `gravity=20`, `jump_speed=7.0`). |
| **Quake CPMA (estimate)** | `quake_cpma` | VQ3 strafe-jumping + snappy ground (`ground_accel=15`, `friction=8`) + `CPM_AirControl` (`air_control=6.0`) turning on pure W/S or A/D + pure A/D `cpm_strafe_accel=70` (`cap=1.05`) + `air_stop_accel=2.5` braking. |
| **Half-Life (estimate)** | `half_life` | GoldSrc/Source low air-wishspeed cap (`0.95 m/s`), high `air_accel=120`, low `friction=4.0`, auto-bhop, and crouch-jump boost (`+0.55 m/s`). |
| **Apex Legends** | `apex_legends` | Stock legend values from the game's data: walk/sprint/crouch speeds, boosted slide with cap, cooldown and fixed plus percentage decay, slide jumps, [tap strafing and optional traversal](AIR_MOVEMENT.md), wall bounce, landing jump penalties. See `APEX_INTEGRATION.md` |
| **Deadlock (estimate)** | `deadlock` | Directional ground/air dash (`13.5 m/s`, 3 stamina pips, `5s` recharge, reduced air gravity during dash), timed dash-jump momentum burst (`+4.2 m/s` horizontal, `+1.0 m/s` vertical in `0.06â€“0.36s` window), crouch-slide, and wall-bounce. |
| **Custom** | `custom` | Hybrid sandbox exposing all mechanics for live tuning via sliders or config file. |
| **Titanfall 2** | `titanfall2` | Pilot kit: sprint, double jump, wall running and wall jumps, boosted sprint slide with fixed plus percentage decay, slide hops, camera lean output. See `TITANFALL_INTEGRATION.md` |
| **Titanfall 2 (original port attempt)** | `titanfall2_classic` | Our first Titanfall 2 port: mostly the same numbers under rules of our own. In the sandbox it is an option of Titanfall 2. |
| **Apex Legends (original port attempt)** | `apex_classic` | Our first Apex port: estimated and community values, not an older Apex. In the sandbox it is an option of Apex Legends. Sprint-to-crouch flat slide boost (`+3.8 m/s`, cooldown `1.2s`), low-friction downhill slope surfing via `slope_normal`, slide-jump boost (`+1.8 m/s`), [fresh-press tap strafing and optional traversal](AIR_MOVEMENT.md) (`0.40s` lurch window), and wall-bounce hook. |

### Solver Execution Order per Tick (`qm_step`)
1. Guard against non-finite inputs/state; return early without mutating velocity if `dt <= 0` or `dt` is NaN; clamp `dt` to `(0, 0.1]` s; normalize `slope_normal` (default `(0, 0, 1)`).
2. Build horizontal `wishdir` and `wishspeed = max_speed * min(1, |wish|)` from `cam_yaw_rad`, `wish_forward` (`-1..+1`), and `wish_right` (`-1..+1`).
   - Feed analog sticks directly into `wish_forward` / `wish_right` when playing on controller so strafe-jumping and air-control feel natural.
3. Tick cooldowns (`slide_cooldown`, `wall_bounce_timer`, dash timers, stamina recharge), coyote time, and jump buffer.
4. Handle directional dash if `dash_enabled && dash_pressed && dash_timer <= 0 && stamina >= cost`.
5. Handle ground/coyote jump (with jump buffer or `auto_bhop`), applying crouch-jump, slide-jump, or timed dash-jump bonuses. **Set `on_ground = 0` immediately on jump** so ground friction is skipped on the takeoff frame (essential for bunnyhopping).
6. If airborne and `jump_pressed`, run the optional `wall_probe` callback for wall-bounce.
7. **Ground branch:** zero downward `vel[2]`, handle crouch-slide entry/maintenance (low friction + steering + downhill slope tangent acceleration from `slope_normal`), or normal `PM_Friction` + `PM_Accelerate`.
8. **Air branch:** apply tap-strafe air-lurch redirect on fresh input during post-jump grace, then `PM_AirAccelerate` (with CPMA pure-strafe / air-stop overrides), then `CPM_AirControl`, then gravity (25% gravity during active dash). Count down lurch grace after movement.
9. Clamp horizontal and fall speeds (`60 m/s` safety cap), integrate predictive position, and update telemetry (`horiz_speed`, `peak_speed`, `mode`, event flags).

---

## 4. Minimum 6 Engine Bindings to Discover Before Writing Code

Inspect **[GAME]** / **[ENGINE]** first and report these 6 bindings before writing gameplay hooks:

1. **Tick Hook:** A per-frame or per-physics-step hook that runs *after* native locomotion computes velocity (or cleanly replaces the locomotion velocity step) and *before* collision/position integration.
2. **Player Velocity (`vec3` R/W):** The player character's current world-space linear velocity.
3. **Player Position (`vec3` R):** World-space position (used for wall-bounce probes and telemetry).
4. **Camera Forward / Yaw (R):** Active gameplay camera's forward vector or yaw angle (camera-relative movement).
5. **Ground & Surface State (R):**
   - `on_ground` (floor contact boolean or grounded locomotion state)
   - `slope_normal` (optional floor normal `vec3` for Apex/Deadlock downhill sliding; fall back to `(0, 0, 1)` if unavailable)
   - `sprint_held` and `wall_probe` for the `titanfall2` and `apex_legends` presets (host notes in `TITANFALL_INTEGRATION.md`; the same crouch-button rule applies to Apex slides)
   - For Pilot crouch kicks, send `jump_pressed` and `crouch_pressed` once per press, together on the same step.
     Use `wall_jumped`, `crouch_kicked`, `wall_boost` and `wall_contact_tick` for feedback. Rebuild hosts against the updated state and parameter structs.
   - Optional `wall_run_crouch_hold` (0 = off, the game's rule): crouch held since before the contact keeps a wall run, a new press lets go.
     It needs a true `crouch_held` in the air. Send every press as `crouch_pressed`, also one made with a second crouch button and the tap that
     switches a toggled crouch off, or that press cannot let go. Keep the crouched hull and camera during the run, anchored at the feet. See `TITANFALL_INTEGRATION.md`.
   - Optional raycast/sweep wrapper for `qm_input_t.wall_probe` (may start as `NULL`).
6. **Player Inputs (R, passive observation):**
   - Move stick X/Y or WASD -> `wish_right`, `wish_forward`
   - Jump held + rising-edge press -> `jump_held`, `jump_pressed`
   - Crouch / slide button -> `crouch_held`, `crouch_pressed`
   - Dash button -> `dash_pressed` (avoid colliding with native abilities unless intentionally replacing them)
   - Observe locomotion inputs passively without breaking animations, aiming, or weapon firing; only consume mod-control hotkeys.

---

## 5. Safety-Guard Checklist (Do Not Skip)

Never overwrite player velocity outside normal on-foot locomotion. Immediately skip velocity writes and reset transient solver timers (`sliding`, `dash_timer`, `coyote_timer`, `jump_buffer_timer`) whenever any of the following are active:

- **Death / Ragdoll / Respawn:** Player is dead, dying, ragdolled, or respawning.
- **Cutscenes & UI:** Cutscene, scripted camera, pause menu, inventory/weapon wheel, or level-loading transition.
- **Rails, Climbing & Tethers:** Grind rails, ladders, ledge grabs, mantling, ziplines, grapples/swingshots, or scripted wall-runs.
- **Vehicles & Mounts:** Driving, piloting, riding turrets, hoverboards, mounts, or passenger seats.
- **Swimming & Zero-G:** Underwater, wading/swimming states, or zero-gravity volumes.
- **Native Air / Traversal Abilities:** Double-jump, glide/jetpack, hoverboots, blink/dash, or melee lunge animations. Decide explicitly whether to yield to them or cleanly disable conflicting native air-drag/speed-caps when the mod is toggled on.
- **Startup Default:** Keep the mod **disabled at startup** (`start_enabled = false`) unless the user requests otherwise, with a single hotkey/chord to toggle it on and off cleanly.

---

## 6. Adapter Pitfalls & Porting Lessons

Lessons from multi-engine ports (including `rac1-mods` / `rac-rs`):

- **Hook placement:** Run the adapter *after* the game's input & locomotion state machine and *before* collision/position integration. Hooking earlier lets native air, crouch, or skid states overwrite your velocity every tick.
- **Native button conflicts (auto-bhop & crouch-slide):** If the native engine reacts to held Jump/Crouch buttons, pulse native Jump released while airborne/descending so holding Jump produces a fresh rising edge on landing for auto-bhop, and suppress native Crouch while sliding (or above `slide_min_speed`) so slides don't freeze in a stationary crouch state.
- **Edge tracking across safety guards:** Keep updating `prev_*_held` button state even while safety guards skip `qm_step()`. Otherwise holding Jump or Crouch through a melee attack, cutscene, or swim fires a phantom `*_pressed` edge on the first frame after exiting the guard.
- **Wall-hit / velocity resync debounce:** Require 2+ consecutive blocked ticks before resyncing solver velocity back to engine velocity so single-tick native state transitions or step-ups don't kill slides or bunnyhops.
- **Optional speed scaling:** When porting to games whose level scale differs significantly from Quake, expose a global `speed_scale` multiplier (default `1.0`) in the adapter's tuning UI/config rather than mutating preset defaults in `qm_physics.c`.

---

## 7. Phased Implementation & Verification Plan

1. **Discover & document hooks first:** Confirm **[GAME]**'s coordinate system (Y-up vs Z-up, handedness), unit scale (`UNITS_PER_METER`), and the 6 bindings above before writing code.
2. **Build & test `qm_physics` standalone:** Compile `core/qm_physics.c` and run `core/test_qm_physics.c` (or translated tests) before touching game memory.
3. **Wire read-only telemetry first:** Hook the tick, read velocity, ground state, and camera yaw, and log/display `horiz_speed`, `on_ground`, and `cam_yaw` in-game to confirm axes and unit scale match.
4. **Enable guarded velocity writes:** Start with `Quake VQ3` on flat ground. Verify smooth jumping and strafing without fighting native ground-snap or double-applying gravity (if **[ENGINE]** applies gravity *after* your hook, either hook *after* native gravity or avoid double-integrating `vel[2]`).
5. **Add controls, persistence & live tuning:** Bind toggle, preset-cycle, and dash inputs; save settings to config; optionally expose `Custom` parameters and wall-bounce raycast probes.

---

## 8. Player Settings (`qm_tune`)

`qm_tune.h` / `qm_tune.c` are optional: a list of the values a player may change, with key, label, unit, help and range. The presets in `qm_physics.c` are never changed.

```c
qm_params_t p;  qmt_base(QM_PRESET_TITANFALL2, 0, &p);   /* exactly the preset */
qmt_set(&p, QMT_WALL_TIME, 3.0f);                        /* clamps; ignores NaN */
```

- Show a setting only if `qmt_used(&preset_values, id)` says so: some presets have another rule in its place.
- `qmt_base(preset, 1, &p)` gives a preset without wall runs Titanfall 2's wall values, switched off.
- Parameters may change at any time, also during a slide or wall run. Save per preset, only what differs, under `key`.
- `wall_run_free_look` (0 or 1) and `wall_run_look_back_speed` (0.1 to 1, neutral 1) are choices of the player for every preset with wall runs, so they are not in the list. Both are ours, not the game's.
- `slide_any_direction` (0 or 1, neutral 0) is such a choice too: slides backwards and sideways for the Titanfall 2 and Apex presets, see [TITANFALL_INTEGRATION.md](TITANFALL_INTEGRATION.md). It is ours, not the games'.
- The ranges below are tested at both ends for every preset at 30 and 240 fps. Other fields of `qm_params_t` are rules of a preset, not settings.

| Key | Setting | Field | Range |
| :--- | :--- | :--- | :--- |
| `run_speed` | Run Speed | `max_speed` | 1 to 20 m/s |
| `sprint_speed` | Sprint Speed | `sprint_speed` | 0 to 20 m/s |
| `crouch_speed` | Crouch Speed | `crouch_speed` | 0 to 10 m/s |
| `ground_accel` | Ground Acceleration | `ground_accel` | 1 to 30 |
| `ground_accel_abs` | Ground Acceleration | `ground_accel_abs` | 2 to 150 m/s² |
| `friction` | Friction | `friction` | 0 to 15 |
| `stop_speed` | Full Braking Below | `stop_speed` | 0 to 10 m/s |
| `ground_decel` | Ground Braking | `ground_decel` | 1 to 150 m/s² |
| `ground_free_decel` | Ground Braking | `ground_free_decel` | 1 to 150 m/s² |
| `gravity` | Gravity | `gravity` | 2 to 40 m/s² |
| `jump_speed` | Jump Speed | `jump_speed` | 1 to 20 m/s |
| `air_jumps` | Air Jumps | `air_jump_count` | 0 to 5 |
| `air_jump_speed` | Air Jump Speed | `air_jump_speed` | 0 to 20 m/s |
| `air_jump_redirect` | Air Jump Push | `air_jump_redirect` | 0 to 12 m/s |
| `auto_bhop` | Auto-Bhop | `auto_bhop` | on / off |
| `coyote` | Late Jump | `coyote_time_sec` | 0 to 0.5 s |
| `jump_buffer` | Early Jump | `jump_buffer_sec` | 0 to 0.5 s |
| `crouch_jump` | Crouch Jump Bonus | `crouch_jump_boost` | 0 to 5 m/s |
| `land_jump_height` | Jump Height After Landing | `land_jump_height_frac` | 0.1 to 1 x |
| `hop_loss` | Hop Speed Loss | `hop_speed_loss` | 0 to 6 m/s |
| `land_hop_height` | Quick Hop Height | `land_hop_height_frac` | 0.1 to 1 x |
| `land_hop_loss` | Quick Hop Speed Loss | `land_hop_speed_loss` | 0 to 6 m/s |
| `air_accel` | Air Acceleration | `air_accel` | 0 to 150 |
| `air_accel_abs` | Air Acceleration | `air_accel_abs` | 0.5 to 60 m/s² |
| `air_cap` | Air Steering Speed | `air_wish_cap` | 0 to 15 m/s |
| `air_control` | Air Control | `air_control` | 0 to 15 |
| `air_turn` | Air Turn Push | `air_turn_accel` | 0 to 5 m/s² |
| `lurch` | Tap-Strafe (Lurch) | `tap_strafe_enabled` | on / off |
| `lurch_strength` | Lurch Strength | `tap_strafe_strength` | 0 to 1.5 |
| `lurch_window` | Lurch Window | `tap_strafe_window_sec` | 0.05 to 1 s |
| `lurch_full` | Full Strength For | `tap_strafe_full_sec` | 0 to 0.6 s |
| `lurch_keep` | Speed Kept at 90 deg | `tap_strafe_retention` | 0.5 to 1 x |
| `lurch_limit` | Most Speed Turned | `tap_strafe_max_delta` | 0.1 to 20 m/s |
| `slide` | Slide | `slide_enabled` | on / off |
| `slide_boost` | Slide Boost | `slide_boost` | 0 to 12 m/s |
| `slide_boost_cap` | Boost Up To | `slide_boost_cap` | 0.5 to 30 m/s |
| `slide_friction` | Slide Friction | `slide_friction` | 0 to 5 |
| `slide_decel` | Slide Slowdown | `slide_decel` | 0.05 to 15 m/s² |
| `slide_keep` | Slide Speed Kept | `slide_keep_per_sec` | 0.1 to 1 x per s |
| `slide_slope` | Downhill Pull | `slide_slope_accel` | 0 to 40 m/s² |
| `slide_jump_boost` | Slide Jump Boost | `slide_jump_boost` | 0 to 6 m/s |
| `slide_jump_speed` | Slide Jump Speed | `slide_jump_speed` | 1 to 20 m/s |
| `slide_min` | Slide From | `slide_min_speed` | 0 to 15 m/s |
| `slide_exit` | Slide Ends Below | `slide_exit_speed` | 0 to 10 m/s |
| `slide_cooldown` | Boost Cooldown | `slide_cooldown_sec` | 0 to 5 s |
| `slide_max` | Slide Speed Limit | `slide_max_speed` | 0 to 60 m/s |
| `slide_steer` | Slide Steering | `slide_steer_accel` | 0 to 5 |
| `wall_run` | Wall Run | `wall_run_enabled` | on / off |
| `wall_time` | Wall Run Time | `wall_run_time_limit` | 0.25 to 30 s |
| `wall_speed` | Wall Run Speed | `wall_run_max_speed` | 2 to 30 m/s |
| `wall_jump_out` | Wall Jump Away | `wall_jump_out` | 0 to 20 m/s |
| `wall_jump_up` | Wall Jump Up | `wall_jump_up` | 0 to 20 m/s |
| `wall_jump_gain` | Wall Jump Speed Gain | `wall_jump_input` | 0 to 10 m/s |
| `wall_accel` | Wall Acceleration | `wall_run_accel` | 2 to 100 m/s² |
| `wall_friction` | Wall Friction | `wall_run_friction` | 0 to 10 |
| `wall_lift` | Lift on Contact | `wall_run_up_boost` | 0 to 15 m/s |
| `wall_gravity` | Gravity Returns Over | `wall_run_gravity_ramp` | 0 to 5 s |
| `wall_climb` | Wall Climb Speed | `wall_run_max_climb` | 0 to 20 m/s |
| `wall_reach` | Attach Distance | `wall_run_probe_dist` | 0.1 to 1.5 m |
| `wall_min_speed` | Attach From | `wall_run_min_speed` | 0 to 8 m/s |
| `wall_grace` | Late Wall Jump | `wall_coyote_sec` | 0 to 0.5 s |
| `wall_tilt` | Wall Lean | `wall_run_tilt_deg` | 0 to 45 deg |
| `crouch_kick` | Crouch Kick (Titanfall 2) | `crouch_kick` | on / off, default on |
| `dash` | Dash | `dash_enabled` | on / off |
| `dash_speed` | Dash Speed | `dash_impulse` | 3 to 40 m/s |
| `dash_jump` | Dash Jump Boost | `dash_jump_boost` | 0 to 12 m/s |
| `dash_count` | Dashes in a Row | `dash_max_stamina` | 1 to 6 |
| `dash_recharge` | Dash Recharge | `dash_recharge_sec` | 0.2 to 20 s |
| `bounce` | Wall Bounce | `wall_bounce_enabled` | on / off |
| `bounce_push` | Bounce Away | `wall_bounce_push` | 0 to 20 m/s |
| `bounce_up` | Bounce Up | `wall_bounce_up` | 0 to 20 m/s |

---

## 9. Existing Reference Ports

- **`fireball-mods` (`mods/quake_movement/native/`):** Original C11 implementation in a right-handed Z-up meters engine with native HUD overlay, config persistence, and wall-bounce support.
- **`rac1-mods` (`mods/quake-movement/`):** Second-engine port demonstrating coordinate/unit adaptation, controller analog stick wishdir feeding, and platformer-specific safety guards (grind rails, swingshots, hoverboots, swimming, wrench attacks).

---

## 10. Stim (`qm_stim`, optional)

`core/qm_stim.h` / `.c` is a pilot skill on top of the solver: higher speed limits and healing for a few seconds, then a recharge. It works with
every preset and needs only `qm_physics.h`. Leave it out and nothing changes. Test: `core/test_qm_stim.c`.

```c
qm_stim_params_t sp; qm_stim_defaults(&sp);          /* once; the player's settings go here */
qm_stim_state_t  st; qm_stim_init(&st);              /* spawn, respawn, teleport, reset */

float heal = qm_stim_step(&sp, &st, dt, skill_pressed, max_health - health); /* every tick, before the movement */
[GAME] add heal to the player's health
qm_params_t now = params;                            /* never change your own params */
qm_stim_apply(&sp, &st, &now);
qm_step(&now, &in, &state, &state);
```

- `skill_pressed` is the edge of the button, one tick long. Call `qm_stim_step` with 0 on all other ticks, or the time stops.
- `qm_stim_damaged(&st)` whenever the player is hurt, `qm_stim_stop(&st)` on death.
- No access to health: pass 0 as the last value. The speed works without it.
- If **[ENGINE]** moves the player itself, multiply its own walk, sprint and crouch limits by `qm_stim_speed(&sp, &st)` instead.
- Numbers and their sources: [TITANFALL_INTEGRATION.md](TITANFALL_INTEGRATION.md), section *Stim*.
