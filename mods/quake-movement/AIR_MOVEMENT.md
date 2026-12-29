# Apex-style air movement and optional traversal

Use `core/qm_physics.c` with its header for air movement. Rebuild consumers because the public structs grew. Zero inputs and initialize parameters and state with the preset functions. The optional header-only `core/qm_traversal.h` has no dependency on the solver. A ledge changes where and how a player launches. Tap strafing changes an airborne velocity after a jump.

The numbers below describe the `apex_classic` preset, our original port attempt with estimated values. The `apex` preset now uses values from the game's data: see section 2 of [APEX_INTEGRATION.md](APEX_INTEGRATION.md).

## Evidence and scope

Read-only observations under `D:\Games\r5Reloaded8-17\R5R Library\LIVE`, build.txt `R5pc__N1094__2025_11_04_12_17_PM`. Script references below are relative to `platform/scripts/vscripts`.

* Movement Gym's `gamemodes/fs_movementgym/cl_movement_gym.nut` lines 103-104 and 1596-1598 restore or zero Player_extraairaccelleration and jump_keyboardgrace_strength for movement modes. The server map in `_movement_gym.nut` line 5449 includes tap-strafe segments. Printable names in r5apex.exe include sv_airaccelerate, jump_keyboardgraceperiod, jump_keyboardgrace_max, m_traversalProgress, automantle_forwarddist and automantle_jumpoff_anim_maxfrac. Names alone establish neither values nor algorithms.
* `mp/pintelemetry.gnut` lines 4612-4669 track a mantle, jump, slide, total speed above 445 and up to 0.6 seconds of counted airtime. This is a Flowstate detection heuristic. It cannot establish launch speed, input order or grace duration. `custom_maps/_custom_mantlejumpmap.nut` line 56 identifies a training map. `sh_onboarding.gnut` lines 1561 and 1616-22 name slide jump height and grapple detach settings. No automatic lurch grant on detach was established.
* [Lurch fundamentals](https://apexmovement.tech/wiki/tech/General%20Tech%3ELurch%20Tech%3ELurch%20Fundamentals%3ELurch%20Fundamentals%20Techpage) describes a new directional press, combined wish, repeated presses and a 400 ms window with a 200 ms plateau. These community timings inform the preset. The angular response, speed loss, thresholds and same-tick policy below are original approximations.
* “Ledge boost” can mean different exits. An [edge slide](https://apexmovement.tech/wiki/tech/General%20Tech%3EFundamentals%3ESlide%3EFundamental%20Slide%20Tech%20Article) carries ordinary slide speed off an edge. A [mantle boost](https://apexmovement.tech/wiki/tech/General%20Tech%3EMantle%20Tech%3EMantle%20boost%3EMantle%20boost%20entry) is a distinct single activation during the final 150 ms of a 300 ms pull. Map that optional action to boost_pressed. Its availability in this R5 build is unverified.
* [Superglide](https://apexmovement.tech/wiki/tech/General%20Tech%3EMantle%20Tech%3ESuperglide%3ESuperglide%20article) describes sprint, late jump, then crouch one frame later. A [mantle jump](https://apexmovement.tech/wiki/tech/General%20Tech%3EZip%20Tech%3ESuperjump%20Variations%3ESuperjump%20variations%20article) instead cancels a mantle near a zipline and uses interact and two jumps during grace. Send cancel and transfer control to the host for that technique. This module supplies no zipline physics.

## Air input contract

Use positive fixed steps up to 100 ms. +Z is up, yaw zero faces +Y, positive yaw rotates toward -X. The existing solver normalizes the camera-relative wish and adds at most air_accel times wish speed times dt along it, limited by remaining projected speed (Apex cap 1.10 m/s). Perpendicular momentum survives. Held movement still accelerates.

A ground, coyote or slide jump or successful wall bounce arms grace. Takeoff consumes that tick without redirecting. Landing clears grace before processing another jump. The default move_press of zero detects new signed local axes over 0.5 magnitude. Turning the camera, releasing a key or holding through takeoff creates no edge. Set -1 for continuous sticks or no digital press, +1 for a genuine fresh press including a release/repress between polls. Supply the combined wish at that instant. Coalesce duplicate bindings before sampling. Queue distinct taps on separate simulation ticks. Custom also uses this event model. `qm_stick.h` optionally turns a flick or snap of an analog stick into such a press.

Each press above 0.5 m/s rotates XY by the signed heading error times strength (Apex 0.55) times remaining weight, clamped to one full turn toward the wish. Exact opposition uses positive rotation. Speed scales by max(0, 1 - weight * (1 - retention) * (1 - cos(error))). Retention defaults to 0.97. Weight falls linearly from full_sec to window_sec. Ordinary air acceleration and gravity follow. Slide jumps retain the solver's slide boost. For simple ledge departures or grapple release feed resolved velocity, clear sliding and stale jump buffers, and resume airborne without opening new grace. Age any existing grace while externally constrained.

## Traversal integration

Start with zeroed qt_state_t and qt_defaults(). Call qt_begin once on a host-confirmed climb with world feet positions at start, lip and top. Use a vertical first segment and level second segment. Validate reach, headroom and surface normals externally. Sweep the proposed motion, splitting at the lip if needed. Cancel on obstruction and use the host's last safe pose. The linear path, 3 m rise limit, 4 m/s lift and 10/13 m/s horizontal launches with 4 m/s vertical speed are design choices. Pass finite values and keep parameters fixed during a climb.

Sample at tick start. Both superglide edges must occur before completion. Jump with sprint in the final window, then crouch on the very next simulation tick (16.67 ms at 60 Hz, 4.17 ms at 240 Hz). Same-tick, reversed, early or late pairs finish normally. Keep boost_pressed independent to avoid consuming jump early. A valid pair wins over a simultaneous boost. Use a fixed simulation rate to decouple this choice from rendering.

Example for an active climb, with initialized Apex parameters p, movement state st, traversal state tr, settings cfg, and sampled inputs edge and cmd. Only the launch branch runs air physics on this tick. The host handles QT_FINISH as grounded and QT_CANCEL as a release.

```c
qt_event_t event = qt_step(&tr, &cfg, edge);
memcpy(st.pos, tr.pos, sizeof st.pos);
memcpy(st.vel, tr.vel, sizeof st.vel);
st.sliding = 0;
st.coyote_timer = st.jump_buffer_timer = 0;
st.tap_strafe_timer = 0;
if (event == QT_SUPERGLIDE || event == QT_BOOST) {
    /* Adapter policy grants jump grace only for the jump-based exit. */
    if (event == QT_SUPERGLIDE && p.tap_strafe_enabled)
        st.tap_strafe_timer = fmaxf(0, p.tap_strafe_window_sec - edge.dt);
    cmd.dt_sec = edge.dt;
    cmd.on_ground = cmd.jump_pressed = cmd.crouch_pressed = 0;
    cmd.move_press = -1; /* seed held axes on exit */
    qm_step(&p, &cmd, &st, &st);
}
```

Resume normal qm_step calls on subsequent ticks. Sweep launch motion too. If traversal suspends other mechanics, age their cooldowns separately. The example assumes fixed dt and no active dash.

## Measurements

MSVC C11 /W4 /WX, test_apex_replay against the original and revised solver. Start at XY (0,10) m/s, jump neutral, then hold right from the first airborne sample or pulse right for one tick every 100 ms through 400 ms. Each cell gives redirect count and final XY in m/s. These are solver measurements only.

| Hz | Original hold | Original taps | Revised hold | Revised taps |
|---|---|---|---|---|
|30|11 (9.9924,0.3889)|4 (9.0535,4.2467)|1 (7.3759,6.2996)|3 (9.3683,2.1996)|
|60|24 (9.9912,0.4205)|4 (5.8566,8.1056)|1 (7.3759,6.2996)|3 (9.3683,2.1996)|
|120|48 (10.0174,0.4897)|4 (3.3342,9.4589)|1 (7.3759,6.2996)|3 (9.3683,2.1996)|
|240|96 (10.0401,0.5121)|4 (2.2121,9.8067)|1 (7.3759,6.2996)|3 (9.3683,2.1996)|

Revised speeds are 9.7000 and 9.6230 m/s. The fourth pulse lands at expiry. Other paths can vary with sampling and acceleration. test_traversal checks the first and last valid pairs at 60/120/240 Hz and an immediate fresh perpendicular redirect from 13 to 12.61 m/s. From core run `cl /std:c11 /W4 /WX qm_physics.c test_qm_physics.c /Fe:movement.exe` then `.\movement.exe` in a developer shell.
