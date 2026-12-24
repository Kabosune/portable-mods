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
- `length` 0 is endless. Otherwise a `PKG_FINISH` platform ends the course within about 60 m after that length (a Climb: at that height).
- `entry` and `exit` of each piece are the planned feet positions. Joining them draws the route. `move` says how to get there.
- `PKG_ANCHOR` pieces are grapple targets. They come before the landing they serve, whose `anchor_id` names them.
- Call `pkg_rebase` when the player is more than `PKG_REBASE_M` from the origin and subtract the shift from everything else.

## Course styles

`PkgConfig.style`; the same seed is another course in each.

**Mixed** (0, the default) is a bit of everything.

**Walls** goes from wall to wall, and ground is the exception. Its phrases: a long run and a kick across, a wall that bends
around the player or away, linked kicks with changing gaps, a wall that ends with the next one lower down on the same
side, a double jump up to a high wall, a corridor, wide crossings with a double jump each, a slide between two walls, and a
pad between two walls. More than half of all pieces are walls on every tier (a little under half with the grapple, whose landings are floors).

- The game gives a new wall run, and the double jump back, on any wall that does not face like the last one. A wall that does
  is only taken from lower down than the last one was left. So walls alternate sides, or the next one is at least 0.5 m lower.
- `PKG_MOVE_WALL_ON` means: keep running, no jump. A bent wall is several pieces that share the corner the route bends at; they
  are one run on one grip time. Each piece's leading edge is buried in the one before it, because an edge level with the
  surface catches the player's capsule and costs a third of the speed.
- Very easy and Easy have floors that reach back towards the wall, so a slow kick still lands.
- Medium and Hard leave the walls onto a pad to slide off. On Hard without the grapple a second slide jump often follows.

**Climb** goes up around a tower, about 20 m up for every 100 m of route from Medium on. Its phrases: stairs of double jumps, a ledge, a
wall run up, kicks up a shaft, a curve around the outside, wide kicks with a double jump each, a vault onto a high block, and
grapple pulls onto a floor or into walls.

- `length` is height here, and so is `pkg_score()`, which turns the furthest distance reached into what a run is worth.
- The route follows a circle of 24 m, left or right by seed. Every piece leaves 7 m above any part of the tower it passes over,
  and the next spot is never more than 45° up from the last.
- `pkg_void_y()` follows the largest distance passed to `pkg_advance()`: one piece down is still safe, an old part of the tower is
  a loss. Pass the furthest distance reached, not the height.
- `pkg_progress()` looks near that distance first, because other turns pass above and below.
- A late double jump arrives low and gives less height for the next one. So the second high wall in a row reaches further
  down, and the way out of the walls asks for less.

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
keeps the default course. To tell courses apart, use seed, difficulty, length, type, style and `pkg_layout_recharge()`.

## How courses are built

One planned point runs through the course with a position, heading and speed. Each move starts from the state the last one
left, and the piece is placed where the point will be, so a wall kick's drift is the next platform's direction. Moves come
in phrases (stairs, slide into jump, wall chain, wall to slide, slide into walls, ledge, grapple). A phrase never follows
itself, and a breather comes after every phrase on the easy tiers, after three on Medium and five on Hard. On those two a
chain of walls ends on a small platform to slide through, so the speed goes on over the next gap. Any plain landing after that
is long enough for someone who still has all of it.

A phrase is kept only if nothing overlaps, the planned flight is clear, and the next spot is in view on arriving at the one
before it. Headings stay within 58° of +Y, so the course cannot cross itself (a Climb turns freely and is checked against the tower below).

| | Very easy | Easy | Medium | Hard |
| --- | --- | --- | --- | --- |
| Gap, share of the longest jump possible | 36 to 52 % | 50 to 64 % | 82 to 91 % | 90 to 95 % |
| Landing width | 7.0 to 5.6 m | 5.0 to 4.0 m | 1.5 to 1.3 m | 0.9 to 0.8 m |
| Landing length | 8.5 to 7.0 m | 7.0 to 6.0 m | 2.3 to 2.0 m | 1.5 to 1.3 m |
| Walls | extras beside the route | one at a time | chains of 3 to 5 | chains of 3 to 7 |
| New in this tier | jumps, wide ramps | slides, double jumps, wall runs, ledges, one per phrase | kicks, kept speed | two slides in a row, few places to stop |

The first 60 m use shorter gaps and wider landings. After that the numbers move from the first value towards the second:
halfway after about 1 km, never past it.

## Same course everywhere

Only `+ - * /`, `sqrt` and `floor` on doubles, own sine, one random draw per statement, and rounding after every move. The test
pins a hash per tier and type. Changing it changes every shared seed and best time, so do that on purpose.

## Tests

`scripts/run-tests.ps1` runs them in two to three minutes. `test_parkour_gen --no-bot` skips the playing and takes a second;
`test_parkour_gen "differ without"` runs the tests with that in their name, so the slow ones can go side by side.

The bot tries take-off, double-jump and hook moments in the real solver at 60 Hz with simple box collision and a mantle like
the sandbox's. `sandbox/tests/parkour_play_test.cpp` plays the same plans through the real sandbox and Jolt. The bot then plays the most forgiving choice, optionally with mistimed presses and wandering aim. Mean distance out
of 500 m, presses up to 120 ms off and aim up to 8° off (24 seeds on the easy tiers, 64 on the others):

| | Very easy | Easy | Medium | Hard |
| --- | --- | --- | --- | --- |
| Grapple-free | 506 m, all finish | 507 m, all | 336 m, 20 | 180 m, 4 |
| Grapple | 496 m, 23 of 24 | 481 m, 22 | 365 m, 29 | 235 m, 12 |

Walls, the same test in the real sandbox (48 seeds):

| | Very easy | Easy | Medium | Hard |
| --- | --- | --- | --- | --- |
| Grapple-free | 478 m | 483 m | 283 m | 208 m |
| Grapple | 500 m | 469 m | 357 m | 257 m |

Climb, the same test in the real sandbox (48 seeds), metres up out of 100:

| | Very easy | Easy | Medium | Hard |
| --- | --- | --- | --- | --- |
| Grapple-free | 94 m | 94 m | 65 m | 41 m |
| Grapple | 93 m | 92 m | 74 m | 60 m |

Without mistakes it clears every tested course, also when it never lets go of the hook early, and always has a charge. At
every grapple landing of those runs it also looks for a way across without the hook and must find none.

The bot is steadier than a person: it plans each move exactly and only its hands are unreliable. The table compares tiers;
it does not predict how far people get. The test wants each tier from Easy on to cost it at least a fifth of its way;
`parkour_play_test tiers` asks the same in the real sandbox. Use many seeds: with 24 the mean is off by 30 m either way.
