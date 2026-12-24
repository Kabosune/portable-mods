# Rope Swing

Swing from buildings, walls and ledges on a line. Hold a button to catch one ahead of you, let go to fly.

- **Weight:** falling into a swing builds speed, the bottom is the fastest part, and letting go on the way up throws you forward and up.
- **Easy by default:** the core picks the anchor, reels the line in over low ground, straightens swings along a street and softens the moment the line pulls tight.
- **Jump any time:** off the ground, off the line with your swing speed kept, or off a wall.
- **Walls are playable:** light touches slide, harder ones turn into a run up the wall, and none of them stop you dead.
- **Optional animation:** a ready-made character layer that holds the line, flips, lands and runs on walls, and cannot change how you move.
- **Misses are harmless:** with nothing in reach you simply keep flying, and holding the button catches the next good spot.
- **Pure C11:** no engine or OS code. You supply raycasts, input, delta time and player state; you get movement and events back.

It is separate from `mods/grapple`, which pulls you to a point. This one swings.

## Try it

Run the [sandbox](../../sandbox/README.md) and press `O`, or start it with `--mode rope`. In the browser add `?mode=rope` to the address, or tap Menu, then Play Rope Swing.

| Action | Keyboard / mouse | Controller | Touch |
| :--- | :--- | :--- | :--- |
| Swing (hold), let go to fly | `LMB`, `RMB` or `Q` | `RT`, `LT` or `LB` | Swing |
| Steer | `WASD` | Left stick | Left stick |
| Look | Mouse | Right stick | Drag anywhere, also from Swing |
| Jump, also off the line or a wall | `Space` | `A` | Either Jump |
| First person | `V` | — | View |
| Restart | `R` | — | Restart |
| Enter / leave | `O` | `L3` + D-pad Up / D-pad Up | Menu, Play Rope Swing / Exit |

**Tip:** drop, catch on the way down, let go as you start to climb.

## Presets

Measured with a scripted player that holds forward and lets go at a 25 degree climb: 40 s along the test avenue at 60 fps.

| Preset | Character | Top speed setting | Average | Peak |
| :--- | :--- | ---: | ---: | ---: |
| **Relaxed** (default) | Easy, floaty, forgiving | 27 m/s | 23.9 m/s | 30.9 m/s |
| **Lively** | Quicker and springier | 36 m/s | 30.6 m/s | 38.3 m/s |
| **Heavy** | Strong gravity, little help; height and timing make the speed | 40 m/s | 33.9 m/s | 43.6 m/s |
| **Swift** | Long lines, high speed | 52 m/s | 44.5 m/s | 55.2 m/s |
| **Rocket** | Very fast | 78 m/s | 66.0 m/s | 79.7 m/s |
| **Custom** | Your own values, starting from Relaxed | | | |

Top speed is not a wall. Pushing fades out as you reach it and extra air drag fades in above it, so a steep dive can pass it and ease back.

## Settings

| Main | Range | What it does |
| :--- | :--- | :--- |
| Top speed | 12–100 m/s | Speed that holding forward can reach |
| Acceleration | 0–40 m/s² | Push along the swing |
| Air resistance | 0–0.6 /s | Speed lost per second at top speed |
| Gravity | 6–40 m/s² | Heavier and quicker, or more hang time |
| Line reach | 15–120 m | Farthest anchor |
| Swing steering | 0–240 deg/s | Turning on the line, costs no speed |
| Swing depth | 0–1 | Skim forward, or dive into deep arcs |
| Release boost | 0–20 m/s | Extra throw for a well-timed release |
| Press to swing, press to let go | on / off | Toggle instead of hold |
| Anchors | Automatic / Aimed | Find a good spot, or use only what you point at |

| Advanced | Range | What it does |
| :--- | :--- | :--- |
| Ground clearance | 0–12 m | Room kept under your feet |
| Shorten line | 0–0.6 | Share of the line pulled in during a swing |
| Reel speed | 0–30 m/s | How fast it shortens; 0 is a fixed length |
| Fall speed kept | 0–1 | Falling speed turned into swing speed at the catch |
| Straighten swings | 0–1 | Swing under the anchor, or straight ahead |
| Jump off the line | 0–20 m/s | Upward kick for jumping while swinging |
| Search width | 5–90 deg | How far to each side Automatic looks |
| Let go over the top | on / off | Releases when you rise above the anchor |
| Air steering | 0–240 deg/s | Turning in free flight |
| Run speed, Jump speed | 3–20 m/s | On foot |
| Wall kick | 0–20 m/s | Push off a wall when you jump against it; 0 is off |
| Slide braking | 2–40 m/s² | Slowing down after a fast landing |
| Camera help | 0–1 | View drifts toward your travel direction |

## Files

| File | What it is |
| :--- | :--- |
| `core/rope_line.h/.c` | One line with its own state. Usable alone, or several on one body |
| `core/rope_swing.h/.c` | Anchors, swinging, flight, ground, settings, presets, events |
| `core/rope_motion.h/.c` | Optional read-only description of what the body is doing, for animation |
| `anim/rope_anim.h/.c` | Optional character animation, using the clips of [`swing-poses`](../swing-poses/README.md) |
| `anim/test_rope_anim.c`, `anim/scenes.h` | Its tests on 21 played scenes. `--report` prints what was measured |
| `anim/preview.py` | Draws any scene as image strips from four sides |
| `core/test_rope_swing.c` | Tests. `--report` prints the speed table above |
| [`PORTING.md`](PORTING.md) | Putting it in a game |
| [`DESIGN.md`](DESIGN.md) | Why it works the way it does |

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/rope-swing/core/rope_line.c mods/rope-swing/core/rope_swing.c mods/rope-swing/core/rope_motion.c mods/rope-swing/core/test_rope_swing.c -lm -o test_rope_swing && ./test_rope_swing
```

## Credits

- **Author & Maintainer:** KaboWabo/Kabosune (me :3)
- **AI Assistance:** Claude Opus 5.6

[MIT](../../LICENSE)
