# Portable Mods Testing Sandbox

Standalone C/C++20 + CMake testing gym for all `portable-mods` modules (`quake-movement`, `weighty-aim`, `free-aim`, `touch-controls`, `zoom-sens`, `aim-analytics`, `pogo-action`, `rope-swing`, `wall-ride`, and `fpv-drone` / `libfpv`), built with **SDL3**, **OpenGL 3.3 Core / OpenGL ES 3.0**, **Dear ImGui**, and **Jolt Physics**.

See [ARCHITECTURE.md](ARCHITECTURE.md) for the full design, coordinate-space contracts, and dependency graph.

---

## Highlights

- **Dedicated `Sandbox` Options Tab:** 4 weapons (**Auto Rifle**, **Battle Rifle 2× optical zoom**, **Scoped Sniper 5×**, **Pump Shotgun 8-pellet**) with natural focal-length zoom sensitivity (`mods/zoom-sens`), settable **Fire Rate (60–1500 RPM)**, procedural SDL3 gunshot, pump-shotgun blast+rack, hit-confirm, headshot ding & player-damaged audio, **Reticle Settings**, **Fullscreen** toggle (`F11` / `Alt+Enter`), World & Viewmodel FOV, **Controller Bypasses Menu** (default ON) + **Select/View** controller-to-UI focus toggle, Quick Teleports (including Advanced Trainer & 1v1 Duel Arena), Reset Player/Drone, Aiming Range stats, and local INI settings persistence (`sandbox_settings.ini`, gitignored).
- **Advanced Aim Trainer Wing (`Trainer` Tab, South Studio Wing):** 8 core aim scenarios (Static/Dynamic Clicking, Precise/Reactive Tracking, Speed/Evasive Switching, Vertical Flicks, Movement Aiming) powered by `mods/aim-analytics`, featuring angular sizing, fixed seeds, Adaptive Difficulty (~75% target), weakest-skill Auto-Routine queue, live crosshair trail & metric strip, Post-Run Report (6-axis radar, 8-direction octant flick heatmap, tracking error timeline, worst-engagement path replay, plain-language coaching), and Trends & Settings A/B Compare persisted to `aim_trainer_history.json` / `aim_trainer_runs.csv`.
- **1v1 Duel Arena vs Humanlike Bot (`Trainer` Tab, South Arena):** Symmetric cover/elevation 1v1 arena against a Quake-movement bot using human-proportioned hitboxes, selectable weapon, strict Jolt LOS (no wallhacks), humanlike aim (reaction delay, ballistic flick + micro-correction, tracking lag, noise, recoil/spread), 4 presets (`Easy`/`Medium`/`Hard`/`Pro`) + 5 advanced sliders, configurable HP & First-to-N rounds, arena-only player damage with screen flash & directional damage indicator, and full `mods/aim-analytics` duel summary & history logging.
- **Live Stick & Deadzone Visualizer:** Real-time 2D circular stick plot alongside the `weighty-aim` Bezier response curve showing unit circle (`1.0`), `0.98` outer saturation ring, `0.03` inner deadzone circle, raw right-stick vector, and post-`weighty-aim` scaled output — stays live while the Tuning Panel is open via controller bypass!
- **Apex Legends Movement (`Quake Move` Tab > `Apex Legends`):** Slides, tap strafes, wall bounces, climbs, mantles with the game's own values and rules, and the Pathfinder grapple (estimate) (`--teleport apex_playground --preset apex`). In the `Apex & Grapple` tab, `Movement Values` under *Advanced* can switch to our original port attempt, a first try with estimated numbers, made before we studied how the game works (`--preset apex_classic`), and `Wall Bounce` set to *Easy* bounces off any wall without a climb first. Values and sources: `mods/quake-movement/APEX_INTEGRATION.md`.
- **`Titanfall 2` Tab:** Everything from Titanfall 2 in one place. The top has the gun, the skill (Grapple, or Stim: faster for a few seconds, and it heals you in the 1v1 Duel), Unlimited Ammo, damage, recoil and spread for all guns, aim assist and Look Around While Wall Running (with it on, also Speed While Looking Back: 10 to 100%, our own addition). Below are the pages Guns (one gun at a time), Smart Pistol, Aim Assist (with Titanfall 2's own stick speeds, off by default), Movement (with Movement Feedback, mantle, Stim, grapple, camera and Pilot HUD, and Movement Values under Advanced) and Courses. Movement Feedback names your last wall kick, boost or slide hop above the speedometer and what it did to your speed; it is on by default, and an "off" saved before that is switched on once. A changed value turns amber and gets a round arrow that sets it back; groups, guns and the whole tab have a reset too, and *Show Only Changed* lists just those. All of it is saved, as `tune_...` lines for the changed numbers only.
- **Gym layout:** Face the dummies from the firing line. The Apex Playground (`--teleport apex`) and its seven-stage course (`--teleport apex_course`) are on the right. Walk east from the hub through the cyan arch. The green plaza 10 m inside is the playground spawn, facing east. The FPV Yard (`--teleport fpv`) is beyond the range, through the north opening at X = -48. The Movement Wing (`--teleport movement`) stays on the left.
- **Movement Lessons (`Lessons` Tab):** Short lessons for moves that are hard to guess, by game, with a mark on the ones you finished. Each also has a button next to its settings (`Titanfall 2` > Movement; `Apex & Grapple`, and for Tap Strafe `Quake Move`, with the Apex preset on). `--lesson` opens the list and `--lesson <name>` one of them (`crouch-kick`, `wall-chain`, `slide-hop`, `edge-boost`, `slingshot`, `superglide`, `tap-strafe`, `wall-bounce`). A see-through pilot shows the move, then you see it from your own view done right and in each wrong way, then right and wrong side by side, then you try it at 25, 50 or 100% speed. After each try it says what you did, how long after the moment that counts, and what it did to your speed. The demos are not films: each lesson plays its scripted buttons on the real movement when you open it, so the speeds are measured. The menu key leaves (or pauses while you try), and your place, movement and settings come back.
- **Titanfall 2 Pilot Movement (default; `Quake Move` Tab > `Titanfall 2`):** The sandbox starts with this movement until you save another preset; saves from before this became the default are switched to it once. Wall running and wall jumps, double jump, sprint slide and crouch slide, slide hops, mantling and the pilot grapple, with a Pilot Course and practice Yard east of the FPV Yard (`--teleport pilot` / `--teleport pilot_yard`). The **Grapple** switch (`Titanfall 2` tab, Movement) turns the grapple off here and in Apex, and **Grapple Aim Visuals** hides the ring, range and look-angle arc around the reticle. **Grapple Ring Thickness** and **Grapple Ring Size** next to it change the ring's line and width (thickness 1 is the thin default, 2 is the old look); they never change what the hook catches. The faint green ring means something is in range, and looks the same on enemies and scenery. The grapple has no cooldown by default in both; *Recharge Time* (Titanfall 2) or *Cooldown Scale* (Apex) at 1 is the real game's. Going over the edge of the map puts you back at a start nearby. **Movement Values** in the `Titanfall 2` tab, under Movement > Advanced, can switch to our original port attempt, made before we studied how the game works (`--preset titanfall2_classic`), and **Look Around While Wall Running** (off by default, saved) lets you look anywhere, even straight back, without stopping a wall run. Values and sources: `mods/quake-movement/TITANFALL_INTEGRATION.md`.
- **Pogo Action Mode (`P`, `Pogo Action` Tab; not on the main site, see below):** Third-person pogo-bounce action platformer feel from `mods/pogo-action` on a 60 Hz tick: variable jump with jump-cut, coyote time, sprint burst and air-stall, dash, dive, pogo bounce off red ground posts (3 hits, respawn) and amber floating lanterns, hit-stop, 3-hit lunge combo, auto-turn / auto-pitch orbit camera with spring-arm collision, and lock-on. Switch the `Prototype` / `Fixed` presets or toggle each prototype quirk live; the preset and quirk toggles persist.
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

### Testing without taking the mouse

Normal play captures the mouse, which confines the Windows cursor to the game even when a script started it. Test runs use the free-mouse switch instead: the game acts as if the mouse were captured, but the real cursor stays free.

| Build | Switch | On by itself |
| :--- | :--- | :--- |
| Web | `?free-mouse` in the address (`?free-mouse=0` forces the real capture) | Headless browsers and browsers driven by automation (`navigator.webdriver`) |
| Desktop | `--free-mouse`, or the environment variable `SANDBOX_FREE_MOUSE=1` | Every `--smoke-frames` run |

- **Web:** send mouse and key events to the page (DevTools `Input.dispatchMouseEvent`, Playwright, Puppeteer). Look follows the movement between events. Read the result with `Module._sb_web_debug_state(n)`.
- **Desktop:** the window is hidden, never takes focus and never goes fullscreen. On Windows, post `WM_MOUSEMOVE`, `WM_LBUTTONDOWN` and `WM_KEYDOWN` to it. Find it by its title, `portable-mods Testing Sandbox`, because the game has other hidden windows. Positions must stay inside the window. Without `--smoke-frames` it runs until you stop it.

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
| `Ctrl` / `C` / `Gamepad East` / `R3` | Crouch / Crouch-Slide. Each button can be `Toggle` (press to crouch or slide, press again or jump to stand up) or `Hold`, next to its binding in `Tab` > `Sandbox`. By default `R3` toggles and the others are held (touch: tap on, tap off; `Crouch: Hold` in the touch settings) | — |
| `Left Shift` / `L3` | Dash (Deadlock / Custom) | — |
| `LB` / `L1` | Toggle free-aim **Force Original Aim** (default ON; HUD toast shows the new state; skipped if L1 is the Gyro Button) | — |
| Controller touchpad | Trackpad aim (`mods/trackpad-aim`): DualSense / DS4 touchpad, Steam Deck right pad, relative like a mouse | — |
| `LMB` / `R2` | Fire hitscan (Auto Rifle full-auto, Battle Rifle / Sniper / Pump Shotgun semi) | — |
| `RMB` / `L2` | Aim Down Sights (ADS; true optical zoom + automatic focal-length zoom sens) | — |
| `1`–`4` | Select Auto Rifle / Battle Rifle / Scoped Sniper / Pump Shotgun | — |
| `D-pad Right / Left` | Next / previous weapon, sorted by class. Hold it to jump from class to class | — |
| **Weapon** button on touch | Opens a list of all 35 weapons by class; one tap picks and closes it, and the grenades are in the last row. A **Reload** button shows up while a gun that can reload is out | — |
| `5` `6` `7` `8` `9` `0` `-` | Pilot guns (`mods/pilot-guns`): SMGs / pistols / rifles / machine guns / shotguns / snipers / launchers. Press again for the next one of that class; a strip at the top shows them. `Screen Tilt` in the `Titanfall 2` tab (Guns, Recoil) sets how far their recoil tilts the view: 1 = as in the game, 0.5 = half (default), 0 = level | — |
| Look stick, touch, mouse | **Aim assist** (`mods/aim-assist`) on the dummies, the armoured targets and the duel bot, with every gun. On by default for a controller's stick, as in Titanfall 2, and for touch, which is our own design. Gyro, also our own design, is on by default too. Mouse and trackpad can be switched on; Flick Stick never gets it. `Titanfall 2` tab: Aim Assist and Aim Assist Strength for all (0 to 10x, 1x by default, Ctrl-click for precise values), a switch and strength per device and each part on the Aim Assist page, **Override Strength** there (off by default) for one strength from 0 to 10x instead of the separate ones of every device that is on (`&tab=titanfall-assist` in a link), and an overlay of the areas (off by default) | — |
| `R` or `X` / `Gamepad West` | Reload, with a pilot gun out (in Apex and practice places `R` keeps its reset; use `X`) | — |
| Charge Rifle | Hold fire until the arc turns green, then let go. Letting go earlier does not fire | — |
| L-STAR | Stop firing before the arc fills up: it cools down by itself. Run dry, it overheats for 6 s | — |
| `G` / `Y` / **grenade button** on touch | Throw a grenade (`mods/grenades`), in the Aiming Range and the duel. Hold to cook a frag. With satchels out: tap for one more, hold to set them off; touch has a **Set off** button. If you put another action on `G`, `G` still throws wherever grenades work, and that action works everywhere else; Bindings shows the clash | — |
| `Z` (ESDF: `A`) / `Y` + `D-pad Left / Right` | Next grenade: Frag, Arc, Firestar, Gravity Star, Electric Smoke, Satchel. `Shift` goes back | — |
| Launchers | Your own blast pushes you, so rocket jumps work. The Archer fires only when aimed and locked on to one of the two armoured targets. They walk between the range and the parkour area, 28 to 32 m away: turn right at the firing line and look through the gap in the wall. **Armoured Targets** (`Titanfall 2` tab, Explosions) switches both; on by default | — |
| **Unlimited Ammo** | One switch below the gun picker in the `Titanfall 2` tab, also in the weapon list and the `Sandbox` tab. Off by default. No reload, no overheating, no grenade recharge. Drills, trainer and duel keep their limits | — |
| Smart Pistol | Keep targets inside the orange arcs until their boxes turn red, then fire once: every lock is a shot | — |
| `Backspace` | Reset player, with a pilot gun out | — |
| `F` | Toggle FPS ↔ FPV Drone mode | Toggle FPS ↔ FPV Drone mode |
| `P` | Toggle FPS ↔ Pogo Action (third-person) mode, in builds that have it | — |
| `I` / `LB` + `D-pad Right` | [Web Swing](../mods/web-swing-inbox/README.md) from FPS. Hold Fire to swing, tap for lift. | - |
| `O` / `L3` + `D-pad Up` | Toggle Rope Swing mode | — |
| `L` / `L3` + `D-pad Right` | Toggle Wall Ride mode | — |
| `V` | — | Cycle FPV / Chase / LOS camera |
| `R` | Reset player to active teleport (with a pilot gun out: reload) | Repair & reset drone upright to launch pad |
| `J` | Start / restart the selected Aim Drill (teleports to the Aiming Range), or save a bookmark in the Apex practice courses. Rebind it in `Tab` > `Sandbox` > Bindings; a saved old default (`G`, ESDF `B`) moves to `J` once | — |
| `Gamepad Select / View (Back)` | Open Tuning Panel with controller UI focus; when UI is open, toggle controller between `Controller -> UI` (ImGui navigation) and `Controller -> Game` | Open Tuning Panel / toggle controller UI vs flight focus |
| `Tab` / `Esc` / `Gamepad Start` | Unlock mouse & toggle Tuning Panel (closing UI restores gameplay focus automatically) | Unlock mouse & toggle Tuning Panel |
| `F11` / `Alt+Enter` | Toggle borderless desktop fullscreen (desktop launches fullscreen; choice is saved) | Toggle borderless desktop fullscreen |
| `F8` | Toggle `libfpv` native overlay (OSD, camera, rates) | Toggle `libfpv` native overlay (OSD, camera, rates) |
| `F1` | Toggle HUD visibility | Toggle HUD visibility |

---

## CLI Options

- `--width <px>` / `--height <px>` — Initial window size (default `1280x720`)
- `--fullscreen` — Force borderless desktop fullscreen for this run (interactive launches are fullscreen by default anyway)
- `--windowed` — Force a window for this run (not saved; `--smoke-frames` runs are always windowed and hidden)
- `--ui-gyro-advanced` — Expand the gyro Advanced + Diagnostics sections (for captures)
- `--player-set-gyro <off|always|aiming>` / `--player-set-flick <0|1>` — Act like a player changing Gyro Mode / Flick Stick at frame 30, so the change is remembered in the ini (relaunch persistence checks). The startup log prints the restored `Gyro Mode | Flick Stick`.
- `--teleport hub|movement|aim|fpv|trainer|duel` — Initial player spawn wing
- `--parkour-seed <text>` / `--parkour-at <m>` — With `--mode parkour`: start a run on this seed at once / stand this far along it (captures)
- `--parkour-style mixed|walls|climb` — With `--mode parkour`: choose this course style
- `--mode fps|fpv|parkour|rope|wallride|gear|gear-course|gear-dummies|gear-carts|gear-chase|gear-walkers|gear-classic|pogo|tower|crown|prism` — Start in FPS, FPV Drone, Parkour, Rope Swing, Maneuver Gear (or its course, dummies, moving carts, chase by car or tall walkers), Maneuver Gear Classic, Pogo Action, Pogo Tower, Crown or Prism mode. The browser build takes `?mode=` with `parkour`, `rope`, the `gear` ones, `pogo`, `tower`, `crown` or `prism`. Parkour also takes `&style=walls` or `&style=climb`
- `--lesson [name]` — Open that movement lesson, or the list of them (`?lesson=crouch-kick` or `?lesson` in a browser). `--lesson-page <N>` starts at its Nth page
- `--rope-bot relaxed|lively|heavy|swift|rocket` — Start in Rope Swing with a scripted player using that preset
- `--fpv-view fpv|chase|los` — Initial FPV camera view
- `--ui-open` — Start with the Dear ImGui Tuning Panel unlocked
- `--ui-tab sandbox|titanfall|lessons|move|weighty|freeaim|fpv|trainer|pogo|rope|parkour|wallride` — Select a specific Tuning Panel tab on startup
- `--debug-ellipse` — Enable the `free-aim` debug ellipse overlay at startup
- `--ascii-mode [edges]` — Start in ASCII mode :3 (optionally with edge strokes) for this run
- `--demo-stick <x,y>` — Inject a static right-stick test vector for visual curve/visualizer captures
- `--ui-scroll-to <gyro|flick|mouse|range|drills|touch>` — Scroll the Tuning Panel so that section is on screen (`touch` = Touch Look Acceleration / Edge Turn, with `--touch-ui`) (for captures; `--ui-focus` is an alias)
- `--flick-stick` — Enable Flick Stick for this run (not saved unless you press Save)
- `--free-mouse` — Test runs: hidden window, real mouse never captured (see [Testing without taking the mouse](#testing-without-taking-the-mouse))
- `--smoke-frames <N>` — Render `N` deterministic frames, check for OpenGL errors, and exit
- `--screenshot <path.png>` — Save the final frame as PNG when `--smoke-frames` completes
- `--fpv-data-dir <dir>` — Custom writable data directory for `libfpv`
- `--touch-ui` — Preview mobile touch controls overlay & touch-scaled ImGui layout on desktop
- `--dummy on|off` — Enable/disable the Aiming Range strafe dummies
- `--dummy-pattern static|strafe|walk` / `--dummy-seed <N>` — Dummy movement and RNG seed
- `--dummy-rows 10,25,50` / `--dummy-per-row 1..3` / `--dummy-dist 10|25|50` — Which rows have dummies, how many per row (`--dummy-dist` = that single row)
- `--weapon auto|battle|sniper|shotgun` — Start with a weapon selected (default without a saved choice: the CAR), or with a pilot gun: `car|alternator|r97|volt|re45|p2016|wingman|smartpistol|r201|flatline|hemlok|g2a5|r101|spitfire|longbow|devotion|chargerifle|eva8|wingmanelite|kraber|mozambique|mastiff|doubletake|lstar`. In a browser, `?weapon=r201` in the address also starts at the Aiming Range
- `--tune <key>=<value>` — Set one saved number for this run, for example `--tune tune_gun_r201_clip=40`. Repeat it for more
- `--grenade frag|arc|firestar|gravity|smoke|satchel`: start with that grenade; in a browser `?grenade=frag`. `--armour-target` switches the armoured targets on if you had them off; links to the Charge Rifle, MGL, Thunderbolt and Archer do it by themselves
- Links to places, in a browser: `?place=pilot` (Pilot Course), `pilot_yard`, `apex` (Apex Playground), `apex_course`, `aim` (Aiming Range). `&tab=titanfall` opens the menu at that tab, also with `?weapon=`
- `--skill grapple|stim` — Titanfall 2 skill on the grapple button. In a browser, `&skill=stim`, for example `?place=pilot_yard&skill=stim`
- `--assist-overlay` — Draw the aim assist areas for this run
- `--ads-hold` — Hold ADS for the whole run (scripted ADS / scope captures)
- `--force-original-aim` / `--no-force-original-aim` — Force free-aim's Force Original Aim on / off for this run (default ON; use `--no-force-original-aim` for free-aim captures; ADS still works: the sandbox owns ADS)
- `--drill grid|track|ladder` — Auto-start an Aim Drill (with `--drill-difficulty easy|standard|hard`, `--drill-duration <s>`, `--drill-seed <N>`)
- `--range-bot head|body|drill|discs` — Scripted aim + fire at the dummy's head/chest, at drill targets, or at airborne clay discs (for repeatable smoke captures; CSV rows are tagged `input_device=bot`)
- `--range-bot-shots <N>` — Stop the scripted range bot after N shots (e.g. `1` to watch a full sniper bolt cycle and its ready cue; `0` = track without firing)
- `--disc-launchers near|far|both` / `--disc-size <radius m>` — Clay disc launcher set and size for this run
- `--no-gamepad` — Ignore connected controllers for this run (clean captures while a controller is in use elsewhere)
- `--adv-scenario static|dynamic|precise|reactive|speed|evasive|vertical|movement|brush` — Auto-start an Advanced Aim Trainer scenario (with `--adv-difficulty easy|standard|hard`, `--adv-duration <s>`, `--adv-countdown <s>`, `--adv-seed <N>`, `--adv-adaptive`, `--adv-bot`)
- `--show-report` / `--show-trends` / `--seed-demo-history` — Open the Post-Run Report or Trends & Settings A/B Compare windows (optionally seeded with synthetic multi-session history)
- `--duel-start` — Auto-start a 1v1 Duel Arena match (with `--duel-difficulty easy|medium|hard|pro`, `--duel-rounds <N>`, `--duel-bot-weapon auto|battle|sniper|shotgun`, `--duel-countdown <s>`, `--duel-seed <N>`, `--duel-player-bot`, `--duel-show-summary`)

---

## Parkour

Titanfall 2 movement on generated courses over a void (`mods/parkour-gen`). Enter and leave with **K**, from the Parkour tab, or with **Play Parkour** at the top of the touch menu. Falling into the void is the only way to lose.

| In Parkour | Keyboard | Controller | Touch |
|---|---|---|---|
| Same course again | R; Jump on the result | D-pad Down; Jump on the result | Restart pill; Again |
| New course | N | Y on the result | New course |
| Pause and menu | Esc / Tab | Start | Menu pill |
| Grapple | Grapple key or LMB | Grapple button or RT | Grapple |

The menu sets the style (Mixed: a bit of everything; Walls: wall to wall, floors are the exception; Climb: up around a tower, counted in metres up), the course type (with grapple or grapple-free), difficulty, Endless or a 600 m course with a finish (100 m up on a Climb), and a random or fixed seed (a number or a word). Grapple cooldown is half the original by default; original, unlimited and custom are there too, and a change counts from the next run. Bests are kept per style, course type, difficulty and Endless or Course. A cooldown faster than half has its own "custom grapple" bests.

White floors, orange walls to run on, teal slides, yellow ledges to climb, pink grapple targets, green finish. The arcs around the aim dot are the grapple uses. The clock starts on your first move and stops in the menu. On a Climb the edge you must not fall past comes up with you: a small slip can be saved, a fall to an older part of the tower is the end.

The mode always plays the Titanfall 2 preset and its own grapple setting. Your movement settings are put aside, never overwritten, and come back when you leave. Choices and bests are saved in `parkour.txt` next to the settings: Endless keeps the best distance per style, course type and difficulty, Course also the best time on each exact course (the last 100).

Code: `src/parkour_mode` (run, bests), `parkour_app.cpp` (input, stepping, settings), `parkour_view` (drawing), `parkour_ui` (menu, HUD). Tests: build `parkour_mode_test` and `parkour_play_test` (the generator's bot in the real sandbox: every run without mistakes must clear, and with mistakes each tier must cost it more; one to two minutes) and run `ctest -R parkour`.

## Pogo Action is left out of the main site

The CMake option `SANDBOX_WITH_POGO` (on by default) includes the Pogo Action mode with its menus, keys, links, model and sounds. Only the main site is built with `-DSANDBOX_WITH_POGO=OFF`; there a link such as `?mode=pogo` starts the sandbox normally. Local builds and the [test site](https://kabosune.github.io/portable-mods/test/) have the mode. A build without it keeps your saved Pogo values and best time for a build that has it.

## Pogo Tower

Enter Pogo with **P**, D-pad Up or the **Pogo** pill. The original practice range is still the default.

| In Pogo | Keyboard | D-pad | Touch |
|---|---|---|---|
| Free climb | V | Left | Tower |
| Start fresh time trial | B | Right | Menu ? Pogo Action ? Time trial |
| Retry from beacon | R | Down | Retry |
| Back to range | V | Left | Menu ? Pogo Action ? Range |

Steer forward into the gold lane on the right. Hold Jump and Attack (Space and right mouse, A and Y, or the two touch buttons). Attack renews on descent. Mint rings mean the lantern is inside strike range. Aim back toward the arch after four gold bounces. The pink shortcut takes three bounces and a dash (E, RB or Dash) toward the arch. Lanes swap at each beacon. Stop on the island, release Jump and jump again. Moving shelves offer a rest and break the chain.

Time starts on movement or action input. Falls and retries keep the clock running. Land at 48 m to finish and retry for a fresh run. The local best includes both presets and custom tuning. Pogo Action ? Tower tuning & sharing exports a PT1 text code for the base preset, gravity, bounce velocity, dash speed and air control. Copy the text, paste it on another build and choose Apply. Other tweaks reset to preset defaults. Bounce height assumes held Attack and dash distance is approximate. Extreme tuning can make a route unreachable.

### Motion Bot integration

CMake embeds the supplied Hornet V4 GLB. The 14-joint skin includes the Obsidian eyes. The controller owns translation, facing, collision and velocity. The renderer samples local translation, scale and shortest-arc quaternion rotations from the seven authored clips. The bind pose is 1.8 m tall, Z up and facing local +Y. A box actor remains available if loading fails.

Idle loops every 72 frames at 60 fps. Hold Attack near the apex or use Dive to enter PogoDive with a short blend. Dive holds frame 14 until resolved. Release without a hit for PogoMiss. Confirmed airborne hits cycle Tuck, Layout and Wheel once per contact, including on Prototype. Dash from the common air pose to play Backflip. The focused pogo_tower test checks the rig, eye vertices, clip movement and real rebound order. The original static loader test still exercises V3.


Build the desktop target `pogo_tower_test` and run `ctest -R ^pogo_tower$` in the build directory for fixed-step route and recovery checks.

## Rope Swing Mode (`O`)

Swing between buildings with [`mods/rope-swing`](../mods/rope-swing/README.md). Press `O`, or hold `L3` and press D-pad Up. You start on a terrace above a district of its own, far from the gym; leaving puts you back where you were.

Hold `LMB`, `RMB` or `Q` (`RT`, `LT` or `LB`) to swing and let go on the way up. The orange marker shows where the line will catch. `WASD` steers, `Space` (`A`) jumps, also off the line and off walls, `V` switches first person, `R` restarts. Presets and every setting are in the **Rope Swing** tab and are saved. **Character and effects** there holds the animation style (Full, Calm, Off), switches for the line, dust and aim marker, camera reactions, wind lines and sound volume. The character comes from [`mods/swing-poses`](../mods/swing-poses/README.md); Off shows a plain figure instead. Other movement modes are paused while it is active. 

On a phone, open the page with `?mode=rope` or tap Menu, then **Play Rope Swing**. Hold **Swing** with the right thumb and drag from it, or anywhere else, to look. The left stick steers. There is a **Jump** beside each thumb, so you can jump off the line while still holding Swing. **Restart**, **Exit**, **View** and **Menu** are at the top. The buttons have their own places in **Customize Touch Layout** and follow the size, opacity, left-handed and look settings.

Check it with `ctest -R rope_mode_test` in the build directory.

## Wall Ride Mode (`L`)

Ride along walls with [`mods/wall-ride`](../mods/wall-ride/PORTING.md), in first person on practice walls of their own. Press `L`, hold `L3` and press D-pad Right, use `--mode wallride`, or open the page with `?mode=wallride`. Leaving puts you back where you were, and the other modes are not affected.

| | Keyboard and mouse | Controller | Touch |
| :--- | :--- | :--- | :--- |
| Move, look | `WASD` (`ESDF`), mouse | Left stick, right stick | Left stick, drag anywhere |
| Jump, then ride | Hold `Space` beside a wall | Hold `A` | Hold **Jump** |
| Wall jump | Let go of `Space`, or `LMB` | Let go of `A`, or `RT` | Lift **Jump**, or **Hop** |
| Drop without a jump | `Ctrl` / `C` | `B` | **Drop** |
| Restart the section | `R` | | **Restart** |
| Choose a section | `1`-`7` | D-pad Left / Right | **Next** |
| Leave | `L` | D-pad Up | **Exit** |

Sections: a long wall, a block with four outside corners, a court with two inside corners, a 24-sided and an 8-sided tower, facing walls to chain, a wall to jump off to a ledge, and a narrow gap to climb. The line at the bottom shows speed, state and chain length, and in the air how long until a wall can be used again.

Every setting is live in the **Wall Ride** tab and is saved. **Reset to defaults** goes back to the Lucio-like values; PORTING.md lists which are published and which are estimates. Check the mode with `ctest -R wall_ride_mode_test`.

## Maneuver Gear Mode (`M`)

Fly on two hooks with [`mods/maneuver-gear`](../mods/maneuver-gear/README.md). Press `M`, or hold `L3` and press D-pad Down. You start on a roof above a practice town of its own; leaving puts you back where you were.

`LMB` or `Q` is the left hook, `RMB` or `E` the right one (`LT`, `RT`), and `F` or the middle mouse button (`Y`) fires both. `Space` (`RB`) reels in, and jumps when no hook is out. `Shift` (`B` or `LB`) is gas, `Ctrl` or `C` (`R3`) lets cable out, dives and slides, `V` switches first person, `R` restarts.

**Tap** a hook button instead of holding it and the hook throws you up; on touch, double tap. **Jump at each landing**, or hold jump, to keep your speed along the floor; without jumps you skid down to a run. **Let go in front of a wall** to fly over its top. **Jump close to a wall** to kick off it, when two yellow arrows show or Jump says Kick; with a hook out, tap it. **Hook a car or van** in the town to be towed behind it, and jump to leave with the speed. The camera falls back, leans and widens with speed; **Cinematic camera** in the tab turns that off.

The blue and orange marks show where each hook would land, always two different places; a white mark means there is only one, or with Nimble where a single hook goes. **Hook spread** sets how far apart they look. A cable holds until you let go; **Hooks let go by themselves** changes that. With the **Pulse** preset gas is one strong burst every three seconds: the strip under the gas bar fills up and lights when the next one is ready. With **Pendulum** only gas, reel and jumps make you faster: without them each swing gets a little lower. Presets, every setting, the animation style and the effects are in the **Maneuver Gear** tab and are saved.

With the **ESDF** layout the hooks are `W` and `R`, `G` fires both, `B` switches automatic hooks, `T` restarts and `Z` is `Ctrl`; the other keys stay. The help line at the top always shows the keys of the active layout.

On a phone, open the page with `?mode=gear` or tap Menu, then **Play Maneuver Gear**. Tap **Hook L**, **Hook R** or **Both** to hook, tap again to let go; cables reel in by themselves and hold until that tap. Hold **Gas** to boost, and drag anywhere to look.

`G`, D-pad Right or **Auto** on a phone switches **automatic hooks**: you only steer, jump and use gas. Jump while moving to start, let go of the stick to stop, and look up or down to fly higher or lower. In this mode `F` does not open FPV; with ESDF, `U` does.

The bands and coloured rings on a cable are fixed to it. They run into the gear at your hip while it reels in, come out while it lets cable out, and rest otherwise. Turn them off with **Marks on the cables** in the **Maneuver Gear** tab.

**Obstacle course:** press **Go to the obstacle course** in the **Maneuver Gear** tab, start with `--mode gear-course`, or open the page with `?mode=gear-course`. It is made for the **Nimble** preset, which you choose in the same tab. Falling into the lava puts you back on the last platform, `R` restarts, and your best times are saved.

**Training dummies:** press **Start the training dummies** in the **Maneuver Gear** tab, start with `--mode gear-dummies`, or open the page with `?mode=gear-dummies`. Fly past the glowing plate on the back of each of the seven machines and slash with `X`, a mouse side button (not in the browser), `X` / Square on a controller or the **Slash** button on a touch screen. Classic uses D-pad Left or `L3` instead. The faster you are, the harder you hit. The clock stops when all are down, and the best time is kept for each preset.

**Moving carts:** press **Start the moving carts** in the same tab, start with `--mode gear-carts`, or open the page with `?mode=gear-carts`. Six training drums roll through the streets. One that sees you flares yellow, then turns its shield to you; when its light is green it rests, so fly behind it and slash. They never attack, hooks hold on them, and the best times are their own.

**Chase by car:** press **Start the chase by car** in the same tab, start with `--mode gear-chase`, or open the page with `?mode=gear-chase`. Six low carts flee once they see you in the air. Hook a car and be towed: behind it no cart notices you. Jump off beside a cart and slash its plate; one clean hit topples it. What is under the crosshair is what you hook: a car glows, a cart gets four corners. The best times are their own.

**Tall walkers:** press **Start the tall walkers** in the same tab, start with `--mode gear-walkers`, or open the page with `?mode=gear-walkers`. Eight three-legged machines, up to 44 m tall, stomp through the streets. Slash a glowing knee or the plate on the back and one goes down on its knees; the plate once more fells it. Yellow light and arrows show which way it will turn, green means it does not follow you. Hooks hold on legs and body. They never attack, and the best times are their own.

**Machine aim:** with the crosshair on or close to a walker, a cart or a standing dummy, the hook marks jump to it and your hooks hold on it. Come from behind or beside it, reel in, and slash as the plate goes by. Turn it off under **Training machines** in the same tab. Best times with and without it are kept apart, and Classic does not have it.

Let the last cable go at the best moment of a swing and two soft notes and a small flash tell you so. **Cue for a well-timed release** in the same tab turns it off.

**Flow score:** in the town and with the training machines, chaining different moves at speed builds a combo with points. It fades when you slow down. Your best runs are saved for each preset, apart for automatic hooks. Turn it off with **Show the flow score** in the **Maneuver Gear** tab.

**Maneuver Gear Classic**, the original without these moves, is [archived](../mods/maneuver-gear-classic/README.md) and starts only with `--mode gear-classic` or `?mode=gear-classic`. It has its own settings and best times; settings saved before the split are its own, and **Copy my Classic settings** in the tab brings them over.

`--gear-bot flow` flies by itself. Check both with `ctest -R gear` in the build directory.

## Pogo Action Mode (`P`)

Third-person mode driven by `mods/pogo-action` (pure C11 core, Y-up meters, converted at the adapter boundary in `src/pogo_mode.cpp`: `zup = (x, -z, y)`). Press `P`, D-pad Up, or tap **Pogo** to switch from FPS at your current spot. Six red ground posts (3 hits each, respawn after 3 s) and 5 amber lanterns stacked upward spawn around you. `R` resets to the active teleport and respawns them.

| Action | Keyboard / Mouse | Controller | Touch |
| :--- | :--- | :--- | :--- |
| Move / camera | `WASD` / mouse | Left stick / right stick | Move stick / swipe |
| Jump (hold for height, release to cut) | `Space` | `South (A)` | Jump |
| Sprint (press = burst; in air with move input = air-stall) | `Left Shift` | `RT` | Push forward past the stick ring |
| Dash | `E` | `RB` | Dash |
| Dive (hold, in air) | `Q` | `LT` | Dive |
| Attack (opens the pogo hitbox; hold to bounce higher) | `RMB` | `North (Y)` | Attack |
| 3-hit combo (lunge, air float) | `LMB` | `West (X)` | Combo |
| Lock-on (toggle) | `T` / `Left Ctrl` / middle mouse | `LB` | Lock |

Jump toward a post or lantern. Press Attack just before reaching it and hold through contact for a higher bounce. Choose Prototype or Fixed in the Pogo Action tab. On touch, the top button shows the next mode and cycles FPS to Pogo to FPV to FPS, skipping FPV when unavailable. Two-Thumb and Claw both reuse the saved FPS button positions.

For a focused check, run `sandbox_smoke_tests --pogo-only` from your desktop build directory.

The physics tick is fixed at the prototype's 60 Hz so per-tick quirks match; the core's hit-stop drives the clock's time scale. The posts are hitboxes only (no collision bodies), and the world counts as one body for the `Pogo on any hit` quirk (floor within the hitbox below you, or a wall ahead).

---

## Aiming Range: Strafe Dummies, Weapons & Aim Drills

The Aiming Range (`--teleport aim`) keeps its 3 sine-wave box movers. The 10 / 25 / 50 m rows belong to the strafe dummies: the 8 static box plates that used to stand in those rows (and blocked the dummies' lanes) were replaced by **clay discs** thrown high above the rows. The range adds:

**Strafe dummies** — an original, box-built ~1.78 m mannequin (head, neck, chest, abdomen, pelvis, arms, legs) whose hitboxes match the visible body. The head is deliberately small, as in competitive FPS hitboxes.
- **Hit zones:** Head / Upper Body (neck, chest, abdomen) / Lower & Limbs (pelvis, arms, legs). Each zone's hits are tracked separately and shown in the HUD badge and the Sandbox tab. Headshots get a gold X marker, a `HEADSHOT` tag, a red head flash and a distinct two-note "ding". Body hits keep the classic red X and tick.
- **Damage (optional, on by default):** 100 HP; each round deals the **current weapon's damage** (Auto Rifle 18) × head 4.0 / upper 1.0 / limbs 0.75. A **Respawn Delay** slider (default 1.2 s) sets how long a killed dummy stays down. Time-to-kill (first damage → kill), best TTK, and hits/kills per weapon are tracked. A floating HP bar shows over each dummy. HP and multipliers are under **Damage Model**.
- **Movement:** `Static`, `Strafe (ADAD)` or `Random Walk`. The dummy accelerates and decelerates at a capped rate (32 m/s² by default, so counter-strafes take about 0.15 s), up to a configurable max speed (5 m/s by default). Strafe lengths, direction changes, brief counter-strafe stops and occasional fake-outs are drawn from a seeded RNG, and **Reaction Jitter** controls how much they vary. Optional crouch spam and jump strafes. The same seed always replays the same path.
- **Rows & lanes:** by default **one dummy stands in each of the 10, 25 and 50 m rows**. Toggle rows and set **Dummies per Row** (1–3, up to 9 dummies). No static target stands in any row, so each row is split into three full-width lanes (centre `[-3.8, 3.8]`, left `[-12.3, -4.7]`, right `[4.7, 12.3]` m). Each dummy strafes freely inside its own lane, and dummies brake early so they never run into a neighbour. The first slot is staggered per row (10 m centre, 25 m right, 50 m left) so a one-per-row squad spreads across the view. **Clear Lane** (on by default) hides the moving box targets in front of or level with the farthest dummy row.
- Hit testing uses the dummy's yaw-oriented per-part boxes. The dummy is stepped on a fixed 120 Hz range clock, not on render frames.

**Clay discs** (`src/range_discs.h`, Sandbox tab → *Aiming Range: Clay Discs*) — small round discs launched clay-pigeon style. Each disc flies an exact ballistic arc (initial velocity + gravity) and always turns its face to the shooter, so it reads as a circle and its hitbox is the disc radius. Two launcher sets of three (**Launchers**: Near set / Far set / Both, default Both = 6 launchers):
- **Near set:** left / right on the side walls (`X ±12.95`, `Y 31.5` between the 10 m and 25 m rows, `Z 3.75` m), throwing straight across, plus a free-floating **centre launcher** (no beam or supports) high above the gap between the 10 m and 25 m rows (`Y 32`, mouth `Z 5.75` m). For each throw it picks a random spot along a left-right line (`X` within ±9 m, clear of the side launchers), pops in there about 0.5 s before the throw, throws downrange with a random ±30° fan, and disappears until its next throw (it keeps its own timer).
- **Far set:** left / right high on the backstop behind the 50 m row (`X ±10`, `Y 74.6`, `Z 6.5` m), throwing across and 45° toward the shooter, plus a **centre launcher** on the backstop centre line (`Z 7.0` m) throwing toward the shooter with a random ±30° fan. Discs arc over the 50 m row.
- **Independent timing:** every active launcher runs its own timer. Each throw waits the base *Launch Interval (each)* ± a random *Interval Jitter*, and the launchers start at random, staggered phases (one shuffled slot of the interval each), so they never fire in sync or in a fixed rotation. Several discs are often in the air at once. **Max discs in flight** caps them (default *Auto* = one per active launcher: 6 for Both, 3 for one set); a launcher that is due while the cap is full waits for a free slot (plus the *Relaunch Delay* after a disc ends).
- **HP:** discs have their own **Disc HP** (`kDiscDefaultHp` = 75, slider 1–300, `range_disc_hp` in the ini; not linked to the dummies' HP) and take the same per-weapon damage as a dummy's body (weapon falloff × the upper-body multiplier): at 75 HP the sniper breaks a disc in one hit, the battle rifle in three, the auto rifle in five; the shotgun needs 7 pellets within 8 m, about 13 at 20 m and 21 beyond 25 m (falloff). Shotgun pellets on the same disc add up into one hit per trigger pull.
- **Non-lethal hit:** hit marker + tick, a few chips knocked off, a hot tint flash, a floating HP bar over the disc, the disc darkening as it loses HP, and a toast like `Disc (20.2m)  -36 HP  (39 left)`.
- **Break (HP reaches 0):** the disc shatters into tumbling shards with a short flash, a crackle "shatter" sound, the hit-confirm tick + hit marker, and a `DISC BREAK  20.2m  air 0.91s  (2 hits) | Broken 5/7 (71%) streak 2` toast. **Miss:** a disc that drops out of play (or reaches a wall) unbroken, damaged or not, counts as a miss. Either way the next disc launches after the relaunch delay.
- **Disc size** (radius 0.10–0.80 m, default 0.33): the hitbox, the rendered disc, the HP bar and the shatter shards all scale with it.
- **Never in the dummies' space:** a descending disc is retired the moment its centre would drop below `kDiscMinPlayZ` (3.3 m; raised automatically for big discs so the disc edge stays ≥ 0.25 m above the tallest dummy point, 2.75 m incl. jump + HP bar). Shard debris is also retired before it reaches that height. Tests sweep 9 jump-strafing dummies against 3 discs in flight to confirm they never overlap.
- **Stats:** thrown, hits (damaging shots on discs), broken, missed (fell out of play unbroken), break % (= broken / (broken + missed)), streak (consecutive breaks) and best streak in the Sandbox tab and the HUD badge (`Discs  Broken 5 / 7 (71%) | Hits 12 | Streak 2 (Best 4)`). Disc hits also count as hits in the range accuracy (`AimStats`). Reset with *Reset Aim Stats*.
- **Only in the free range:** discs do not launch, render or take hits during Aim Drills, the Advanced Aim Trainer or the 1v1 Duel Arena.
- **Tunable** (sliders, persisted in the INI as `range_disc_*`; defaults are the `kDiscDefault*` constants):

| Setting | Default | Range |
| :--- | :--- | :--- |
| Launch Speed | 14.5 m/s | 4–30 |
| Launch Angle | 50° | 15–80° |
| Gravity | 9.81 m/s² | 2–25 |
| Disc size (radius) | 0.33 m | 0.10–0.80 |
| Launchers | Both (6) | Near set (3) / Far set (3) / Both (6) |
| Disc HP | 75 | 1–300 |
| Launch Interval (each launcher's own timer) | 3.5 s | 0.5–10 |
| Interval Jitter (± per throw) | 1.5 s | 0–5 |
| Max discs in flight | Auto (one per active launcher) | Auto, 1–6 |
| Relaunch Delay (at the cap, after a break / miss) | 0.6 s | 0–5 |
| Angle / Speed / Heading spread | ±6° / ±1.2 m/s / ±8° | 0–20° / 0–5 / 0–25° |

**Weapons** (Sandbox tab → *Weapon*; keys `1`–`4`; gamepad D-pad Right / Left cycles). Each weapon has its own editable damage, fire mode, RPM, ADS optical magnification & time, procedural viewmodel, and distinct procedural gunshot audio. Stats persist in the INI.
| Weapon | Fire | Damage (body) | ADS Magnification | Notes |
| :--- | :--- | :--- | :--- | :--- |
| **Auto Rifle** | Full-auto 600 RPM | 18 (6 body / 2 head to kill) | Follows Free-Aim tab ADS zoom/time | Original sandbox rifle |
| **Battle Rifle (semi)** | Semi, 650 RPM cap | 36 (3 body / 1 head) | **2.0× true optical zoom**, 0.22 s | FAL-style full-power semi-auto: recovering camera kick (`1.6°` up, `±0.35°` side), `0.8°` hip spread (`0°` ADS) |
| **Scoped Sniper** | Bolt cadence (60 RPM) | 75 (1 head / 2 body / 2 limbs) | **5.0× optical scope**, 0.30 s | Black scope vignette + duplex crosshair at full ADS, viewmodel hidden in scope, `3°` hip spread (`0°` scoped), animated bolt cycle + ready cue (below) |
| **Pump Shotgun** | Pump cadence (70 RPM) | **8 pellets × 16.8 dmg** (1.4× buff) (100% ≤ 8 m, linear falloff to 30% at ≥ 25 m) | **1.25× zoom**, 0.22 s | `5.5°` hip spread cone (`3.4°` ADS), per-pellet hitboxes & headshot multiplier, dedicated blast + mechanical pump-rack synth audio |

**Sniper bolt cycle & "next shot ready" cue:** after each sniper shot the viewmodel works the bolt over the existing fire interval (1.0 s at 60 RPM): settle (0–12%), lift the handle (12–30%), pull back (30–52%), push forward (52–76%), lock down (76–100%). The rifle comes in, rises and cants slightly so the handle is on screen even from the hip. The lock finishes on the **exact frame** the next shot is allowed (`BoltCycleTracker` only reads the `WeaponFireController` cooldown; fire rate and damage are unchanged). Each phase has a short metallic click, and the lock plays a crisp "clack-tick". The reticle shows a thin amber arc that fills clockwise during the cycle, and at the lock a green ring pops outward with four ticks (~0.24 s). Fully scoped (viewmodel hidden), the same arc runs around the scope centre, the red centre dot stays dim until the bolt locks, and the ready cue also flares the dot and glints the lens rim.

**Controller ADS Sensitivity** (Weighty Aim tab, under Vertical Sensitivity; `wa_ads_sensitivity` in the ini; 10–200 %, default **75 %**): the right-stick look rate is multiplied by `1 + (ADS% - 1) × ads_amount` (100 % at the hip, the setting at full ADS / scoped, blended through the ADS transition), on top of the automatic focal-length zoom scaling below. Mouse, touch look, gyro and Flick Stick are not affected. It lives in weighty-aim's stick config (`wa_stick_cfg_t::ads_sensitivity`, `wa_stick_ads_multiplier()` / `wa_process_stick_ads()`), so it travels to game ports with the rest of the controller stick settings.

**Gyro aim defaults:** Gyro Mode defaults to **Always On** in the sandbox, so a DualSense / DualShock 4 / Switch Pro or other gyro controller aims with gyro straight away (75 % vertical and every other gyro default unchanged; the first-play calibration prompt appears until the gyro settles). A controller without a gyro has nothing to process, so nothing changes. The phone's own gyro (Android) has a separate **Phone Gyro Aim** opt-in (`phone_gyro`, default off), so touch play is unchanged. An ini that saved `wa_gyro_mode=0` keeps gyro off; an older ini that saved gyro on keeps phone gyro on. The weighty-aim core default (`wa_gyro_cfg_defaults`) stays Off.

**ADS with free aim:** when aiming down sights, the weapon follows the free-aim reticle exactly (`fa_compute_ads_sight_pose` in `mods/free-aim`): each weapon's sight line (rear sight to front post / bead / scope axis) is placed on the ray through the reticle as drawn on screen, converted from the world FOV into the viewmodel FOV, so the sights sit on the reticle wherever free aim has drifted it and the shot lands where the sights point. The free-aim reticle and all HUD are drawn after the viewmodel, so the reticle is never hidden behind the gun. (The free-aim `ADS Height` setting only affects the older `fa_compute_viewmodel_offset` path and is not used by the sandbox.)

**Host-owned ADS & Natural Focal-Length Zoom Sensitivity (`mods/zoom-sens`):** Free-aim's Force Original Aim / Classic bypass reports `ads_amount = 0` by contract, so the host blends its own ADS amount from aim input (RMB, L2, touch ADS, toggle-ADS mode) over the weapon's ADS time. World FOV blends smoothly in tangent space (`zs_magnified_fov()`), and look sensitivity automatically scales by exact 0% monitor-distance focal-length ratio `k = tan(current_fovy/2) / tan(hip_fovy/2)` (`1/M` at full zoom — no manual ADS sensitivity slider needed). Scaling applies uniformly to mouse, right stick, gyro, and touch look, while **never** scaling Flick Stick. When free-aim is active, its internal `ads_sens` is divided out so scaling never stacks.

**Mouse** (Sandbox tab, second section, also linked from the Weapon and Range sections): sensitivity in degrees per count (the legacy `mouse_sens_deg_per_px` key; default 0.06, about 19.1 cm/360 at 800 DPI, the same on every platform), an editable **Mouse DPI** (default 800) with a **cm/360** readout, editable **CS2 / Source** (0.022°/count) and **Valorant** (0.07°/count) equivalents, automatic focal-length zoom sensitivity, and **Invert Y**. All persist in the INI.

**Aim Drills** (Sandbox tab → *Aim Drills*, or press `J`): timed scenarios. Starting a drill teleports you to the firing line, hides the moving box targets, the dummies and the clay discs, and runs a 2 s countdown.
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
# Clay discs mid-arc (dummies strafing), and a scripted disc break
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 110 --teleport aim --screenshot sandbox/build/verify_range_discs.png
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 103 --teleport aim --weapon auto --range-bot discs --screenshot sandbox/build/verify_disc_break.png
# Sniper bolt cycle: one scripted shot, then mid-cycle (hip) and the ready cue (scoped)
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 34 --teleport aim --weapon sniper --range-bot body --range-bot-shots 1 --screenshot sandbox/build/verify_sniper_bolt.png
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 67 --teleport aim --weapon sniper --ads-hold --range-bot body --range-bot-shots 1 --screenshot sandbox/build/verify_sniper_ready_scope.png
# Weapons / ADS: sniper scope, battle-rifle 2x iron sights, shotgun, ADS with free-aim forced off
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 60 --teleport aim --weapon sniper --ads-hold --screenshot sandbox/build/verify_sniper_scope.png
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 60 --teleport aim --weapon battle --ads-hold --screenshot sandbox/build/verify_battle_rifle_ads.png
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 60 --teleport aim --ads-hold --force-original-aim --screenshot sandbox/build/verify_ads_fa_off.png
.\sandbox\build\portable_mods_sandbox.exe --smoke-frames 40 --teleport aim --ui-open --ui-tab sandbox --ui-scroll-to mouse --screenshot sandbox/build/verify_mouse_section.png
```

---

### Grappling range targets and the duel bot

Choose Grapple and aim at the chest of a nearby dummy in the Aiming Range
(`--teleport aim`). The ring turns green when something is in range, and looks
the same on targets and scenery. Press your grapple key (Q, F or Mouse 4 by default).
Press again or crouch to let go, or release the button with *Hold to Grapple*.
Lead a moving target to allow for hook flight. Walls can block the shot or cut
the pull. Step past the firing counter if it stops a low pull.

The duel bot and dummies come toward you as you reel in. Dummies walk back
after release. The armoured targets and visible moving boxes pull
you along while keeping their routes. Clay discs are excluded. The hook
does no damage and awards no hits or points. Drills, trainer and Parkour
keep their existing scenery hooks and ignore these targets.

Both Titanfall 2 and Apex catch targets by default. Turn on **Scenery Only**
under Titanfall 2 → Movement → Grapple or **Grapple Scenery Only** under
Apex & Grapple to pass through targets. Both controls save the same setting.

## Advanced Aim Trainer & 1v1 Duel Arena (`Trainer` Tab)

### Advanced Aim Trainer (South Studio Wing, `--teleport trainer`)
A dedicated high-contrast studio wing (`X: [-20, +20], Y: [-56, -18]`) completely separate from the classic Aiming Range, powered directly by `mods/aim-analytics`:
- **8 Core Scenarios:** `Static Clicking`, `Dynamic Clicking`, `Precise Tracking`, `Reactive Tracking`, `Speed Switching`, `Evasive Switching`, `Vertical Flicks`, and `Movement Aiming` (with flanking strafe-deck markers and moving vs standing accuracy split).
- **Angular Sizing, Fixed Seeds & Adaptive Difficulty:** Target angular size is FOV- and distance-independent. Fixed seeds guarantee deterministic replayable paths. Optional **Adaptive Difficulty** adjusts target size/speed every 4 s to keep performance near ~75% success.
- **Auto-Routine Queue:** Ranks your weakest skill categories from session history and queues them automatically.
- **Live Overlays, Post-Run Report & Trends / A/B Compare:** Optional fading crosshair trail and minimal live metric strip during runs. Completing a run opens the **Post-Run Report** (6-axis skill radar, 8-direction octant flick overshoot/undershoot polar heatmap, tracking error timeline, interactive worst-engagement path replay with `0.25×`/`0.5×`/`1×` playback & scrub bar, and plain-language coaching tips) and persists to `aim_trainer_history.json` and `aim_trainer_runs.csv` (both gitignored). Use **Trends & Settings A/B Compare** to view session sparklines, personal bests, per-device breakdown (KBM / Gamepad / Gyro / Touch), and side-by-side deltas across custom Settings Tags.

### 1v1 Duel Arena vs Humanlike Bot (South Arena, `--teleport duel`)
A symmetric 1v1 arena (`X: [-22, +22], Y: [-104, -60]`) with center waist-high barrier, tall cover pillars, peek boxes, and twin 2 m elevated side platforms with dual walkable ramps:
- **Fair Rules & Hitboxes:** The bot uses the exact same 13-part human-proportioned hitboxes (`dummy_parts()`) and weapon definitions (`Auto Rifle`, `Battle Rifle`, `Scoped Sniper`, `Pump Shotgun`) as the player.
- **Quake-Style Movement & Strict LOS:** Bot locomotion runs through `qm_step()` with Jolt collision & ramp walking, ADAD strafing, cover peeking, and flank repositioning. Every sighting and shot raycasts static world geometry first — **zero wallhacks** and **zero wallbangs**.
- **Humanlike Aim Model (Never Perfect):** Reaction delay on fresh sightings, ballistic flick + damped micro-correction, low-pass tracking lag on strafe reversals, continuous sway + per-shot angular noise, headshot bias, and weapon recoil/spread. Choose from 4 presets (**Easy** / **Medium** / **Hard** / **Pro**) or fine-tune all 5 **Advanced Bot Sliders** directly.
- **Round Loop, Arena-Only Damage & Analytics:** Configurable Player/Bot HP and First-to-N rounds with symmetric respawns. The player takes damage **only** inside an active duel match, with crimson screen-edge flash, directional damage indicator chevrons pointing toward the bot relative to player yaw, and procedural hurt audio. Completed matches compute full `mods/aim-analytics` duel metrics (round win rate, avg TTK, time to first damage, damage dealt/taken, first-sight crosshair placement error to head, headshot %, moving accuracy) and log directly into the shared trainer history (`aim_trainer_history.json` / `aim_trainer_runs.csv`) via `AdvancedTrainer::record_external_run()`.

```powershell
# Advanced Aim Trainer & 1v1 Duel Arena verification captures
.\sandbox\build\portable_mods_sandbox.exe --windowed --teleport trainer --adv-scenario reactive --adv-countdown 0.2 --adv-bot --smoke-frames 95 --screenshot sandbox/build/verify_p3_trainer_live.png
.\sandbox\build\portable_mods_sandbox.exe --windowed --teleport trainer --seed-demo-history --show-report --smoke-frames 15 --screenshot sandbox/build/verify_p3_postrun_report.png
.\sandbox\build\portable_mods_sandbox.exe --windowed --teleport trainer --seed-demo-history --show-trends --smoke-frames 15 --screenshot sandbox/build/verify_p3_trends_ab.png
.\sandbox\build\portable_mods_sandbox.exe --windowed --teleport duel --duel-start --duel-difficulty pro --duel-rounds 5 --duel-countdown 0.2 --duel-bot-weapon auto --weapon battle --smoke-frames 78 --screenshot sandbox/build/verify_p4_duel_arena_midround.png
.\sandbox\build\portable_mods_sandbox.exe --windowed --teleport duel --duel-difficulty hard --duel-rounds 5 --duel-bot-weapon battle --duel-show-summary --smoke-frames 20 --screenshot sandbox/build/verify_p4_duel_summary.png
```

---

## Android Port

See [android/README.md](android/README.md) for the Android Gradle + CMake + NDK (`arm64-v8a`, OpenGL ES 3.0) build & `adb` sideload guide.

---

## Controller Lurch

**Controller Lurch** in the `Quake Move` tab is off by default and saved. When on, a flick of the move stick from the centre, or a quick snap to a clearly different direction, lurches just after a jump exactly like a fresh key press. It needs a preset with lurch: Titanfall 2, Apex Legends (both sets of values), Deadlock and Custom. `mods/quake-movement/core/qm_stick.h` holds the thresholds.

## Slide Boost

**Slide Boost** is one choice for all movements, in three places: the `Quake Move` tab, the top of the `Apex & Grapple` tab, and `Titanfall 2` > Movement > **Sliding**. It sets how often sliding from a sprint gives a speed boost, and is saved. *No cooldown* (default) boosts every new slide; *Classic* keeps each preset's own cooldown (2 s between slide starts in Titanfall 2 and Apex Legends). Boost size, required speed and boost cap are the same in both.

## Slide In Any Direction

**Slide In Any Direction** is our own addition for Titanfall 2 and Apex Legends, off by default and saved. On: run backwards, sideways or diagonally and press crouch to slide that way, with the normal boost and the Slide Boost cooldown above. Keep holding your move key and the slide goes on whichever way you look; push against it to brake. Off, like the games: a crouch press only slides forward, and a landing in any direction. It is one switch for both games, under **Sliding** on the Movement page of the `Titanfall 2` tab, and under **Sliding** in the `Quake Move` tab while Apex Legends is on. The other movements with a slide already allow it.

## Player Height

**(estimate)** after a movement's name means it was made from public knowledge and tuned by feel, not checked against the game's own code: Quake VQ3, Quake CPMA, Half-Life, Deadlock and the Pathfinder grapple.

**Player Height** in the `Quake Move` tab sets the full body height from feet to top of head, 0 to 4 m, 1.6 m by default, and is saved. Below 1.4 m the body gets narrower too; the physics body is never shorter than 1 cm, and the camera sits at the floor at 0 m. Expect odd movement at the extremes. The collision capsule, crouch height, eye level (1.50 m at 1.6 m tall) and the hitbox the duel bot shoots at follow it; speeds, jumps and ledge reach do not. A taller body waits until there is headroom. Pogo Action, Rope Swing, Web Swing and Maneuver Gear keep their own characters. Parkour keeps the 1.8 m body, no wall jump grace and the classic slide boost its courses were built for (`mods/parkour-gen/core/parkour_movement.h`).

---

## Movement Sounds

Jumps, double jumps, wall runs, slides, landings, the grapple, mantles, boosts, dashes and Pogo Action moves have synthesized sounds (no audio files). `src/movement_audio.cpp` holds the recipes and the rules that read the solvers' state; the `mods/` cores know nothing about audio. **Movement Volume** and **Mute Movement Sounds** are in the `Sandbox` tab under *Movement Sounds* and are saved with the other settings. The mute also covers Rope Swing, which keeps its own volume slider in its tab. `movement_audio_test --report` prints peak, loudness, length and brightness of every sound for tuning.

---

## Local Settings Persistence

Click **Save Settings** in the `Sandbox` tab to write your local preferences (fullscreen, RPM, fire mode, gun audio volume/mute, hit-confirm sound, FOV, controller menu bypass, `weighty-aim` deadzones/curve, and active presets, and Aiming Range dummy/drill/weapon options) to `sandbox_settings.ini` beside the executable. With no saved settings, or after **Reset Everything** (at the top of the menu, above the tabs; it asks first, and keeps your best times), the movement preset is Titanfall 2; a saved preset is always kept. The file is listed in `.gitignore` and auto-loads on interactive launch. The desktop sandbox launches in borderless desktop fullscreen by default (fresh install or no `fullscreen` key); toggling with `F11` / `Alt+Enter` / the checkbox immediately writes just `fullscreen=0|1` to the ini (other saved values untouched), so a player who switches to windowed stays windowed. **Gyro Mode** (`wa_gyro_mode`: Off / Always On / While Aiming; default **Always On**, so a controller with a gyro aims with it out of the box) and **Flick Stick** on/off (`wa_flick_enabled`) are remembered the same way: the moment the player changes them, just those keys (plus the last fullscreen choice) are rewritten. One-run CLI overrides such as `--windowed` or `--flick-stick` are never saved. Reset Gyro Tuning keeps the mode. The ini carries `settings_rev` (now 5): when an older file still holds a value that was a previous default it loads as the new default (rev 2: sniper damage 60 -> 75, Disc HP 50 -> 75; rev 3: disc size 0.30 -> 0.32 m, launch interval 1.2 -> 3.5 s per launcher, discs in flight 1 -> Auto; rev 4: disc size 0.32 -> 0.33 m; rev 5: shotgun 12 -> 16.8 per pellet); values the player changed, and anything saved at the current revision, are kept. The old `range_disc_alternate` key is ignored.

---

## Credits

- **Author & Maintainer:** KaboWabo/Kabosune (me :3)
- **AI Assistance:** Gemini 4 Neon
- **Libraries:** SDL3, Dear ImGui, Jolt Physics, and `libfpv` (Betaflight SimITL)

### Crown ascent

Enter Pogo with P, D-pad Up or the Pogo pill. Start Crown from the Pogo Action tab, J, LB + D-pad Left or the Crown pill, including at the old summit. Practice starts on that same 48 m arch. The original trial best stays separate.

Jump (Space/A) and hold Attack (RMB/Y). Steer over each gold lamp on descent. Land on the moving jade tile after three hits, jump again and light three more. Dash (E/RB) near the apex after hit six in Breach and Switchback. R, D-pad Down or Retry returns to the saved arch. Finish at 144 m. V or D-pad Left returns to range.

### Prism spar

From Pogo, choose Prism spar in the Pogo Action tab, press K, hold LB and press D-pad Right, or tap Crown then Spar in the same top slot. Rematch with R, D-pad Down or Again. Use V / D-pad Left or the Range button to leave.

Lock with T / LB / Lock. Sidestep the orange lane, jump over the six-metre pulse or dash through contact. Jade signals 1.55 seconds of recovery with +1 damage per hit. Tap LMB / X / Combo to lunge in a three-hit sequence. A finisher or descending aerial Attack deals three damage before the bonus. Each hit taken grants one second of protection.
