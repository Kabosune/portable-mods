# Wall ride

Standalone C11 velocity controller. Compile core/wall_ride.c with your host and link libm where required. No sandbox binding is included.

## Host contract

1. Identify the fixed movement tick, jump edge and held state, collision queries, gravity and final velocity write. Verify axis orientation, velocity units and any downstream speed clamps with telemetry. Convert to right-handed Z-up meters and seconds.
2. Keep one zero-initialized WRState per actor. Start with wr_defaults(). Persist settings per player behind an opt-in toggle. Reset state when disabling, teleporting, dying or entering scripted movement, vehicles, water or ragdoll. Skip paused ticks.
3. Supply a zero-initialized WRInput each tick with current position, velocity and world-space horizontal movement wish of length 0 to 1. Supply held continuously and jump_pressed only on a fresh edge. A ground jump remains host-owned. Airborne attachment needs held plus tangential velocity or wish. Release launches by default. With jump_on_release off, release drops and a fresh press while riding launches (bind a separate action if needed). Set cancel for an unboosted drop.
4. Sweep the character against rideable static sides. Supply one nearby outward normal and stable nonzero face ID, or zero ID for a miss. Group coplanar triangles. Prefer the current face until obstructed or past its edge. Probe ahead for inside corners and around exposed edges for outside corners. Keep the body within probe range with collision-safe snapping while riding. Reject unreachable hits across gaps. The core has no geometry or moving-platform model.
5. Call wr_step once before ordinary gravity, acceleration and collision integration. When override_velocity is set, use the returned velocity instead of ordinary forces this tick, still sweeping for collisions. Feed resolved velocity back next tick. Otherwise run normal physics. Preserve launch momentum in air. Use events as bit flags for effects and state.wall for ongoing contact. Treat hard impacts as cancel since the core carries signed ride speed internally.
6. Use a fixed tick near 60-120 Hz. Invalid inputs, nonpositive steps and steps above 250 ms leave state untouched. Subdivide long active frames with fresh contacts and consume input edges once. Contact transitions are tick-quantized. Discrete position integration can vary with tick rate.

## Tuning and evidence

[Blizzard's ability description](https://overwatch.blizzard.com/en-gb/heroes/lucio/) describes jumping onto walls. The [March 2017 PTR notes](https://overwatch.blizzard.com/en-us/news/patch-notes/ptr/2017/03/) describe a 30% ride speed increase and leap burst. [May 2018 live notes](https://overwatch.blizzard.com/en-us/news/patch-notes/live/2018/5/) describe both corner types, a minimum hold and distance-based reuse. [October 2020 PTR notes](https://overwatch.blizzard.com/en-us/news/patch-notes/ptr/2020/10/) describe jump on release. These are historical references. All numerical defaults are design estimates, without live-game measurements or extracted settings.

- ride_speed is 7.15 m/s using an assumed 5.5 m/s baseline times 1.3. Entry redirects horizontal speed along the wall, preserving faster arrivals up to max_speed (18 m/s). Opposing wish brakes and reverses at acceleration (24 m/s squared). Vertical entry is clamped to 0 through climb_speed (3 m/s) and decays at the same acceleration.
- jump_boost adds 2.5 m/s along the wall. jump_out adds 3 m/s outward with the tangent trimmed to the horizontal cap. jump_up sets 5 m/s vertically. Another wall can convert that horizontal momentum into a faster ride.
- max_normal_z accepts absolute normalized Z through 0.3. corner_cos is the minimum horizontal normal dot product (-0.2). Turns over about 18 degrees require corner_hold (80 ms). gap_time bridges 50 ms of missed contacts.
- lock_time blocks all walls for 100 ms after leaving. The last face additionally requires reattach_distance (2 m straight-line separation from exit). Landing clears both restrictions. This simplified rule also applies to drops.
- Use finite nonnegative settings through 1e6 except corner_cos in [-1,1]. Keep max_normal_z below one and max_speed at least ride_speed and jump_out. Test tuning with representative geometry and host gravity.

## Tests

From core, compile with `gcc -std=c11 -Wall -Wextra -Werror -pedantic wall_ride.c test_wall_ride.c -lm -o test_wall_ride` and run the executable. The repository PowerShell runner also includes the suite. Tests compare half-second reversal and release at 30/60/120/240 Hz and exercise eligibility, invalid samples, turns, misses, chaining, speed limits, drops and resets.

Credits: KaboWabo/Kabosune (me :3) with GPT-6 assistance.
