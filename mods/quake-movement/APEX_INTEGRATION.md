# Apex Legends Movement & Pathfinder Grapple Integration

### Catching targets

The R5Reloaded program strings reference a `grapple_slow` status effect.
That gives no force, timing or target classification. The sandbox uses the
same [estimated target response](../grapple/PORTING.md) as the pilot grapple.
The duel bot and range dummies move toward you. The armoured target and
moving boxes carry the hook while continuing their routes. Pathfinder keeps
its own flight, swing, release and cooldown rules. *Grapple Scenery Only*
is saved and shared with Titanfall 2. Drill and trainer targets are excluded.

This document describes the architecture, controls, mechanics, R5 evidence vs approximations, framerate-independence verification, and local build/run workflow for the Apex Legends movement and Pathfinder grapple integration in `portable-mods` (native desktop + Emscripten WebAssembly browser sandbox).

---

## 1. Overview & Architecture Decisions

All physics run inside zero-dependency pure-C11 cores compiled directly into both the native executable and Emscripten WebAssembly (`sandbox/web/dist/index.wasm`). There is **zero JavaScript physics duplication**.

### Core & Sandbox Module Map

| Layer | File(s) | Responsibility |
| --- | --- | --- |
| **Air / Ground Movement Core (C11)** | `mods/quake-movement/core/qm_physics.c`, `qm_physics.h` | Fixed-step movement solver (`QM_PRESET_APEX_LEGENDS`), directional air-lurch/tap-strafe (`tap_strafe_window_sec = 0.40s`, `tap_strafe_full_sec = 0.20s`, `strength = 0.55`, `retention = 0.97`), crouch-slide with over-cap momentum preservation, bhop, coyote/jump buffer, wall-bounce. Numbers here are the original port attempt's; section 2 has the default ones. |
| **Climb / Mantle / Superglide Core (C11)** | `mods/quake-movement/core/qm_traversal.h` | Header-only 2-segment climb/mantle state machine (`qt_begin`, `qt_step`) supporting strict 1-tick Jump->Crouch Superglide (`13.0 m/s` H, `4.0 m/s` Z), Ledge Boost (`10.0 m/s`), and Mantle Cancel (original port attempt; section 2 has the default rules). |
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
   Entering `Apex Playground` or `Apex Course` activates the Apex preset with the chosen movement values (section 2), Traversal, and Apex HUD automatically. The grapple follows the saved **Grapple** switch (on by default). Switching back to Quake VQ3, CPMA, Aiming Range, Advanced Trainer, 1v1 Duel, or Pogo restores normal behavior without interference.

---

## 2. Preset values

The preset list has one **Apex Legends** entry. **Apex & Grapple -> Apex Traversal -> Advanced -> Movement Values** picks its numbers:

- **Like the game (default)** (`--preset apex`, preset 3): values of a stock legend, read from the game's data, used with the
  game's own rules, read from an older build of its program.
- **Original port attempt** (`--preset apex_classic`, preset 7): our first Apex port. Its numbers were estimated, taken
  from community sources and tuned by feel. They are not an older version of Apex. The numbers and frame-rate tables in the
  later sections of this document were measured with it unless they say otherwise.

The choice is saved (`apex_original_values`), also while another preset is on. Saved files with preset 7 still open Apex with
the original port attempt values.

1 unit (u) = 0.0254 m; the preset writes game numbers as `QM_HU(260.0f)`.

- **G** = game data: the player settings every stock legend shares, console-variable defaults, or behaviour read in the
  client binary (without running it) of a local R5Reloaded install, so they match the older Apex build it runs, not today's live game. The legend values are identical in the original
  game archives and their later patch, so they are not R5Reloaded edits. Flowstate, movement-gym and server configuration
  overrides in the same install were read only to rule them out; none is used.
- **C** = community source, see [AIR_MOVEMENT.md](AIR_MOVEMENT.md).
- **T** = tuned here, not a game value.

No game files, scripts or code are included in this repo; the behaviour is reimplemented.

| Mechanic | Original port attempt, all C or T | Like the game | Source |
| --- | --- | --- | --- |
| Walk speed | 295 u/s (7.5 m/s), one speed | 173.5 u/s (4.4 m/s) | G |
| Sprint speed | same as walk | 260 u/s (6.6 m/s), weapon out | G (300 u/s with weapons holstered) |
| Crouch speed | same as walk | 80 u/s (2.0 m/s) | G |
| Ground acceleration | 11 × speed | 2500 u/s² to 120 u/s, 450 to walk speed, 100 to sprint speed | G |
| Ground braking | friction 5.5 | fixed 1250 u/s² on speed the input does not ask for, 1500 crouched | G |
| Ground acceleration rate is picked by | | total speed; crouched always 2500 | G |
| Sprint needs | nothing | input within 45° of forward and the stick pushed to 80 % | G |
| Stick on the ground | plain | length L counts as L·(2 − L), sprinting is full from 80 % | G |
| Hard landing | none | falls of 300 to 800 u take up to all speed; full speed is back after 1 s, no sprint below 70 % | G |
| Gravity | 748 u/s² (19 m/s²) | 750 u/s² (19.05 m/s²), in two halves per tick | G |
| Jump launch | 268 u/s (6.8 m/s) | 289.8 u/s (7.4 m/s), 56 u high | G |
| Late jump grace | 0.10 s | 0.20 s; the launch adds to the falling speed | G |
| Early jump buffer | 0.12 s | none | G |
| Jump while pushing into a wall | plain | 30 u/s towards the wall, for the climb that follows | G |
| Jump again soon after landing from a jump | full height | 30 % height until 0.15 s, full again at 0.75 s | G |
| Bunny hop within 1 s of landing | free | costs 100 u/s, but never below sprint speed | G |
| Air acceleration, speed cap | 45 × 1.10 m/s, 43 u/s | 500 u/s², 60 u/s | G |
| Extra air acceleration past the cap | none | 2 | G |
| Air control raises total speed | yes | never above 60 u/s: it only turns | G |
| Lurch: window, full part | 0.40 s, 0.20 s | 0.50 s, 0.20 s | G |
| Lurch: strength, limit | 0.55, keeps 97 % at 90° | 0.7, at most 0.7 × sprint speed, after the air acceleration | G |
| Slide: start speed | 177 u/s (4.5 m/s) | 200 u/s, input within 53° of forward, on the crouch press | G |
| Slide: start speed on landing | same | 90 u/s after falling faster than 200 u/s, any direction | G |
| Slide: stop speed | 71 u/s (1.8 m/s) | 125 u/s | G |
| Slide: boost, boost cap | 150 u/s (3.8 m/s), 669 u/s | 150 u/s, 400 u/s | G |
| Slide: boost cooldown | 1.2 s after a boost | 2.0 s after any slide start | G |
| Slide: decay | friction 0.45 | 100 u/s² and × 0.7 per second | G |
| Slide: braking | none | 400 u/s² when pulling back or letting go | G |
| Slide: letting go above 350 u/s keeps braking in the slide | stands up | 350 u/s | G |
| Slide: steering | 2.5 × speed | 50 u/s² | G |
| Slide: slope acceleration, ceiling | 22 m/s², 17 m/s | 750 u/s² × sin × cos of the slope, no ceiling | G |
| Slide: going up a step | free | costs 10 u/s per u of height | G |
| Slide jump | 268 u/s up, +71 u/s (1.8 m/s) forward | 273.9 u/s up (50 u high), no gain; speeds from 85 % of 350 u/s are raised to it if the slide began with the boost ready | G |
| Slide jump right after the boost | keeps the boost | gives the boost back in about the first 0.2 s | G; the 0.2 s is inferred |
| Slide camera lean | none | 15°, 125 to 400 u/s, 5 /s in and 2.5 /s out | G; the client code matches Titanfall 2, direction included |
| Wall bounce: out, up | 256, 244 u/s (6.5, 6.2 m/s) | 188, 204.9 u/s (28 u high); only 37.6 out when looking and pushing straight in | G |
| Wall bounce: when | within 0.90 m of any wall, every 0.35 s | jump during a climb, wall within 17 u, looking at it | G |
| Climb: speed | 157 u/s (4 m/s) | 200 u/s, slowing to 50 u/s over 100 u | G |
| Climb and mantle: highest ledge | 118 u (3.0 m) | 180 u (4.57 m) from the ground, 227 u (5.77 m) with a jump first, about 270 u with the last hop | G values, their sum is inferred |
| Mantle time | climb, then 0.30 s | 0.35 / 0.50 / 0.60 / 0.70 s from low to high ledges | G |
| Mantle: lift and pull share of that time | | by length, about 3 to 1 for a full mantle | G rule; the 26 u forward length is inferred |
| Mantle: facing and push angle | any | 50° | G |
| Mantle: speed at the end | tuned | 260 u/s sprinting, 173.5 walking, 0 without input | G |
| Mantle: letting go or pulling back | | drops off early on, see below | G |
| Superglide: forward, up | 512, 157 u/s (13, 4 m/s) | 400, 289.8 u/s (10.2, 7.4 m/s); 260 forward without a ready boost | G |
| Superglide: window | jump in the last 0.15 s, crouch one tick later | jump on the way forward, about the last 0.17 s, crouch one tick later | G; the 0.17 s is inferred |
| Ledge boost 10 m/s, 4 m/s up | same | same; the game has no such move | T |
| Mantle jump: forward, up | 453, 362 u/s (11.5, 9.2 m/s) after cancelling | 260, 289.8 u/s (6.6, 7.4 m/s), jump on the way forward | G |
| Wall running, double jump | off | off | G |

**Slide boost without a cooldown (host option):** the presets keep the 2 s cooldown. `slide_no_cooldown = 1` lets every fresh slide boost instead: a new crouch press or a real landing, never a held crouch or a bump. A boost taken inside the 2 s may not lift the speed past one boost on top of a sprint, or past the boost cap if that is lower. The sandbox switches this on by default (**Slide Boost** in the `Quake Move` tab).

**Slide in any direction (host option, our own addition):** `slide_any_direction = 1` lets a crouch press slide backwards, sideways and
diagonally, with the normal boost and cooldown, and lets the view turn freely during a slide. Off by default: the game only starts such
slides on landing. 173 u/s before, 322 after the boost, 223 after half a second. The rules are in
[TITANFALL_INTEGRATION.md](TITANFALL_INTEGRATION.md); the sandbox has one switch for both games (**Slide In Any Direction** under
**Slide** in the `Quake Move` tab).

### What the values change in the playground

- The course is unchanged and can be finished with both sets of values. With game data the 4.5 m wall in stage 4 can also be
  climbed, so the grapple there is the fast way instead of the only way.
- Zone 1: every wall up to 3.6 m can be climbed (the original port attempt stops at 3.0 m). The 5.2 m wall with the cyan edge needs a
  jump first. The 7.5 m wall with the coral edge is too high: climb it and fall off.
- The playground's outer walls are 8 m and the duel arena's 7.4 m, so a climb does not lead out of them.
- A lurch changes the velocity by at most 182 u/s (4.6 m/s), so tap strafes turn less at grapple speeds. Four taps turn a
  20.6 m/s slide jump by 59° and leave 14.9 m/s; at 11 m/s they still turn a full 90°.
- Lesson `tap-strafe` (`sandbox/src/lesson_apex.cpp`), a corner at 11 m/s: four taps from 0.09 s on, while the view turns, take the
  flight round by 71° and 10.0 m/s of it goes around the corner. Forward held: 1.5. No taps: 0. Taps after 0.5 s: 1.1. A controller
  stick only taps with **Controller Lurch**; a touch stick by letting go and pushing again.
- Superglides are slower and higher: 10.2 m/s forward instead of 13, 7.4 m/s up instead of 4. Lane 1 (10.5 m) needs the jump late
  in the window. Lane 2 (13.5 m) is out of reach by calculation (about 12 to 13 m); the original port attempt still clears it.
- The ledge boost is ours, not the game's. It still launches at 10 m/s from the second half of the way forward.

On touch, both use the small HUD card in the free top corner: movement state, grapple and slide boost readiness, and
one bar for the lurch window, mantle progress or mantle-jump window. The full card would cover the move stick.

### Wall climb

Like the game only. It works on any near-vertical wall, also when no ledge is in reach. Walls with a ledge in reach climb and
mantle as one move, as before, and that also starts from a run.

- **Start:** jump at the wall and hold forward. It begins once the jump rises slower than 100 u/s, with the wall within 17 u and
  the view within 45.6° of it (G). Looking further along the wall never climbs, so a glancing touch does nothing. Running into
  a tall wall without a jump does nothing either.
- **Up:** 200 u/s fading to 50 u/s over 100 u, gaining 500 u/s² and losing 300 u/s² (G). Pushing at an angle climbs slower
  and moves sideways at up to 100 u/s, gained at 100 u/s² and lost at 500 u/s² (G).
- **Height:** the climb is measured from where it started, but at most 47 u above the last floor (G: 175 u total gain minus the
  28 u hop and the 100 u climb). At the top the player hops off: 204.9 u/s up on top of the climb speed, 70 u/s away (G).
- **Again:** every climb or wall bounce takes 128 u off the floor height used above, until the next landing (G). In practice a
  second climb needs a landing. A re-climb of under 20 u is skipped (T).
- **Ledge:** a ledge within 80 u of the feet is mantled.
- **Let go:** crouch, looking away, pulling back for 0.05 s, the wall ending or bending by more than 37°, or no longer rising
  after 1 s (G). With no direction held the player slips down at 0.7 of gravity (value G, use inferred).
- **Jump** during a climb is the wall bounce: 188 u/s out and 204.9 u/s up, less out the straighter you look and push in, down
  to 37.6 u/s (G). Let go of forward just before the jump for the full push.
- Lesson `wall-bounce` (`sandbox/src/lesson_apex.cpp`), at a wall 30° off straight: 4.8 m/s away from it with forward let go, 1.9 with
  it held, and nothing for a jump 0.1 s before the wall or a look along it. It always uses the game's bounce, never *Easy*.
- **Wall Bounce** under *Apex Traversal* set to *Easy* bounces off any wall within 0.90 m without a climb, always with
  the full push. *Like the game* is the default. The choice is saved.
- Closing the last gap to the wall at 2.5 m/s is T. The game also treats wall ends, moving walls and the first half second after
  leaving the ground without a jump in ways that are not reproduced here.

### Mantle, mantle jump and superglide

Like the game only. These are one mechanism (G):

- The mantle goes up, then forward. **Jump on the way forward** is a mantle jump: a normal jump at running speed that opens the
  lurch window. A jump on the way up does nothing while pushing in, and kicks off the wall (188 u/s out, 240 up) without.
- **Crouch exactly one tick after that jump** starts a slide in the air, with the slide boost: 260 + 150, capped at 400 u/s. That is
  the superglide. In the same tick, or two ticks later, it fails and stays a mantle jump. It needs a sprint and a ready boost.
- One tick is one frame in the game, so it gets harder at high frame rates there. Here it is one physics tick (8.3 ms by default)
  at every frame rate. **Superglide Timing Assist** widens it, as before.
- Letting go of forward before 40 % of the way (30 % on the highest ledges), or pulling back, drops the player.
- Lesson `superglide` (`sandbox/src/lesson_apex.cpp`), off a 2 m ledge at a run of 6.6 m/s: crouch one tick after jump 10.2 m/s, 50 ms
  after 6.6, before or with the jump 4.4, because the crouch ends auto-sprint first. Only the first clears the 10.5 m gap.
- *Game Climb, Mantle & Superglide* off brings back the sliders with the original port attempt's launches and cancel-then-jump.

### Tests

- `core/test_qm_apex.c`: ground speeds, slides, slide jumps, landing penalties, lurch, hard landings, wall bounce, air slide start and climb
  timing at 30/60/120/240 Hz, plus a check that the original port attempt holds exactly its old values.
- `apex_movement_test` runs the sandbox tests with the original port attempt values, and `apex_movement_test game` with the default,
  including a scripted run of the whole course at 30/60/120/240 FPS and the wall climb rules at 30/60/120/240 Hz.

### Known differences from the game

On purpose:

- The slide boost has no cooldown, the grapple is unlimited and sprint is automatic by default in the sandbox. Without the
  cooldown every superglide has its boost ready.
- Results do not depend on the frame rate. The game picks its ground acceleration once per frame and its jumps get a little
  higher at high frame rates; here the ground move runs in small steps and physics in fixed ticks.
- Running into a ledge climbs it without a jump press (`Auto-Mantle on Forward`), and a wall with a ledge in reach climbs and mantles as
  one move.
- The ledge boost is an extra.
- The weapon-out sprint speed is used at all times, because the sandbox always shows a weapon.

Left out:

- With toggle crouch, the game's jump only stands the player up, and it refuses a jump while standing up. Here a jump out of a
  crouch works.
- After walking off an edge the game waits 0.5 s before a climb.
- A lurch key pressed in the very tick of the jump does not lurch here.
- A knock-back that switches braking off for a moment, moving walls, and wall ends.
- The Pathfinder grapple was not changed, and is marked "(estimate)" in the menu: it was tuned by feel, not checked against the game's own code. A short look says its separate swing mode is switched off in the game and that the
  swing comes from sideways speed that fades slowly, so our swing is still our own.

Not certain:

- All of this was read from the program and calculated. Nothing was measured in a running game, and the server's copies of the
  rules were not compared. Settings packed inside the game's archives could override a console-variable default.
- The mantle's forward length (26 u), and with it the 0.17 s window for the mantle jump and superglide.
- That the slide of a superglide lasts for the whole flight.

## 3. Controls & Configurable Bindings

All movement, grapple, traversal, and practice bindings are customizable in **Tab -> Apex & Grapple -> Bindings (Keyboard / Wheel / Controller)** and persisted automatically to `sandbox_settings.ini` (desktop) or IndexedDB `/persist/sandbox_settings.ini` (browser).

### Default Bindings

| Action | Keyboard / Mouse Default | Mouse Wheel / Side Button | Controller Default (SDL3 & WebHID DualSense/DS4) |
| --- | --- | --- | --- |
| **Move** | `W / A / S / D` | — | Left Stick (continuous analog -> `move_press = -1`, no unintended stick lurch; **Controller Lurch**, off by default, sends `+1` on a flick, see `core/qm_stick.h`) |
| **Jump / Bhop / Grapple Jump** | `Space` | `MWheelDown` (`Jump`) | South (`A` / `Cross`) |
| **Tap-Strafe Forward Pulse** | `W` (fresh key taps) | `MWheelUp` (`Tap-Strafe (W)`) | — (or rebind) |
| **Crouch / Slide / Grapple Cancel** | `Left Ctrl` or `C` *(browser: prefer `C` to avoid `Ctrl+W`)* | — | East (`B` / `Circle`, hold) or Right Stick (`R3`, toggle); Toggle or Hold can be chosen per button |
| **Sprint (Superglide prerequisite)** | `Left Shift` *(Auto-Sprint ON by default in Apex and Titanfall 2)* | — | Left Stick (`L3`) |
| **Pathfinder Grapple** | `Q` or `F` (ESDF: `W` or `B`) *(overrides FPV toggle while grapple enabled)* | `Mouse4` (Side Back) | Left Shoulder (`LB` / `L1`) *(touch: `Grapple`)* |
| **Ledge Boost (Optional Mantle Boost)** | `V` | — | Right Shoulder (`RB` / `R1`) |
| **Quick Reset (Bookmark / Checkpoint / Spawn)** | `R` | — | D-Pad Up |
| **Toggle Slow-Motion (`0.25x / 0.50x / 0.75x / 1.00x`)** | `T` | — | D-Pad Down |
| **Save Practice Bookmark** | `J` | — | *(UI button in `Apex & Grapple` tab)* |
| **Tuning Panel / Pause** | `Tab` or `Esc` | — | `Start` / `Options` |
| **Compact HUD / Toggle HUD** | `H` / `F1` | — | — |

### Customizing & Persisting Bindings

- Open **Tab -> Apex & Grapple -> Bindings**:
  - Click any keyboard action button and press any key (`Esc` cancels).
  - Choose `Mouse Wheel Up` / `Mouse Wheel Down` action (`None`, `Tap-Strafe (W)`, `Jump`, `Grapple`).
  - Toggle `Mouse4 Grapple` and `Auto-Sprint (Apex & Titanfall 2)`.
  - Remap all 8 controller actions via dropdowns (also in **Sandbox -> Controller & Button Mapping**).
  - Click **Reset Bindings to Defaults** to restore factory defaults at any time.
- Browser note: `sandbox/web/shell.html` attaches a non-passive `wheel` listener on `#canvas` calling `ev.preventDefault()` during gameplay so rapid `MWheelUp`/`MWheelDown` scrolling never scrolls or zooms the browser page.

---

## 4. Mechanics & Chaining Guide + Apex Movement Playground Zones

### Implemented Mechanics

Numbers and inputs here are for the original port attempt; section 2 has the default ones.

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

1. **Zone 1 — Wall Climb & Mantle Wall (`Z1 Climb`):** Walls of `1.0`, `1.6`, `2.2`, `2.8` and `3.6 m` (amber edge), `5.2 m` (cyan, jump first) and `7.5 m` (coral, too high: climb and fall off).
2. **Zone 2 — Superglide Terrace & Mantle Jump Shaft (`Z2 Superglide`, `Z2 Mantle Jump`):** Three `0.9 m`-thick climb ledges facing progressive chasms (`7.5 m` Ledge Boost lane, `10.5 m` Superglide lane, `13.5 m` Superglide + Tap-Strafe lane), plus a dedicated `2.2 m` Mantle Jump shaft.
3. **Zone 3 — Slide & Tap-Strafe Arena (`Z3 Slide/Strafe`):** Elevated `22 deg` downhill slide ramps, 90-degree & 180-degree corner pillars, and wall-bounce corridors.
4. **Zone 4 — Pathfinder Grapple Yard (`Z4a`–`Z4d`):**
   - `Z4a Grapple Jump`: Flat strip with ground distance markers for timing ground grapple-jumps.
   - `Z4b Slingshot`: Three freestanding `1.2 m x 12 m` anchor pillars spaced `18 m` apart with cyan height bands and wide lateral swing clearance.
   - `Z4c Beams`: Elevated deck facing overhead Spider-Man pendulum beams.
   - `Z4d Tower`: Vertical ascent tower + range calibration wall (`<= 21.6 m` indicator check).
5. **Zone 5 — 7-Stage Timed Obstacle Course (`Apex Course`):** Continuous speedrun circuit chaining Downhill Slide-Jump -> 90-deg Tap-Strafe Corner -> Climb + Superglide Gap -> Wall-Bounce Corridor -> Pillar Grapple Slingshot -> Overhead Beam Pendulum -> Final Finish Gate, with live split timer, PB tracking, Peak speed, and Air/Ground time telemetry.

---

## 5. Verified R5 Behavior vs Approximations & Remaining Accuracy Limitations

Read-only reference evidence was inspected from local R5Reloaded (`R5pc__N1094__2025_11_04_12_17_PM`) scripts and `r5apex.exe` (v0.7.0.8) ConVar / symbol inspection (see also `mods/quake-movement/AIR_MOVEMENT.md`). The first three rows describe the original port attempt. The default movement has since moved to the game's own rules, which answer the open points in those rows: see section 2.

| Feature / Parameter | Verified R5 Evidence | Community-Informed / Original Approximation | Remaining Accuracy Limitations |
| --- | --- | --- | --- |
| **Air Accel & Lurch Existence** | `cl_movement_gym.nut` references `Player_extraairaccelleration` and `jump_keyboardgrace_strength`; `r5apex.exe` exposes `sv_airaccelerate`, `jump_keyboardgraceperiod`, `jump_keyboardgrace_max`. | `air_accel = 45`, `air_wish_cap = 1.10 m/s`, `0.40 s` window with `0.20 s` plateau, `strength = 0.55`, `retention = 0.97`, event-driven signed-axis delta model. | Exact Respawn internal lurch kernel equation & per-tick decay curve are not decompiled; angular response & speed retention are tuned approximations. |
| **Climb / Mantle / Superglide** | `r5apex.exe` exposes `m_traversalProgress`, `automantle_forwarddist`, `automantle_jumpoff_anim_maxfrac`; `pintelemetry.gnut` tracks mantle+jump+slide heuristics. | Linear 2-segment climb/mantle (`3.0 m` max rise, `4.0 m/s` lift, `0.30 s` pull, `0.15 s` final window), `13.0 m/s` Superglide, `10.0 m/s` Ledge Boost, `4.0 m/s` Z. | Simplified linear 2-segment path instead of animated capsule vault; strict 1-tick window is tied to fixed `physics_tick_hz` (`120 Hz` default) rather than retail Apex's render-framerate coupling. |
| **Mantle Jump** | `custom_maps/_custom_mantlejumpmap.nut` identifies mantle-jump training. | Generalized post-mantle-cancel grace window (`11.5 m/s` H, `9.2 m/s` Z) usable on any ledge without requiring a zipline entity. | No dedicated Apex zipline entity physics or interact+double-jump zipline superjump state machine. |
| **Pathfinder Grapple (estimate)** | `sh_onboarding.gnut` names grapple detach settings; R5 distance-scaled cooldown model (`10..30 s` scaling over 2D travel distance with early-cancel grace refund) and `~21.6 m` (`850 hu`) reach. | Dual-mode `GR_PULLING` / `GR_SWINGING` solver, `0.18 s` pull delay, `95 deg` look-angle break (`45..80 deg` sweet spot), `0.0` detach speed loss, `GR_PRESET_APEX_PLAYGROUND` instant cooldown (`cooldown_scale = 0`). The sandbox starts every grapple preset, with either set of movement values, without a cooldown; *Cooldown Scale* 1 is the real game's. | Compressed `.rpak` legend `.set` swing parameter overrides were not extracted; thin-pole targeting uses a 4-ray center+offset assist rather than Respawn's exact capsule trace. |
| **Edge-Case Engine Quirks** | — | Standard Jolt capsule sweep with `disable_stick_to_floor` during launches. | No Respawn Source-engine collision hull quirks (e.g., melee punch-boosting, Horizon passive air-control, zipline bounce caps, or geometry-seam boop glitches). |

---

## 6. Framerate Independence Verification (30 / 60 / 120 / 144 / 240 FPS)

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
- **Apex Integration & Framerate Suite (`apex_movement_test.exe`)**: 50/50 passed with the original port attempt, 110/110 with the default (`game`) (all individual mechanics, all 11 technique detection badges, continuous 9-mechanic Zone 5 chain reaching `29.63 m/s`, and 30–240 FPS + Slow-Mo checks).
- **CTest (`sandbox/build`)**: 3/3 passed (`pogo_tower`, `sandbox_smoke_tests`, `apex_movement_test`).
- **Live Browser Play-Test (`sandbox/web/dist`)**: Verified WebGL 2 boot with 0 console/page/WebGL errors, interactive controls (`WASD`, `MWheelUp`/`MWheelDown` with `preventDefault()`, `C` slide, `Q` grapple attach/pull/detach, `R` quick reset, `T` slow-mo, `G` bookmark), HUD/Practice Mode overlays, and Tuning Panel (`Quake Move`, `Apex & Grapple`, `Bindings`).

---

## 7. Local Build & Run Instructions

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
