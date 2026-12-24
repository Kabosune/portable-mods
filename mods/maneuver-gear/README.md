# Maneuver Gear

Two hooks on cables, one from each hip, a winch and a bottle of gas. Fire left and right, reel in, let go, and fly between buildings.

- **Two real cables:** each side fires, holds, reels and lets go on its own. A cable can only pull.
- **Speed you keep:** reeling and gas add speed, and letting go keeps all of it.
- **Easy by default:** hold both hooks and the reel, and the gear picks good spots and lets go once you are past them. Press again for the next ones.
- **Automatic hooks, if you want them:** you steer, jump and use gas, and the gear fires, reels and lets go.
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
| Both hooks | `F` or middle mouse | `Y` | Both |
| Automatic hooks on / off | `G` | D-pad Right | Auto |
| Reel in | `Space` | `RB` or `A` | By itself |
| Jump, wall kick (no hook out) | `Space` | `A` | Jump |
| Gas | `Shift` | `LB` or `X` | Gas |
| Let cable out, dive, slide | `Ctrl` or `C` | `B` | — |
| Steer | `WASD` | Left stick | Left stick |
| Look | Mouse | Right stick | Drag anywhere, also from the buttons |
| First person | `V` | — | View |
| Restart | `R` | — | Restart |
| Enter / leave | `M` | `L3` + D-pad Down / D-pad Up | Menu, Play Maneuver Gear / Exit |

**One press, one hook.** After a cable has ended, for whatever reason, that hook stays in until you press again. A button held with nothing in reach waits for the first spot; a tap into nothing is over. **Re-hook while held**, off by default, makes a held button hook the next spot by itself.

The hook buttons mix freely: a hook stays out while its own button or the one for both holds it. If only one side has something in reach, Both fires that one.

Gas pushes where you steer. Looking far up or down tilts it; around the usual view it pushes level.

On touch, a tap on a hook stays hooked until the next tap, and a longer press lets go with the thumb. Turn off **Easy touch controls** in the menu to use the settings below instead.

**First flight:** run off the roof, hold both hooks and `Space`, and steer with the mouse. Press again when a cable lets go, then try letting go yourself as you climb.

## Presets

| Preset | Character |
| :--- | :--- |
| **Flow** (default) | Quick and forgiving. Cables let go once you are past them, and flight bends around walls |
| **Heavy** | Physical. Cables hold until you let go, gas is short, and swings and timing make the speed |
| **Storm** | Very fast: long cables, a violent winch, plenty of gas |
| **Custom** | Your own values, starting from Flow. Changing any setting switches to it |

Scripted players flying the practice town for 60 s at 60 fps. Those that never press twice need re-hook; "presses again" takes 0.2 s to do so:

| Preset | Player | To 30 m/s | Average | Peak | Under 12 m/s | On foot | Crashes |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| Flow | Holds both, reels, re-hook on | 0.6 s | 46 m/s | 60 m/s | 2% | 0% | 0 |
| Flow | Left, right, left | 0.7 s | 44 m/s | 56 m/s | 0% | 1% | 0 |
| Flow | One hook, re-hook on | 0.6 s | 46 m/s | 58 m/s | 0% | 0% | 0 |
| Flow | Both and gas, re-hook on | 0.6 s | 48 m/s | 61 m/s | 0% | 0% | 0 |
| Flow | No reel, no gas | 1.7 s | 26 m/s | 45 m/s | 2% | 1% | 0 |
| Flow | Presses both again | 0.8 s | 47 m/s | 58 m/s | 0% | 0% | 0 |
| Flow | Plays well | 0.6 s | 47 m/s | 58 m/s | 0% | 0% | 0 |
| Flow | Automatic | 0.9 s | 43 m/s | 59 m/s | 2% | 0% | 0 |
| Flow | Automatic and gas | 0.8 s | 49 m/s | 58 m/s | 0% | 0% | 0 |
| Heavy | Holds both, reels, re-hook on | 1.0 s | 30 m/s | 53 m/s | 14% | 3% | 0 |
| Heavy | Left, right, left | 1.0 s | 29 m/s | 51 m/s | 16% | 4% | 0 |
| Heavy | One hook, re-hook on | 1.0 s | 27 m/s | 52 m/s | 14% | 4% | 0 |
| Heavy | Both and gas, re-hook on | 1.0 s | 18 m/s | 53 m/s | 57% | 3% | 0 |
| Heavy | No reel, no gas | 1.5 s | 12 m/s | 44 m/s | 72% | 73% | 0 |
| Heavy | Presses both again | 1.2 s | 26 m/s | 51 m/s | 25% | 1% | 0 |
| Heavy | Plays well | 1.1 s | 31 m/s | 51 m/s | 15% | 3% | 0 |
| Heavy | Automatic | 0.9 s | 43 m/s | 55 m/s | 0% | 2% | 0 |
| Heavy | Automatic and gas | 1.0 s | 44 m/s | 56 m/s | 0% | 3% | 0 |
| Storm | Holds both, reels, re-hook on | 0.4 s | 79 m/s | 102 m/s | 0% | 0% | 0 |
| Storm | Left, right, left | 0.4 s | 74 m/s | 95 m/s | 0% | 0% | 0 |
| Storm | One hook, re-hook on | 0.4 s | 76 m/s | 101 m/s | 0% | 0% | 0 |
| Storm | Both and gas, re-hook on | 0.4 s | 79 m/s | 97 m/s | 0% | 0% | 0 |
| Storm | No reel, no gas | 1.3 s | 36 m/s | 67 m/s | 0% | 1% | 0 |
| Storm | Presses both again | 0.6 s | 78 m/s | 98 m/s | 0% | 0% | 0 |
| Storm | Plays well | 0.4 s | 81 m/s | 98 m/s | 0% | 0% | 0 |
| Storm | Automatic | 0.7 s | 78 m/s | 100 m/s | 0% | 0% | 0 |
| Storm | Automatic and gas | 0.6 s | 79 m/s | 98 m/s | 0% | 0% | 0 |

## Automatic hooks

Off by default. Switch it on with `G`, D-pad Right, the **Auto** button or the menu; it works with every preset, and the screen shows **AUTO HOOKS ON**.

- **Start:** jump while moving, run off a roof, or use gas. Standing, walking and looking around never fire a hook.
- **Turn:** push the stick where you want to go. The next hooks come from that side.
- **Stop:** let go of the stick. Both hooks let go and you slow down. Pulling back turns you round. `Ctrl` also lets go.
- **Jump on a cable:** lets go with a hop, and the hooks wait for about half a second.
- **Look up** to climb: harder reeling at the bottom of each swing and a later release. **Look down** to come lower on flat arcs. Small looks change nothing. **Camera steers height** sets how strong this is, 0 turns it off.
- **Nothing in reach:** you fall and run on as usual, until there is something to hook.

The same course with the camera held up or down:

| Preset | Looking | Average height | Average speed | Under 12 m/s |
| :--- | :--- | ---: | ---: | ---: |
| Flow | 35 degrees down | 17 m | 45 m/s | 1% |
| Flow | 20 degrees down | 29 m | 42 m/s | 2% |
| Flow | level | 54 m | 43 m/s | 2% |
| Flow | 20 degrees up | 54 m | 45 m/s | 0% |
| Flow | 35 degrees up | 65 m | 42 m/s | 0% |
| Heavy | 35 degrees down | 8 m | 42 m/s | 1% |
| Heavy | 20 degrees down | 8 m | 42 m/s | 1% |
| Heavy | level | 15 m | 43 m/s | 0% |
| Heavy | 20 degrees up | 36 m | 44 m/s | 0% |
| Heavy | 35 degrees up | 59 m | 42 m/s | 1% |
| Storm | 35 degrees down | 45 m | 68 m/s | 0% |
| Storm | 20 degrees down | 67 m | 66 m/s | 0% |
| Storm | level | 64 m | 78 m/s | 0% |
| Storm | 20 degrees up | 79 m | 77 m/s | 0% |
| Storm | 35 degrees up | 87 m | 71 m/s | 0% |

Height is paid for with speed. The same moments of level flight, 3 s later:

| Preset | Looking | Height | Forward speed | Speed |
| :--- | :--- | ---: | ---: | ---: |
| Flow | 35 degrees down | 39 m | 38.6 m/s | 43.2 m/s |
| Flow | level | 51 m | 40.7 m/s | 43.6 m/s |
| Flow | 35 degrees up | 61 m | 38.5 m/s | 42.3 m/s |
| Flow | 3 s up, then 5 s down | 35 m | 39.7 m/s | 45.0 m/s |
| Heavy | 35 degrees down | 6 m | 40.5 m/s | 42.6 m/s |
| Heavy | level | 12 m | 43.0 m/s | 44.3 m/s |
| Heavy | 35 degrees up | 35 m | 40.6 m/s | 43.2 m/s |
| Heavy | 3 s up, then 5 s down | 7 m | 46.3 m/s | 48.1 m/s |
| Storm | 35 degrees down | 71 m | 51.6 m/s | 63.6 m/s |
| Storm | level | 74 m | 64.1 m/s | 71.3 m/s |
| Storm | 35 degrees up | 91 m | 54.6 m/s | 65.5 m/s |
| Storm | 3 s up, then 5 s down | 58 m | 58.3 m/s | 70.2 m/s |

## Hook steers momentum

A slider above the presets, 0 by default. Each hook that catches bends your flight toward where you look, or halfway between that and the stick when you steer.

- It only turns your speed and never adds any.
- One hook turns you by up to 50 degrees at full strength, 25 at half, eased over about 0.3 s. Hooks in quick succession share that allowance, which comes back at 60 degrees per second.
- It never turns you round to straight behind, into a wall, or away from the cable that caught.
- It works by hand and with automatic hooks, with every preset. **0.5** is a good first value.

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
| Re-hook while held | on / off | off | off | off | Off: one press, one hook. On: a held button hooks the next spot after a cable ended by itself. |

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
| `core/test_maneuver_gear.c` | Tests. `--report` prints the flight tables above |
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
