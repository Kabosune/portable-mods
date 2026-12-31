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
- `QM_PRESET_TITANFALL2_CLASSIC` (`titanfall2_classic`) is our first port, bit for bit: mostly the same numbers under formulas of
  our own. It is there to compare with, and is not an older version of the game.
- `core/test_qm_pilot_game.c`: unit tests for the game's rules and for looking around, at 30/60/120/240 Hz.
- `core/test_qm_any_slide.c`: slides in any direction, for Titanfall 2 and Apex.
- `core/test_qm_pilot.c`: the same for our first port. Both use the small world in `core/test_pilot_world.h`.
- `sandbox/tests/pilot_movement_test.cpp`: the real sandbox and collision world, including a scripted run of the course.

## Units

Source engine units are inches: **1 unit = 0.0254 m**. The preset writes game numbers as `QM_HU(420.0f)`, so code and
table can be compared directly. Example: 420 units/s = 10.67 m/s.

## Values

**G** = read from a local, multiplayer Titanfall 2 install: player settings, console-variable defaults, startup configuration, and
the formulas, conditions and order of steps in the compiled client movement code. It was only read, never run or measured.
**T** = tuned here, not a game value. No value below comes from public documentation. No game files, scripts or code are
included in this repo; the behaviour is reimplemented from a plain-language description.

| Mechanic | Value | Source |
| --- | --- | --- |
| Walk / sprint / crouch speed | 173.5 / 260 / 80 u/s | G |
| Ground acceleration | 2500 u/s² | G |
| Ground braking: constant, only on speed the input does not ask for | 1500 u/s² (0.6 × acceleration). The friction and stop speed settings are not used by pilots | G |
| Half pushed stick | length L counts as L · (2 − L), done by the host on the ground | G |
| Gravity | 750 × 0.80 = 600 u/s² | G |
| Jump and double jump launch | 300 u/s = sqrt(2 · 750 · 60 u height) | G |
| Gravity order | half before the move, half after, one more half on the tick of a jump | G |
| Late jump grace | 0.20 s; the launch is added to the falling speed | G |
| Early jump buffer | none | G |
| Jump within 0.1 s of landing | 0.75 of the height; above 450 u/s it costs 12 u/s | G |
| Jump while pushing into a touched wall | 30 u/s towards it, so a wall run or mantle can follow | G; what it is for is inferred |
| Air acceleration, air speed cap | 500 u/s², 60 u/s | G |
| Extra air acceleration past the cap | 2 | G value; bends the path only |
| Lurch: after air acceleration; window, full part, strength, limit | 0.5 s, 0.2 s, 0.7, 0.7 × sprint | G |
| Double jump redirect | 180 u/s toward input | G |
| Double jump while rising fast | adds 25 % of the jump height | G |
| Slide: start, stop speed | 200, 125 u/s | G |
| Slide: boost, boost cap, cooldown | 150 u/s, 400 u/s, 2 s between slide starts | G |
| Slide: decay | 50 u/s² and × 0.7 per second | G |
| Slide: braking | 400 u/s² | G |
| Slide: letting go of crouch above 350 u/s keeps braking in the slide | 350 u/s | G |
| Slide: start | on the crouch press with the stick within about 53° of the view, or on any crouched landing | G |
| Slide: steering | 50 u/s², sideways and backward only; forward does nothing | G |
| Slide jump: launch, minimum speed | 273.9 u/s (50 u height), 350 u/s | G |
| Slide jump inside 0.4 s returns the boost | 0.4 s | G |
| Slide on a slope | 600 · sin · cos of the slope, no ceiling (20° settles near 400 u/s, 30° near 590) | G |
| Wall contact | the body has to touch the wall while moving into it. No input, speed, height or air time needed | G; the 4 cm contact gap is T |
| Wall probes: height above the feet, reach | 0 to 32 u and 36 to 68 u, 13 u | G (boxes there, rays here) |
| Wall slant, as normal z | −0.35 (leaning over) to 0.70 (leaning away) | G |
| Wall direction | forward follows the view in the wall plane, pitch included; more than 45.6° off the wall line it climbs, or descends when facing away | G |
| Wall climb: cap, acceleration, automatic share | 225 u/s, 360 u/s², 0.65 of the forward input | G |
| Level view with forward held | 0.838 along the wall, 0.545 up: settles at 352 u/s | G |
| Wall speed cap: forward, or when the push is more than 127° from the view | 420, 50 u/s | G |
| Wall acceleration, friction | 1500 u/s², 4 on the whole velocity; neither push may raise the total past its own cap | G |
| Contact lift | tops the speed up the wall up to 250 u/s: falling at 300 becomes 50, not 0 | G |
| Gravity fade-in on the wall | linear over 0.7 s; at once on a weak run | G |
| Weak run: no lift, full gravity | after falling off a wall, walking off an edge, or going back to the same wall; any jump clears it | G |
| Time limit, slip start, slip fade, idle slip | 1.75 s, 1.5 s, 1.0 s, 0.7. Slip takes from the climb push and from friction while falling | G |
| Run ends by time, steering away (0.7 for 0.05 s), crouch or the end of the wall | always 70 u/s off the wall and weak | G |
| Same wall, sharpest corner (cosines) | 0.9, 0.8 | G |
| Same wall again | only below the height where the last run **started** | G |
| Wall-top climb braking | 3000 u/s² once the wall ends 16 u above the feet | G (we apply it every tick) |
| Wall jump: out, up, toward input | 205, 230, 80 u/s; always the full height, also off a weak run | G |
| Late wall jump (`wall_coyote_sec`) | 0.2 s after a run ends, not after crouching off. It adds to the 70 u/s shove | G |
| Wall repel after a jump | none: the code is there but nothing was found that uses it | G, likely |
| Camera lean: angle, rate, lead time | 15°, 6 /s, 0.25 s | G |
| Slide camera lean: angle, speed range, ease in and out | 15°, 125 to 400 u/s, 5 /s in and 2.5 /s out | G |
| Mantle: height | 80 u; one of 80, 66.5, 34.5, 26.5, 16.5 u is tried every 60th of a second | G (the rhythm is likely) |
| Mantle: view and input, both to straight at the wall | 50°; view 45° and at most 100 u/s into the wall during a run | G |
| Mantle: reach along the view, forward input | 4.5 u or one tick of travel, 0.3 | G |
| Mantle: length by ledge height | 80 u 1.11 s, 70 u 1.0 s, 60 u 0.90 s, 40 u 0.44 s, 20 u 0.29 s | G |
| Mantle: path | straight up, then straight forward | T (the game plays an animation we did not read) |
| Mantle: speed afterwards | walk, sprint or crouch speed toward the input, or 0. The entry speed is gone | G |
| Mantle: wait after a start, after giving up | 0.25, 0.5 s | G |
| Mantle: wall run first (default, `wall_run_first`) | on top of the above: any speed up to 20° off square, then 12 m/s falling to 3 m/s at 35° | T |

**Slide boost without a cooldown (host option):** the presets keep the 2 s cooldown. `slide_no_cooldown = 1` lets every fresh slide boost instead: a new crouch press or a real landing, never a held crouch or a bump. A boost taken inside the 2 s may not lift the speed past one boost on top of a sprint, or past the boost cap if that is lower. The sandbox switches this on by default (**Slide Boost** in the `Quake Move` tab).

## How it behaves

**Attach.** In the air, touch a wall while moving into it. That is all it takes: a wall next to the player is not grabbed, a
brushed one is, with or without input. Speed into the wall is lost, upward speed is lifted, and the double jump comes back.
Someone who walks off an edge without jumping gets no lift. Holding crouch touches it and drops off at once, unless `wall_run_crouch_hold` is set.

**Run.** Forward goes where the player looks, up or down the wall too. A level view rises first and then sinks as gravity fades
in; about 30° down runs flat and fastest; looking further up costs speed. Facing the wall climbs straight up.
Friction acts on the whole velocity, so entries above the cap bleed off quickly. Gentle curves are followed.

**Leave.** Jump; run out of time; steer away; crouch; or reach the end. All but the jump shove the player off, and the next wall
gives no lift until a jump.

**Why looking back stops a run.** Not because of the 50 u/s cap: that one is for the back key. Forward follows the view, so once
the view is turned past about 135° it pushes back along the wall at 1500 u/s² on top of friction, and the run stops in about
0.2 s. Between 45° and 135° there is no push along the wall at all, and looking away from it steers the player off after 0.05 s.

**Looking around (`wall_run_free_look`, host option, off by default).** Each held move key keeps the direction it had when it pushed
best along the run, and the view is free. So:

- A key that stays held never brakes, drops the player or changes the path, whichever way the view turns, and turns with the wall on
  curves. The speed cap, time limit, gravity and slip are the same.
- A key pressed anew counts from the view of that moment. Looking back, the back key carries on along the run, forward turns it
  round, and the key away from the wall lets go. Jump and crouch work as always.
- A wall jump, double jump or air control with the same key still held goes on along the run until the view is back within 45°,
  the key is let go, or the player lands. After that the keys follow the view again.
- Looking up and down still steers while the view is within 30° of the run, and fades out by 60°.
- Turning past the wall near its top is not a mantle. Press forward again while facing it for one.

**Slower while looking back (`wall_run_look_back_speed`, our own addition, not the game's).** A share of the run's speed from 0.1 to 1;
1 is the default and changes nothing. It only works with `wall_run_free_look`. The angle between the view and the run is measured
from above, so looking up or down does not count: full speed up to 45°, easing down to the share when looking straight back.
The speed changes at the pace of the wall's friction (`wall_run_friction`, 4 per second: 87% of the way after half a second), extra
speed brought into the run included. Height, time limit and every way of leaving the wall are those of the run at full speed. A
wall jump or double jump starts from the speed the player really has, and nothing more is taken in the air.

**Crouch Kick.** Under Titanfall 2 → Movement → Wall Running, enabled by default. Send fresh
`crouch_pressed` and `jump_pressed` together on one physics step. The sandbox splits a known jump-first
pair over two steps. A held or latched crouch alone still gives the wall bump. A successful kick sets
`wall_jumped` and `crouch_kicked` for one step and keeps the double jump. The TF2SR glossary describes
the combination. We model it as the existing 70 u/s outward shove followed by a wall jump. The first
25 ms (ticks 1–3 at 120 Hz) are a tuning estimate, not a verified game constant.

The sandbox teaches it in a lesson (`sandbox/src/lesson_titanfall.cpp`, `--lesson crouch-kick`). Its demos are scripted
inputs on this same core. At 120 Hz, from 12.3 m/s at the wall: together 15.3, jump first 14.6, crouch first 11.7,
too late (83 ms) 11.9, crouch already held 12.1 m/s.

**Wall Run While Crouching (`wall_run_crouch_hold`, our own addition, not the game's; 0 = off by default).** Off, any crouch on a
wall lets go, as above. At 1:

- Crouch held since before the contact, by at least one step, catches the wall and runs on it. Speed, height, time limit, gravity and
  the late wall jump are those of a standing run. Letting go of crouch keeps the run.
- A new press on the wall, or on the step of the contact, still lets go with the usual shove and no late wall jump. While that press
  stays held it does not catch the same wall again, but another wall counts.
- Crouch and jump pressed together give the same crouch kick, once. Jump with crouch already held is a normal wall jump.
- The host keeps the crouched body and camera on the wall, so the feet do not move and nothing changes at the landing: crouch
  held to the ground lands in a slide.

A toggled crouch counts as held; the next press lets go and stands up, and a wall jump ends it like any jump. It is in the Wall Running
list of every preset, since they share the wall run. Parkour courses and the lessons use
their own fixed movement and leave it off.

**Crouched edge boost.** With Crouch Kick on, the same fresh pair also works on the step when an
active run first loses wall support. This uses the normal wall probe at the current position. A jump
during grace already keeps the shove and cannot get another. On a wall jump, `wall_boost` identifies
an edge exit or a timed/steered exit. Sharp turns without a shove count as neither.

Lesson `edge-boost`, speed away from the wall: 7.0 m/s with a jump inside the 0.2 s after the edge, crouch or not, 5.2 with a jump
before it. A jump later than that, or a crouch before the jump, is a double jump. The speed over the ground hardly differs (11.9
and 12.1 m/s at 120 Hz), because the player's round body catches on the wall's last corner and loses about 1 m/s along the wall
(1.8 at 60 Hz, 0.3 at 240 Hz). That is our collision, not a rule of the game.

**Kick timing.** The jump impulse is the same on later ticks. Above wall speed each tick of friction
reduces the speed carried into the kick. A slower approach can gain speed by running a little longer.

**Movement Feedback.** The switch at the top of Titanfall 2 → Movement starts on. A saved "off" from
before that became the default is switched on once. It is hidden during a lesson,
which has its own words for the same things.
The sandbox reads `wall_contact_tick` (1 on attachment), highlights the first tick in gold and calls
the first five default ticks wall kicks. The label window is an estimate and does not change the impulse.
For a slidehop it checks for a crouched ground jump in the landing hop window. The signed m/s value is
the horizontal speed change across the jump step, scaled like the speedometer, before blasts and collision.
An earlier exit shove is already in the starting speed for a late jump.

Lesson `slide-hop`, landing at 12.0 m/s, speed on the jump at 120 Hz: crouched and 42 ms after landing 11.5, crouched and 608 ms
after 9.0, standing and 67 ms after 9.8 m/s.

**Late wall jump.** For 0.2 s after a run ends without a jump, jump still performs a wall jump and keeps the double jump.
Jumping, landing, a new wall, `leave_wall` or a mantle ends the window.

**Re-attach.** A wall facing the same way as the last one is only accepted from below the height where that run started. A wall
facing another way is free, which is what makes chaining work.

Lesson `wall-chain`, from 9.5 m/s at 120 Hz: two walls with short runs 12.0 m/s, one wall until the time limit 9.0, steering back
to the same wall 4.5. A wall brings any level run to about 8.9 m/s within 0.1 s, and a jump adds the same on top at any time
before the limit. So a long run costs the time spent at that pace, not a little more with every moment. The lesson's 0.5 s per
wall is our advice.

**Speed.** Each wall jump adds 80 u/s toward the input. Short contacts keep more of it: jumping between walls 3.6 m apart
after 0.2 s settles at about 10.8 m/s along the wall, against 8.9 m/s for one run with a level view (the original port attempt: 12.1
and 9.5 m/s).

**Wall run or mantle.** The mantle is tried first every tick. By the game's rules it wins whenever view and input are within 50° of
straight at a wall whose top is within reach, so a 45° approach just under a wall top always mantles. We looked for a further
condition and there is none, only the short reach and the one height per tick. In the sandbox that takes many wall runs, so the
default keeps our limit on top: facing the wall within 20° mantles at any sideways speed, from 20° to 35° less and less speed is
allowed, and beyond that it is a wall run. **Near a Wall Top: Like the game** switches to the exact rule.

**During a mantle.** Letting go before 40 % (30 % for the highest ledges) or pulling back drops off. Jump without pushing at the
wall kicks off it, or jumps on from the top.

**Slide camera.** The camera is level when looking along the slide and leans up to 15° when looking across it, toward the
side the player looks. It follows the slide's direction and speed, not the stick, and eases in over 0.2 s and out over 0.4 s.

**Slides.** A sprint slide gets the boost. Walking is too slow to slide. Landing with crouch held slides at landing speed in any
direction. Holding forward does not make a slide longer; slopes steeper than about 9° do. Slide jumps keep their speed.

**Slide in any direction (`slide_any_direction`, our own addition, not the game's; 0 = off by default).** At 1:

- A crouch press slides whichever way the player moves, with the normal boost, boost cap and cooldown. 90% of `max_speed` is enough
  (156 u/s), so running backwards or sideways (173 u/s) starts one. That goes for forward too: a full walk without sprint can slide.
- Standing, creeping, crouch-walking and pulling against the way you move just crouch.
- In every slide, a held key keeps the direction it had when the slide began, so turning the view neither steers nor brakes. A key
  pressed anew goes by the view of that moment: against the slide it brakes, to the side it steers. A half pushed stick axis counts
  from a tenth of the way.
- After a slide jump a held key keeps its direction too, until the view is back within 45°, the key is let go, or the player lands
  without sliding on. On foot and on a wall the keys follow the view as always.
- Landings, slopes, slide jumps, letting go of crouch and the camera lean are unchanged. The lean is level when looking straight
  back along the slide too.

It needs `slide_game_rules`, so only the Titanfall 2 and Apex presets read it. Deadlock, Custom and our two first ports already
slide in any direction (the first Titanfall 2 port without a boost below 200 u/s); Quake and Half-Life have no slide.

Speeds on flat ground, the same backwards, sideways and diagonally: 173 u/s before, 322 after the boost, 247 after half a second.
1.5 s down a 20° slope from 220 u/s: 383 u/s, forwards or backwards.

### Grapple

The pilot grapple is a mode of `mods/grapple` (`GR_PRESET_TITANFALL2`, `GR_SOLVER_REEL`). It only changes the velocity, so
wall runs, double jumps, slides and mantles keep working while attached.

The extracted `mp_ability_grapple.nut` script hands the shot direction to the game.
It does not specify how the two bodies move. Titanfall 2 program settings describe
`grapple_decelMeleeStrength` (1) as bringing a melee target toward the player,
`grapple_autoMeleeConvergeTime` (1 s) as a relative velocity adjustment and
`grapple_initialImpulseOffGround_human_npc` (150 u/s) as a separate launch setting.
These clues do not establish the exact forces or which enemies get them.

In the sandbox the duel bot stands for a pilot and the dummies for light infantry.
Both come toward the player as the player reels in. The walking armoured target
stands for a Titan and the practice boxes for moving fixtures. They keep their
paths and pull the player. This mapping, the braking and the target response
are estimates shared with Apex. See [the host interface](../grapple/PORTING.md).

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

Lesson `slingshot`, a 24 m approach at 6.6 m/s to a bar 12 m up, at 120 Hz: looking level ahead and letting go under the bar leaves
at 14.1 m/s (20.5 on the rope), 258 ms later at 11.6, and looking at the hook ends at the bar with 9.2 m/s. Letting go takes 300 u/s but
never below 460, so short swings all leave at 11.7 m/s. The lesson's 150 ms either side of the bar are our estimate.

### Stim

The pilot's other skill here: `core/qm_stim.h`, a small module of its own. `qm_physics` does not know it. The host gives `qm_step` a
copy of the values that `qm_stim_apply` has made faster, so nothing changes for a host or a preset that does not use it.

Sources: **files** = the game's weapon settings, **script** = its scripts, **program** = the compiled movement code, **inferred** =
follows from those but was not found written down. Nothing was measured in the running game.

| What | Value | Source |
| --- | --- | --- |
| Speed limits: walk, sprint, crouch, air steering, wall run along, back and up | × 1.8 (1 + 2 × 0.4) | script (0.4), program (formula) |
| Push along a wall | 1500 → 2700 u/s² | program |
| Most speed one lurch can turn | × 1.8 | program |
| Speed out of a mantle | × 1.8 | program |
| Loss of speed in a slide | keeps 0.78 per second instead of 0.70 | program |
| Not changed: ground and air acceleration, braking, slide start, boost and its limit, wall friction, upward push on a wall | | program |
| Not changed: jumps, wall jumps, gravity, time on a wall | | inferred |
| Speed added at the moment of use | none | script, program |
| Length of the effect | 3 s (2 s in the campaign) | files |
| Length of the speed | 3.5 s, the last 0.25 s of it easing out along half a cosine | script (times), program (shape) |
| Two at once | the stronger one counts, they do not add up | program |
| Recharge | 25 s, starting when the 3 s are over, so 28 s from use to use; one use in stock | files, program (order) |
| Healing while it works | 120 health/s of 100, not until 2 s after the last damage. Without Stim: 60/s after 5 s | script |
| Shooting, sprinting, sliding, wall running while using it | all go on, no animation of the hands | files |
| Field of view | not changed | script, program |

Speeds on flat ground and walls: sprint 6.60 → 11.89 m/s, run 4.41 → 7.93, crouch 2.03 → 3.66, air steering 1.52 → 2.74, wall run
9.5 → 17.1 m/s, where the push and the friction of the wall balance. A running start is above the limit of the slide boost, so a slide with Stim
starts without the boost.

Ours: healing runs evenly, where the game heals in steps of a tenth of a second. One use gives back at most 100 health, a setting;
the game has no such limit, which only matters when you are hit again in between. Using it again while it works (only possible
without a recharge) starts the time over. The game refuses to climb into one kind of window while it works; that is left out. The game's normal
healing without Stim is left out too.

### Known differences from the game

- Near a wall top the default prefers the wall run (see above).
- The mantle's path is two straight lines; only its length, limits and exit speed are the game's. Give-ups drop at once instead of
  climbing back down, and hanging from a ledge with open space under it is left out.
- A wall that curves turns the run at once; the game turns it by at most 172° per second.
- Stepping up while sliding costs no speed (the game takes 10 u/s per unit of height), and speed on a slope is measured level.
- Walls are found with rays instead of boxes, so a run ends up to 16 u earlier at a wall's end.
- The 30 u/s towards a touched wall are added to ground and late jumps only; the game adds them to double jumps as well.
- The slide boost has no cooldown, the grapple is unlimited and sprint is automatic by default in the sandbox. These are choices.
- The rope does not wrap around corners. The sandbox has no pickup grappling, automatic melee on release or grapple damage. It tracks body yaw and translation without following animated limbs.
- Hanging on a wall while aiming, phase shift and titans are left out.
- `Wall Run Enabled` can be switched on in other presets from the tuning panel; it is off by default.

The Apex preset uses `slide_game_rules`, `coyote_keep_fall`, `tap_strafe_after_accel`, `gravity_half_steps` and `jump_wall_push`
too (see [APEX_INTEGRATION.md](APEX_INTEGRATION.md)). They are separate switches, off at 0.

## Host notes

1. Pass `wall_probe`, as for wall bounce, and `cam_pitch_rad` (positive = up). The game's rules expect the probe origin 0.95 m above the
   feet and call it at heights from the feet to 1.8 m. Report walls that lean away up to a normal z of 0.7.
2. Set `sprint_held`. Pass the real crouch button while sliding, not the capsule state, or a release is never seen.
3. While `wall_running`, `wall_jumped` or `air_jumped` is set, do not snap the character to the floor.
4. Roll the camera by `view_roll_deg` (positive = clockwise). Keep the aim direction unrolled.
5. Clear `wall_running` and `wall_coyote_timer` when something else takes over the player, such as a mantle. Clear the
   timer when a grapple attaches.
6. After moving the player by other means (mantle, teleport), set `last_vel` to the new velocity, or the speed from before can count
   as touching a wall.
7. Grapple: call `gr_step` first and copy its velocity when `vel_modified` is set, then run `qm_step`. While `gr_is_reeling`,
   use gravity × `gravity_frac` and the `reel_air_*` air control. Set `leave_wall` when the hook pulls off a wall, and
   `on_ground = 0` on `release_ground`. Call `gr_cancel` when a mantle starts.

8. Stim: call `qm_stim_step` once per tick before the movement, with the skill button's press and the health the player is missing,
   and add the health it returns. Copy your `qm_params_t`, run `qm_stim_apply` on the copy and use it for `qm_step` and mantles of that
   tick. Call `qm_stim_damaged` on every hit, `qm_stim_stop` on death and `qm_stim_init` on respawn, teleport and reset. `qm_stim_view`
   (1 to 0) is for a screen effect, `qm_stim_charge` for the recharge display, and `started`, `ended`, `ready` and `denied` for sounds.
   A host without health passes 0.

## Sandbox

This is the sandbox's default movement: a fresh start and **Reset All Defaults** both lead here, while a saved preset is
kept. To come back from another preset, choose **Titanfall 2** under **Tab > Quake Move > Preset**, or press **Pilot Course** / **Pilot Yard** under **Titanfall 2 > Courses**.
Everything of Titanfall 2 is in the **Titanfall 2** tab. **Movement Values** under **Movement > Advanced** switches between *Like the game* (default) and *Original port attempt*, our first try, made before we studied how the game works. It is saved. While the attempt is chosen, a line at the top of the tab says so, with a button back.
From the command line: `--teleport pilot`, `--teleport pilot_yard`, `--preset titanfall2`, `--preset titanfall2_classic`.

| Action | Keyboard / mouse | Gamepad | Touch |
| --- | --- | --- | --- |
| Move; hold toward or along a wall to run it | W A S D | Left stick | Left thumb |
| Jump, double jump, wall jump | Space | A / Cross | Jump |
| Slide, drop off a wall | Ctrl or C (hold) | B / Circle (hold) or R3 (toggle); Toggle or Hold can be chosen per button | Crouch (tap on, tap off; can be set to Hold) |
| Sprint (automatic by default) | Shift | L3 | automatic |
| Mantle | look at the ledge and hold forward in the air | same | same |
| Skill: grapple (press again or crouch to let go) or Stim | Q, F or Mouse 4 | LB / L1 | Grapple / Stim |
| Reset | R | | |

**Pilot Course**: slide ramp, a single wall over a 20 m gap, a left-right-left chain over 32 m, a climb between two walls
with a mantle, and a double-jump gap. **Pilot Yard**: a 60 m parallel pair 4.4 m apart, a round tower, a slide hill,
and a grapple line to the right of the pair: three beams to swing under and a 14 m block to pull up and mantle.
The existing wall-bounce corridor (6 m wide, 5.5 m tall) is short on height for a chain, so these are new.

All values are on that tab's *Movement* page, in groups from *Wall Running* to *Camera & HUD*, and all are saved, separately for each preset.
**Look Around While Wall Running** (off by default) is at the top of the tab. While it is on, **Speed While Looking Back** (10 to 100%, default 100%) is below it. **Near a Wall
Top** is in the *Mantle* group.

**Grapple** (*Movement* page, *Grapple* group) switches the grapple off for Titanfall 2 and both Apex presets. It is on
by default, saved, and nothing but the player changes it. While it is off, `F` switches to the FPV drone again, and L1 switches
Force Original Aim. *Recharge Time* is 0 by default: unlimited uses. 1 is the real game's cooldown. *Hold to Grapple* lets go with the
button. The ring around the crosshair turns green in range; with a cooldown, the dots under it are the uses left. Saves from when 1 was the default
are moved to 0 once.

**Skill**, near the top of the tab, chooses what the grapple button does: *Grapple* (default) or *Stim*. It is saved, and it only counts
for Titanfall 2 movement; Apex keeps its own grapple. `--skill stim`, or `&skill=stim` in a link, starts with it. Changing it puts the other
skill away at once, also in the middle of a swing.

**Stim** (*Movement* page, *Stim* group): speed, duration, recharge (0 = endless uses), healing, its speed and the view effect, a soft tint at
the edges of the screen (0 = off). The waits and the fade are under *Advanced*. It heals in the 1v1 Duel, the only place where the player
has health. The ring around the crosshair is the time left, then the recharge; the touch button and the Pilot HUD say the same in seconds.
Death, reset, teleport and a change of mode end it and make it ready again. The sounds and the tint are ours.

Best times: the Apex Course keeps a separate best for runs in which Stim worked at any moment (*PB with Stim*). Parkour never uses Stim,
so its bests are not touched. The other courses have no clock.
