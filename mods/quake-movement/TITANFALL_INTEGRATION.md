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
| Wall repel after a jump | 0.2 s | G (the game then fades it to 0.4 s) |
| Camera lean: angle, rate, lead time | 15°, 6 /s, 0.25 s | G |
| Slide camera lean | 15° at 400 u/s | G value; direction and rate T |
| Mantle: height | 80 u | G |
| Mantle: facing and push angle, speed along the wall | 35°, 3 m/s | T (the game allows 50°) |
| Mantle: climb speed, pull time | 5 m/s, 0.25 s | T |

## How it behaves

**Attach.** In the air, not crouched, moving or pushing into a wall within reach that is upright (within about 20°) and
tall enough to be found at two heights. Any approach angle works. The part of the velocity going into the wall is lost and
upward speed is lifted. Attaching restores the double jump.

**Run.** Forward input along the wall also climbs a little. Friction acts on the whole velocity, so entries above the cap
bleed off quickly. Gravity fades in, so a run rises, levels and sinks. Gentle curves are followed.

**Leave.** Jump; run out of time; steer away; crouch; or reach the end. Timing out, steering away and crouching nudge the
player off, and the next wall gives no lift until a jump or a landing.

**Re-attach.** A wall facing the same way as the last one is only accepted from below the height where it was left. A wall
facing another way is free, which is what makes chaining work.

**Speed.** Each wall jump adds 80 u/s toward the input. Short contacts keep more of it: jumping between walls 3.6 m apart
after 0.2 s settles at about 12.1 m/s along the wall, against 9.5 m/s for one long run.

**Wall run or mantle.** Moving along a wall always gives a wall run. A mantle needs all of: looking and pushing within
35° of straight into the wall, moving no faster than 3 m/s along it, and a lip at most 80 u above the feet. Turning to face
the wall during a run therefore mantles once the sideways speed has dropped. The game's 50° took every 45° approach here.

**Slides.** A sprint slide gets the boost. Below 200 u/s a crouch slide starts without one and leaves it ready. Landing
with crouch held slides at landing speed. Slide jumps keep their speed.

### Known differences from the game

- The view pitch does not steer the wall run up or down; pushing into the wall climbs instead.
- Walls must be within about 20° of vertical. The game also accepts surfaces that slope away more.
- After a wall jump, the repel is a plain 0.2 s block on the same wall instead of a soft push.
- Hanging on a wall while aiming, grapple, stim, phase shift and titans are left out.
- `Wall Run Enabled` can be switched on in other presets from the tuning panel; it is off by default.

## Host notes

1. Pass `wall_probe`, as for wall bounce. It is called at 0.45 m above and below the usual probe height.
2. Set `sprint_held`. Pass the real crouch button while sliding, not the capsule state, or a release is never seen.
3. While `wall_running`, `wall_jumped` or `air_jumped` is set, do not snap the character to the floor.
4. Roll the camera by `view_roll_deg` (positive = clockwise). Keep the aim direction unrolled.
5. Clear `wall_running` when something else takes over the player, such as a mantle.

## Sandbox

This is the sandbox's default movement: a fresh start and **Reset All Defaults** both lead here, while a saved preset is
kept. To come back from another preset, choose **Titanfall 2** under **Tab > Quake Move > Preset**, or press **Pilot Course** / **Pilot Yard** in the Sandbox tab.
From the command line: `--teleport pilot`, `--teleport pilot_yard`, `--preset titanfall2`.

| Action | Keyboard / mouse | Gamepad | Touch |
| --- | --- | --- | --- |
| Move; hold toward or along a wall to run it | W A S D | Left stick | Left thumb |
| Jump, double jump, wall jump | Space | A / Cross | Jump |
| Slide, drop off a wall | Ctrl or C | B / Circle or R3 | Crouch |
| Sprint (automatic by default) | Shift | L3 | automatic |
| Mantle | hold forward in the air at a ledge | same | same |
| Reset | R | | |

**Pilot Course**: slide ramp, a single wall over a 20 m gap, a left-right-left chain over 32 m, a climb between two walls
with a mantle, and a double-jump gap. **Pilot Yard**: a 60 m parallel pair 4.4 m apart, a round tower and a slide hill.
The existing wall-bounce corridor (6 m wide, 5.5 m tall) is short on height for a chain, so these are new.

Tunables are under **Quake Move**: *Wall Run & Wall Jump* and *Double Jump, Sprint & Mantle*. Like the other movement
sliders they reset with the preset; the preset choice and the camera tilt are saved.
