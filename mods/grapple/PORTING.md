# Pathfinder on the current Apex movement preset

Use `gr_params_defaults` with Apex Playground or Authentic, then
`gr_params_r5`, then apply user overrides. The sandbox chooses this path for
`QM_PRESET_APEX_LEGENDS` in `SandboxApp::movement_grapple_defaults`. Classic
keeps the original rope. Pilot selects its own reel. The INI bit
`grapple_custom_r5` records the origin of a newly edited profile so changing
a switch does not change solvers on reload. Older custom profiles keep
their original motion. Selecting a named Apex grapple restores the new
defaults. The Grapple switch, scenery-only option, toggle/hold, hitscan,
angle break (180 disables), lurch, timing assist, custom tuning and zero
cooldown remain practice choices. The sandbox starts unlimited.

## Host contract

Rebuild callers and zero-initialize `gr_input_t`. Use metres, seconds, Z up.
Call `gr_step` once per movement tick with actual post-collision velocity,
feet, eye height and camera. Pass the current ground flag and set
`jump_grace` when the host will still accept a late jump. Copy the returned
velocity when `vel_modified` is set. Use host movement for the **entire**
tick, including flight, contact, delay and exit. Ignore the core position
for this solver. On ground lift clear ground and allow the ordinary late
jump interval plus optional practice assist. On a graded jump add the
remaining positive lift after the first gravity half-step to jump speed.
The host handles jump input, gravity, air acceleration, sliding and
collision once. While attached with `delay_completed`, multiply host
gravity by `gravity_frac`, use `reel_air_speed` as air wish cap and
`steer_accel` as absolute air acceleration. See `sandbox/src/sandbox_app.cpp`
and the ray and pose callbacks in `sandbox/src/sandbox_grapple.cpp`.

## Offline evidence and limits

The local Steam Apex directory contained only Crashpad. Neither Steam
library listed app 1172470 and no retail executable was found in the
checked EA or Origin locations. The evidence below is from R5Reloaded
LIVE, build.txt `R5pc__N1094__2025_11_04_12_17_PM`, r5apex.exe file version 0.7.0.8,
product version 3.0.9.1094,
SHA-256 `ff34f73ed172bd02e52dbaf331c88145d4b7e1320466ae97d2c3173c751ae307`.
This identifies the installed distribution. Its date does not establish a
retail season. No live Apex measurements or current retail parity claim.

The executable matched the prior local movement study byte for byte.
Read-only disassembly addresses below are client RVAs. The prior decoded
common archive matches the installed header identifier and expanded size.
Its base `settings/player/mp/pilot_survival_grapple` record uses the player
layout and predates runtime playlist overrides. Patch records can refer
back to older pages. I could not establish a final effective server profile
or prove stock provenance of the loose scripts. No mod-specific ability,
server config or training-gym changes were applied. One game unit is
0.0254 m under the movement port's convention.

| Component | Evidence and translation |
| --- | --- |
| Flight | Loose `platform/scripts/weapons/mp_ability_grapple.txt` gives 850 units in both range fields. Engine defaults give 2000 units/s out, 6000 return and 3000 forced return (launch 0x86d160, flight 0x9d4760). Existing swept flight and partial contact tick retained. The four-ray assist and preview gate approximate acquisition. |
| Contact | 0x9d1b00 records first contact and raises Z to at least 200 units/s. 0x9d3d20 compares elapsed contact time to 0.2 s before 0x9d1970 sets the pulling flag. A separate immediate-attach branch exists. Normal human flight is modeled here. |
| Start | 0x9d7b40 retains positive closing velocity, scales residual XY by 1 and Z by 0.4, then adds at most 350 units/s toward the line up to 50 units/s closing, cancelling negative closing if needed. 0x9d7960 adds 50 up on ground. Neither number is a free 350-unit launch. Lift target is 25 units above impact. |
| Motion | 0x9d7f60 and 0x9d8270 use player settings when present. Linear closing target rises from 50 to 800 units/s over 1.5 s from contact, with 1500 units/s² acceleration. Human 400 and 1000 fallbacks differ. Excess closing speed survives. Side speed loses 425 units/s² after protecting falling and positive view-aligned motion. The player record disables the separate swing mechanism. Swing is a telemetry label and optional user scaling here. No added centripetal force, rigid length constraint or total speed clamp. |
| Movement order | 0x8221b0 updates grapple before 0x81a080, which calls gravity, jump, pull, air movement and gravity. 0x809cb0 uses normal jump grace (0.2 s) and jump fraction 1. 0x808550 and 0x816c60 support 0.25–0.70 gravity, push-under factor 2, steep downward cosine 0.8, air cap 420 and acceleration 650. The port reuses velocity helpers and applies pull before the host's split gravity and jump. Contact-to-pull substeps, view steering and gravity interpolation approximate the original tick boundaries. |
| Exit | 0x86d160 records fire time for 0.5 s repress debounce. 0x9d2c20 uses 33–50 units for arrival with closing speed scaled by 1.5/400, stretch allowance 256 and impact lift up to 300. 0x9d2680 has a 500 units/s outward test, 200 up and low-speed timers (250 threshold, 0.7 s ground, 1.5 s ordinary). 0x80caa0 and 0x86c5b0 request loss through 0x86c220 after pull starts. 0x86bfc0 subtracts 300 from 3D speed without reducing it below 460 or raising slower players. The normal automatic path requests loss too. Window exceptions, exact view/velocity history, wall and melee gates and dynamic obstacle handling remain approximate. The existing configurable angle, LOS and safety rules remain. |
| Recharge | Loose `platform/scripts/vscripts/weapons/mp_ability_grapple.nut` and weapon settings charge 100 plus the integer part of 300 times clamped horizontal travel fraction over 300–4500 units. Clip 300, refill 10/s. At scale 1 this reaches 30 s by 3100 units. The script passes accumulated XY despite computing a vertical alternative. It samples every 0.1 s and tracks while active or above 500 units/s for up to 5 s. The sandbox samples per tick and approximates the tracking cutoff, omitting zipline, perk and playlist exceptions. |

## Reproducible simulation

`test_grapple_physics.c` compares the original Playground defaults and R5
defaults with the same inputs at 120 Hz, starting at rest, 1.60 m eyes,
wall 18 m ahead and a flat floor. Fire at zero. Pitch 0.28 rad except
−0.08 on the low shot. Jump at 0.4 s in both jump cases. On the wide
shot also yaw −0.93 rad and hold right from 0.4 s. Repress at 1.0 s
(1.2 s wide). Values are 3D speed immediately after release and XY
displacement before the next free movement tick. These are deterministic
port comparisons, not game captures.

| Input | Old m/s | R5 m/s | Old m | R5 m |
| --- | ---: | ---: | ---: | ---: |
| Straight pull | 16.240 | 9.254 | 7.093 | 2.629 |
| Timed ground jump | 19.426 | 9.960 | 10.168 | 3.064 |
| Wide slingshot | 23.942 | 11.684 | 12.071 | 4.834 |

At 30, 60, 120 and 240 simulation Hz the largest speed difference from
120 Hz was 0.105 m/s. With fixed sandbox physics and render rates of
30/60/120/144/240 FPS the scripted pillar run attached at 0.3608 s and
varied by at most 0.112 m/s at release and 0.162 m at landing relative
to 120 FPS. In Zone 4a the timed jump reached 2.75 m versus 1.72 m early.
The old 4 m hurdle demonstration depends on Classic's added boost.
For the high course deck, aim near the top of the post (9.6 m).


# Grappling a moving body

All solvers use the same optional target interface in `core/grapple_physics.h`.
Recompile hosts with the new header. Zero-initialize inputs and call
`gr_state_init` before the first step. Hosts with only scenery can leave the new
fields zero. Positions are in metres, velocities in m/s and yaw in radians
counterclockwise around +Z.

1. Return the nearest permitted hit on each ray, including world geometry.
   Set `target_id` to zero for scenery. Give each body a nonzero ID that stays
   fixed for its lifetime. Use a fresh one on respawn or replacement, even in
   the same slot. A negative ID works too. Read `preview_target_id` with
   `preview_in_range` for the aim hint. A flying hook uses the actual swept hit.
2. Set `target` and `target_ctx` on every step. For a live ID, fill the
   zeroed `gr_target_t` with the current origin (feet for characters), yaw,
   linear velocity, ground contact and whether the body accepts a pull
   (`light`). Return zero if dead, hidden, disabled or no longer eligible.
   That or a jump beyond `safety_max_step_m` releases with
   `GR_DETACH_TARGET_LOST`. Set `safety_abort` for a player teleport.
3. Call `gr_step` before moving the bodies. Keep the existing player motion
   and collision integration. When `target_moved` is set, give the same
   `target_id` the absolute velocity `target_vel` for this step. Integrate
   with collision and skip its own steering, friction and gravity during
   that step. The output already includes gravity. Resume normal motion
   when the pulse stops. No damage or weapon event is needed.
4. The core tracks a rigid local point and normal. Use `gr_target_point`
   with the latest pose for rendering after moving the body. Individual limb
   animation is outside this interface. A hit on the held ID cannot block
   its own rope. Other obstructions use the preset's usual grace period.
   Call `gr_cancel` when changing modes or reinitialize on reset.

The light-body response is an estimate. After the pull delay the desired
speed rises by 2.5 m/s per metre beyond 1.5 m, up to 10 m/s. Velocity
approaches it with a 0.125 s time constant and braking near contact.
Heavy bodies keep their own velocity. Both pull the player.

The C tests in `core/test_grapple_physics.c` link with the grapple and
quake-movement cores. The desktop target `grapple_target_test` exercises
the sandbox at 30 and 240 fps with its own settings.
