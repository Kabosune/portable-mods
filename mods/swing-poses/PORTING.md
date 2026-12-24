# Porting swing-poses

Read [docs/PORTING_CONVENTIONS.md](../../docs/PORTING_CONVENTIONS.md) first. `core/` is pure C11 with no engine and no allocation;
link `core/swing_poses.c` and `core/sp_clips_data.c` and leave them as they are. `courier/` is optional.

## Axes and units

World: right-handed, +X right, +Y forward, +Z up, meters, seconds, radians. Quaternions are x, y, z, w. Convert at the edge:

| Engine | Position (x, y, z) here is | Quaternion |
| :--- | :--- | :--- |
| Unreal (cm, left-handed, X forward, Y right, Z up) | (Y, X, Z) / 100 | swap x and y, negate x, y and z |
| Unity (m, left-handed, Z forward, Y up) | (X, Z, Y) | swap y and z, negate x, y and z |
| Y-up right-handed, -Z forward (OpenGL, Godot) | (X, -Z, Y) | (x, -z, y, w) |

`[0]` is left and `[1]` is right in every pair.

## One frame

```c
static sp_track_t track;   /* sp_track_init, sp_state_init once */
static sp_state_t state;

if (something_begins) {
    sp_track_play(&track, SP_FLIP_BACK_STRAIGHT, 0.12f, 1, 0);   /* clip, fade in seconds, speed, mirrored */
}
sp_track_step(&track, dt);
sp_track_place(&track, place);                                   /* only matters while a sweep plays: 0..1 */

sp_input_t in = { 0 };
in.layer = track.layer;
in.layers = track.count;
in.base = &game_pose;                 /* what the layers fade from and to; NULL = standing */
/* hips, forward, up, velocity: where the body is, how it is turned and how it moves */
in.hand[1].kind = SP_HOLD_LINE;       /* pos: where on the line, dir: the way up it, weight: 0..1 */

sp_output_t out;
sp_step(NULL, &skeleton, &in, dt, &state, &out);
```

- **Your own layers.** `sp_track_t` is only a helper for one clip after another. Any set of `{ clip, time, weight, mirrored }` works;
  what the weights leave to 1 is the base pose.
- **Turning the body** is `up` and `forward`. For a body on a line, `up` is usually the way to where the line is held. The clip's own turns (a flip) come on top.
- **Holding on.** Raise and lower `weight` over 0.05 to 0.15 s. If the line is out of reach, the body is drawn after it by up to
  `sp_params_t.pull`; a hand further away than that stays short of it.
- **Feet.** `SP_HOLD_FLAT` puts a sole on a point with a normal, for a foot that has to stay where it is. `solid` planes only keep hands
  and feet out: give the ground under the body, and a wall beside it. They do not stop the head or the knees; your collision does that.
- **After a cut or a teleport** call `sp_state_init`.

## The skeleton

Only lengths matter. `sp_skeleton_default(&k, height)` is a grown person; for a character of other proportions replace `offset`, `palm`,
`sole`, `heel` and `toe` with its own. Arms and legs have to be straight in the rest pose, along X and Z.

To put the result on a rig whose rest pose is turned differently, take `world`: for each joint, once, `fix = the rig's
rotation in the same T pose`, then `rig rotation = world * fix` every frame. Knees and elbows are hinges: a twist of the forearm in `base` is
dropped, so move it to the hand or the upper arm. A rig with two spine or neck bones fits as it is; with more, share the turn out over them.

## Time

Give the real `dt_sec`. A value that is not a positive finite number changes nothing and returns the last output again. Longer than 0.25 s
counts as 0.25 s. Results are the same within a few centimeters from 30 to 120 fps.

## Settings

| `sp_params_t` | Default | |
| :--- | :--- | :--- |
| `looseness` | 1 | 0 plays the clips exactly, without weight, wind or lag |
| `life` | 1 | breath and small movements |
| `gravity` | 9.81 | what the clips count as normal weight; use the game's own |
| `pull` | 0.3 m | see "Holding on" |
| `turn_rate`, `joint_rate` | 22, 24 rad/s | the fastest the body and a joint turn; what keeps any change of clip from snapping |

## The courier

`courier_pose()` is a base pose on foot for a velocity, `courier_scarf()` moves the scarf and the bag after `sp_step()`, and
`courier_parts()` lists rounded cones with colors to draw. `tools/sheet.c` is a small complete example of all of it.

## Checklist

- [ ] Standing still, the soles are on the ground and the hands beside the thighs.
- [ ] `forward` and the character's face agree; nothing is mirrored (the right hand holds on in one-handed clips).
- [ ] The hand stays on the line at 30 and at 120 fps.
- [ ] A flip that is cut short by another clip does not snap.
- [ ] The core's tests pass with your compiler.
