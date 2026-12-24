# Porting Guide: Rope Swing (`rope_swing`)

You are porting a standalone, toggleable line-swinging movement mode into **[GAME]** (**[ENGINE]**). Read [docs/PORTING_CONVENTIONS.md](../../docs/PORTING_CONVENTIONS.md) first.

## 1. Two layers

1. **Core** (`core/rope_line.*`, `core/rope_swing.*`, optional `core/rope_motion.*`): pure C11. Compile it as is; do not edit it to match one game's axes or units.
2. **[GAME] adapter** (you write this): converts units, axes and input, answers raycasts, moves the player and draws the line. `sandbox/src/rope_mode.cpp` is a complete small example.

## 2. Axes and units

Right-handed **Z-up meters**, seconds and radians, the same as `quake-movement` and `grapple`:

- `cam_yaw_rad = 0` faces `+Y`, positive turns counter-clockwise: `forward = (-sin yaw, cos yaw, 0)`, `right = (cos yaw, sin yaw, 0)`.
- `cam_pitch_rad` is positive looking up.
- `pos` is the **feet**. The line pulls on a point `RS_BODY_HEIGHT` (1.1 m) above them.

Convert with one scale constant and one axis remap, in one place. For a character much larger or smaller than 1.8 m, scale the world so the character is about 1.8 m to the core.

## 3. Bindings to find first

1. A per-tick hook that can replace the native movement step.
2. Player position, read and write (or a "move and collide" call).
3. Player velocity, read and write.
4. Camera yaw and pitch, with yaw writable if you want camera help.
5. A raycast against solid world geometry that returns point, normal and distance, and ignores the player.
6. Swing, jump and move input, and an on-ground flag.
7. States that must cancel it: death, vehicles, cutscenes, menus, loading, ladders, mode switches.

## 4. Per tick

```c
rs_params_t params;  rs_params_defaults(RS_PRESET_RELAXED, &params);
rs_state_t  state;   rs_state_init(&state);

/* every tick */
rs_input_t in = {0};
in.dt_sec = dt;
/* pos, vel, wish_forward, wish_right, cam_yaw_rad, cam_pitch_rad, swing_held, jump_held, jump_pressed */
in.on_ground = host_on_ground;   /* or -1: the core finds the floor by raycast */
in.looking = camera_input_active;
in.raycast = my_raycast;  in.raycast_ctx = world;
rs_step(&params, &in, &state, &state);

/* move by state.move_delta with your own collision, then feed back pos and vel next tick */
camera_yaw += state.camera_yaw_delta_rad;
```

- **Turn off native gravity, friction and air control** while the mode is active. Never run it together with `grapple` or `quake-movement`: two solvers fighting over one velocity is not supported.
- **Collision:** the core stops at anything its movement ray meets, so it cannot fly through a wall. That ray is not a full character shape. Do your own sweep with `move_delta` and keep whatever speed it took away.
- **Walls only your shape touched:** put the speed your sweep took away into `in.wall_speed` with that wall's normal on the next step, and the core reacts as if it had hit the wall itself. If you do, compare against `state.vel`, not `move_delta / dt`: the core may already have stopped there within the step.
- **Large steps:** the core splits time to 1/240 s by itself, and treats anything above 0.1 s as 0.1 s. If your character sweep dislikes long moves, call `rs_step` twice with half the time.
- **Cancel** with `in.safety_abort = 1` for one tick. It drops the line and changes neither position nor velocity.
- **Rays per tick:** about 65 while searching (12 searches a second), plus up to 3 per anchor candidate that passes the first checks, and a handful per 1/240 s step while on a line. Use a query against static geometry.

## 5. Drawing, sound and feedback

Draw from the hand to `state.anchor.point` while `state.line.active`. `state.line.pivot` is the point the body really circles; it is moved away from the wall, so do not draw to it.

| Event | Use |
| :--- | :--- |
| `RS_EVENT_ATTACHED` | Line shot, impact at `anchor.point` |
| `RS_EVENT_MISSED` | Short line toward `miss_point`, once per press |
| `RS_EVENT_BOTTOM` | Whoosh, small camera or controller rumble |
| `RS_EVENT_RELEASED` | `release_reason` says why |
| `RS_EVENT_LAUNCHED` | Well-timed release, `launch_quality` 0..1 |
| `RS_EVENT_LANDED`, `RS_EVENT_SLIDING` | `impact_speed`, `land_strength` (light, firm, hard) |
| `RS_EVENT_WALL_HIT` | `wall_speed`, `wall_strength`, `wall_normal` |
| `RS_EVENT_JUMPED` | `jump_kind`: ground, line or wall |

Read the bits from `state.events` after the step, or set `event_hook` to be called as they happen. `rs_find_anchor()` gives the anchor the player would get right now, for a marker; call it at about 10 Hz.

If you call `rs_step` several times a frame, collect the events of every call.

### Animation

There are two ways. Drive your own character from `rope_motion`, below, or use the ready-made layer in `anim/`, after it.

`rope_motion` turns the movement state into what an animation layer needs. It takes the state as `const`, so it cannot affect movement. Call `rs_motion_update()` after every `rs_step()` and read:

| Need | Fields |
| :--- | :--- |
| Which pose family | `action` (stand, run, slide, rise, fall, swing, wall), `last_action`, `action_time` |
| Where in the swing | `swing_part` (catch, down, bottom, up, hang), `swing_part_time`, `swing_angle_rad` |
| Arms and line | `line_dir`, `line_length`, `line_slack`, `line_load` (1 = body weight) |
| Catch, release, jump | `since_catch`, `since_release`, `release_reason`, `release_quality`, `since_jump`, `last_jump` |
| Wall | `wall_touching`, `wall_side`, `wall_normal`, `since_wall_hit`, `wall_strength`, `wall_speed` |
| Landing | `since_land`, `land_strength`, `land_speed`, `time_to_land` |
| Lean and air | `facing_yaw_rad`, `turn_rate`, `climb_rad`, `air_time`, `fall_time`, `fall_speed` |

#### The ready-made layer

`anim/rope_anim` chooses and places clips of [`mods/swing-poses`](../swing-poses/README.md). Add `rope_anim.c`, `swing_poses.c`, `sp_clips_data.c` and `courier.c` to the build. Once per rendered frame, after the last `rs_step()` and `rs_motion_update()`:

```c
ra_near_t around;
ra_look_around(my_raycast, world, &state, &motion, &around); /* six short rays */
ra_step(RA_STYLE_FULL, &params, &state, &motion, &around, dt, &anim);
/* anim.body: joints. anim.courier: the sandbox character. anim.grip: draw the line from here. */
```

- `RA_STYLE_CALM` leaves out the flips. For Off, do not call `ra_step` and draw your own figure.
- Every movement argument is `const`. The layer keeps its own state and never writes yours.
- Call `ra_init()` once, and `ra_cut()` after a teleport.
- For another character, read the joints in `anim.body`; `mods/swing-poses/PORTING.md` explains them.
- It costs about 25 microseconds and six rays a frame on a desktop PC. State is about 4 KB, with no allocation.

## 6. Making it your own

- **Your own anchors:** set `anchor_hook` to offer hook points or moving things, or to say "not here". Your anchors skip the surface checks, so release the line yourself when they go away.
- **Different taste in anchors:** set `score_hook` to re-rate or reject the built-in candidates.
- **Menus and config files:** loop over `rs_settings()`. Every entry has a stable key, name, unit, range and one line of help. Read and write with `rs_setting_get()` / `rs_setting_set()`. The sandbox menu, INI file and range tests all use this table.
- **Your own preset:** fill an `rs_params_t`. `rs_params_sanitize()` clamps it; `rs_step()` also does so on its own copy.
- **More than one line:** `rope_line` holds all its state in `rl_line_t` and knows nothing about players. The solve order for several lines is in `rope_line.h`, and `test_two_lines_one_body` shows it. Swinging gameplay with two lines is not part of this module.

## 7. Checklist

- [ ] Runs beside a wall, under a bridge and off a roof without entering geometry at the fastest preset
- [ ] Same swing at 30, 60 and 120 fps
- [ ] Holding the button in open air changes nothing but the one missed-line effect
- [ ] Jump works from the line and from walls, with hold and toggle
- [ ] Pushing into a wall gives one reaction and then a steady slide
- [ ] Death, menus, vehicles and mode switches drop the line
- [ ] Toggling the mod off gives native movement back exactly
- [ ] Settings survive a restart
- [ ] The drawn line starts in the hand, and movement is the same with animation on and off
