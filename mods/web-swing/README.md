# Web Swing (`web_swing`)

Swinging on webs, with the feel of **Web Shooters 0.1.1** kept exactly: aim at a wall, hold to swing, let go to fly off. Pure C11 (`core/web_swing.h` / `core/web_swing.c`), no OS or engine code. The host supplies rays, input, delta time and the player's state.

To add it to a game, read [PORTING.md](PORTING.md).

## Licence: GPL-3.0, not MIT

This folder is **GPL-3.0-only** ([LICENSE](LICENSE)), unlike the MIT modules in this repository. It is ported from [GTA-6-Webshooters](https://github.com/dreddsy/GTA-6-Webshooters) by **dreddsy** (GPL-3.0), by way of Web Shooters 0.1.1.

- A program that contains this module has to be offered as a whole under GPL-3.0, with its source, when you give it to others.
- Do not copy code from here into the MIT modules.
- The Testing Sandbox does not contain it.

## What it covers

- **Aiming:** a straight ray, then a 3 m and a 6 m wide sweep around it. The range grows with height.
- **Swinging:** first jump, reeling in, steering along the arc, coming to rest under a held web, staying clear of the ground.
- **Release:** the throw at the end, the launch over a wall's edge, a tap that throws the player up, and the web that comes off by itself.
- **Everything around it:** steering in the air, skids and the jump off them, landings, wall bumps, sliding along walls, and webs on moving actors (dragged behind or lifted).
- **The swing camera**, because 0.1.1 aims from where that camera stands. It is an offset for the host's camera and can be switched off.

Left out: animations, drawing the web, sounds, the hookshot look, and everything taken from a game.

## Where it comes from

| | |
|---|---|
| Source | [`Kabosune/oot-remake-modding`](https://github.com/Kabosune/oot-remake-modding), `mods/web-shooters/src/swing.c` with `wmath.h` and `web.h` |
| Commit | `81885133b8abc252167b4d24b04c0bef093a9b8e` (pull request #29, version 0.1.1) |
| Checked against `main` | `960fb49847a228fbcf252a0c075de9048936da50`, 23 December 2026: no file of the mod has changed since 0.1.1 |
| Original | [`dreddsy/GTA-6-Webshooters`](https://github.com/dreddsy/GTA-6-Webshooters), commit `59bf974eae3ba79d773db172b80ae48ead9f6e52` |

## What differs from 0.1.1

On usable input nothing about the movement does. The differences are:

| Difference | Why |
|---|---|
| Z-up axes at the boundary instead of Y-up | Same frame as `quake-movement` and `grapple`. The solver still runs in the original's axes; the conversion only moves components and flips one sign, so it is exact |
| One `ws_state_t` per player instead of one global state | Several players, snapshots |
| `ws_params_t` is read only | The original writes clamped settings back into its global |
| No clips, sound volumes, loose strand or log lines. The two reasons it logged are fields: `last_release`, `last_return` | Presentation |
| 1 or 9 fewer rays on the step a web is let go | The original looks at the ground once more there, only to choose an animation |
| Positions, directions and speeds of 10⁹ m or more count as unusable, like NaN | The original checks for NaN and Inf only. A finite 1e30 gets through and comes back as a useless position, speed, facing or camera offset |

What the original already guards, and this keeps: NaN and Inf from the host, delta time that is zero, negative or not finite (nothing moves, button presses wait), and long frames (counted as at most 4/30 s, so below 7.5 fps the player flies slower than the clock).

## Tests

`scripts/run-tests.ps1` runs them with the other suites. By hand, from the repository's root:

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/web-swing/core/web_swing.c mods/web-swing/fixtures/original_host.c mods/web-swing/core/test_web_swing.c -lm -o test_web_swing && ./test_web_swing
```

**Parity.** The unmodified 0.1.1 `swing.c` ([fixtures](fixtures/SOURCE.txt)) is compiled and run behind a stub host next to the new core. Both get the same inputs, and each flies its own player from its own output. After every step the test compares mode, position, velocity, facing, anchor, swing center, rope length, aim, events, camera, both reasons and every ray asked for. **The tolerance is zero: all bits must be equal** (only -0 and 0 count as the same). The one exception is the ray count on a release, listed above.

The flights are scripted ones at 30, 60 and 120 fps, plus random ones through five places with other settings, body sizes, uneven frames, bad delta times, NaN and Inf from the host, and rays that miss or return nonsense. The test fails if any mode, event or reason was not reached. The one it does not demand is the original's "bad numbers" way out, a safety net no input here gets to.

`test_web_swing 300 600` compares random flights 600 to 899, so a longer run can be split over several processes.

**Not covered:** the comparison runs on a PC and in WebAssembly, not on the console 0.1.1 was built for. A compiler that merges multiply and add (Clang does on ARM) can differ from another compiler in the last bits, for both cores.

## Browser test page

[`web/`](web) is a small standalone page: a town of boxes, a player on foot, a plain line for the web. It has its own WebAssembly file and links nothing of the sandbox.

```sh
sh mods/web-swing/web/build.sh out/web-swing   # needs Emscripten's emcc on PATH
```

Serve the folder over HTTP to try it.

## Credits

- **[dreddsy](https://github.com/dreddsy):** GTA-6-Webshooters, the original swing
- **KaboWabo/Kabosune (me :3):** Web Shooters and this module
- **AI Assistance:** Claude Opus 5.6
