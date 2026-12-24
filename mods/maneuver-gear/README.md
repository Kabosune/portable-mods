# Maneuver Gear

Two hooks on cables, one from each hip, a winch and a bottle of gas. Fire left and right, reel in, let go, and fly between buildings.

- **Two real cables:** each side fires, holds, reels and lets go on its own. A cable can only pull.
- **Speed you keep:** reeling and gas add speed, and letting go keeps all of it.
- **Easy by default:** hold both hooks and the reel, and the gear picks good spots, lets go once you are past them and hooks the next ones.
- **Clear aim:** a mark per side shows where that hook would land. No mark means nothing is in reach on that side.
- **Walls and ground are soft:** flight bends along them, and a jump kicks off a wall.
- **Optional animation:** a ready-made character layer that cannot change how you move.
- **Pure C11:** no engine or OS code. You supply raycasts, input, delta time and player state; you get movement and events back.

It is separate from [`rope-swing`](../rope-swing/README.md) (one line, pendulum arcs) and `grapple` (pulls you to one point).

## Try it

Run the [sandbox](../../sandbox/README.md) and press `M`, or start it with `--mode gear`. In the browser add `?mode=gear` to the address, or tap Menu, then Play Maneuver Gear.

| Action | Keyboard / mouse | Controller | Touch |
| :--- | :--- | :--- | :--- |
| Left hook | `LMB` or `Q` | `LT` | Hook L |
| Right hook | `RMB` or `E` | `RT` | Hook R |
| Reel in | `Space` | `RB` or `A` | By itself |
| Jump, wall kick (no hook out) | `Space` | `A` | Jump |
| Gas | `Shift` | `LB` or `X` | Gas |
| Let cable out, dive, slide | `Ctrl` or `C` | `B` | — |
| Steer | `WASD` | Left stick | Left stick |
| Look | Mouse | Right stick | Drag anywhere, also from Hook R, Gas and Jump |
| First person | `V` | — | View |
| Restart | `R` | — | Restart |
| Enter / leave | `M` | `L3` + D-pad Down / D-pad Up | Menu, Play Maneuver Gear / Exit |

On touch, a tap on a hook stays hooked until the next tap, and a longer press lets go with the thumb. Turn off **Easy touch controls** in the menu to use the settings below instead.

**First flight:** run off the roof, hold both hooks and `Space`, and steer with the mouse. Then try letting go as you climb.

## Presets

| Preset | Character |
| :--- | :--- |
| **Flow** (default) | Quick and forgiving. Cables let go once you are past them, and flight bends around walls |
| **Heavy** | Physical. Cables hold until you let go, gas is short, and swings and timing make the speed |
| **Storm** | Very fast: long cables, a violent winch, plenty of gas |
| **Custom** | Your own values, starting from Flow. Changing any setting switches to it |

Scripted players flying the practice town for 60 s at 60 fps:

| Preset | Player | To 30 m/s | Average | Peak | Under 12 m/s | On foot | Crashes |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| Flow | Holds both, reels | 0.6 s | 46 m/s | 60 m/s | 2% | 0% | 0 |
| Flow | Left, right, left | 0.7 s | 43 m/s | 58 m/s | 0% | 1% | 0 |
| Flow | One hook | 0.6 s | 46 m/s | 58 m/s | 0% | 0% | 0 |
| Flow | Both and gas | 0.6 s | 48 m/s | 61 m/s | 0% | 0% | 0 |
| Flow | No reel, no gas | 1.7 s | 27 m/s | 50 m/s | 10% | 1% | 0 |
| Heavy | Holds both, reels | 1.0 s | 30 m/s | 53 m/s | 14% | 3% | 0 |
| Heavy | Left, right, left | 1.0 s | 29 m/s | 51 m/s | 16% | 4% | 0 |
| Heavy | One hook | 1.0 s | 27 m/s | 52 m/s | 14% | 4% | 0 |
| Heavy | Both and gas | 1.0 s | 25 m/s | 52 m/s | 25% | 2% | 0 |
| Heavy | No reel, no gas | 1.5 s | 12 m/s | 44 m/s | 73% | 77% | 0 |
| Storm | Holds both, reels | 0.4 s | 79 m/s | 102 m/s | 0% | 0% | 0 |
| Storm | Left, right, left | 0.4 s | 75 m/s | 99 m/s | 0% | 0% | 0 |
| Storm | One hook | 0.4 s | 76 m/s | 101 m/s | 0% | 0% | 0 |
| Storm | Both and gas | 0.4 s | 82 m/s | 99 m/s | 0% | 0% | 0 |
| Storm | No reel, no gas | 1.3 s | 43 m/s | 78 m/s | 5% | 3% | 0 |

## Settings

| Main | Range | Flow | Heavy | Storm | What it does |
| :--- | :--- | ---: | ---: | ---: | :--- |
| Top speed | 15–120 m/s | 46 | 44 | 78 | Speed that gas can reach. Dives and good reeling may pass it and ease back. |
| Reel power | 0–120 m/s² | 44 | 27 | 78 | How hard the winch pulls you toward your hooks. |
| Reel speed | 5–110 m/s | 42 | 30 | 70 | Speed the winch can pull you to. Faster than that it only holds on. |
| Gas power | 0–120 m/s² | 34 | 22 | 60 | Push while you hold gas, toward your move direction or where you look. |
| Gas burst | 0–30 m/s | 7 | 5 | 12 | Speed added at once each time you press gas. |
| Gas tank | 0.5–20 s | 5 | 2.6 | 7 | How long a full tank lasts. |
| Gas refill | 0–5 x | 0.9 | 0.4 | 1.5 | Seconds of gas regained per second in the air. Four times that on the ground. |
| Unlimited gas | on / off | off | off | off | The tank never empties. |
| Gravity | 4–40 m/s² | 17 | 25 | 20 | Higher feels heavier, lower gives more hang time. |
| Cable reach | 20–160 m | 80 | 70 | 120 | Farthest surface a hook can catch. |
| Aim assist | 0–1 | 0.75 | 0.45 | 0.85 | 0 hooks exactly where you point. Higher searches more of each side for a good spot. |
| Hook buttons | Hold / Press / Tap or hold | Hold | Hold | Hold | Hold: hooked while pressed. Press: again to let go. Tap or hold: a tap stays hooked, a longer press lets go with the button. |
| Reel by itself | on / off | off | off | off | Cables reel in as soon as they catch, without the reel button. |

| Cables | Range | Flow | Heavy | Storm | What it does |
| :--- | :--- | ---: | ---: | ---: | :--- |
| Hook speed | 60–1000 m/s | 340 | 200 | 600 | How fast a hook flies out. |
| Catch softness | 0.02–0.5 s | 0.14 | 0.1 | 0.12 | How gently a cable pulls tight. |
| Momentum kept | 0–1 | 0.95 | 0.8 | 0.97 | Share of your speed that survives when a cable pulls tight. |
| Passing distance | 0–12 m | 5 | 1.5 | 6.5 | Reeling flies past a hook this far from its wall. 0 pulls straight at it. |
| Search width | 10–85 deg | 60 | 50 | 60 | How far to its own side each hook looks at full aim assist. |
| Let go when past | on / off | on | off | on | A cable you are reeling lets go once you have flown past its hook. |
| Hook again while held | on / off | on | off | on | A held button finds the next spot after the cable let go by itself. |

| Body and camera | Range | Flow | Heavy | Storm | What it does |
| :--- | :--- | ---: | ---: | ---: | :--- |
| Air steering | 0–240 deg/s | 80 | 40 | 110 | How fast flight turns toward the direction you hold. Costs no speed. |
| Air push | 0–40 m/s² | 11 | 7 | 16 | How hard holding a direction pushes you in the air. |
| Air resistance | 0–0.6 /s | 0.05 | 0.07 | 0.04 | Share of your speed lost every second at top speed. |
| Run speed | 3–20 m/s | 9 | 8 | 11 | Speed on foot. |
| Jump speed | 3–20 m/s | 9 | 8.5 | 11 | Upward speed of a jump. |
| Wall kick | 0–20 m/s | 10 | 8 | 14 | Push off a wall when you jump against it. 0 turns it off. |
| Wall and ground help | 0–1 | 0.85 | 0.35 | 0.95 | How much flight bends along walls and the ground instead of crashing. |
| Slide braking | 1–40 m/s² | 7 | 9 | 6 | How quickly you slow down after a fast landing. |
| Camera help | 0–1 | 0.3 | 0.2 | 0.3 | How strongly the view drifts toward your travel direction. |

## Files

| File | What it is |
| :--- | :--- |
| `core/maneuver_gear.h/.c` | The mod: hooks, cables, winch, gas, flight, ground, settings, presets, events |
| `anim/gear_anim.h/.c` | Optional character animation, using the clips of [`swing-poses`](../swing-poses/README.md) |
| `core/practice_town.h` | The town of the sandbox as a list of boxes, also used by the tests |
| `core/flight.h` | Scripted players for the tests |
| `core/test_maneuver_gear.c` | Tests. `--report` prints the flight table above |
| `anim/test_gear_anim.c` | Tests of the animation. `--report` prints what was measured |
| [`PORTING.md`](PORTING.md) | Putting it in a game |
| [`DESIGN.md`](DESIGN.md) | Why it works the way it does |

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/maneuver-gear/core/maneuver_gear.c mods/maneuver-gear/core/test_maneuver_gear.c -lm -o test_maneuver_gear && ./test_maneuver_gear
```

## Credits

- **Author & Maintainer:** KaboWabo/Kabosune (me :3)
- **AI Assistance:** Claude Opus 5.6

[MIT](../../LICENSE)
