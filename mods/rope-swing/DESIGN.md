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

## How values were found

A scripted player ran a 40 s avenue for every preset, holding forward and letting go at a chosen climb angle. Each run reported average and peak speed, the biggest single-frame change, wall hits, landings, floor scrapes and missed lines. Values were changed one at a time until:

1. Relaxed never scraped, hit a wall or landed, for release angles from -10 to 25 degrees and with rapid tapping.
2. Its biggest single-frame change stayed small. Forgiveness was tuned first, speed second.
3. Average speed sat a little under the top speed setting, and peaks a little over it.

The other presets started from Relaxed and moved a few values each. The same scripted player then flew the real sandbox at 30, 60 and 144 fps.

## Known limits

- A scripted player judged the feel numbers. Human playtesting has not shaped them yet.
- The movement ray is thin. The host's own character collision must do the rest.
- Rocket still changes direction sharply when it has to dodge a bridge, and misses more often than the others.
- Moving anchors work only through the host's anchor hook, and the line does not follow them by itself.
