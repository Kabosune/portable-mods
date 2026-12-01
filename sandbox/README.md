# Portable Mods Testing Sandbox

Standalone C/C++20 + CMake testing gym for all four `portable-mods` modules (`quake-movement`, `weighty-aim`, `free-aim`, and `fpv-drone` / `libfpv`), built with **SDL3**, **OpenGL 3.3 Core**, **Dear ImGui**, and **Jolt Physics**.

See [ARCHITECTURE.md](ARCHITECTURE.md) for the full design, coordinate-space contracts, and dependency graph.

---

## Highlights

- **Dedicated `Sandbox` Options Tab:** Full-auto / semi-auto weapon fire mode, settable **Fire Rate (60–1500 RPM)**, procedural SDL3 gunshot & hit-confirm audio volume/mute, **Reticle Settings** (high-contrast neon-green outlined default, Crosshair+Dot/Crosshair/Dot/Circle+Dot styles, arm/gap/thickness/dot/outline controls, color picker + high-contrast presets & light/dark preview), **Fullscreen** toggle (`F11` / `Alt+Enter`), World & Viewmodel FOV, **Controller Bypasses Menu** (default ON), Quick Teleports, Reset Player/Drone, Aiming Range stats, and local INI settings persistence (`sandbox_settings.ini`, gitignored).
- **Live Stick & Deadzone Visualizer:** Real-time 2D circular stick plot alongside the `weighty-aim` Bezier response curve showing unit circle (`1.0`), `0.98` outer saturation ring, `0.03` inner deadzone circle, raw right-stick vector, and post-`weighty-aim` scaled output — stays live while the Tuning Panel is open via controller bypass!
- **FPV Launch Pads & Position Reset:** Instant `R` drone reset (and buttons in both the `Sandbox` and `FPV Drone` tabs) restoring upright launch-pad pose, zero linear/angular velocity, and disarmed idle throttle, plus quick launch-pad teleports and "Set Drone Spawn Here".

---

## Prerequisites

1. **Submodules initialized:**
   ```powershell
   git submodule update --init
   git -C mods/fpv-drone/vendor/libfpv submodule update --init
   ```
2. **Windows Toolchain:** MSYS2 MinGW-w64 (`C:\msys64\mingw64\bin` with `gcc`, `g++`, `cmake`, and `ninja`) is used because `libfpv` embeds Betaflight SITL (GNU linker script + GCC bitfield layout). The final executables link the C/C++ runtimes statically and copy `libfpv.dll` beside the `.exe`, so they launch directly from any terminal or Explorer.

---

## Build & Run (Windows PowerShell)

```powershell
$env:PATH = "C:\msys64\mingw64\bin;$env:PATH"
cmake -S sandbox -B sandbox/build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build sandbox/build -j
```

Launch the sandbox:

```powershell
.\sandbox\build\portable_mods_sandbox.exe
```

Run the automated headless verification suite (CTest):

```powershell
ctest --test-dir sandbox/build --output-on-failure
# or directly:
.\sandbox\build\sandbox_smoke_tests.exe
```

Capture headless/automated visual verification screenshots:

```powershell
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 10 --ui-open --ui-tab sandbox --debug-ellipse --teleport aim --screenshot sandbox/build/verify_fps_gym.png
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 10 --ui-open --ui-tab weighty --demo-stick 0.68,0.34 --teleport aim --screenshot sandbox/build/verify_weighty_aim.png
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 10 --ui-open --ui-tab weighty --ui-scroll-to gyro --teleport aim --screenshot sandbox/build/verify_gyro_section.png
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 10 --ui-open --ui-tab weighty --ui-scroll-to flick --flick-stick --teleport aim --screenshot sandbox/build/verify_flick_stick.png
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 15 --mode fpv --screenshot sandbox/build/verify_fpv_mode.png
```

---

## Controls

| Key / Input | FPS Mode | FPV Drone Mode |
| :--- | :--- | :--- |
| `W / S` | Move Forward / Back | Auto-Hover Throttle Up / Cut (`libfpv` keyboard flight) |
| `A / D` | Strafe Left / Right | Yaw Left / Right |
| `Arrow Keys` | — | Pitch Up/Down, Roll Left/Right |
| `Enter` / `Gamepad South` | — | Toggle Arm / Disarm (`libfpv` / Mode-2 gamepad) |
| `T` / `Gamepad North` | — | Toggle Turtle Mode (crash flip) |
| `B` / `Gamepad East` | — | Beeper (hold) |
| `Mouse` | Look (`free-aim` + camera) | Pointer (when overlay/UI unlocked) |
| `Space` / `Gamepad South` | Jump / Auto-Bhop / Wall-Bounce | — |
| `Ctrl` / `C` / `Gamepad East` | Crouch / Crouch-Slide | — |
| `Left Shift` / `LB` | Dash (Deadlock / Custom) | — |
| `LMB` / `R2` | Fire hitscan (per-weapon fire mode: Auto Rifle full-auto, Battle Rifle / Sniper semi) | — |
| `RMB` / `L2` | Aim Down Sights (ADS; works with free-aim forced off too) | — |
| `1` / `2` / `3`, `D-pad Right / Left` | Select Auto Rifle / Battle Rifle / Scoped Sniper (D-pad cycles) | — |
| `F` | Toggle FPS ↔ FPV Drone mode | Toggle FPS ↔ FPV Drone mode |
| `V` | — | Cycle FPV / Chase / LOS camera |
| `R` | Reset player to active teleport | Repair & reset drone upright to launch pad |
| `G` / `Gamepad Back` | Start / restart the selected Aim Drill (teleports to the Aiming Range) | — |
| `Tab` / `Esc` / `Gamepad Start` | Unlock mouse & toggle Tuning Panel (gamepad bypasses menu by default) | Unlock mouse & toggle Tuning Panel (gamepad bypasses menu by default) |
| `F11` / `Alt+Enter` | Toggle borderless desktop fullscreen (desktop launches fullscreen; choice is saved) | Toggle borderless desktop fullscreen |
| `F8` | Toggle `libfpv` native overlay (OSD, camera, rates) | Toggle `libfpv` native overlay (OSD, camera, rates) |
| `F1` | Toggle HUD visibility | Toggle HUD visibility |

---

## CLI Options

- `--width <px>` / `--height <px>` — Initial window size (default `1280x720`)
- `--fullscreen` — Force borderless desktop fullscreen for this run (interactive launches are fullscreen by default anyway)
- `--windowed` — Force a window for this run (not saved; `--smoke-frames` runs are always windowed)
- `--ui-gyro-advanced` — Expand the gyro Advanced + Diagnostics sections (for captures)
- `--player-set-gyro <off|always|aiming>` / `--player-set-flick <0|1>` — Act like a player changing Gyro Mode / Flick Stick at frame 30, so the change is remembered in the ini (relaunch persistence checks). The startup log prints the restored `Gyro Mode | Flick Stick`.
- `--teleport hub|movement|aim|fpv` — Initial player spawn wing
- `--mode fps|fpv` — Start in FPS or FPV Drone mode
- `--fpv-view fpv|chase|los` — Initial FPV camera view
- `--ui-open` — Start with the Dear ImGui Tuning Panel unlocked
- `--ui-tab sandbox|move|weighty|freeaim|fpv` — Select a specific Tuning Panel tab on startup
- `--debug-ellipse` — Enable the `free-aim` debug ellipse overlay at startup
- `--demo-stick <x,y>` — Inject a static right-stick test vector for visual curve/visualizer captures
- `--ui-scroll-to <gyro|flick|mouse|range|drills>` — Scroll the Tuning Panel so that section is on screen (for captures; `--ui-focus` is an alias)
- `--flick-stick` — Enable Flick Stick for this run (not saved unless you press Save)
- `--smoke-frames <N>` — Render `N` deterministic frames, check for OpenGL errors, and exit
- `--screenshot <path.png>` — Save the final frame as PNG when `--smoke-frames` completes
- `--fpv-data-dir <dir>` — Custom writable data directory for `libfpv`
- `--touch-ui` — Preview mobile touch controls overlay & touch-scaled ImGui layout on desktop
- `--dummy on|off` — Enable/disable the Aiming Range strafe dummies
- `--dummy-pattern static|strafe|walk` / `--dummy-seed <N>` — Dummy movement and RNG seed
- `--dummy-rows 10,25,50` / `--dummy-per-row 1..3` / `--dummy-dist 10|25|50` — Which rows have dummies, how many per row (`--dummy-dist` = that single row)
- `--weapon auto|battle|sniper` — Start with a weapon selected
- `--ads-hold` — Hold ADS for the whole run (scripted ADS / scope captures)
- `--force-original-aim` — Start with free-aim's Force Original Aim on (ADS still works: the sandbox owns ADS)
- `--drill grid|track|ladder` — Auto-start an Aim Drill (with `--drill-difficulty easy|standard|hard`, `--drill-duration <s>`, `--drill-seed <N>`)
- `--range-bot head|body|drill` — Scripted aim + fire at the dummy's head/chest or at drill targets (for repeatable smoke captures; CSV rows are tagged `input_device=bot`)

---

## Aiming Range: Strafe Dummies, Weapons & Aim Drills

The Aiming Range (`--teleport aim`) keeps its 8 static box targets and 3 sine-wave movers, and adds:

**Strafe dummies** — an original, box-built ~1.78 m mannequin (head, neck, chest, abdomen, pelvis, arms, legs) whose hitboxes match the visible body. The head is deliberately small, as in competitive FPS hitboxes.
- **Hit zones:** Head / Upper Body (neck, chest, abdomen) / Lower & Limbs (pelvis, arms, legs). Each zone's hits are tracked separately and shown in the HUD badge and the Sandbox tab. Headshots get a gold X marker, a `HEADSHOT` tag, a red head flash and a distinct two-note "ding". Body hits keep the classic red X and tick.
- **Damage (optional, on by default):** 100 HP; each round deals the **current weapon's damage** (Auto Rifle 18) × head 4.0 / upper 1.0 / limbs 0.75. A **Respawn Delay** slider (default 1.2 s) sets how long a killed dummy stays down. Time-to-kill (first damage → kill), best TTK, and hits/kills per weapon are tracked. A floating HP bar shows over each dummy. HP and multipliers are under **Damage Model**.
- **Movement:** `Static`, `Strafe (ADAD)` or `Random Walk`. The dummy accelerates and decelerates at a capped rate (32 m/s² by default, so counter-strafes take about 0.15 s), up to a configurable max speed (5 m/s by default). Strafe lengths, direction changes, brief counter-strafe stops and occasional fake-outs are drawn from a seeded RNG, and **Reaction Jitter** controls how much they vary. Optional crouch spam and jump strafes. The same seed always replays the same path.
- **Rows & lanes:** by default **one dummy stands in each of the 10, 25 and 50 m rows**. Toggle rows and set **Dummies per Row** (1–3, up to 9 dummies). Each dummy strafes inside its own lane slot. The slots sit between the classic box targets and outside the sight-line "shadow" the 10 m boxes cast onto farther rows, and dummies brake early so they never run into a box. **Clear Lane** is now **off** by default: it hides the classic targets in front of or level with the farthest dummy row and gives each row's first dummy the wide center lane.
- Hit testing uses the dummy's yaw-oriented per-part boxes. The dummy is stepped on a fixed 120 Hz range clock, not on render frames.

**Weapons** (Sandbox tab → *Weapon*; keys `1` / `2` / `3`; gamepad D-pad Right / Left cycles). Each weapon has its own editable damage, fire mode, RPM, ADS zoom / time / sensitivity, procedural viewmodel and gunshot pitch. Stats persist in the INI.
| Weapon | Fire | Damage (body) | ADS | Notes |
| :--- | :--- | :--- | :--- | :--- |
| **Auto Rifle** | Full-auto 600 RPM | 18 (6 body / 2 head to kill) | Zoom / time / sens follow the Free-Aim tab's ADS settings (unchanged feel) | The original sandbox rifle |
| **Battle Rifle (semi)** | Semi, 650 RPM cap | 36 (3 body / 1 head) | 1.4× iron sights, 0.22 s | Full-power semi-auto feel: camera kick (1.6° up, small random side) that recovers, 0.8° hip spread |
| **Scoped Sniper** | Bolt cadence (60 RPM) | 60 (2 body / 1 head) | 5× scope, 0.30 s, **scoped sensitivity** 0.22× | Black scope vignette + duplex crosshair at full ADS, viewmodel hidden in scope, 3° hip-fire spread (0 scoped) |

**ADS is owned by the sandbox, not free-aim.** Free-aim's Force Original Aim / Classic bypass reports `ads_amount = 0` by contract, so the host blends its own ADS amount from the aim input (RMB, L2, touch ADS, toggle-ADS mode) over the weapon's ADS time. That amount drives FOV zoom, viewmodel raise, the scope overlay and ADS look sensitivity. ADS therefore works with free-aim off. When free-aim is active its own ADS sensitivity is divided out, so the two never stack.

**Mouse** (Sandbox tab, second section, also linked from the Weapon and Range sections): sensitivity in degrees per count (the legacy `mouse_sens_deg_per_px` key, range widened), an editable **Mouse DPI** (default 800) with a **cm/360** readout, editable **CS2 / Source** (0.022°/count) and **Valorant** (0.07°/count) equivalents, an **ADS Multiplier** (default 1.0, mouse only, on top of the weapon's ADS / scoped sensitivity), and **Invert Y**. All persist in the INI.

**Aim Drills** (Sandbox tab → *Aim Drills*, or press `G` / gamepad `Back`): timed scenarios. Starting a drill teleports you to the firing line, hides the classic targets and the dummy, and runs a 2 s countdown.
| Drill | What it trains | Scoring |
| :--- | :--- | :--- |
| **Static Grid** | 1–5 targets alive (3 by default) on a 5×3 grid; each kill respawns one in a random free cell | kills × accuracy % |
| **Smooth Track** | One target on a predictable sine/Lissajous path at a set peak angular speed | on-target % × 10 |
| **Vertical Ladder** | One target at a time, alternating high/low around the layout center (tests vertical / gyro vertical scale) | kills × accuracy % |

- Target size and spacing are set in **angular degrees from the eye** (Easy / Standard / Hard presets), so they don't depend on FOV or render distance. Low targets move closer so they stay above the floor without changing their angular size.
- Runs are repeatable: spawns come from a fixed seed (`Drill Seed`, default 1337).
- **Metrics:** hits, shots, accuracy, kills, time-to-target (spawn → crosshair first on target), time-to-kill, on-target %, and overshoot / undershoot split into horizontal and vertical. An overshoot is a flick that passes beyond the target's far edge. An undershoot is a flick that stops (< 15°/s) short of the target.
- When a run ends, a **summary panel** shows these metrics and the **personal best** for that drill and difficulty. Each run is appended to `aim_drills.csv`, which is gitignored and lives in the same writable data dir as `sandbox_settings.ini`. Each row includes the **weapon** used (plus its damage / ADS zoom / ADS sens) and a snapshot of the active input settings: mouse DPI / cm/360 / ADS mult / invert, dominant input device (kbm / gamepad / touch, `+gyro`), movement and aim presets, FOV, mouse sensitivity, `weighty-aim` curve, sensitivity, vertical scale, deadzones and full-stick rate, gyro mode, space and sensitivity, and touch preset and look sensitivity, so you can A/B compare settings in a spreadsheet. Personal bests are re-read from the CSV at launch. When the snapshot columns change, a new header line is written above the new rows, so old rows keep their own columns.

```powershell
# Dummy capture: headshot kill on the strafing dummy, then a finished drill summary
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 8 --teleport aim --dummy-pattern strafe --range-bot head --screenshot sandbox/build/verify_dummy_headshot.png
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 520 --drill grid --drill-duration 6 --range-bot drill --screenshot sandbox/build/verify_drill_summary.png
# Weapons / ADS: sniper scope, battle-rifle iron sights, ADS with free-aim forced off, Mouse section
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 60 --teleport aim --weapon sniper --ads-hold --screenshot sandbox/build/verify_sniper_scope.png
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 60 --teleport aim --weapon battle --ads-hold --screenshot sandbox/build/verify_battle_rifle_ads.png
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 60 --teleport aim --ads-hold --force-original-aim --screenshot sandbox/build/verify_ads_fa_off.png
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 40 --teleport aim --ui-open --ui-tab sandbox --ui-scroll-to mouse --screenshot sandbox/build/verify_mouse_section.png
```

---

## Android Port

See [android/README.md](android/README.md) for the Android Gradle + CMake + NDK (`arm64-v8a`, OpenGL ES 3.0) build & `adb` sideload guide.

---

## Local Settings Persistence

Click **Save Settings** in the `Sandbox` tab to write your local preferences (fullscreen, RPM, fire mode, gun audio volume/mute, hit-confirm sound, FOV, controller menu bypass, `weighty-aim` deadzones/curve, and active presets, and Aiming Range dummy/drill/weapon options) to `sandbox_settings.ini` beside the executable. The file is listed in `.gitignore` and auto-loads on interactive launch. The desktop sandbox launches in borderless desktop fullscreen by default (fresh install or no `fullscreen` key); toggling with `F11` / `Alt+Enter` / the checkbox immediately writes just `fullscreen=0|1` to the ini (other saved values untouched), so a player who switches to windowed stays windowed. **Gyro Mode** (`wa_gyro_mode`: Off / Always On / While Aiming) and **Flick Stick** on/off (`wa_flick_enabled`) are remembered the same way: the moment the player changes them, just those keys (plus the last fullscreen choice) are rewritten. One-run CLI overrides such as `--windowed` or `--flick-stick` are never saved. Reset Gyro Tuning keeps the mode.

---

## Credits

- **Author & Maintainer:** KaboWabo/Kabosune (me :3)
- **AI Assistance:** Gemini 4 Neon
- **Libraries:** SDL3, Dear ImGui, Jolt Physics, and `libfpv` (Betaflight SimITL)
