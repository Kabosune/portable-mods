# Web Swing (`web_swing`)

Swinging on webs, with the feel of **Web Shooters 0.1.1** kept exactly: aim at a wall, hold to swing, let go to fly off. Pure C11 (`core/web_swing.h` / `core/web_swing.c`), no OS or engine code. The host supplies rays, input, delta time and the player's state.

To add it to a game, read [PORTING.md](PORTING.md).

## Licence: GPL-3.0, not MIT

This folder is **GPL-3.0-only** ([LICENSE](LICENSE)), unlike the MIT modules in this repository. It is ported from [GTA-6-Webshooters](https://github.com/dreddsy/GTA-6-Webshooters) by **dreddsy** (GPL-3.0), by way of Web Shooters 0.1.1.

- A program that contains this module has to be offered as a whole under GPL-3.0, with its source, when you give it to others.
- Do not copy code from here into the MIT modules.
- The Testing Sandbox does not contain it.
- One file goes the other way: the test page uses the sandbox's [`webhid_controller.js`](web/mit/webhid_controller.js) unchanged (`sandbox/web/webhid_controller.js`, blob `1e6f11050faa636d2f60e81a0f01a44c0a2833c0`). It stays under the MIT License, whose text is beside it in [web/mit/LICENSE](web/mit/LICENSE) and is published with the page. To update it, copy the sandbox's file again.

## What it covers

- **Aiming:** a straight ray, then a 3 m and a 6 m wide sweep around it. The range grows with height.
- **Swinging:** first jump, reeling in, steering along the arc, coming to rest under a held web, staying clear of the ground.
- **Release:** the throw at the end, the launch over a wall's edge, a tap that throws the player up, and the web that comes off by itself.
- **Everything around it:** steering in the air, skids and the jump off them, landings, wall bumps, sliding along walls, and webs on moving actors (dragged behind or lifted).
- **The swing camera**, because 0.1.1 aims from where that camera stands. It is an offset for the host's camera and can be switched off.

The rest is in layers you can leave out. They read the swing after each step and never change it:

| Layer | Files | What it gives the host |
|---|---|---|
| Movement | `core/web_swing` | Everything above |
| Animation | `anim/web_swing_anim`, `anim/wsa_motion`, `anim/wsa_clips_data.c`, `anim/wsa_moves_data.c` | A pose on a generic 20-joint humanoid: swings, tricks, landings, skids, hands on the web, fingers. Full, Minimal, Classic or Off |
| Effects | `fx/web_swing_fx` | Webs, threads on the wall, the web that was let go, dust, aim marker, cuffs, how loud each sound loop is |
| Sound | `fx/web_swing_sound` | The sounds, worked out from noise and sines |

## Inventory

Every feature of Web Shooters, and where it is now.

| Feature | Here |
|---|---|
| Swing, release, air steering, tap throw, skids, landings, moving anchors | Core, exactly 0.1.1's |
| Swing camera, on / off, strength | Core |
| Size of the world, range, strength, gravity, wait between webs | Core, `ws_params_t` |
| Top speed, acceleration, air resistance, kept speed | Core, `ws_params_t`. New here, off by default |
| Animations: 71 clips for one and two hands, throws, putting them on, 9 release tricks, falls, wall hits, skids; the calm pose | Animation layer |
| Animations Full (now the new moves below; the original's is called Classic) / Minimal / Off, softer releases, looks at the camera, hands on the web, feet on the floor | Animation layer |
| Wound web, slack, the loose web after a release, threads that stay on the wall for 4 s | Effects layer |
| Aim marker, dust, cuffs on the wrists (off by default) | Effects layer; the host draws them |
| Own sounds: shot, release, landing, hit, on / off, wind, rope, skid; volume | Sound layer |
| Button layout: ZR shoots, L + right on / off, L + left swing camera, A jumps; F8 and F7 | Test page |
| Put on / take off now | `toggle_pressed` |
| **Left out** | **Why** |
| The game's own sounds instead of the mod's, its dust effects, the thread of its "HangingWeb" actor | They are the game's |
| Finger bones, the child's separate head and arm numbers, eyes that move by themselves | Measured on or made for that character. Here: `grip`, `wsa_skeleton_t`, and `eye_yaw` / `eye_up` for rigs with eyes |
| Link moved by position or velocity, Turn Link, keeping the shoot button from the game | How that mod reaches into its game. A host does this itself |
| Web timing in frames, web brightness by the game's clock, rays for webs behind walls | Work around that game's renderer. A depth buffer does the last one |
| Menu page and key bindings, debug overlay, detailed log | Belong to that mod's framework |
| Hookshot look (pull request 35) | Changes one of that game's items |
| Custom map fix (pull request 36) | About that game's collision actors. The rule behind it is in [PORTING.md](PORTING.md), "Moving actors" |
| Rumble | Web Shooters has none |

## Where it comes from

| | |
|---|---|
| Source | [`Kabosune/oot-remake-modding`](https://github.com/Kabosune/oot-remake-modding), `mods/web-shooters/src/swing.c` with `wmath.h` and `web.h` |
| Commit | `81885133b8abc252167b4d24b04c0bef093a9b8e` (pull request #29, version 0.1.1) |
| Checked against `main` | `960fb49847a228fbcf252a0c075de9048936da50`, 23 December 2026: no file of the mod has changed since 0.1.1 |
| Animations, effects, sounds | the same repository at `234086086255ac0b47c965fb80eeedba7b712bca` (draft pull request #33). Files, and how to take over newer ones: [anim/SOURCE.txt](anim/SOURCE.txt) |
| Original | [`dreddsy/GTA-6-Webshooters`](https://github.com/dreddsy/GTA-6-Webshooters), commit `59bf974eae3ba79d773db172b80ae48ead9f6e52` |

## What differs from 0.1.1

On usable input nothing about the movement does. The differences are:

| Difference | Why |
|---|---|
| Z-up axes at the boundary instead of Y-up | Same frame as `quake-movement` and `grapple`. The solver still runs in the original's axes; the conversion only moves components and flips one sign, so it is exact |
| One `ws_state_t` per player instead of one global state | Several players, snapshots |
| `ws_params_t` is read only | The original writes clamped settings back into its global |
| Clips, sound volumes and the loose web are in the layers, not in the core. The two reasons it logged are fields: `last_release`, `last_return` | Presentation |
| The core asks for 1 or 9 fewer rays on the step a web is let go. The animation layer asks for them | They only choose an animation |
| Positions, directions and speeds of 10⁹ m or more count as unusable, like NaN | The original checks for NaN and Inf only. A finite 1e30 gets through and comes back as a useless position, speed, facing or camera offset |

What the original already guards, and this keeps: NaN and Inf from the host, delta time that is zero, negative or not finite (nothing moves, button presses wait), and long frames (counted as at most 4/30 s, so below 7.5 fps the player flies slower than the clock).

## Speed settings

0.1.1 has no air resistance. It feels like it because the level speed is cut to 21 m/s in every step, and steering on a web fades out towards 26 m/s. Four settings change that. At their defaults, or left at zero, everything is bit for bit 0.1.1. What each value means is in [PORTING.md](PORTING.md), section 6.

The test page has three presets. Measured by `core/test_web_swing_speed.c`, with a simple player swinging down an endless street for a minute at 60 fps:

| Preset | Range | Gravity | Wait | Top speed | Acceleration | Resistance | Kept | Measured top | Average after 20 s | Time to 21 / 30 / 45 / 60 m/s |
|---|---|---|---|---|---|---|---|---|---|---|
| Classic (0.1.1) | 100 % | 100 % | 1.5 s | 21 m/s | 100 % | none | none | 21.0 m/s | 20.6 m/s | 1.1 s / - / - / - |
| Fast | 120 % | 100 % | 1.0 s | 36 m/s | 150 % | none | 50 % | 43.9 m/s | 34.7 m/s | 1.0 / 1.5 s / - / - |
| Blazing | 150 % | 130 % | 0.6 s | 63 m/s | 200 % | 3 % | 70 % | 61.2 m/s | 41.6 m/s | 0.8 / 1.3 / 4.9 / 8.5 s |

- Flights at 30 and 120 fps stay within 8 % of these top speeds, averages and distances.
- With any speed setting on, webs reach farther the faster you are (up to twice as far), the launch over an edge keeps 70 % of your speed, and the swing camera widens a little more.
- "No limit" still stops at 120 m/s. With everything at its most, the player gets there in seconds and stays there.

## The moves of Full

Classic shows the clips of Web Shooters as they are. Full puts 37 moves of its own above them, typed in as angles in `anim/tools/moves.py`, and works out the rest from the swing's state in `anim/wsa_motion.c`:

- **Swings:** six ways to swing, never the same twice in a row, two more close to the ground, and hanging. The place on the arc drives them: caught, stretched, loaded at the bottom, kicked up, floating at the top.
- **Throws:** five, with the whole body behind the arm.
- **Tricks:** eleven, plus the original's. The choice depends on the arc and on the time until the ground, and none of the last three comes again.
- **In the air:** rising, floating, falling, diving, and reaching for the ground just before it.
- **Landings:** soft, hard, or a roll, by the speed.
- **On top of all of them:** every joint follows on its own spring, the outer ones later. Limbs give way to load, wind and turning. The head looks at the anchor, then where the swing goes. Fingers point, open and close. Hands, knees and feet stay on the outside of a wall that was hit.

Speeds go through curves that flatten out, so the poses also hold at the fast presets.

## What differs in the layers

- **The body.** The poses are typed in as angles, and none of them came out of a game. They are baked on a skeleton made from common body proportions, not on Link's. So hands and feet end up in slightly other places, and in 13 clips on the ground the hips are up to 5 % of the hip height higher or lower.
- **Turns** use exact sines instead of a quick approximation. Next to the original's player, on the same skeleton, joints are a few thousandths of a millimeter apart on average over 584,000 poses. This holds for Classic and Minimal. The largest gap is 2.4 cm, in the first five frames of putting the shooters on. An earlier gap of 12 cm, once after a switch to Minimal, came from rounding: 0.00000004 of a pose was left over and counted as a pose to fade from. Now less than 0.0001 counts as none.
- **The shaking of a web** follows real time. The original counts 1/30 s per frame.
- **Animation Off** shows the host's own animation. The web then starts beside the body, as in the original.
- On the frame of a landing the knees can fold by up to 60 degrees at once, because the floor stops the feet. The original does the same. Full spreads it over a few frames.

## Tests

`scripts/run-tests.ps1` runs them with the other suites. By hand, from the repository's root:

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/web-swing/core/web_swing.c mods/web-swing/fixtures/original_host.c mods/web-swing/core/test_web_swing.c -lm -o test_web_swing && ./test_web_swing
```

**Parity.** The unmodified 0.1.1 `swing.c` ([fixtures](fixtures/SOURCE.txt)) is compiled and run behind a stub host next to the new core. Both get the same inputs, and each flies its own player from its own output. After every step the test compares mode, position, velocity, facing, anchor, swing center, rope length, aim, events, camera, both reasons and every ray asked for. **The tolerance is zero: all bits must be equal** (only -0 and 0 count as the same). The one exception is the ray count on a release, listed above.

The flights are scripted ones at 30, 60 and 120 fps, plus random ones through five places with other settings, body sizes, uneven frames, bad delta times, NaN and Inf from the host, and rays that miss or return nonsense. The test fails if any mode, event or reason was not reached. The one it does not demand is the original's "bad numbers" way out, a safety net no input here gets to.

**Speed.** `core/test_web_swing_speed.c`: every speed setting and preset at 30, 60 and 120 fps, streets with and without gaps, a 0.2 m thin wall across the way at up to 120 m/s, bad values, and zeroed settings giving exactly the default flight.

**Parity with the layers on.** `anim/test_parity_with_layers.c` is the same test with the animation and effects layers running after every step. The movement must stay bit for bit the same. So must the chosen clip with its place and fade, the loose web, the loop volumes, and the rays asked for on a release.

**Layers and controller.** `anim/test_web_swing_anim.c`: usable numbers, no jumps at 30, 60 and 120 fps, bad delta times, hands towards the web, feet on the floor, changing the style in mid-air, bodies of 0.9 to 2.4 m, and flights at up to 129 m/s in which nearly every move of Full comes up. `fx/test_web_swing_fx.c`: webs, wall threads, dust, sounds. `web/test_pad.c`: dead zones, trigger, look speed at every frame rate, three button layouts, and a controller unplugged on a web.

**Connecting.** `python web/test_pads.py <built page>` runs the page in Edge or Firefox with simulated controllers: USB and Bluetooth reports of the four PlayStation pads, the same pad through WebHID and the Gamepad API at once, refused permission, unplugging on a web, coming back. It needs Playwright and is not part of `run-tests.ps1`.

**By hand, when re-syncing.** `anim/tools/bake.py --check` compares the clips with the original's, and `anim/tools/compare_player.py` runs the original's animation code next to this one, as Classic and Minimal.

**By eye.** `python anim/tools/film.py <folder> [scene ...]` draws contact sheets of the test page's player without a browser: every swing, trick, landing and skid from several sides, and runs at the three speed presets. It needs gcc and Pillow.

`test_web_swing 300 600` compares random flights 600 to 899, so a longer run can be split over several processes.

**Not covered:** the comparison runs on a PC and in WebAssembly, not on the console 0.1.1 was built for. A compiler that merges multiply and add (Clang does on ARM) can differ from another compiler in the last bits, for both cores.

## Browser test page

[`web/`](web) is a small standalone page: a town of boxes and a made-up courier built from rounded shapes, with all the layers on. It has its own WebAssembly file and links nothing of the sandbox. The deployed one is at <https://kabosune.github.io/portable-mods/test/web-swing/>.

```sh
sh mods/web-swing/web/build.sh out/web-swing   # needs Emscripten's emcc on PATH
```

Serve the folder over HTTP to try it.

| | Mouse and keyboard | Controller (Xbox / PlayStation / Switch) |
|---|---|---|
| Swing, let go to fly off | Left mouse button | RT / R2 / ZR |
| Look, steer | Mouse, W A S D | Right stick, left stick |
| Jump, also off a skid | Space | A / Cross / A |
| Web shooters on / off | E or F8 | L + d-pad right |
| Swing camera | C or F7 | L + d-pad left |
| Settings | Tab | Menu / Options / + |
| Start again | R | View / Create / - |

### Connecting a controller

| Browser | DualSense, DualSense Edge, DualShock 4 | Any other controller |
|---|---|---|
| Chrome, Edge and other browsers with WebHID | Plug it in or pair it, click **Connect controller**, choose it in the browser's list. From then on it connects by itself, also after unplugging | Plug it in or pair it, press a button |
| Firefox, Safari and others without WebHID | Plug it in or pair it, press a button | The same |

A DualSense also works in Chrome and Edge without the click, through the Gamepad API. [`web/pads.js`](web/pads.js) picks the one source that counts: while a pad is connected through WebHID, its Gamepad API copy is ignored. Another controller takes over when it is used while the first one lies still. Unplugging lets go of the web. The button is also in the settings, and disconnects while a pad is connected.

The settings start at Web Shooters' defaults and are kept in the browser. The preset buttons Classic, Fast and Blazing set all values of the swing except the camera's. The current speed is at the bottom of the picture. Look speed and reversed look are the page's own.

## Credits

- **[dreddsy](https://github.com/dreddsy):** GTA-6-Webshooters, the original swing
- **KaboWabo/Kabosune (me :3):** Web Shooters and this module
- **AI Assistance:** Claude Opus 5.6
