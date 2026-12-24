# Apex Legends Movement & Pathfinder Grapple Integration

This document describes the architecture, controls, mechanics, R5 evidence vs approximations, framerate-independence verification, and local build/run workflow for the Apex Legends movement and Pathfinder grapple integration in `portable-mods` (native desktop + Emscripten WebAssembly browser sandbox).

---

## 1. Overview & Architecture Decisions

All physics run inside zero-dependency pure-C11 cores compiled directly into both the native executable and Emscripten WebAssembly (`sandbox/web/dist/index.wasm`). There is **zero JavaScript physics duplication**.

### Core & Sandbox Module Map

| Layer | File(s) | Responsibility |
| --- | --- | --- |
| **Air / Ground Movement Core (C11)** | `mods/quake-movement/core/qm_physics.c`, `qm_physics.h` | Fixed-step movement solver (`QM_PRESET_APEX_LEGENDS`), directional air-lurch/tap-strafe (`tap_strafe_window_sec = 0.40s`, `tap_strafe_full_sec = 0.20s`, `strength = 0.55`, `retention = 0.97`), crouch-slide with over-cap momentum preservation, bhop, coyote/jump buffer, wall-bounce. |
| **Climb / Mantle / Superglide Core (C11)** | `mods/quake-movement/core/qm_traversal.h` | Header-only 2-segment climb/mantle state machine (`qt_begin`, `qt_step`) supporting strict 1-tick Jump->Crouch Superglide (`13.0 m/s` H, `4.0 m/s` Z), Ledge Boost (`10.0 m/s`), and Mantle Cancel. |
| **Pathfinder Grapple Core (C11)** | `mods/grapple/core/grapple_physics.c`, `grapple_physics.h` | Decoupled projectile-flight grapple state machine (`GR_IDLE` -> `GR_SHOOTING` -> `GR_ATTACHED_DELAY` -> `GR_PULLING` / `GR_SWINGING` -> `GR_RETRACTING`), timed Grapple Jump, dual-mode Pull/Swing slingshot, tangent steering, look-angle/crouch/arrival/LOS detach, and R5 distance-scaled cooldown model. |
| **Traversal Host Adapter (C++)** | `sandbox/src/apex_traversal.h`, `apex_traversal.cpp` | Bridges `qm_traversal.h` with `PhysicsWorld`, adding optional Superglide timing assist (`0 ms` default = strict 1-tick), post-cancel Mantle Jump grace window, and Early/Late timing diagnostics. |
| **Physics World Extensions (C++)** | `sandbox/src/physics_world.h`, `physics_world.cpp` | Adds `probe_ledge()` (wall/lip/headroom sweep), `step_traversal_move()` (swept climb/mantle translation), `disable_stick_to_floor` (prevents Jolt stair-stick from swallowing upward grapple/superglide launches), and thin-pole 4-ray grapple assist. |
| **Input & Framerate-Independent Latching (C++)** | `sandbox/src/control_helpers.h`, `input_manager.h/.cpp` | `ControlBindings` (KB/Mouse/Wheel/Controller), `InputHistoryBuffer` (32-event ring buffer), and `InputEdgeLatch` (latches discrete jump/crouch/grapple/boost/tap-strafe edges, `jump_before_crouch_this_frame` ordering, and `(latched_wish_fwd, latched_wish_rgt)` across render-to-physics substeps). |
| **Playground, Course & HUD (C++)** | `sandbox/src/gym_map.cpp`, `apex_course.h/.cpp`, `sandbox_app.cpp`, `ui_hud.cpp` | 5-Zone Apex Playground + 7-Stage Obstacle Course, Practice Mode (Slow-Mo, Quick Reset, Bookmarks, Input History, Timing Log), Apex Telemetry HUD, Grapple Reticle/Arc, and Tuning Panel (`Quake Move` + `Apex & Grapple` + `Bindings`). |
| **Browser Shell (HTML/JS)** | `sandbox/web/shell.html`, `sandbox/web/webhid_controller.js` | WebGL 2 canvas lifecycle, raw mouse pointer lock, `wheel` `preventDefault()` to prevent scroll/zoom leaks during tap-strafe/bhop, IDBFS settings persistence, and optional WebHID DualSense/DS4 input + gyro. |

### Key Architectural Decisions

1. **Fixed-Timestep Decoupling (`120 Hz` default, selectable `60 / 120 / 240 Hz`):**
   `SandboxApp` accumulates real frame time in `double sim_accumulator` (with `1e-7` boundary tolerance to eliminate 144 Hz -> 120 Hz single-precision rounding drops) and steps physics in fixed `dt = 1.0 / physics_tick_hz` ticks. Slow-Motion scales only `sim_accumulator` input, so `0.50x` and `0.25x` produce bit-identical trajectories to `1.00x`.
2. **`InputEdgeLatch` Across Substeps:**
   - At 30/60 FPS, pressing Jump then Crouch within the same rendered frame (`jump_event_ns < crouch_event_ns`) sets `jump_before_crouch_this_frame`, dispatching Jump on substep `0` and Crouch on substep `1` so strict 1-tick Superglides work identically at 30, 60, 120, 144, and 240 FPS.
   - At 240 FPS (where odd render frames execute 0 physics substeps), `InputEdgeLatch` preserves `digital_move_press_count` and `(latched_wish_fwd, latched_wish_rgt)` until the next physics tick so keyboard `W` taps and mouse-wheel tap-strafes match 100.0% identically.
3. **Over-Cap Slide Momentum Preservation (`qm_physics.c`):**
   Landing from a high-speed Grapple Slingshot (`~20 m/s`) or Superglide (`~13 m/s`) into a crouch-slide never hard-clamps pre-existing speed down to `slide_max_speed` (`17.0 m/s`); instead, `slide_boost` and `slide_slope_accel` only add speed below the cap while `slide_friction` gently decays excess momentum.
4. **Clean Mode Isolation:**
   Entering `Apex Playground` or `Apex Course` activates `QM_PRESET_APEX_LEGENDS`, Traversal, Grapple, and Apex HUD automatically. Switching back to Quake VQ3, CPMA, Aiming Range, Advanced Trainer, 1v1 Duel, or Pogo restores normal behavior without interference.

---

## 2. Controls & Configurable Bindings

All movement, grapple, traversal, and practice bindings are customizable in **Tab -> Apex & Grapple -> Bindings (Keyboard / Wheel / Controller)** and persisted automatically to `sandbox_settings.ini` (desktop) or IndexedDB `/persist/sandbox_settings.ini` (browser).

### Default Bindings

| Action | Keyboard / Mouse Default | Mouse Wheel / Side Button | Controller Default (SDL3 & WebHID DualSense/DS4) |
| --- | --- | --- | --- |
| **Move** | `W / A / S / D` | — | Left Stick (continuous analog -> `move_press = -1`, no unintended stick lurch) |
| **Jump / Bhop / Grapple Jump** | `Space` | `MWheelDown` (`Jump`) | South (`A` / `Cross`) |
| **Tap-Strafe Forward Pulse** | `W` (fresh key taps) | `MWheelUp` (`Tap-Strafe (W)`) | — (or rebind) |
| **Crouch / Slide / Grapple Cancel** | `Left Ctrl` or `C` *(browser: prefer `C` to avoid `Ctrl+W`)* | — | East (`B` / `Circle`) or Right Stick (`R3`) |
| **Sprint (Superglide prerequisite)** | `Left Shift` *(Auto-Sprint ON by default in Apex and Titanfall 2)* | — | Left Stick (`L3`) |
| **Pathfinder Grapple** | `Q` or `F` *(overrides FPV toggle while grapple enabled)* | `Mouse4` (Side Back) | Left Shoulder (`LB` / `L1`) |
| **Ledge Boost (Optional Mantle Boost)** | `V` | — | Right Shoulder (`RB` / `R1`) |
| **Quick Reset (Bookmark / Checkpoint / Spawn)** | `R` | — | D-Pad Up |
| **Toggle Slow-Motion (`0.25x / 0.50x / 0.75x / 1.00x`)** | `T` | — | D-Pad Down |
| **Save Practice Bookmark** | `G` | — | *(UI button in `Apex & Grapple` tab)* |
| **Tuning Panel / Pause** | `Tab` or `Esc` | — | `Start` / `Options` |
| **Compact HUD / Toggle HUD** | `H` / `F1` | — | — |

### Customizing & Persisting Bindings

- Open **Tab -> Apex & Grapple -> Bindings**:
  - Click any keyboard action button and press any key (`Esc` cancels).
  - Choose `Mouse Wheel Up` / `Mouse Wheel Down` action (`None`, `Tap-Strafe (W)`, `Jump`, `Grapple`).
  - Toggle `Mouse4 Grapple` and `Auto-Sprint (Apex & Titanfall 2)`.
  - Remap all 8 controller actions via dropdowns.
  - Click **Reset Bindings to Defaults** to restore factory defaults at any time.
- Browser note: `sandbox/web/shell.html` attaches a non-passive `wheel` listener on `#canvas` calling `ev.preventDefault()` during gameplay so rapid `MWheelUp`/`MWheelDown` scrolling never scrolls or zooms the browser page.

---

## 3. Mechanics & Chaining Guide + Apex Movement Playground Zones

### Implemented Mechanics

| Mechanic | How to Execute | Key Physics Behavior |
| --- | --- | --- |
| **Air Acceleration & Strafe** | Airborne `A/D` + smooth camera turn | `air_accel = 45`, `air_wish_cap = 1.10 m/s` (`~43.3 hu/s`), perpendicular momentum preserved. |
| **Crouch-Slide & Slide-Jump** | Sprint (`7.5 m/s`) -> `C` -> `Space`/`MWheelDown` | Instant `slide_boost = 3.8 m/s`, low `slide_friction = 0.45`, downhill `slide_slope_accel = 22 m/s^2`, `slide_jump_boost` + arms `0.40s` lurch grace. |
| **Bunnyhop (Bhop)** | Hold crouch/strafe + time `Space`/`MWheelDown` on landing | Preserves over-cap horizontal velocity across ground contacts; Practice Mode grades landing timing (`ms`). |
| **Tap-Strafe (Air-Lurch)** | Jump/slide-jump -> turn camera + scroll `MWheelUp` (or tap `W`) + hold `A`/`D` | Event-driven directional redirect during `0.40s` lurch window (`0.20s` full-strength plateau, `0.55` strength, `0.97` 90-deg retention). Analog sticks send `move_press = -1`. |
| **Wall Climb & Mantle** | Run/jump into climbable wall up to `3.0 m` rise | Vertical climb at `4.0 m/s` -> automatic `0.30s` mantle pull onto ledge lip (`Auto-Mantle on Forward`). |
| **Ledge Boost** | Press `V` (or `RB/R1`) during final `0.15s` of mantle pull | Horizontal launch at `10.0 m/s` + `4.0 m/s` Z (`QT_BOOST`). |
| **Superglide** | During final `0.15s` of mantle (with Sprint/Auto-Sprint), press **Jump** then **Crouch** on the very next physics tick (`0 ms` default; optional `0..80 ms` Practice Assist) | Horizontal launch at `13.0 m/s` + `4.0 m/s` Z (`QT_SUPERGLIDE`) and arms full lurch grace for instant tap-strafe chaining! |
| **Mantle Jump** | Cancel mantle with `S`/crouch -> Jump within post-cancel grace window | High upward + forward redirect (`11.5 m/s` H, `9.2 m/s` Z) with lurch grace. |
| **Wall Bounce** | Airborne toward wall -> Jump on contact | Pushes cleanly off wall normal (`wall_bounce_push` / `wall_bounce_up`) and opens lurch grace. |
| **Pathfinder Grapple Jump** | Fire `Q`/`Mouse4` at range (`<= 21.6 m`) -> press `Space` right as hook connects (`0..0.18s` window) | Converts initial pull into high upward arc (`GR_JUMP_PERFECT` / `GOOD` / `EARLY` / `LATE` timing feedback). |
| **Pathfinder Slingshot & Steering** | Look `45..80 deg` away from anchor + strafe `A`/`D` -> look past `95 deg` (or press `C`/`Q`) to release | Switches `GR_PULLING` -> `GR_SWINGING` (centripetal tension + tangent steering); angle/crouch detach preserves **100%** launch velocity (`20+ m/s`) into slide-hop / tap-strafe chains. |

### Apex Movement Playground (5 Zones) & 7-Stage Course

Access via **Tab -> Sandbox -> Apex Playground / Apex Course** or **Tab -> Apex & Grapple -> Apex Playground Zones**:

1. **Zone 1 — Wall Climb & Mantle Wall (`Z1 Climb`):** Graded step/wall heights (`1.2 m` to `3.0 m`) with color-coded height bands for climb, auto-mantle, and wall-bounce practice.
2. **Zone 2 — Superglide Terrace & Mantle Jump Shaft (`Z2 Superglide`, `Z2 Mantle Jump`):** Three `0.9 m`-thick climb ledges facing progressive chasms (`7.5 m` Ledge Boost lane, `10.5 m` Superglide lane, `13.5 m` Superglide + Tap-Strafe lane), plus a dedicated `2.2 m` Mantle Jump shaft.
3. **Zone 3 — Slide & Tap-Strafe Arena (`Z3 Slide/Strafe`):** Elevated `22 deg` downhill slide ramps, 90-degree & 180-degree corner pillars, and wall-bounce corridors.
4. **Zone 4 — Pathfinder Grapple Yard (`Z4a`–`Z4d`):**
   - `Z4a Grapple Jump`: Flat strip with ground distance markers for timing ground grapple-jumps.
   - `Z4b Slingshot`: Three freestanding `1.2 m x 12 m` anchor pillars spaced `18 m` apart with cyan height bands and wide lateral swing clearance.
   - `Z4c Beams`: Elevated deck facing overhead Spider-Man pendulum beams.
   - `Z4d Tower`: Vertical ascent tower + range calibration wall (`<= 21.6 m` indicator check).
5. **Zone 5 — 7-Stage Timed Obstacle Course (`Apex Course`):** Continuous speedrun circuit chaining Downhill Slide-Jump -> 90-deg Tap-Strafe Corner -> Climb + Superglide Gap -> Wall-Bounce Corridor -> Pillar Grapple Slingshot -> Overhead Beam Pendulum -> Final Finish Gate, with live split timer, PB tracking, Peak speed, and Air/Ground time telemetry.

---

## 4. Verified R5 Behavior vs Approximations & Remaining Accuracy Limitations

Read-only reference evidence was inspected from local R5Reloaded (`R5pc__N1094__2025_11_04_12_17_PM`) scripts and `r5apex.exe` (v0.7.0.8) ConVar / symbol inspection (see also `mods/quake-movement/AIR_MOVEMENT.md`).

| Feature / Parameter | Verified R5 Evidence | Community-Informed / Original Approximation | Remaining Accuracy Limitations |
| --- | --- | --- | --- |
| **Air Accel & Lurch Existence** | `cl_movement_gym.nut` references `Player_extraairaccelleration` and `jump_keyboardgrace_strength`; `r5apex.exe` exposes `sv_airaccelerate`, `jump_keyboardgraceperiod`, `jump_keyboardgrace_max`. | `air_accel = 45`, `air_wish_cap = 1.10 m/s`, `0.40 s` window with `0.20 s` plateau, `strength = 0.55`, `retention = 0.97`, event-driven signed-axis delta model. | Exact Respawn internal lurch kernel equation & per-tick decay curve are not decompiled; angular response & speed retention are tuned approximations. |
| **Climb / Mantle / Superglide** | `r5apex.exe` exposes `m_traversalProgress`, `automantle_forwarddist`, `automantle_jumpoff_anim_maxfrac`; `pintelemetry.gnut` tracks mantle+jump+slide heuristics. | Linear 2-segment climb/mantle (`3.0 m` max rise, `4.0 m/s` lift, `0.30 s` pull, `0.15 s` final window), `13.0 m/s` Superglide, `10.0 m/s` Ledge Boost, `4.0 m/s` Z. | Simplified linear 2-segment path instead of animated capsule vault; strict 1-tick window is tied to fixed `physics_tick_hz` (`120 Hz` default) rather than retail Apex's render-framerate coupling. |
| **Mantle Jump** | `custom_maps/_custom_mantlejumpmap.nut` identifies mantle-jump training. | Generalized post-mantle-cancel grace window (`11.5 m/s` H, `9.2 m/s` Z) usable on any ledge without requiring a zipline entity. | No dedicated Apex zipline entity physics or interact+double-jump zipline superjump state machine. |
| **Pathfinder Grapple** | `sh_onboarding.gnut` names grapple detach settings; R5 distance-scaled cooldown model (`10..30 s` scaling over 2D travel distance with early-cancel grace refund) and `~21.6 m` (`850 hu`) reach. | Dual-mode `GR_PULLING` / `GR_SWINGING` solver, `0.18 s` pull delay, `95 deg` look-angle break (`45..80 deg` sweet spot), `0.0` detach speed loss, `GR_PRESET_APEX_PLAYGROUND` instant cooldown (`cooldown_scale = 0`). | Compressed `.rpak` legend `.set` swing parameter overrides were not extracted; thin-pole targeting uses a 4-ray center+offset assist rather than Respawn's exact capsule trace. |
| **Edge-Case Engine Quirks** | — | Standard Jolt capsule sweep with `disable_stick_to_floor` during launches. | No Respawn Source-engine collision hull quirks (e.g., melee punch-boosting, Horizon passive air-control, zipline bounce caps, or geometry-seam boop glitches). |

---

## 5. Framerate Independence Verification (30 / 60 / 120 / 144 / 240 FPS)

Verified via headless `SandboxApp` production loop (`apex_movement_test.exe`, `physics_tick_hz = 120 Hz`):

### (a) Slide-Jump + Air-Strafe (`1.50 s`)

| FPS | Peak (m/s) | Final X (m) | Final Y (m) | Total Dist (m) |
| ---: | ---: | ---: | ---: | ---: |
| 30 | 13.0371 | 3.4851 | 188.4277 | 15.1159 |
| 60 | 13.0617 | 3.5924 | 188.5511 | 15.1080 |
| 120 | 13.1087 | 3.6147 | 188.5840 | 15.1286 |
| 144 | 13.0617 | 3.6036 | 188.5667 | 15.1216 |
| 240 | 13.1087 | 3.6147 | 188.5840 | 15.1286 |

*Max spread vs 120 FPS*: `dSpd = 0.0716 m/s`, `dPos = 0.2030 m`, `dDist = 0.0206 m`.

### (b) Tap-Strafe Turn (Keyboard `W` Taps vs `MWheelUp` Pulses, 10 pulses over `0.30 s`)

| FPS | Key Turn (deg) | Key Speed (m/s) | Wheel Turn (deg) | Wheel Speed (m/s) |
| ---: | ---: | ---: | ---: | ---: |
| 30 | 88.740 | 10.8134 | 88.740 | 10.8134 |
| 60 | 87.964 | 10.8529 | 87.964 | 10.8529 |
| 120 | 87.712 | 10.8564 | 87.712 | 10.8564 |
| 144 | 87.654 | 10.8550 | 87.654 | 10.8550 |
| 240 | 87.712 | 10.8564 | 87.712 | 10.8564 |

*Max spread vs 120 FPS*: `dTurn = 1.03 deg`, `dSpd = 0.043 m/s` (**Keyboard == Mouse Wheel identically at all 5 FPS**).

### (c) Wall Climb + Mantle + Strict 1-Tick Superglide (Zone 2 Lane 1, `10.5 m` gap, `assist = 0 ms`)

| FPS | HitStrict | Launch H (m/s) | Cleared Gap | Land Y (m) |
| ---: | :---: | ---: | :---: | ---: |
| 30 | YES | 13.0000 | YES | 134.7636 |
| 60 | YES | 13.0000 | YES | 134.5616 |
| 120 | YES | 13.0000 | YES | 134.5616 |
| 144 | YES | 13.0000 | YES | 134.5185 |
| 240 | YES | 13.0000 | YES | 134.5616 |

*Max launch speed spread*: `0.0000 m/s` (exact `13.0000 m/s` across all 5 FPS).

### (d) Pathfinder Grapple-Jump + Slingshot Arc (Zone 4b Pillar)

| FPS | Attach (s) | Peak (m/s) | Detach (m/s) | Land X (m) | Land Y (m) |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 30 | 0.3598 | 19.8415 | 19.8415 | -92.7283 | 176.3235 |
| 60 | 0.3598 | 20.3801 | 20.3801 | -91.8608 | 176.1000 |
| 120 | 0.3598 | 20.3911 | 20.3911 | -91.9966 | 176.1779 |
| 144 | 0.3598 | 20.6248 | 20.6248 | -91.6845 | 176.0588 |
| 240 | 0.3598 | 20.3911 | 20.3911 | -91.9966 | 176.1779 |

*Max spread vs 120 FPS*: `dAtt = 0.0000 s`, `dPeak = 0.550 m/s`, `dDet = 0.550 m/s`, `dLand = 0.746 m` (`Detach == Peak`, 100.0% velocity preserved).

### (e) Slow-Motion Practice Mode (120 FPS)

| Scale | Real Time (s) | Peak (m/s) | Final X (m) | Final Y (m) | Dist (m) | Pos Error vs 1.0x |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1.00x | 1.50 | 13.1087 | 3.6147 | 188.5840 | 15.1286 | 0.00000 m |
| 0.50x | 3.00 | 13.1087 | 3.6147 | 188.5840 | 15.1286 | 0.00000 m |
| 0.25x | 6.00 | 13.1087 | 3.6147 | 188.5840 | 15.1286 | 0.00000 m |

### Automated Test Suites Summary

- **Pure-C11 Core Test Suites (`scripts/run-tests.ps1`)**: 13/13 suites passed (including `test_qm_physics` 11/11 and `test_grapple_physics` 9/9).
- **Native Sandbox Smoke Tests (`sandbox_smoke_tests.exe`)**: 324/324 passed (all pre-existing sandbox modes unaffected).
- **Apex Integration & Framerate Suite (`apex_movement_test.exe`)**: 50/50 passed (all individual mechanics, all 11 technique detection badges, continuous 9-mechanic Zone 5 chain reaching `29.63 m/s`, and 30–240 FPS + Slow-Mo checks).
- **CTest (`sandbox/build`)**: 3/3 passed (`pogo_tower`, `sandbox_smoke_tests`, `apex_movement_test`).
- **Live Browser Play-Test (`sandbox/web/dist`)**: Verified WebGL 2 boot with 0 console/page/WebGL errors, interactive controls (`WASD`, `MWheelUp`/`MWheelDown` with `preventDefault()`, `C` slide, `Q` grapple attach/pull/detach, `R` quick reset, `T` slow-mo, `G` bookmark), HUD/Practice Mode overlays, and Tuning Panel (`Quake Move`, `Apex & Grapple`, `Bindings`).

---

## 6. Local Build & Run Instructions

Run from the repository root (`portable-mods`):

### 1. Pure-C11 Core Test Suites (13/13)

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\run-tests.ps1
```

### 2. Native Desktop Build & Automated Tests (Ninja / CMake)

```powershell
cmake --build sandbox/build --target portable_mods_sandbox sandbox_smoke_tests apex_movement_test
ctest --test-dir sandbox/build --output-on-failure
```

Launch directly into Apex Playground or Apex Course (optional CLI flags):

```powershell
.\sandbox\build\portable_mods_sandbox.exe --teleport apex_playground --preset apex
.\sandbox\build\portable_mods_sandbox.exe --teleport apex_course --preset apex
```

### 3. Emscripten WebAssembly Browser Build

Requires Emscripten SDK (`emcc` / `emcmake` in `PATH` or installed at standard `emsdk` location):

```powershell
powershell -ExecutionPolicy Bypass -File .\sandbox\web\build_web.ps1
```

Outputs are staged into `sandbox/web/dist/` (`index.html`, `index.js`, `index.wasm`, `webhid_controller.js`).

### 4. Serve & Play Locally in Browser

```powershell
py -m http.server 8188 --bind 127.0.0.1 --directory sandbox/web/dist
# (or: python -m http.server 8188 --bind 127.0.0.1 --directory sandbox/web/dist)
```

Then open `http://127.0.0.1:8188/` in a WebGL 2-capable browser, click **Play**, press **Tab**, and click **Apex Playground** or **Apex Course**.
