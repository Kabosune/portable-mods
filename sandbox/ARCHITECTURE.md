# Portable Mods Testing Sandbox — Architecture

A standalone C/C++20 + CMake testing harness for all `portable-mods` modules (`quake-movement`, `weighty-aim`, `free-aim`, `touch-controls`, `zoom-sens`, `aim-analytics`, `pogo-action`, and `fpv-drone` / `libfpv`) running inside a single unified greybox **Testing Gym** with **SDL3**, **OpenGL 3.3 Core / OpenGL ES 3.0**, **Dear ImGui**, and **Jolt Physics**.

---

## 1. Design Principles

1. **Zero Duplicated Mod Code (Direct Core Linking):**
   - `mods/quake-movement/core/qm_physics.c`
   - `mods/weighty-aim/core/weighty_aim.c`
   - `mods/free-aim/core/free_aim.c`
   - `mods/touch-controls/core/touch_controls.c`
   - `mods/zoom-sens/core/zoom_sens.h` (header-only pure C11)
   - `mods/pilot-guns/core/pilot_guns.c`, `pilot_guns_data.c`, `smart_lock.c`, `pg_tune.c`
   - `mods/projectiles/core/projectile.c`, `thrown.c`, `blast.c` (`BoltRig` in `bolt_rig.h`, flown by `sandbox_bolts.cpp` before each gun step; launcher shells and all explosions in `sandbox_blasts.cpp` with `BlastRig`)
   - `mods/grenades/core/grenades.c`, `gn_tune.c` (`NadeRig` in `nade_rig.h`, stepped by `sandbox_nades.cpp`). Own blasts and pulls reach the player in the fixed movement steps
   - `mods/aim-assist/core/aim_assist.c` (after the stick curve and zoom scale, before free-aim; its own turn goes straight to the camera)
   - `mods/aim-analytics/core/aim_analytics.c`
   - `mods/pogo-action/core/pogo_action.c`
   - `mods/wall-ride/core/wall_ride.c`
   - `mods/rope-swing/core/rope_line.c`, `rope_swing.c`, `rope_motion.c` and `mods/rope-swing/anim/rope_anim.c`
   - `mods/maneuver-gear/core/maneuver_gear.c`, `mods/maneuver-gear/core/gear_moves.c`, `mods/maneuver-gear/anim/gear_anim.c` and `gear_tricks.c`
   - `mods/swing-poses/core/swing_poses.c`, `sp_clips_data.c` and `mods/swing-poses/courier/courier.c`
   - `mods/fpv-drone/vendor/libfpv` (CMake subdirectory target `libfpv::fpv`)
   All cores are compiled and linked directly from `../mods/`. No mod logic is copied into `sandbox/`.
2. **Single Source of Truth for Geometry:**
   - `GymBuilder` procedurally generates the entire Testing Gym once in canonical **Z-up meters** as indexed triangles with vertex colors, normals, and surface tags (flat floor, slopes, walls, targets, FPV gates).
   - The exact same triangle stream feeds:
     1. **OpenGL 3.3 Core** static scene VAO/VBO/EBO (with procedural checkerboard/grid shading in the fragment shader),
     2. **Jolt Physics** static `MeshShape` (via an explicit determinant-`+1` axis map at the Jolt boundary), and
     3. **`libfpv`** static collision (`fpv_static_surfaces_load()`).
3. **Single SDL3 Instance (No HID/Device Contention):**
   - `libfpv` is configured with `-DLIBFPV_WITH_SDL=OFF -DLIBFPV_WITH_OVERLAY=ON -DLIBFPV_BUILD_TESTS=OFF -DLIBFPV_BUILD_EXAMPLES=OFF`.
   - The sandbox builds `SDL3::SDL3-static` once from `../mods/fpv-drone/vendor/libfpv/third_party/SDL` (zero duplicate SDL3 linkage) and owns all video, audio, mouse, keyboard, gamepad, and motion sensor (`SDL_SENSOR_GYRO` / `SDL_SENSOR_ACCEL`) devices.
   - In FPV mode, the sandbox feeds keyboard scancodes (`fpv_input_key`), mouse/overlay events (`fpv_overlay_*`), and host-mapped gamepad/UI channels (`fpv_input_set_channels`) into `libfpv`, preventing Windows HIDAPI contention on DualSense/Switch Pro controllers.
4. **Native Windows Toolchain Choice:**
   - `libfpv` embeds Betaflight SITL, which uses GNU linker script section markers (`sitl.ld`) and GCC bitfield layout (`-mno-ms-bitfields`).
   - On Windows, the sandbox builds cleanly in one CMake + Ninja pass using **MSYS2 MinGW-w64 GCC (`C:/msys64/mingw64/bin`)** with static C/C++ runtime flags (`-static-libgcc -static-libstdc++ -static`) and a post-build copy of `libfpv.dll` beside the executables so the built `.exe` runs directly from any shell or Explorer without PATH tweaks.

---

## 2. Directory Layout & CMake Dependency Graph

```text
sandbox/
├── ARCHITECTURE.md               # This document
├── README.md                     # Build, run, controls, and test guide
├── CMakeLists.txt                # Top-level CMake project (C11 + C++20, desktop + Android NDK)
├── android/                      # Android Gradle + SDLActivity + NDK arm64-v8a / GLES3 project
├── src/
│   ├── main.cpp                  # App entry, CLI flags (--smoke-frames, --screenshot, --adv-*, --duel-*), ImGui gamepad nav sync
│   ├── math_types.h              # Vec2/Vec3/Mat4/Quat helpers + Z-up camera basis + boundary transforms
│   ├── control_helpers.h         # WeaponFireController, MenuInputRouter, ControllerUiFocusRouter, AimStats, InputEdgeLatch, FPV RC mapper
│   ├── weapons.h / .cpp          # 4 weapons (Auto Rifle, 2x Battle Rifle, 5x Sniper, 8-pellet Pump Shotgun) + the 31 guns of mods/pilot-guns, sorted into groups, HostAds, focal-length zoom sens
│   ├── weapon_audio.h / .cpp     # Pure C++20 48kHz stereo procedural gunshot, shotgun blast+rack, hit/headshot confirm & player-damaged synth
│   ├── movement_audio.h / .cpp   # Synthesized movement sounds (jump, wall run, slide, landing, grapple, Stim, pogo...) & the rules that trigger them
│   ├── sandbox_settings.h / .cpp # Plain-text INI serializer/deserializer for local sandbox_settings.ini
│   ├── touch_input_adapter.h/.cpp# Multi-touch bridge to mods/touch-controls (FPS Two-Thumb/Claw & FPV Mode-2 presets)
│   ├── range_common.h            # Seeded deterministic RNG, yaw-oriented box raycast, renderer-agnostic RenderBox
│   ├── range_dummy.h / .cpp      # 13-part human-proportioned strafe dummies (Head / Upper / Limbs) & DummySquad
│   ├── range_discs.h / .cpp      # Clay discs on ballistic arcs from wall launchers (above the dummy rows), shards & stats
│   ├── aim_drills.h / .cpp       # Classic Aiming Range timed drills (Static Grid, Smooth Track, Vertical Ladder) + CSV logger
│   ├── advanced_trainer.h / .cpp # Phase 3 headless 8-scenario Advanced Aim Trainer + Adaptive Difficulty + Auto-Routine + JSON/CSV persistence
│   ├── duel_arena.h / .cpp       # Phase 4 headless 1v1 Duel Arena + Quake-movement humanlike bot (strict Jolt LOS) + aim-analytics duel metrics
│   ├── gl_loader.h               # Minimal OpenGL 3.3 Core / OpenGL ES 3.0 loader
│   ├── gym_map.h / .cpp          # Unified procedural Testing Gym (Hub, Movement, Range, FPV Yard, Advanced Trainer Studio, 1v1 Duel Arena)
│   ├── physics_world.h / .cpp    # Jolt Physics world, static gym MeshShape, capsule collide-and-slide, raycasts
│   ├── input_manager.h / .cpp    # SDL3 raw mouse, keyboard, un-deadzoned gamepad sticks, Start/Select buttons & gyro/accel sensors
│   ├── renderer.h / .cpp         # OpenGL 3.3 / GLES3 3D world, dynamic boxes, weapon viewmodels (4 own, 7 shapes shared by the pilot guns), player/enemy tracers, FBO, ASCII post-process, PNG writer
│   ├── ascii_glyphs.h / .c       # Pure-C11 8x8 glyph atlas + glyph picks for the "ASCII mode :3" easter egg (unit-tested)
│   ├── fpv_bridge.h / .cpp       # libfpv lifecycle, launch pad resets, static surfaces, camera/OSD/overlay GL3/GLES3, SDL3 audio stream
│   ├── sandbox_app.h / .cpp      # Fixed-timestep FPS+FPV+Trainer+Duel simulation wiring all mod cores + weapon audio together
│   ├── bolt_rig.h, sandbox_bolts.cpp # Flying bolts, patterns and the cone blast: sweep, damage, one count per trigger pull
│   ├── ui_hud.h / .cpp           # Dear ImGui HUD (speedometer, aiming stats, reticle, ellipse, touch overlay) + Tuning Panel
│   └── trainer_ui.h / .cpp       # Trainer tab (8 scenarios + 1v1 Duel Arena), live overlays, directional damage HUD, Post-Run Report, Trends & Duel Summary
└── tests/
    └── smoke_tests.cpp           # Headless automated verification executable (sandbox_smoke_tests)
```

### Dependency Graph

```text
                ┌──────────────────────────┐
                │  portable_mods_sandbox   │ (C++20; libmain.so on Android)
                └────┬────┬────┬────┬──────┘
                     │    │    │    │
       ┌─────────────┘    │    │    └──────────────────┐
       ▼                  ▼    ▼                       ▼
┌─────────────┐   ┌──────────────┐   ┌──────────┐   ┌────────────────┐
│ sandbox_sim │   │ SDL3 (static │   │  ImGui   │   │  libfpv::fpv   │
│ (static lib)│   │  or shared)  │   │(libfpv3p)│   │ (SHARED DLL/SO,│
└──────┬──────┘   └──────────────┘   └──────────┘   │  WITH_SDL=OFF) │
       │                                            └────────────────┘
       ├──► ../mods/quake-movement/core/qm_physics.c      (C11, direct)
       ├──► ../mods/weighty-aim/core/weighty_aim.c        (C11, direct)
       ├──► ../mods/free-aim/core/free_aim.c              (C11, direct)
       ├──► ../mods/touch-controls/core/touch_controls.c  (C11, direct)
       ├──► ../mods/zoom-sens/core/zoom_sens.h            (C11 header-only)
       ├──► ../mods/pilot-guns/core/pilot_guns*.c, smart_lock.c (C11, direct)
       ├──► ../mods/projectiles/core/projectile.c         (C11, direct)
       ├──► ../mods/aim-assist/core/aim_assist.c          (C11, direct)
       ├──► ../mods/aim-analytics/core/aim_analytics.c    (C11, direct)
       ├──► ../mods/pogo-action/core/pogo_action.c        (C11, direct)
       ├──► ../mods/wall-ride/core/wall_ride.c            (C11, direct)
       ├──► ../mods/rope-swing/core/rope_*.c, anim/       (C11, direct)
       ├──► ../mods/maneuver-gear/core/, anim/            (C11, direct)
       ├──► ../mods/swing-poses/core/, courier/           (C11, direct)
       └──► Jolt (FetchContent v5.2.0, static, double-precision OFF)

                ┌──────────────────────────┐
                │   sandbox_smoke_tests    │ (links sandbox_sim + libfpv::fpv)
                └──────────────────────────┘
```

Splitting the headless simulation + gym + Jolt + mod cores into a reusable `sandbox_sim` static library allows `sandbox_smoke_tests` to exercise the **exact** production code paths (gym generation, Jolt static mesh & capsule sweep & raycast, `qm_physics`, `weighty_aim`, `free_aim`, and `libfpv`) with zero graphics context required.

---

## 3. Coordinate System & Boundary Contracts

### Canonical Sandbox Space (Right-Handed Z-Up, Meters)

Matches `qm_physics.h` 1:1:
- **`+X`** = Right (East) at `cam_yaw_rad = 0`
- **`+Y`** = Forward (North) at `cam_yaw_rad = 0`
- **`+Z`** = Up
- **Units:** `1.0` world unit = `1.0` meter.

### Camera & Mod Angle Conventions

- `cam_yaw_rad = 0` looks toward `+Y`. Positive `cam_yaw_rad` rotates **counter-clockwise around `+Z`** (turning left):
  - `forward_xy = (-sin(yaw),  cos(yaw), 0)`
  - `right_xy   = ( cos(yaw),  sin(yaw), 0)`
- `cam_pitch_rad` in `[-89°, +89°]`: positive pitches **up**.
  - `cam_forward = (-sin(yaw) * cos(pitch), cos(yaw) * cos(pitch), sin(pitch))`
  - `cam_right   = ( cos(yaw),             sin(yaw),              0)`
  - `cam_up      = cross(cam_right, cam_forward)`
- `weighty-aim` and `free-aim` use `+yaw_deg` = turn **right**, `+pitch_deg` = pitch **up**:
  - `cam_yaw_rad   -= deg2rad(fa_out.cam_delta_deg[0])`
  - `cam_pitch_rad += deg2rad(fa_out.cam_delta_deg[1])`
- `fa_compute_shot_dir(cam_forward, cam_right, cam_up, fa_out.reticle_deg, shot_dir)` operates directly on the Z-up camera basis and yields a Z-up unit ray.

### Boundary Conversions

| Boundary | Target Space | Exact Map | Handedness / Winding |
| :--- | :--- | :--- | :--- |
| **`qm_physics`**, **`rope_swing`**, **`maneuver_gear`**, **`wall_ride`** | Z-up RH meters | Identity `(x, y, z)` | Preserved |
| **`pogo_action`** | Y-up RH meters (camera yaw/pitch in degrees) | `to_core(x, y, z) = (x, z, -y)`<br>`from_core(x, y, z) = (x, -z, y)`; core camera yaw equals the sandbox yaw | `det = +1` |
| **`libfpv`** | Configurable `fpv_coord_system` | `{ right = POS_X, up = POS_Z, forward = POS_Y, units_per_meter = 1.0f }` | Preserved internally by `libfpv` |
| **Jolt Physics** | Y-up RH meters | `to_jolt(x, y, z) = (x, z, -y)`<br>`from_jolt(x, y, z) = (x, -z, y)` | `det = +1` (strictly right-handed; preserves triangle winding, normals, and lengths) |
| **OpenGL 3.3** | Clip space (view looks down `-Z`) | World vertices stay Z-up; `viewFromBasis(eye, right, up, forward)` maps `(right, up, -forward)` into view `(X, Y, Z)` | Preserved (`GL_CCW` front faces) |

---

## 4. Simulation Loop, Physics & Input Stack

### Fixed-Timestep FPS Simulation
- Selectable physics tick rate in the Tuning Panel: **60 / 120 / 240 Hz** (default **120 Hz**), stepped via an accumulator capped at `0.1s` frame delta (`max 8 substeps/frame`) to prevent spiral-of-death.
- Each tick in FPS mode:
  1. **Aiming pipeline (`weighty-aim` → `free-aim`):**
     - Raw SDL3 mouse deltas (`SDL_EVENT_MOUSE_MOTION` in relative mode) convert to degrees (`mouse_sens`).
     - Un-deadzoned right gamepad stick (`[-1, +1]`, zero SDL deadzone) passes through `wa_process_stick()` → multiplied by `full_stick_deg_per_sec * dt`.
     - Gamepad `SDL_SENSOR_GYRO` (converted from rad/s to deg/s) and `SDL_SENSOR_ACCEL` pass through `wa_process_gyro()` → degrees directly.
     - Combined `{stick_deg, mouse_deg, gyro_deg}` feed `fa_step()` with `fov_scale = fa_fov_scale(current_fovy_deg, base_world_fovy_deg)`.
     - **Flick Stick** (optional, default OFF): when enabled, the right stick goes through `wa_process_flick()` instead of `wa_process_stick()` (which is fed `(0, 0)` so Look Acceleration decays). The returned yaw delta (flick eased over Flick Time + wrapped turn while held) is applied straight to `cam_yaw_rad` after `fa_step()`, so free-aim's reticle is not slammed by 90–180° flicks while gyro/mouse keep adding on top. Stick pitch is ignored. `Pause While Using Look Stick` then pauses gyro only while `wa_flick_is_flicking()`. Force Original Aim returns the stick to rate look.
     - `fa_output.cam_delta_deg` updates `(cam_yaw_rad, cam_pitch_rad)`.
     - `fa_output.reticle_deg` drives: (a) 2D sub-pixel reticle via `fa_project_reticle_ndc()` using **world camera FOV** (never viewmodel FOV), (b) hitscan ray via `fa_compute_shot_dir()`, and (c) procedural 3D weapon viewmodel offset via `fa_compute_viewmodel_offset()` rendered in a separate depth-cleared viewmodel pass at its own `viewmodel_fovy_deg`.
  2. **Movement pipeline (`qm_physics` + Jolt capsule):**
     - Crouch height smoothly switches capsule half-height (`1.80m` standing / `1.10m` crouching) with an overhead clearance check in Jolt before uncrouching.
     - Ground probe (short downward Jolt capsule cast) supplies `on_ground` and exact `slope_normal` (in Z-up meters).
     - Wall-bounce callback (`qm_input_t.wall_probe`) wraps a Jolt sphere/ray sweep from torso height to return outward wall normals in Z-up meters.
     - `qm_step()` computes updated velocity (with optional `speed_scale` applied cleanly at the adapter boundary without mutating presets).
     - Jolt `ExtendedUpdate` / multi-iteration capsule collide-and-slide (`sweep + clip velocity against hit normals + stair step-up`) integrates the player's position cleanly against the static gym `MeshShape`, preventing tunneling on ramps, corners, and low crouch tunnels.
  3. **Hitscan, Continuous Auto-Fire & Procedural Audio:**
     - `WeaponFireController` supports **Continuous / Full-Auto** (default, configurable `60–1500 RPM`, default `600 RPM`) and **Semi-Auto**, preserving cooldown across release/re-press with zero dropped first shot.
     - Each shot fires along `fa_compute_shot_dir()` from eye position against Jolt static world geometry, the Aiming Range's oscillating/strafing box targets, strafe dummies and airborne clay discs, triggers damped spring viewmodel recoil + emissive muzzle flash starburst + fading 3D laser tracer, records `AimStats` (shots, hits, accuracy %, streaks), and synthesizes a soft-limited 48 kHz stereo gunshot (plus a crisp hit-confirm tick on target hits) via `WeaponAudioSynth` over an independent SDL3 `SDL_AudioStream` that coexists safely with `libfpv`'s motor audio stream.
  4. **Controller Menu Bypass, `Start` & `Select/View` UI Focus Toggle:**
     - `MenuInputRouter` separates KB+Mouse gating (`allow_kbm`) from Gamepad gating (`allow_gamepad`). When UI is open and `controller_bypasses_menu == true` (default ON), mouse and keyboard drive Dear ImGui while gamepad sticks, triggers, buttons, and gyro/accel keep driving live FPS/FPV gameplay.
     - `ControllerUiFocusRouter` handles rising-edge `SDL_GAMEPAD_BUTTON_BACK` (Select / View): when UI is closed, it opens the Tuning Panel and routes the controller exclusively to ImGui (`ImGuiConfigFlags_NavEnableGamepad` + `ImGui_ImplSDL3_SetGamepadMode(Manual, &gp, 1)`), pausing gameplay gamepad inputs; when any UI window is already open, Select / View toggles controller focus between `Controller -> UI` and `Controller -> Game`. Closing all UI windows automatically clears `controller_ui_focus` and detaches ImGui gamepad nav so gameplay is never blocked.
     - Rising-edge `SDL_GAMEPAD_BUTTON_START` toggles `ui_open` (or closes standalone Trainer/Duel popups) and immediately restores gameplay capture when all windows close.
  5. **Focal-Length Zoom Sensitivity (`mods/zoom-sens`):**
     - `HostAds` drives true optical magnification in tangent space (`zs_magnified_fov`) independently of `free-aim` (Auto Rifle follows Free-Aim ADS; Battle Rifle 2×; Sniper 5×; Pump Shotgun 1.25×).
     - `natural_zoom_look_scale()` scales mouse, stick, gyro, and touch look inputs by `zs_focal_scale(current_fovy, hip_fovy)` (`1/M` at full zoom) while dividing out `free-aim`'s internal `ads_sens` factor so scaling never doubles. Flick Stick is intentionally exempt from zoom scaling.
  6. **Advanced Aim Trainer & 1v1 Duel Arena (`mods/aim-analytics`):**
     - Both `AdvancedTrainer` (8 studio scenarios) and `DuelArena` (1v1 match vs Quake-movement humanlike bot) live in `sandbox_sim` with zero GL/SDL/ImGui dependencies and feed frame samples, target tracks, shot events, and duel round/damage events into `aa_run_t`.
     - Completed duel matches record into the shared `aa_session_t` via `AdvancedTrainer::record_external_run()`, appearing alongside trainer scenarios in the Trends & Settings A/B Compare view and persisting to `aim_trainer_history.json` and `aim_trainer_runs.csv`.

### FPV Drone Mode (`libfpv`)
- Toggle seamlessly via **`F`** or UI button (`FPS` ↔ `FPV`).
- While in FPV mode:
  - FPS player locomotion is safely paused (`qm_physics` timers preserved/frozen, `fpv_drone_set_pilot_position()` tracks the player avatar's feet).
  - `fpv_drone_tick()` steps Betaflight SimITL presentation and supplies `frame.camera`, `frame.chase_camera`, `frame.los_camera`, `frame.motors[4]`, `frame.osd`, and `frame.video_feed`.
  - The 3D scene renders into an offscreen RGBA8/D24 FBO; in `FPV_VIEW_FPV`, `fpv_video_gl3_draw()` applies lens distortion / video feed / OSD (falling back cleanly to `fpv_gl3_render()` OSD if needed), and `fpv_gl3_render()` renders `libfpv`'s own F8 overlay when opened.
  - Procedural motor & beeper audio pulls stereo 48 kHz float PCM from `fpv_audio_read()` inside an `SDL_AudioStream` callback (gracefully no-oping if no audio playback device is available).
  - Keyboard (`WASD`/arrows/Enter/Space/etc. forwarded via `fpv_input_key`), gamepad (mapped to AETR + AUX1 arm / AUX2 angle / AUX3 beeper / AUX4 turtle via `fpv_input_set_channels`), and Tuning Panel buttons (Arm/Disarm, Camera View, Reset/Repair, Camera Tilt/Rates via `fpv_cli_exec`, Volume/Mute, OSD toggle) all work out of the box.

---

## 5. Unified Greybox Testing Gym Layout (Z-Up Meters)

Centered around a hub plaza at `(0, 0, 0)` with clear sightlines and color-coded wings:

```text
                      +Y (North)
                 FPV YARD (Y 100..250)      PILOT COURSE & YARD
                 Five gates, twin arches,
                 dive tower and canopy
                 Entrance at X = -48
                 ┌──────────────────┐
                 │   AIMING RANGE   │  Y: +12 .. +76m, X: -18 .. +18m
                 │ Near / Mid / Far │  Dummy rows (10/25/50 m), clay
                 │  + Moving Targets│  discs overhead, 3 movers, markers
                 └────────┬─────────┘
                          │
┌────────────────────┐    │    ┌──────────────────────────────┐
│   MOVEMENT WING    │    │    │       APEX PLAYGROUND        │
│  X: -62 .. -12m    ├────┼────┤     X: +40 .. +190m          │
│  Y: -28 .. +42m    │HUB │    │     Y: -164 .. +76m          │
│ • Strafe runway    │0,0 │    │ • Wall climbs                │
│ • Bhop platforms   │    │    │ • Superglide terrace         │
│ • 20/25/30/35°     │    │    │ • Slide and tap-strafe       │
│   surf ramps       │    │    │ • Grapple training           │
│ • Wall-bounce lane │    │    │ • Seven-stage course         │
│ • Crouch tunnel    │    │    └──────────────────────────────┘
│ • Dash-jump gaps   │    │
└────────────────────┘    │
                          ▼ -Y (South)
                 ┌──────────────────┐
                 │ ADVANCED TRAINER │  Y: -56 .. -18m, X: -20 .. +20m
                 │   STUDIO WING    │  8-scenario backdrop + strafe deck
                 └────────┬─────────┘
                          │
                 ┌────────┴─────────┐
                 │ 1v1 DUEL ARENA   │  Y: -104 .. -60m, X: -22 .. +22m
                 │ Symmetric Cover  │  Center barrier, tall pillars,
                 │ + Twin 2m Ramps  │  peek boxes & twin elevated decks
                 └──────────────────┘
```

### Teleport Presets
1. **Hub Spawn:** `(0, -6, 0.05)`, facing `+Y` (Aiming Range ahead, Movement Wing left, Apex Playground right, Advanced Trainer behind)
2. **Movement Wing:** `(-18, -20, 0.05)`, facing `+Y` down the strafe runway & ramps
3. **Aiming Range:** `(0, 14, 0.05)`, facing `+Y` down the target lane
4. **FPV Yard:** `(-48, 160, 0.05)`, facing `+X/+Y` toward the slalom gates and dive tower. The drone launches at `(-40, 164, 0.14)`
5. **Advanced Trainer:** `(0, -22, 0.05)`, facing `-Y` into the South Studio Wing
6. **1v1 Duel Arena:** `(0, -64.5, 0.05)`, facing `-Y` from the North spawn pad toward the South bot spawn `(0, -99.5, 0.05)`
7. **Apex Playground:** `(50, -6, 0.05)`, facing `+X`. Walk east from the hub through the opening at (40, -6) to the same plaza.
8. **Apex Course:** `(51, -115)` on the raised starting deck, facing `+X`.

---

## 6. Controls, HUD & Dear ImGui Layout

### Controls
| Input | FPS Mode | FPV Mode |
| :--- | :--- | :--- |
| `W / A / S / D` | Move (camera-relative) | Throttle/Yaw (forwarded to `libfpv`) |
| `Mouse` | Look (`free-aim` + camera) | Overlay pointer when unlocked |
| `Space` | Jump / Auto-bhop / Wall-bounce | Forwarded to `libfpv` |
| `Ctrl` / `C` | Crouch / Crouch-slide | Forwarded to `libfpv` |
| `Left Shift` | Dash (Deadlock/Custom) | Forwarded to `libfpv` |
| `LMB` / `R2` | Fire hitscan (Full-Auto default / Semi-Auto) | — |
| `RMB` / `L2` | Hold ADS (or toggle in UI) | — |
| `F` | Toggle FPS ↔ FPV Drone mode | Toggle FPS ↔ FPV Drone mode |
| `V` | — | Cycle FPV / Chase / LOS camera |
| `R` | Reset player to active spawn | Repair & reset drone upright to launch pad |
| `F11` / `Alt+Enter` | Toggle borderless desktop fullscreen (default on; persisted as `fullscreen` in the ini) | Toggle borderless desktop fullscreen |
| `F8` | Toggle `libfpv` native overlay | Toggle `libfpv` native overlay |
| `Tab` / `Esc` / `Start` | Unlock mouse & toggle Tuning Panel | Unlock mouse & toggle Tuning Panel |
| `F1` | Toggle HUD visibility | Toggle HUD visibility |

### HUD & Tuning Panel
- **Always-Visible HUD (toggleable with `F1`):**
  - Bottom-center **Quake Speedometer**: horizontal speed in `m/s` and Quake `UPS` (`m/s * 33.68`), peak speed, mode badge (`GROUND` / `AIR` / `SLIDE` / `DASH`), slope angle readout, stamina pips, and color-coded horizontal speed bar.
  - **`free-aim` Sub-Pixel Reticle:** drawn at exact screen pixel coordinates from `fa_project_reticle_ndc()`, honoring `show_reticle`, `size`, `opacity`, and `smooth_reticle`, plus hit-marker flash on target impact.
  - **Optional `free-aim` Debug Ellipse:** renders `zone_x/zone_y` ellipse, `target`, `display`, `over`, `lead_rate`, `catchup_rate`, `catchup_vel`, `last_input`, and `edge_turn_active` from `fa_get_debug_info()`.
  - Top-left compact **Mode & Control Hint Bar** (`FPS` / `FPV`, active presets, fire mode/RPM, controller bypass badge) and top-right **Aiming Range Stats** badge (shots, hits, accuracy %, current/best hit streak).
- **Tuning Panel (collapsible tabbed ImGui window when unlocked):**
  - **`Sandbox`:** Dedicated Sandbox Options tab grouping **Weapon** (Full-Auto/Semi-Auto, Fire Rate RPM, Gun Audio Volume/Mute, Hit-Confirm Sound), **Reticle Settings** (high-contrast neon-green outlined default, Crosshair+Dot/Crosshair/Dot/Circle+Dot styles, arm/gap/thickness/dot/outline/color/opacity + quick presets & split light/dark preview), **Display** (Fullscreen, World/Viewmodel FOV, Mouse Sens, HUD/ADS toggles), **Controls** (Controller Bypasses Menu default ON, gamepad/sensor status, `Start` toggle hint), and **Gym & Reset** (Quick Teleports, Reset Player/Drone, Aiming Stats + Reset, and Save/Load/Reset `sandbox_settings.ini`).
  - **`Titanfall 2`** (`titanfall_ui.h/.cpp`): built from the lists in `tuning.h` (guns, Smart Pistol, aim assist, movement, grapple, mantle), so a new entry in a module's list shows up, saves and resets by itself.
  - **`Quake Move`:** All 7 presets (Titanfall 2 is the default, `kSandboxDefaultQmPreset`), tick-rate selector (`60/120/240 Hz`), `speed_scale`, and, for every preset but Titanfall 2, its numbers in groups from the same lists, saved per preset.
  - **`Weighty Aim`:** Curve selector (`Classic`, `Linear`, `Balanced`, `Steady`, `Glide Precise` / `Glide` / `Glide Balanced` / `Glide Responsive`, `Custom 1`..`3`), sandbox right-stick deadzone defaults (`0.03` inner / `0.98` outer saturation) plus an Anti-Deadzone slider (default `0`), interactive **live Bezier response curve plot** (`wa_build_curve_graph()`, including the anti-deadzone step) with a plain slope readout ("Gentle start (0.40x) -> quick edge (1.83x)") and dead-start / steep-edge warnings side-by-side with a **live 2D circular stick & deadzone visualizer** (unit circle, `0.98` outer ring, `0.03` inner deadzone, raw stick & post-`weighty-aim` output vectors), deadzone/sensitivity/Look Acceleration sliders, Force Original Aim toggle, full gyro settings (mode, natural-unit sensitivity + Vertical % (default 75%), acceleration preset, auto-calibrate, pause-on-stick, Local/Player/World space, gyro button mode + binding, Invert X/Y, Calibrate Now, first-play calibration prompt, and a collapsed Advanced section for smoothing/tightening/raw accel/Player relax/source-axis inverts), a **Flick Stick** section below the gyro settings (on/off with live Idle/Flicking/Turning state; Flick Threshold, Flick Time, Turn Smoothing, Flick Snap and Reset Flick Tuning appear only while it is ticked). The gyro section's main area is Gyro Mode, Sensitivity, Vertical %, Acceleration preset, Gyro Space (description as a `(?)` tooltip; a one-line no-accelerometer note only for World/Player), Gyro Button Mode (+ binding unless Always On), Invert X/Y and Calibrate Now, plus a one-line status only when no gyro is found or while calibrating. The collapsed **Advanced** node holds Auto-Calibrate, Pause While Using Look Stick, smoothing/tightening, raw acceleration, Player relax, source-axis inverts, a collapsed **Diagnostics** node (status, live gyro/accel/sensor readout) and Reset Gyro Tuning at the bottom. The `Sandbox` tab shows the same gyro section.
  - **`Free-Aim`:** Preset picker (`Classic`..`Custom 3`), Force Original Aim toggle, zone/share/lead/catch-up/spring/sway/ADS/edge-auto-turn sliders, reticle profile controls, debug ellipse toggle, scripted look pattern toggle, and CSV telemetry logger (`fa_format_telemetry_csv_header/row`) with file export.
  - **`FPV Drone`:** FPS/FPV mode toggle, prominent **Reset Drone Position (`R`)**, quick **Launch Pads** (FPV Yard, Hub Plaza, Movement Wing, Aiming Range, plus "Set Drone Spawn Here"), camera view (`FPV`/`Chase`/`LOS`), Arm/Disarm switch, camera tilt / rate adjustment, motor/beep volume & mute, OSD toggle, `libfpv` F8 overlay trigger, and live telemetry (RPM, battery voltage, altitude, speed km/h, armed/arming flags).
  - **`Trainer`:** Houses both the **Advanced Aim Trainer** (8 scenarios, difficulty + Adaptive Difficulty, fixed seed, Settings Tag, Auto-Routine queue, live crosshair trail/strip toggles, Post-Run Report & Trends/A-B Compare triggers) and the **1v1 Duel Arena** (teleport, Easy/Medium/Hard/Pro presets, 5 Advanced Bot Sliders, bot weapon picker, Player/Bot HP, First-to-N rounds, Start/Stop & Last Duel Summary).

---

## 7. Verification Strategy

1. **Automated Headless Verification (`sandbox_smoke_tests`):**
   - Gym mesh generation non-empty, finite vertices, valid indices, all wing bounds present.
   - Jolt Physics static `MeshShape` creation, downward raycasts onto flat floor (`n ≈ (0,0,1)`), 30° surf ramp (`n` tilted ~30°), wall-bounce wall (`|n.x| ≈ 1`), and hitscan raycasts hitting static & moving targets.
   - Jolt player capsule sweep & ground/slope/wall probe verification.
   - `qm_physics` stepping across all 6 presets (strafe acceleration, Apex downhill 30° slope surf speedup, Deadlock dash + dash-jump, wall-bounce via real Jolt wall probe).
   - `weighty_aim` → `free_aim` composition, `zoom-sens` focal-length scaling (`2×` Battle Rifle, `5×` Sniper, `1.25×` Shotgun, Flick Stick exempt), `touch-controls` presets, `MenuInputRouter` + `ControllerUiFocusRouter` (`Start` & `Select/View`).
   - All 4 weapons (including 8-pellet Pump Shotgun falloff & audio synth), Strafe Dummies, classic Aim Drills, all 8 `AdvancedTrainer` scenarios (adaptive difficulty, fixed seed determinism, radar/A-B/auto-routine, JSON+CSV persistence), and `DuelArena` (symmetric arena & ramp geometry, strict Jolt LOS / zero wallhacks, reaction delay, humanlike imperfection, Pro > Easy monotonicity, arena-only player damage, round scoring, duel analytics & `record_external_run()` persistence).
   - `libfpv` manual-timing init (`FPV_TIMING_MANUAL`), `fpv_static_surfaces_load()` with the exact Testing Gym triangles, `fpv_drone_create()`, `fpv_step()` + `fpv_drone_tick()`, and `fpv_audio_read()`.
2. **Pure-C11 Mod Core Tests (`scripts/run-tests.ps1`):**
   - Compiles and runs all 6 standalone C11 test suites (`qm_physics`, `weighty_aim`, `free_aim`, `touch_controls`, `zoom_sens`, `aim_analytics`) with `-std=c11 -Wall -Wextra -Werror`.
3. **Real OpenGL + SDL3 + ImGui Visual Smoke Verification & Android NDK Build:**
   - CLI options `--smoke-frames <N> --screenshot <path.png>` render real frames on desktop OpenGL 3.3 Core, verify zero GL errors, and save PNG captures for visual inspection.
   - `sandbox/android/gradlew.bat assembleDebug` cross-compiles the full native `libmain.so` + `libfpv.so` + `libSDL3.so` stack for Android `arm64-v8a` / OpenGL ES 3.0.
