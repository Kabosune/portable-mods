# Design log

Short notes on what was tried, what was kept and where the numbers came from.

## Sources

- Textbook mechanics: the pendulum, energy, angular momentum, centripetal acceleration, velocity Verlet, and position/velocity constraint projection (the RATTLE scheme). Written from general knowledge; no article or other implementation was copied or consulted.
- This repository's `main`: `docs/PORTING_CONVENTIONS.md` for the rules, `mods/quake-movement` and `mods/grapple` for axes, units, API shape and test style. **No code was copied from them.** Grapple pulls along a rope to a point, so its solver did not fit.
- No other swinging mod or game data was used. All numbers were chosen by the runs described below.

## The line

**A line that can only pull.** Position is stepped with velocity Verlet, then projected back onto the circle, and the velocity along the line is removed. A free swing keeps its energy: tests compare the period and bottom speed with the pendulum formulas. A spring was not used because it needs tuning per speed and bounces.

**Soft catch.** The first version pulled tight at once. A fast fall onto a slack line changed velocity by up to 52 m/s in a single frame. Now the line may still lengthen for a moment, by an amount that dies away over about 0.2 s, and the energy taken out of falling goes into flying along the arc (`momentum_kept`). With normal timing Relaxed now changes by at most about 1.4 m/s in a 60 fps frame. Letting go far too early and catching again at once can still reach about 6.

**Reeling costs nothing and gives little.** Shortening a real rope speeds a swing up a lot. Kept at full strength it built speed without limit, so only a quarter is kept.

## Choosing an anchor

63 rays: a tight group where the player looks and a fan to both sides and up. Each hit is rated on angle (about 50 degrees ahead of overhead is best), a length that suits the current speed, how far it is from the look direction, whether it is a wall square in the way, and whether the arc is clear.

**The pivot is not the anchor.** Real anchors sit on building faces, and a real pendulum would swing into that face. The body circles a point moved from the anchor toward the travel line (`street_centering`). The line is still drawn to the wall. This removed almost all wall hits.

**Too short for the speed is worse than nothing.** In the sandbox, Rocket caught 13 m lines at 65 m/s and whipped round. Automatic now skips anchors that would turn the body faster than 4 rad/s and takes the next one a moment later. Aimed still allows them.

## Feel

- **Depth.** With only a loose line, flying toward a high anchor skims under it and never feels heavy. `swing_depth` bends the flight down into the arc, changing direction but not speed.
- **No scraping.** The line reels in for ground clearance. Letting go too early could still leave a very low catch that dragged along the floor, so a soft floor slows sinking near the clearance height and turns it into forward speed.
- **Steering turns, it does not push.** Turning keeps speed, so a corner never punishes. Holding forward adds a separate push that fades out at top speed.
- **Top speed is a slope.** Above it, extra drag grows smoothly. There is no clamp in normal play.
- **Release.** The boost depends on climb angle: nothing on the way down, full from about 14 to 60 degrees, fading toward straight up. It is spread over 0.12 s so it reads as a throw and not a jump cut.
- **Walls and edges.** A hard wall hit turns part of the speed into a run up the wall. A ledge or beam that would only catch the feet or head bends the flight over or under it. That one came from the sandbox: a footbridge at ankle height stopped a 46 m/s flight dead.

- **Jumping off the line.** The line's own release throw stays, and the jump comes on top. Part of any sinking turns into forward flight, so jumping is never slower than letting go. A held button waits 0.45 s before it catches again, long enough to feel the jump.
- **No free climbing.** Jumps off the line and off walls share one charge that only falling or landing refills. Mashing jump between two walls, or on every new line, loses height over time. A tired line jump still gives 40%, so the button always answers.
- **Wall contact.** Only the speed straight into the wall counts, so angle and speed both matter: under 6 m/s is a light touch, under 15 a brace, above that a hard hit with a small bounce. Speed along the wall stays. Pushing into a wall is turned into pushing along it, which stopped the grinding and repeated hits. A wall kick within 0.3 s of the hit gives some of it back.
- **Contact remembers.** Wall contact has 0.15 s of grace, so a slightly late kick still works, and a slightly early press waits for the wall.

## Motion for animation

Kept in its own file with a `const` input: the easiest way to promise that animation never changes movement. Line load is measured from what the line really did to the body, soft catch included, so hanging still reads exactly one body weight.

## Character animation

- **It only watches.** `anim/` gets everything about the movement as `const`, and a test compares the movement bit by bit with it on and off.
- **Place in the arc, not time.** Swing clips are placed by the angle of the line, so long and short lines, slow and fast presets all fit the same clips.
- **Events from their clocks.** A catch, jump, landing or wall hit is noticed when its `since_*` time starts again, so it does not matter how many physics steps a frame had.
- **The line decides the hand.** The hand on the anchor's side takes it, otherwise the hands take turns. The drawn line starts at that hand.
- **Flips must fit.** With Swing held, the next line comes 0.45 s after a jump, so six quick flips have their turn over by about then. Longer ones need a high flight. A flip that is not over well before the ground is not started.
- **The way it goes picks the flip.** Turning favours a side flip into the turn, steep climbs a back flip, flat and fast flight a front flip or a screw. The last two are left out and the same direction twice is rarer. Good releases flip four times out of five, jumps at a run two out of three, jumps off a line or a wall whenever there is room. Standing jumps stay hops.
- **A flip is finished.** A line caught while upside down waits with the hand hold until the turn is over, which goes by quickly. One that has hardly begun is dropped instead.
- **Limbs stay where they are put.** Standing feet keep their spot. On walls each hand and foot takes steps; above 12 m/s they skid instead. The hips move out from a wall until head, knees and elbows have room.
- **Clips own the look, rules own the choice.** `swing-poses` knows nothing about Rope Swing. Sixteen clips for walls, sliding, braking, jumping off the line and quick flips were added there by hand in the same way as the others.

## Sandbox effects

Line sag follows from the spare length, and the line thins and brightens under load. Dust, wind lines and sounds scale with the measured speed into the surface or through the air. Sounds are synthesised from filtered noise and short tones; there are no audio files. Camera nudges never exceed half a metre. All of it can be turned off.

## How values were found

A scripted player ran a 40 s avenue for every preset, holding forward and letting go at a chosen climb angle. Each run reported average and peak speed, the biggest single-frame change, wall hits, landings, floor scrapes and missed lines. Values were changed one at a time until:

1. Relaxed never scraped, hit a wall or landed, for release angles from -10 to 25 degrees and with rapid tapping.
2. Its biggest single-frame change stayed small. Forgiveness was tuned first, speed second.
3. Average speed sat a little under the top speed setting, and peaks a little over it.

The other presets started from Relaxed and moved a few values each. The same scripted player then flew the real sandbox at 30, 60 and 144 fps.

## Known limits

- Animated feet know flat planes, not stairs or rubble.
- A roll that ends in a sudden stop finishes on the spot.
- After a catch in the middle of a flip the body needs up to about 0.2 s to come upright. The line hangs from a moving hand until then.
- On Heavy a jump from the ground is too short for a flip, so it is always a hop.
- With a wall right behind the body there is only one pose.
- A scripted player judged the feel numbers. Human playtesting has not shaped them yet.
- The movement ray is thin. The host's own character collision must do the rest.
- Rocket still changes direction sharply when it has to dodge a bridge, and misses more often than the others.
- Wall contact is found with a single ray and the host's report, so a corner can end contact a moment early.
- Moving anchors work only through the host's anchor hook, and the line does not follow them by itself.
