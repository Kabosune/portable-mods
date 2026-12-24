# Porting Guide: Web Swing (`web_swing`)

You are adding web swinging to **[GAME]** (**[ENGINE]**). Read [docs/PORTING_CONVENTIONS.md](../../docs/PORTING_CONVENTIONS.md) first.

> **Licence.** This module is **GPL-3.0-only**. A mod or game that contains it has to be offered under GPL-3.0 with its source when you give it to others. Ship [LICENSE](LICENSE) and keep the credit to [dreddsy's GTA-6-Webshooters](https://github.com/dreddsy/GTA-6-Webshooters). If **[GAME]**'s port cannot be GPL-3.0, stop here.

## 1. Files

Compile `core/web_swing.c` with `core/web_swing.h` and `core/ws_math.h`. It needs C11 and `sqrtf`. Do not build it with `-ffast-math`: that breaks the NaN checks and the exact match with 0.1.1. `fixtures/` is for the tests only.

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

## 5. Showing it

- **Web:** a line from `web_from` (or your model's hand, `web_hand` says which) to `web_anchor` while `web_on`. It visibly arrives with `WS_EV_ATTACH`.
- **Aim marker:** at `aim` while `aim_ok`.
- **Animation:** `mode`, `arc_deg` (-90 start, 0 bottom, 90 end), `ground_m` and `last_release` tell the parts apart.
- **Sound and dust:** `events`, `event_pos`, `event_normal`.

## 6. Settings

`ws_params_t`, all `1` = 0.1.1. Keep these defaults. `scale` changes only while the player is on foot.

## 7. Check it

1. Build and run `core/test_web_swing.c` with **[GAME]**'s compiler.
2. Log positions with writing switched off, and check the axes: an anchor to the right must have a larger `X`.
3. Play at 30, 60 and 120 fps, pause on a web, walk through a door on a web, die on a web.
4. Swing at walls, under ceilings, up slopes, over a bottomless edge.
