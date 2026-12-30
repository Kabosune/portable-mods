# Wall ride

Standalone C11 velocity controller. Compile core/wall_ride.c with your host and link libm where required. The sandbox runs it as Wall Ride mode; `sandbox/src/wall_ride_mode.cpp` is a complete host to copy from, with the corner probes this module leaves to you.

## Host contract

1. Identify the fixed movement tick, jump edge and held state, collision queries, gravity and final velocity write. Verify axis orientation, velocity units and any downstream speed clamps with telemetry. Convert to right-handed Z-up meters and seconds.
2. Keep one zero-initialized WRState per actor. Start with wr_defaults(), build menus and config files from wr_settings(), and call wr_sanitize() on anything a player or file has changed: wr_step does nothing with a config it cannot use. Persist settings per player behind an opt-in toggle. Reset state when disabling, teleporting, dying or entering scripted movement, vehicles, water or ragdoll. Skip paused ticks.
3. Supply a zero-initialized WRInput each tick with current position, velocity and world-space horizontal movement wish of length 0 to 1. Supply held continuously and jump_pressed only on a fresh edge. A ground jump remains host-owned. Airborne attachment needs held plus tangential velocity or wish, and is refused while flying away from the wall faster than 1 m/s. Below 1 m/s along the wall the stick decides the direction. Release launches by default. With jump_on_release off, release drops and a fresh press while riding launches (bind a separate action if needed). Set cancel for an unboosted drop.
4. Sweep the character against rideable static sides. Supply one nearby outward normal and stable nonzero face ID, or zero ID for a miss. Group coplanar triangles. Prefer the current face until obstructed or past its edge. Probe ahead for inside corners and around exposed edges for outside corners. Keep the body within probe range with collision-safe snapping while riding. Reject unreachable hits across gaps. The core has no geometry or moving-platform model.
5. Call wr_step once before ordinary gravity, acceleration and collision integration. When override_velocity is set, use the returned velocity instead of ordinary forces this tick, still sweeping for collisions. Feed resolved velocity back next tick. Otherwise run normal physics. Preserve launch momentum in air. Use events as bit flags for effects and state.wall for ongoing contact. The core carries the ride speed itself, so the velocity you feed back matters: if the body makes less than a quarter of that speed for 150 ms, the ride ends, and after 50 ms a jump uses the real speed.
6. Use a fixed tick near 60-120 Hz. Invalid inputs, nonpositive steps and steps above 250 ms leave state untouched. Subdivide long active frames with fresh contacts and consume input edges once. Contact transitions are tick-quantized. Discrete position integration can vary with tick rate.

## Tuning and evidence

The defaults (`wr_defaults` in core/wall_ride.c) aim at Lucio's wall ride (estimate). Nothing was measured in the live game, and no game code or data was used.

| Setting | Default | Basis |
| :--- | :--- | :--- |
| ride_speed | 7.15 m/s | Published: 5.5 m/s base speed times the +30% wall ride buff [1][2] |
| jump_boost | 2.5 m/s | Published wall leap speed [1]. That it applies along the wall is an estimate |
| jump_up | 6.54 m/s | Published for looking straight ahead [1]. The game varies it from 4.12 (looking down) to 9.12 (up); this module does not |
| lock_time | 0.5 s | Published cooldown [1]. That it blocks every wall, not only the last, is an estimate |
| boost_limit | 11 m/s | Estimate from a published rule: air speed only decays above twice the base speed [1] |
| jump_on_release | on | Published option [1] |
| reattach_distance | 2 m | The rule is official [3], the distance is an estimate |
| corner_hold | 80 ms | The rule is official [3], the time is an estimate |
| jump_out, acceleration, max_speed, climb_speed, corner_cos, gap_time, max_normal_z | 3, 24, 18, 3, -0.2, 0.05, 0.3 | Estimates |

[1] [Overwatch Wiki, Lucio](https://overwatch.weirdgloop.org/w/L%C3%BAcio), community figures. [2] [Overwatch Wiki, Character](https://overwatch.fandom.com/wiki/Character), base speed and 0.98 m jump height, as quoted by a search result. [3] [May 2018 patch notes](https://overwatch.blizzard.com/en-us/news/patch-notes/live/2018/5/): both corner types, a minimum hold before corners, and landing back on the same wall after leaping far enough. All read in December 2026.

- Entry redirects horizontal speed along the wall and keeps faster arrivals up to max_speed. Opposing wish brakes and reverses at acceleration. Vertical entry is clamped to 0 through climb_speed and fades at the same rate.
- A wall jump goes jump_out away from the wall and adds jump_boost along it, until the total horizontal speed reaches boost_limit. Speed already above the limit is kept, never added to, so chaining cannot build speed forever.
- max_normal_z accepts absolute normalized Z. corner_cos is the minimum horizontal normal dot product. Turns over about 18 degrees require corner_hold. gap_time bridges missed contacts.
- lock_time blocks all walls after leaving. The last face additionally requires reattach_distance (straight line from the exit). Landing clears both. This also applies to drops.
- Test tuning with representative geometry and host gravity.

## Tests

From core, compile with `gcc -std=c11 -Wall -Wextra -Werror -pedantic wall_ride.c test_wall_ride.c -lm -o test_wall_ride` and run the executable. The repository PowerShell runner also includes the suite. Tests compare half-second reversal and release at 30/60/120/240 Hz and exercise eligibility, invalid samples, turns, misses, chaining, speed limits, drops, resets, obstacles, drifting against the stick, 40 chained jumps, and every setting at out-of-range values. `ctest -R wall_ride_mode_test` in the sandbox build checks a real character on real walls at 30, 60 and 144 fps.

Credits: KaboWabo/Kabosune (me :3) with GPT-6 assistance.
