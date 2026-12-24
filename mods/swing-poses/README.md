# swing-poses

53 original clips of a body that hangs, flies, turns over, falls and lands, and a small pure C11 player for them. MIT.

- **[CLIPS.md](CLIPS.md)**: every clip with its name, length and a contact sheet. Start here to choose.
- **[PORTING.md](PORTING.md)**: how to use it in a game.

| Part | What it is |
| :--- | :--- |
| `core/swing_poses.h` / `.c` | 19-joint skeleton (lengths only), clip sampling, blending, springs, look-at, fingers, hand and foot contact |
| `core/sp_clips.h`, `core/sp_clips_data.c` | the baked clips, about 130 KB; written by `tools/bake.py` |
| `courier/` | a character: rounded cones for any renderer, standing, walking and running, a scarf and a bag that swing |
| `tools/poses.py` | the clips as joint angles, to edit; `body.py` says what the angles mean, `keys.py` joins them into movement |
| `tools/sheet.py` | draws the contact sheets in `sheets/` |

The player decides nothing. The caller says which clips play, how far along and how strongly, how the body moves, and where hands
and feet belong. It gives back a pose.

What it adds to a clip: arms and legs follow with weight, the wind and every change of speed pull at them, a body hanging on a line
gets long under load and folds without it, hands close around the line or lie flat on a surface, feet stand on slopes, and nothing
goes through the ground or a wall you name.

## Who uses it

[`mods/rope-swing/anim`](../rope-swing/PORTING.md) chooses clips for a rope-swinging character and is a complete example. The clips on the `wall_and_ground`
and `tricks_quick` sheets were added for it; they are as free of game logic as the rest.

## Tests

`scripts/run-tests.ps1` runs them with all others. On their own:

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/swing-poses/core/*.c -lm -o test_swing_poses && ./test_swing_poses
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/swing-poses/courier/*.c mods/swing-poses/core/swing_poses.c mods/swing-poses/core/sp_clips_data.c -lm -o test_courier && ./test_courier
```

## Changing the clips

```sh
python -B mods/swing-poses/tools/bake.py     # after editing poses.py
python -B mods/swing-poses/tools/sheet.py    # new contact sheets: needs gcc or clang, and Pillow
```

## Where it comes from

Every pose is typed in by hand as joint angles. Nothing was captured, traced or read from a game, a film or an asset pack, and the
skeleton uses common body proportions. Some of the poses and the courier were first made for other work of the same author, who
releases them here under the repository's [MIT license](../../LICENSE).

Credits: KaboWabo/Kabosune (me :3), with AI assistance from Claude Opus 5.6.
