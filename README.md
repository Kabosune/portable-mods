# portable-mods

Engine-agnostic gameplay mod cores and porting blueprints designed to be dropped into or ported across any game or engine (C/C++ decomps, Rust recomps, Unity/BepInEx, Unreal/UE4SS, native DLL mod loaders, etc.).

## Play in Browser

**[Play the Testing Sandbox in your browser](https://kabosune.github.io/portable-mods/)** — runs directly via WebAssembly + WebGL 2 with no install required. Supports desktop (mouse + keyboard), mobile (touch + gyro), and controllers (including WebHID gyro/touchpad on Chromium browsers). *FPV drone mode is excluded to keep the web build light; use a native download below for Betaflight FPV flight.*

**[Play the test branch](https://kabosune.github.io/portable-mods/test/)**. Push changes to `test` to publish a preview. Keep the Test sandbox updated workflow on that branch. By default, pushes to either branch rebuild production from the pinned commit and Emscripten version in `.github/workflows/pages.yml` and the preview from the tip of `test`. Only the workflow on `main` deploys, and both builds must succeed before the previous deployment is replaced. Append `commit.txt` to either URL to check its revision. Both sites share a browser origin, so use trusted code on `test` and a separate browser profile for independent saved settings.

**Promoting production.** Set `ref` for the `main` matrix entry in `.github/workflows/pages.yml` to the full SHA of a reviewed commit already on `main`. Push the workflow change to `main` without a skip marker and verify the root `commit.txt` after deployment. To merge without triggering Pages, include `[skip ci]` in the tip commit message. This skips push workflows for that push only.

## Download the sandbox

Try every module in the **Testing Sandbox** (firing range, aim trainer, FPV drone). These links always point at the newest build:

| Platform | Download | Notes |
| :--- | :--- | :--- |
| **Windows 10/11 x64** | [portable-mods-sandbox-windows-x64.zip](https://github.com/Kabosune/portable-mods/releases/download/sandbox-latest/portable-mods-sandbox-windows-x64.zip) | Unzip and run `portable_mods_sandbox.exe` (keep `libfpv.dll` next to it). The build is unsigned, so SmartScreen may ask: **More info -> Run anyway**. |
| **Android (arm64-v8a)** | [app-debug.apk](https://github.com/Kabosune/portable-mods/releases/download/sandbox-latest/app-debug.apk) | Open the APK on your phone to install (allow **Install unknown apps** if prompted). |

<!-- Maintainers: when publishing a new sandbox-preview-N, also refresh the rolling release: `gh release upload sandbox-latest app-debug.apk portable-mods-sandbox-windows-x64.zip --clobber` and update its "Currently mirrors" line with `gh release edit sandbox-latest --notes-file ...`. Keep sandbox-latest marked Latest (previews stay pre-releases). -->

Release notes and older builds: [all sandbox releases](https://github.com/Kabosune/portable-mods/releases). Build from source: [sandbox/README.md](sandbox/README.md).

## Modules

| Module | Core | Summary | Porting Blueprint |
| :--- | :--- | :--- | :--- |
| **`wall-ride`** | Pure C11 (`wall_ride.h` / `.c`) | Hold jump to ride, turn corners and chain boosted wall jumps in Z-up meters. Own practice walls in the sandbox (`L`, or [`?mode=wallride`](https://kabosune.github.io/portable-mods/test/?mode=wallride) on the test site). | [mods/wall-ride/PORTING.md](mods/wall-ride/PORTING.md) |
| **`quake-movement`** | Pure C11 (`qm_physics.h` / `.c`) | 9-preset arena/movement-shooter physics solver (Titanfall 2, Apex Legends, Quake VQ3 (estimate), Quake CPMA (estimate), Half-Life (estimate), Deadlock (estimate), Custom, and our original port attempts of Apex and Titanfall 2) in Z-up meters. *(estimate)* = made from public knowledge and tuned by feel, not checked against the game's own code. | [mods/quake-movement/PORTING.md](mods/quake-movement/PORTING.md) |
| **`weighty-aim`** | Pure C11 (`weighty_aim.h` / `.c`) | Per-player stick curves (Classic, Linear, Balanced, Steady, Glide presets, Custom 1–3 cubic Bezier), radial deadzones with optional anti-deadzone, Look Acceleration turn boost, live curve graph data API with slope readout and curve warnings, Force Original Aim, GyroWiki gyro pipeline, and optional Flick Stick. | [mods/weighty-aim/PORTING.md](mods/weighty-aim/PORTING.md) |
| **`free-aim`** | Pure C11 (`free_aim.h` / `.c`) | Unlocked free-aim / dynamic reticle system (Bodycam / Receiver / Wii-shooter style): elliptical zone, Camera Share/Lead, jerk-free C1 Catch-Up, damped weapon spring, Edge Auto-Turn, ADS scaling, delta-only sway, and debug/telemetry tools. | [mods/free-aim/PORTING.md](mods/free-aim/PORTING.md) |
| **`fpv-drone`** | `libfpv` git submodule (C ABI) | Drop-in Betaflight SimITL 1 kHz FPV quadcopter with hidden SDL3 radio input, Betaflight OSD, ImGui settings overlay, procedural motor audio, and world collision/wind hooks. | [mods/fpv-drone/PORTING.md](mods/fpv-drone/PORTING.md) |
| **`touch-controls`** | Pure C11 (`touch_controls.h` / `.c`) | Multi-touch virtual controls: 16-finger tracker, floating/fixed sticks (FPV non-centering throttle, sprint ring), drag look pad with accel/smoothing, drag-to-aim Fire, momentary/toggle buttons, FPS Two-Thumb / Claw / FPV Mode-2 presets, safe-area/scale/mirror customization, and a renderer-agnostic draw list. | [mods/touch-controls/README.md](mods/touch-controls/README.md) |
| **`trackpad-aim`** | Pure C11 (`trackpad_aim.h` / `.c` + shared `touch-controls/core/tc_look_accel.c`) | Controller-trackpad aiming (DualSense / DS4 touchpad, Steam Deck trackpads, any SDL3 gamepad touchpad): relative "trackpad as mouse" look with touch-controls' acceleration curve, optional trackball inertia, whole-pad / right-half area and left / right pad pick. | [mods/trackpad-aim/README.md](mods/trackpad-aim/README.md) |
| **`zoom-sens`** | Pure C11 header-only (`zoom_sens.h`) | True optical magnification (`tan`-space FOV zoom) and natural 0% monitor-distance focal-length zoom sensitivity scaling (`k = tan(cur/2) / tan(hip/2)`) for mouse, stick, gyro, and touch. | [mods/zoom-sens/README.md](mods/zoom-sens/README.md) |
| **`pilot-guns`** | Pure C11 (`pilot_guns.h` / `.c`, `pilot_guns_data.c`) | Gunplay of 31 fast movement-shooter guns (SMGs, pistols, rifles, machine guns, shotguns, snipers and launchers with Titanfall 2 multiplayer tuning): exact fire timing at any frame rate, bursts, speed-up, charging, bolt action, shell reloads, overheating, bolt patterns, springy recoil split between camera and gun, hip cones by stance, aim timing and zoom, reload checkpoints, swap times and damage by distance. | [mods/pilot-guns/PORTING.md](mods/pilot-guns/PORTING.md) |
| **`projectiles`** | Pure C11 (`projectile`, `thrown`, `blast`) | Flight of bolts, rockets and thrown things with no idea of guns: the same path at any frame rate, hit events, homing, bouncing, rolling and sticking, explosions with cover and push, burning areas and pulls. |
| **`grenades`** | Pure C11 (`grenades.h` / `.c`) | Six Titanfall 2 grenades: Frag with cooking, Arc Grenade, Firestar, Gravity Star, Electric Smoke and Satchel, with pin, throw, fuse, recharge and lasting effects. |
| **`aim-assist`** | Pure C11 (`aim_assist.h` / `.c`) | Aim assist for any gun and camera, with Titanfall 2 multiplayer values for a controller: slowdown on a target, following its motion, and a pull to the chest while aiming down sights. Touch, mouse, trackpad and gyro have rules of our own that leave flicks alone, with a switch and strength per device. |
| **`pogo-action`** | Pure C11 (`pogo_action.h` / `.c`) | Third-person pogo-bounce action-platformer feel: fall/low-jump/jump-cut gravity, coyote time, sprint burst and air-stall, dash, dive, pogo bounce with hold boost, hit-stop time scale, 3-hit lunge combo, auto-turn / auto-pitch orbit camera, and lock-on, in Y-up meters. `Prototype` preset keeps the source prototype's feel (quirks included); `Fixed` corrects them. | [mods/pogo-action/PORTING.md](mods/pogo-action/PORTING.md) |
| **`rope-swing`** | Pure C11 (`rope_swing.h` / `.c`, `rope_line.h` / `.c`) | Swing from buildings, walls and ledges on a line: automatic or aimed anchors, soft catch, deep weighty arcs, timed release boost, jumps off the line and off walls, a read-only motion layer and an optional animated character, ground clearance, soft top speed, 5 presets from Relaxed to Rocket plus Custom, a settings table for menus, events, and hooks for your own anchors, in Z-up meters. | [mods/rope-swing/PORTING.md](mods/rope-swing/PORTING.md) |
| **`parkour-gen`** | Pure C11 (`parkour_gen.h` / `.c`) | Parkour course generator for the Titanfall 2 movement: endless or fixed length, four difficulties, grapple-free courses and courses that need the grapple. Same seed, same course on every platform; fixed memory, no allocation. A test bot plays the courses through the real movement solver. | [mods/parkour-gen/README.md](mods/parkour-gen/README.md) |
| **`maneuver-gear`** | Pure C11 (`maneuver_gear.h`, `gear_moves.h` / `.c`) | Fly between buildings on two hooks: a separate cable from each hip, a winch and gas, momentum that survives releases, a tap that throws you up, jumps that carry your speed along the floor, a launch over the edge of a wall, an easy wall kick, a tow behind vehicles, a cinematic camera, 7 presets plus Custom, settings tables for menus, events, and an optional animated character, in Z-up meters. The original is archived as [Maneuver Gear Classic](mods/maneuver-gear-classic/README.md). | [mods/maneuver-gear/PORTING.md](mods/maneuver-gear/PORTING.md) |
| **`aim-analytics`** | Pure C11 (`aim_analytics.h` / `.c`) | Engine-agnostic FPS aim & 1v1 duel analytics: Fitts' Law throughput, 8-octant overshoot/undershoot bias, tracking smoothness/lead-lag/reversal latency, click timing, movement aiming, duel TTK/crosshair placement, worst-engagement path replay, 6-axis radar, A/B settings comparison, coaching tips, and JSON/CSV export. | [mods/aim-analytics/README.md](mods/aim-analytics/README.md) |
| **`swing-poses`** | Pure C11 (`swing_poses.h` / `.c`) | 53 original clips of a body that hangs, flies, flips, falls and lands, with a player for them: blending, springs, wind and load on loose limbs, hands on a line, feet and palms on surfaces, fingers, look-at, plus a ready-made courier character with a scarf and a bag, in Z-up meters. | [mods/swing-poses/PORTING.md](mods/swing-poses/PORTING.md) |

> **Composing `weighty-aim` + `free-aim`:** Both modules are intentionally standalone. A game can adopt input conditioning (`weighty-aim`), unlocked free-aim (`free-aim`), or stack them together by feeding `weighty-aim`'s curved stick and gyro degree outputs directly into `free-aim`'s `fa_step()`.

See [docs/PORTING_CONVENTIONS.md](docs/PORTING_CONVENTIONS.md) for cross-mod architecture, discovery-first rules, and commit hygiene.

---

## Cloning

Clone with `--recurse-submodules` to fetch `mods/fpv-drone/vendor/libfpv`:

```sh
git clone --recurse-submodules <repo-url>
```

If you already cloned without submodules:

```sh
git submodule update --init --recursive
```

---

## Porting a Module with an AI Agent

Each module's `PORTING.md` is written as a self-contained porting blueprint:

1. Point your agent at [`docs/PORTING_CONVENTIONS.md`](docs/PORTING_CONVENTIONS.md) and the module's `PORTING.md` (for example, [`mods/weighty-aim/PORTING.md`](mods/weighty-aim/PORTING.md)).
2. Replace `[GAME]` and `[ENGINE]` with your target title and mod setup.
3. Let the agent complete the **Discovery First** step and report hooks, coordinate system, unit scale, and input/sensor paths before writing game adapter code.
4. Link or vendor the module's `core/` C11 files directly whenever your mod loader supports C/C++ or FFI; otherwise translate 1:1 and mirror the unit tests.

---

## Testing Sandbox

A standalone **SDL3 + OpenGL 3.3 Core / OpenGL ES 3.0 + Dear ImGui + Jolt Physics** testing gym in [`sandbox/`](sandbox/README.md) links all mod cores directly (zero duplicated code) so you can playtest movement physics, right-stick curves & gyro/Flick Stick aim, unlocked free-aim reticles, focal-length zoom sensitivity, a third-person pogo-bounce platformer mode (desktop builds and the test branch, not the main site), a rope-swinging mode with its own city blocks, 4 weapons (including 2× Battle Rifle, 5× Sniper, and Pump Shotgun), an 8-scenario Advanced Aim Trainer with analytics & A/B compare, a symmetric 1v1 Duel Arena vs a humanlike bot, and Betaflight SimITL FPV flight on desktop and Android.

- **Build, Controls & CLI Guide:** [sandbox/README.md](sandbox/README.md)
- **Architecture & Coordinate Contracts:** [sandbox/ARCHITECTURE.md](sandbox/ARCHITECTURE.md)

---

## Running Core Unit Tests

The pure-C11 core libraries (`quake-movement`, `weighty-aim`, `free-aim`, `touch-controls`, `zoom-sens`, `pilot-guns`, `projectiles`, `grenades`, `aim-assist`, `aim-analytics`, `pogo-action`, `parkour-gen`, `rope-swing`, `wall-ride`, `maneuver-gear`, and `swing-poses`) have zero OS or third-party dependencies.

On Windows (PowerShell), auto-detects `clang`, `gcc` (including MSYS2 MinGW64/UCRT64), `zig cc`, or MSVC `cl.exe`:

```powershell
.\scripts\run-tests.ps1
```

Or compile manually with any C11 compiler:

```sh
gcc -std=c11 -Wall -Wextra -Werror mods/quake-movement/core/qm_physics.c mods/quake-movement/core/test_qm_physics.c -lm -o test_qm_physics && ./test_qm_physics
gcc -std=c11 -Wall -Wextra -Werror mods/weighty-aim/core/weighty_aim.c mods/weighty-aim/core/test_weighty_aim.c -lm -o test_weighty_aim && ./test_weighty_aim
gcc -std=c11 -Wall -Wextra -Werror mods/free-aim/core/free_aim.c mods/free-aim/core/test_free_aim.c -lm -o test_free_aim && ./test_free_aim
gcc -std=c11 -Wall -Wextra -Werror mods/touch-controls/core/touch_controls.c mods/touch-controls/core/tc_look_accel.c mods/touch-controls/core/test_touch_controls.c -lm -o test_touch_controls && ./test_touch_controls
gcc -std=c11 -Wall -Wextra -Werror -Imods/touch-controls/core mods/trackpad-aim/core/trackpad_aim.c mods/touch-controls/core/tc_look_accel.c mods/trackpad-aim/core/test_trackpad_aim.c -lm -o test_trackpad_aim && ./test_trackpad_aim
gcc -std=c11 -Wall -Wextra -Werror -Imods/zoom-sens/core mods/zoom-sens/core/test_zoom_sens.c -lm -o test_zoom_sens && ./test_zoom_sens
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/pilot-guns/core/pilot_guns.c mods/pilot-guns/core/pilot_guns_data.c mods/pilot-guns/core/test_pilot_guns.c -lm -o test_pilot_guns && ./test_pilot_guns
gcc -std=c11 -O2 -Wall -Wextra -Werror -Imods/projectiles/core mods/pilot-guns/core/pilot_guns.c mods/pilot-guns/core/pilot_guns_data.c mods/projectiles/core/projectile.c mods/pilot-guns/core/test_heavy_guns.c -lm -o test_heavy_guns && ./test_heavy_guns
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/projectiles/core/projectile.c mods/projectiles/core/test_projectile.c -lm -o test_projectile && ./test_projectile
gcc -std=c11 -O2 -Wall -Wextra -Werror -Imods/projectiles/core -Imods/grenades/core mods/grenades/core/*.c mods/projectiles/core/blast.c mods/projectiles/core/thrown.c mods/projectiles/core/projectile.c -lm -o test_grenades && ./test_grenades
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/pilot-guns/core/smart_lock.c mods/pilot-guns/core/test_smart_lock.c -lm -o test_smart_lock && ./test_smart_lock
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/aim-assist/core/aim_assist.c mods/aim-assist/core/test_aim_assist.c -lm -o test_aim_assist && ./test_aim_assist
gcc -std=c11 -Wall -Wextra -Werror mods/aim-analytics/core/aim_analytics.c mods/aim-analytics/core/test_aim_analytics.c -lm -o test_aim_analytics && ./test_aim_analytics
gcc -std=c11 -Wall -Wextra -Werror mods/pogo-action/core/pogo_action.c mods/pogo-action/core/test_pogo_action.c -lm -o test_pogo_action && ./test_pogo_action
gcc -std=c11 -Wall -Wextra -Werror mods/rope-swing/core/rope_line.c mods/rope-swing/core/rope_swing.c mods/rope-swing/core/rope_motion.c mods/rope-swing/core/test_rope_swing.c -lm -o test_rope_swing && ./test_rope_swing
gcc -std=c11 -O2 -Wall -Wextra -Werror -Imods/quake-movement/core -Imods/grapple/core mods/parkour-gen/core/parkour_gen.c mods/quake-movement/core/qm_physics.c mods/grapple/core/grapple_physics.c mods/parkour-gen/core/test_parkour_gen.c -lm -o test_parkour_gen && ./test_parkour_gen
gcc -std=c11 -Wall -Wextra -Werror mods/wall-ride/core/wall_ride.c mods/wall-ride/core/test_wall_ride.c -lm -o test_wall_ride && ./test_wall_ride
gcc -std=c11 -Wall -Wextra -Werror mods/maneuver-gear/core/maneuver_gear.c mods/maneuver-gear/core/test_maneuver_gear.c -lm -o test_maneuver_gear && ./test_maneuver_gear
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/maneuver-gear/core/maneuver_gear.c mods/maneuver-gear/core/gear_moves.c mods/maneuver-gear/core/test_gear_moves.c -lm -o test_gear_moves && ./test_gear_moves
```

---

## Credits

- **Author & Maintainer:** KaboWabo/Kabosune (me :3)
- **AI Assistance:** Gemini 4 Neon; Claude Opus 5.6 (`pilot-guns`, `projectiles`, `grenades`, `aim-assist`)
- **Upstream Projects:**
  - [`libfpv`](https://github.com/hammerill/libfpv) by hammerill & contributors (GPL-3.0-or-later; client/shared dual-licensed `GPL-3.0-or-later OR MIT`)
  - [`perfect_dark_weighty_aim`](https://github.com/Kabosune/perfect_dark_weighty_aim) (MIT)

---

## License

[MIT](LICENSE) © 2026 Kabosune. This covers the code in this repository; git submodules and other vendored upstream projects (such as `libfpv` above) keep their own licenses.
