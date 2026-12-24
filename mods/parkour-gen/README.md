# parkour-gen

Endless or fixed-length parkour courses for the Titanfall 2 movement in `quake-movement`. Pure C11, fixed memory, no
dependencies. The host gets a moving window of boxes and asks where the player is along the course.

- `core/parkour_gen.h` / `.c`: the generator.
- `core/parkour_bot.h`, `core/test_parkour_gen.c`: tests only. A bot plays the courses through the real movement and grapple solvers.

## Use

```c
PkgConfig cfg = { .seed = 7, .difficulty = PKG_EASY, .length = 0, .limits = pkg_titanfall2_limits() };
static PkgCourse course;
pkg_init(&course, &cfg);
pkg_spawn(&course, feet, &yaw);

/* every tick */
best = fmaxf(best, pkg_progress(&course, feet));
if (pkg_advance(&course, best)) { /* pieces changed: match them by id */ }
if (feet[2] < pkg_void_y(&course, feet)) { /* lost */ }
if (pkg_finished(&course, feet)) { /* fixed length only */ }
```

- World: Z up, metres, yaw 0 faces +Y, as in the sandbox. `void_y` is a Z height.
- `length` 0 is endless. Otherwise a `PKG_FINISH` platform ends the course within about 60 m after that length.
- `entry` and `exit` of each piece are the planned feet positions. Joining them draws the route. `move` says how to get there.
- `PKG_ANCHOR` pieces are grapple targets. They come before the landing they serve, whose `anchor_id` names them.
- Call `pkg_rebase` when the player is more than `PKG_REBASE_M` from the origin and subtract the shift from everything else.

## Course types

**Grapple-free** has no targets and never needs the grapple.

**Grapple** has gaps and climbs beyond any jump (slide speed, double jump and mantle counted), each with a target high
over the far part of the gap. It lifts the player early on purpose: the pull leaves falling to gravity, so a target over the
landing drags anyone who hooks late, or looks down at the landing, under it. Holding on throws the player onto a long landing.
Letting go early keeps the speed. Charges
are counted for a player 20 % faster than planned, because slower players have recharged more. Before a grapple is asked
for, a full pair of uses is in hand on Very easy and Easy, one and a half on Medium, and barely more than one on Hard,
where two can follow each other.

Fill `PkgGrappleLimits` from the active grapple: `recharge_sec = power_cost / power_regen * cooldown_scale`,
`recharge_delay = power_regen_delay_sec`. A slower recharge spaces the grapples out. A faster one, unlimited included,
keeps the default course. To tell courses apart, use seed, difficulty, length, type and `pkg_layout_recharge()`.

## How courses are built

One planned point runs through the course with a position, heading and speed. Each move starts from the state the last one
left, and the piece is placed where the point will be, so a wall kick's drift is the next platform's direction. Moves come
in phrases (stairs, slide into jump, wall chain, wall to slide, slide into walls, ledge, grapple). A phrase never follows
itself, and a breather comes after every phrase on the easy tiers, two on Medium and three on Hard.

A phrase is kept only if nothing overlaps, the planned flight is clear, and the next spot is in view on arriving at the one
before it. Headings stay within 58° of +Y, so the course cannot cross itself.

| | Very easy | Easy | Medium | Hard |
| --- | --- | --- | --- | --- |
| Gap, share of the longest jump possible | 36 to 52 % | 50 to 64 % | 77 to 85 % | 87 to 94 % |
| Landing width | 7.0 to 5.6 m | 5.0 to 4.0 m | 2.1 to 1.7 m | 1.2 to 0.9 m |
| Walls | extras beside the route | one at a time | chains of 2 to 3 | chains of 3 to 7 |
| New in this tier | jumps, wide ramps | slides, double jumps, wall runs, ledges, one per phrase | kicks, kept speed | few places to stop |

The first 60 m use shorter gaps and wider landings. After that the numbers move from the first value towards the second:
halfway after about 1 km, never past it.

## Same course everywhere

Only `+ - * /`, `sqrt` and `floor` on doubles, own sine, one random draw per statement, and rounding after every move. The test
pins a hash per tier and type. Changing it changes every shared seed and best time, so do that on purpose.

## Tests

`scripts/run-tests.ps1` runs them in two to three minutes. `test_parkour_gen --no-bot` skips the playing and takes a second.

The bot tries take-off, double-jump and hook moments in the real solver at 60 Hz with simple box collision and a mantle like
the sandbox's. `sandbox/tests/parkour_play_test.cpp` plays the same plans through the real sandbox and Jolt. The bot then plays the most forgiving choice, optionally with mistimed presses and wandering aim. Mean distance out
of 500 m over 24 seeds, presses up to 120 ms off and aim up to 8° off:

| | Very easy | Easy | Medium | Hard |
| --- | --- | --- | --- | --- |
| Grapple-free | 506 m, 24 finish | 489 m, 23 | 502 m, 23 | 372 m, 11 |
| Grapple | 495 m, 22 | 501 m, 23 | 391 m, 15 | 300 m, 6 |

Without mistakes it clears every tested course, also when it never lets go of the hook early, and always has a charge. At
every grapple landing of those runs it also looks for a way across without the hook and must find none.

The bot is steadier than a person: it plans each move exactly and only its hands are unreliable. The table compares tiers;
it does not predict how far people get. It hardly notices Medium without the grapple, so judge that tier by playing it.
