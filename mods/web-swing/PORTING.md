# Porting Guide: Web Swing (`web_swing`)

You are adding web swinging to **[GAME]** (**[ENGINE]**). Read [docs/PORTING_CONVENTIONS.md](../../docs/PORTING_CONVENTIONS.md) first.

> **Licence.** This module is **GPL-3.0-only**. A mod or game that contains it has to be offered under GPL-3.0 with its source when you give it to others. Ship [LICENSE](LICENSE) and keep the credit to [dreddsy's GTA-6-Webshooters](https://github.com/dreddsy/GTA-6-Webshooters). If **[GAME]**'s port cannot be GPL-3.0, stop here.

## 1. Files

Compile `core/web_swing.c` with `core/web_swing.h` and `core/ws_math.h`. It needs C11 and `sqrtf`. Do not build it with `-ffast-math`: that breaks the NaN checks and the exact match with 0.1.1. `fixtures/` is for the tests only.

Add only the layers you want. Each needs the core, and none needs another:

| For | Compile |
|---|---|
| Poses | `anim/web_swing_anim.c`, `anim/wsa_motion.c`, `anim/wsa_clips_data.c` (166 KB of data), `anim/wsa_moves_data.c` (102 KB) |
| Webs, dust, marker, sound volumes | `fx/web_swing_fx.c` |
| Sounds | `fx/web_swing_sound.c` |

## 2. Axes and units

Right-handed, **Z-up, meters, seconds, radians**: `+X` right, `+Y` forward, `+Z` up, as in `quake-movement` and `grapple`. The player's position is at the **feet**. Convert at your boundary, never inside the core.

| Engine | Position and direction to the core |
|---|---|
| Y-up, right-handed, `-Z` forward (Godot, OpenGL) | `(x, -z, y) * meters_per_unit` |
| Y-up, left-handed, `+Z` forward (Unity) | `(x, z, y) * meters_per_unit` |
| Z-up, left-handed, `+X` forward (Unreal) | `(y, x, z) * 0.01` |

Do not scale directions. `ws_params_t.scale` is something else: it makes the whole swing smaller or larger for a world of another size, and leaves the player's body as it is.

## 3. Discovery first

Find these in **[GAME]** before writing code:

1. The per-frame player update, and a way to **set** position and velocity after the game's own movement.
2. A segment raycast that skips the player, in two kinds: what a body collides with, and what a web may stick to.
3. The gameplay camera: position, three axes, vertical field of view, and where to add an offset.
4. Raw stick and button state, and a way to hide the shoot button from the game.
5. Every state in which the player is not free: cutscenes, menus, loading, death, swimming, climbing, vehicles.
6. Fall damage, and how to reset it.

## 4. Each frame

```c
static ws_state_t  swing;   /* one per player; ws_state_init() at start */
static ws_output_t out;

ws_input_t in = {0};
in.dt_sec = real_dt;                       /* unclamped; the core limits it */
/* pos, vel, fwd, body_height_m: the player as the game has them now */
/* cam_*: the game's own camera, WITHOUT the cam_offset added last frame */
in.stick_right = x;  in.stick_forward = y; /* -1..1 */
in.fire_held = shoot_is_down;
in.toggle_pressed = toggle_went_down;      /* the web shooters start switched off */
in.jump_pressed = jump_went_down;
in.allowed = player_is_free;
in.raycast = my_ray;
in.actor_to_world = my_to_world;           /* optional, for moving actors */
in.actor_to_local = my_to_local;
ws_step(NULL, &in, &swing, &out);          /* NULL = 0.1.1's settings */

if (out.holds_player) {
    set_position(out.pos);                 /* already includes this frame's way */
    set_facing(out.fwd);                   /* out.up leans with the web: for the model */
} else if (was_held) {
    set_velocity(out.vel);                 /* once: what the player leaves with */
}
was_held = out.holds_player;
if (out.safe_fall) reset_fall_damage();
```

While it holds the player:

- Switch the game's own movement and gravity off, or they are added on top.
- Feed the core's own last `out.vel` and `out.pos` back as `vel` and `pos`. If the game keeps putting the player far away for three frames, the core takes that as a door or a respawn and lets go.
- Do not run `quake-movement` or `grapple` on the same player in the same frame.

**To match 0.1.1's stick**, use a 10 % dead zone on each axis and stretch the rest to 0..1. The core then ignores anything below 0.2 in total.

**Camera.** When `cam_on`, add `cam_offset` and `cam_fov_offset_rad` to the game's newest camera for the picture only. The core aims from the shifted place, so what is in the middle of the screen is what gets hit. If you do not want it, set `params.camera = 0`; do not just ignore the output.

**Rays.** Return the nearest hit on the segment, with the surface's normal pointing out. A swing asks for about 12 to 20 rays a step, and up to four steps are done in one frame. A sweep for an anchor adds up to 17. If a ray has no answer, return 0: a web that holds needs no ray, and a player over nothing is given back after half a second.

**Moving actors.** Put a stable, non-zero id into `hit.actor`. `actor_to_world` must return 0 once the actor is gone; never let an id be used again for another one.

Give an id only to things that really move. Many engines report an actor for ordinary map pieces too, and a map piece that is unloaded or has no usable transform drops the web. Use `0` for everything that stands still.

## 5. Showing it

Without the layers:

- **Web:** a line from `web_from` (or your model's hand, `web_hand` says which) to `web_anchor` while `web_on`. It visibly arrives with `WS_EV_ATTACH`.
- **Aim marker:** at `aim` while `aim_ok`.
- **Animation:** `mode`, `arc_deg` (-90 start, 0 bottom, 90 end), `ground_m` and `last_release` tell the parts apart.
- **Sound and dust:** `events`, `event_pos`, `event_normal`.

### With the layers

Call them right after `ws_step()`, with the same input, state and output. They change nothing in the swing.

```c
static wsa_state_t anim;  static wsf_state_t fx;      /* wsa_state_init(), wsf_state_init() at start */
wsa_output_t body;  wsf_scene_t scene;                /* the scene is about 2 KB */

wsa_input_t a = {0};
a.swing_input = &in;  a.swing_state = &swing;  a.swing = &out;
a.host = &game_pose;                                  /* the game's own animation this frame, or NULL */
/* a.pos, a.fwd: where the player is drawn */
wsa_step(NULL, &a, &anim, &body);
wsf_step(NULL, &in, &swing, &out, body.web_hand, &fx, &scene);
```

`in` has to be what `ws_step()` got: do not write the new position into it before these two calls.

**The skeleton.** Hips (the root), Spine, Chest, Neck, Head, Pelvis, and left and right Clavicle, UpperArm, Forearm, Hand, Thigh, Shin, Foot. At rest the body stands in a T facing `+Y`, with straight arms to the sides, palms down and straight legs. In that pose every joint's axes are `+X` right, `+Y` forward, `+Z` up, and every rotation is the identity.

**Retargeting.** Your rig's bones are probably turned differently at rest. For each bone, once:

1. Put your rig into the same T pose, facing the same way, and convert to this frame. Store each bone's world rotation `B`.
2. Each frame take `world_rot[j]` from `wsa_output_t`. The bone's world rotation is `world_rot[j] * B`.
3. Turn that into a rotation relative to the parent bone the way your engine wants it. Move only the hips, to `body.hips`.

- A rig with one spine bone takes Chest, one with three can put the middle one halfway between Spine and Chest. A rig without a Pelvis bone hangs its legs on the Hips and still uses the thighs' world rotations.
- Fill `wsa_skeleton_t.offset` with your character's own bone lengths, or hands miss the web and feet the floor. Check `heel` and `toe` against the shoes, and `head_radius` against hair and hats.
- `grip` goes from an open hand (0) to a fist (1). Roll your finger bones in with it.
- Rigs with fingers can use `finger` instead of `grip`: for each finger, thumb first, how far it bends at the knuckle and in the joints after it, in radians. `spread` fans them out. Nothing breaks if you ignore both.
- `load` is what the body feels, for a camera or a rope sound. `move_name` is what Full really plays; `clip_name` stays the clip of Web Shooters.
- `style`: `WSA_FULL` is the default, `WSA_CLASSIC` shows only Web Shooters' own clips, `WSA_MINIMAL` is one calm pose, `WSA_OFF` leaves the player to the game. It may change at any time.
- For `host`, do the same backwards: `rot` is each joint relative to its parent, starting from the T pose. With `NULL` the layer blends to a plain standing pose.
- `upper` and `lower` say how much of the pose is the layer's. While both are 0 (`active` is 0), leave the game's pose alone.

**Webs.** `wsf_strand_lines()` and `wsf_splat_lines()` turn the scene into tapered lines. Draw them as thin round or camera-facing strips. Take the hand's place from the pose you really draw, or the web trails behind it.

**Sounds.** Call `wss_events()` with `out.events` after each step, `wss_loops()` with `scene.loop`, and `wss_render()` for samples. All three belong on one thread. While the game is paused, stop rendering.

## 6. Settings

`ws_params_defaults()` = 0.1.1. Keep these defaults. `scale` changes only while the player is on foot.

The last four fields are not from 0.1.1. Zero means "as in 0.1.1" for each, so a host that fills only the first six keeps its feel. It does have to be recompiled, since the struct has grown.

| Field | Range | Default | Meaning |
|---|---|---|---|
| `top_speed` | 0.25 to `WS_NO_TOP_SPEED` (5.71) | 1 | The level speed steering can reach, 1 = 21 m/s. Steering on a web fades later by the same factor. The top value means no limit but the ceiling, `WS_MAX_SPEED` = 120 m/s |
| `accel` | 0.25 to 5 | 1 | How hard the stick pushes, on a web and in the air. Multiplies with `strength`, but leaves the reel alone |
| `drag` | 0 to 1 | 0 | Air resistance, growing with the square of the speed. At 21 m/s it takes this share of the speed a second |
| `carry` | 0 to 1 | 0 | What happens to speed a swing brings above `top_speed`. 0 cuts it off at once, 0.5 halves the excess every 0.17 s, 1 keeps it |

Values outside the range are clamped. NaN, and for `top_speed` and `accel` anything from 0 down, gives the default. All speeds here multiply with `scale`.

For fast settings:
- Answer rays up to twice as long as before. Webs reach that far at speed.
- Load the world early enough: 60 m/s is a 100 m block in under two seconds.
- Check that your own player movement does not clamp the velocity you hand back, or the speed is lost there.
- `README.md` has the test page's presets with their measured speeds.

## 7. Check it

1. Build and run `core/test_web_swing.c` with **[GAME]**'s compiler.
2. Log positions with writing switched off, and check the axes: an anchor to the right must have a larger `X`.
3. Play at 30, 60 and 120 fps, pause on a web, walk through a door on a web, die on a web.
4. With the animation layer: put your character into the identity pose first. It must stand in the T, facing forward. Then compare a swing with the test page.
5. Swing at walls, under ceilings, up slopes, over a bottomless edge.
