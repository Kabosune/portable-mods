# Titanfall 2 pilot movement

Wall running, wall jumps, double jump, slides and sprint, added to `quake-movement` as the `titanfall2` preset
(`QM_PRESET_TITANFALL2`), plus a wall-run course in the sandbox.

## Why it extends `quake-movement`

The pilot kit needs what this module already has: ground friction and acceleration, coyote time and jump buffer,
crouch slide, the post-jump lurch window, the wall-probe callback and the mantle in `qm_traversal.h`. A separate module
would have copied all of it and hosts would have had to hand velocity back and forth between two solvers.

- `core/qm_pilot.h`: new mechanics (attach, wall movement, wall jump, double jump, camera lean). Private to `qm_physics.c`.
- `core/qm_physics.h/.c`: new parameters and state. Every new parameter is inert at 0, so the other presets do not change.
  The preset sits after `CUSTOM` so preset numbers in saved settings keep their meaning.
- `core/test_qm_pilot.c`: unit tests, including 30/60/120/240 Hz.
- `sandbox/tests/pilot_movement_test.cpp`: the real sandbox and collision world, including a scripted run of the course.

## Units

Source engine units are inches: **1 unit = 0.0254 m**. The preset writes game numbers as `QM_HU(420.0f)`, so code and
table can be compared directly. Example: 420 units/s = 10.67 m/s.

## Values

**G** = read from the game's own data (player settings, console-variable defaults and startup configuration, or
behaviour observed in the client binary) in a local Titanfall 2 install, multiplayer pilot.
**T** = tuned here, not a game value. No value below comes from public documentation. No game files, scripts or code are
included in this repo; the behaviour is reimplemented.

| Mechanic | Value | Source |
| --- | --- | --- |
| Walk / sprint / crouch speed | 173.5 / 260 / 80 u/s | G |
| Ground acceleration, friction, stop speed | 2500 u/s², 4, 100 u/s | G |
| Gravity | 750 × 0.80 = 600 u/s² | G |
| Jump and double jump launch | 300 u/s = sqrt(2 · 750 · 60 u height) | G |
| Late jump grace | 0.20 s | G |
| Early jump buffer | 0.10 s | T |
| Air acceleration, air speed cap | 500 u/s², 60 u/s | G |
| Extra air acceleration past the cap | 2 | G value; bends the path only |
| Lurch: window, full part, strength, limit | 0.5 s, 0.2 s, 0.7, 0.7 × sprint | G |
| Double jump redirect | 180 u/s toward input | G |
| Double jump while rising fast | adds 25 % of the jump height | G |
| Slide: start, stop speed | 200, 125 u/s | G |
| Slide: boost, boost cap, cooldown | 150 u/s, 400 u/s, 2 s between slide starts | G |
| Slide: decay | 50 u/s² and × 0.7 per second | G |
| Slide: braking | 400 u/s² | G |
| Slide: letting go of crouch above 350 u/s keeps braking in the slide | 350 u/s | G value, use inferred |
| Slide: steering | 50 u/s² | G |
| Slide jump: launch, minimum speed | 273.9 u/s (50 u height), 350 u/s | G |
| Slide jump inside 0.4 s returns the boost | 0.4 s | G |
| Crouch slide from a walk, no boost | from 160 u/s | T (the game needs 200) |
| Slide slope acceleration, ceiling | gravity along the slope, 17 m/s | T |
| Wall reach | 13 u | G |
| Wall attach: minimum speed along the wall, time off the ground | 1.5 m/s, 0.08 s | T |
| Wall speed cap forward / backward | 420 / 50 u/s | G |
| Wall acceleration, friction | 1500 u/s², 4 | G (settles at 375 u/s) |
| Wall climb: cap, acceleration, automatic share | 225 u/s, 360 u/s², 0.65 | G |
| Contact lift | up to 250 u/s | G |
| Gravity fade-in on the wall | 0.7 s | G |
| Time limit, slip start, slip fade, idle slip | 1.75 s, 1.5 s, 1.0 s, 0.7 | G |
| Letting go: push, steer-away amount and time | 70 u/s, 0.7, 0.05 s | G |
| Same wall, sharpest corner (cosines) | 0.9, 0.8 | G |
| Wall-top climb braking | 3000 u/s² | G |
| Wall jump: out, up, toward input | 205, 230, 80 u/s | G |
| Wall jump grace after a run ends (`wall_coyote_sec`) | 0.2 s | T |
| Wall repel after a jump | 0.2 s | G (the game then fades it to 0.4 s) |
| Camera lean: angle, rate, lead time | 15°, 6 /s, 0.25 s | G |
| Slide camera lean: angle, speed range, ease in and out | 15°, 125 to 400 u/s, 5 /s in and 2.5 /s out | G |
| Mantle: height | 80 u | G |
| Mantle: facing angle, speed along the wall | any speed up to 20° off square, then 12 m/s falling to 3 m/s at 35° | T (the game allows 50°) |
| Mantle: extra squareness needed during a wall run, push angle | 5°, 66° | T |
| Mantle: climb speed, pull time | 5 m/s, 0.25 s | T |

**Slide boost without a cooldown (host option):** the presets keep the 2 s cooldown. `slide_no_cooldown = 1` lets every fresh slide boost instead: a new crouch press or a real landing, never a held crouch or a bump. A boost taken inside the 2 s may not lift the speed past one boost on top of a sprint, or past the boost cap if that is lower. The sandbox switches this on by default (**Slide Boost** in the `Quake Move` tab).

## How it behaves

**Attach.** In the air, not crouched, moving or pushing into a wall within reach that is upright (within about 20°) and
tall enough to be found at two heights. Any approach angle works. The part of the velocity going into the wall is lost and
upward speed is lifted. Attaching restores the double jump.

**Run.** Forward input along the wall also climbs a little. Friction acts on the whole velocity, so entries above the cap
bleed off quickly. Gravity fades in, so a run rises, levels and sinks. Gentle curves are followed.

**Leave.** Jump; run out of time; steer away; crouch; or reach the end. Timing out, steering away and crouching nudge the
player off, and the next wall gives no lift until a jump or a landing.

**Late wall jump.** For 0.2 s after a run ends without a jump, jump still performs the wall jump the player would have had
on the wall and keeps the double jump. Jumping, landing, a new wall, `leave_wall` or a mantle ends the window.

**Re-attach.** A wall facing the same way as the last one is only accepted from below the height where it was left. A wall
facing another way is free, which is what makes chaining work.

**Speed.** Each wall jump adds 80 u/s toward the input. Short contacts keep more of it: jumping between walls 3.6 m apart
after 0.2 s settles at about 12.1 m/s along the wall, against 9.5 m/s for one long run.

**Wall run or mantle.** The view decides. Looking within 20° of straight at the wall while pushing forward mantles as soon
as the lip is within 80 u of the feet, whatever the sideways speed and even during a wall run. From 20° to 35° less and less
sideways speed is allowed, and beyond 35° it is always a wall run. A run that has started needs the view 5° squarer, so the
choice does not flicker. The game's 50° took every 45° approach here.

**Slide camera.** The camera is level when looking along the slide and leans up to 15° when looking across it, toward the
side the player looks. It follows the slide's direction and speed, not the stick, and eases in over 0.2 s and out over 0.4 s.

**Slides.** A sprint slide gets the boost. Below 200 u/s a crouch slide starts without one and leaves it ready. Landing
with crouch held slides at landing speed. Slide jumps keep their speed.

### Grapple

The pilot grapple is a mode of `mods/grapple` (`GR_PRESET_TITANFALL2`, `GR_SOLVER_REEL`). It only changes the velocity, so
wall runs, double jumps, slides and mantles keep working while attached.

| Setting | Value | Source |
| --- | --- | --- |
| Range, extra length before it lets go, closest hook | 1100, 50, 33 u | G |
| Hook speed out, back after a miss, back after letting go | 3000, 6000, 3000 u/s | G |
| Delay between the hit and the pull | 0.2 s | G |
| Pull start: closing speed | adds 350 u/s, up to 50 u/s | G |
| Pull start: upward speed kept, hop off the floor | 0.4, 50 u/s | G |
| Pull speed, build-up time, acceleration | 50 to 800 u/s, 1.5 s, 1000 u/s² | G |
| Sideways damping, except falling and speed along the view | 425 u/s² | G |
| Pull aims above the hook | 25 u | G |
| Gravity while pulled; when steering away or pushing below the hook | 0.25, up to 0.7 | G |
| Gravity when the hook is well below (cosine 0.8) | normal | G |
| Air control while pulled: speed, acceleration | 420 u/s, 650 u/s² | G |
| Lets go near the hook | 33 u, up to 50 u at speed | G |
| Upward boost on arrival; when flying past | 300, 200 u/s | G |
| Lets go when moving away faster than | 500 u/s | G |
| Lets go below 250 u/s for | 1.5 s in the air, 1.2 s on a wall, 0.7 s on the ground | G |
| Speed lost on letting go, never below | 300, 460 u/s | G |
| Power: full, per use, refill, wait after a use | 100, 50, 3 /s, 3 s | G |
| Two uses when full, one back about 20 s after the last (*Recharge Time* 1; the sandbox starts at 0, unlimited) | from the power values | inferred |
| Blocked rope lets go after | 0.35 s | T (the game bends the rope around corners) |
| Hook direction away from the wall that ends a wall run | cosine 0.15 | T |
| Arriving at the hook ends a wall run | | T |

Fire at a surface in range. The pull builds up speed, and looking past the hook swings that way. Press again or crouch to
let go. Jumping on the rope is a normal double jump and does not let go. A hook further along the same wall keeps the wall
run; one in the open pulls the player off it. Reaching a ledge hops up, and holding forward mantles it. A miss costs nothing.

### Known differences from the game

- The view pitch does not steer the wall run up or down; pushing into the wall climbs instead.
- Walls must be within about 20° of vertical. The game also accepts surfaces that slope away more.
- After a wall jump, the repel is a plain 0.2 s block on the same wall instead of a soft push.
- The grapple rope does not wrap around corners, and grappling other players, titans and pickups is left out.
- Hanging on a wall while aiming, stim, phase shift and titans are left out.
- `Wall Run Enabled` can be switched on in other presets from the tuning panel; it is off by default.

## Host notes

1. Pass `wall_probe`, as for wall bounce. It is called at 0.45 m above and below the usual probe height.
2. Set `sprint_held`. Pass the real crouch button while sliding, not the capsule state, or a release is never seen.
3. While `wall_running`, `wall_jumped` or `air_jumped` is set, do not snap the character to the floor.
4. Roll the camera by `view_roll_deg` (positive = clockwise). Keep the aim direction unrolled.
5. Clear `wall_running` and `wall_coyote_timer` when something else takes over the player, such as a mantle. Clear the
   timer when a grapple attaches.
6. Grapple: call `gr_step` first and copy its velocity when `vel_modified` is set, then run `qm_step`. While `gr_is_reeling`,
   use gravity × `gravity_frac` and the `reel_air_*` air control. Set `leave_wall` when the hook pulls off a wall, and
   `on_ground = 0` on `release_ground`. Call `gr_cancel` when a mantle starts.

## Sandbox

This is the sandbox's default movement: a fresh start and **Reset All Defaults** both lead here, while a saved preset is
kept. To come back from another preset, choose **Titanfall 2** under **Tab > Quake Move > Preset**, or press **Pilot Course** / **Pilot Yard** in the Sandbox tab.
From the command line: `--teleport pilot`, `--teleport pilot_yard`, `--preset titanfall2`.

| Action | Keyboard / mouse | Gamepad | Touch |
| --- | --- | --- | --- |
| Move; hold toward or along a wall to run it | W A S D | Left stick | Left thumb |
| Jump, double jump, wall jump | Space | A / Cross | Jump |
| Slide, drop off a wall | Ctrl or C | B / Circle or R3 | Crouch (tap on, tap off; can be set to Hold) |
| Sprint (automatic by default) | Shift | L3 | automatic |
| Mantle | look at the ledge and hold forward in the air | same | same |
| Grapple; press again or crouch to let go | Q, F or Mouse 4 | LB / L1 | Grapple |
| Reset | R | | |

**Pilot Course**: slide ramp, a single wall over a 20 m gap, a left-right-left chain over 32 m, a climb between two walls
with a mantle, and a double-jump gap. **Pilot Yard**: a 60 m parallel pair 4.4 m apart, a round tower, a slide hill,
and a grapple line to the right of the pair: three beams to swing under and a 14 m block to pull up and mantle.
The existing wall-bounce corridor (6 m wide, 5.5 m tall) is short on height for a chain, so these are new.

Tunables are under **Quake Move**: *Wall Run & Wall Jump* and *Double Jump, Sprint & Mantle*. Like the other movement
sliders they reset with the preset; the preset choice, *Camera Tilt* and *Slide Camera Tilt* are saved.

**Grapple** (under the preset in *Quake Move*, and in the Sandbox tab) switches the grapple off for Titanfall 2 and both Apex presets. It is on
by default, saved, and nothing but the player changes it. While it is off, `F` switches to the FPV drone again, and L1 switches
Force Original Aim. Under *Grapple (Titanfall 2)*, *Recharge Time* is 0 by default: unlimited uses. 1 is the real game's cooldown. *Hold to Grapple* lets go with the
button. The ring around the crosshair turns green in range; with a cooldown, the dots under it are the uses left. Saves from when 1 was the default
are moved to 0 once.
