# Grappling a moving body

Both solvers use the same optional target interface in `core/grapple_physics.h`.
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
