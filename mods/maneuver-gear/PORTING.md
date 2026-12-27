# Porting Guide: Maneuver Gear (`maneuver_gear`)

You are porting a standalone, toggleable two-cable movement mode into **[GAME]** (**[ENGINE]**). Read [docs/PORTING_CONVENTIONS.md](../../docs/PORTING_CONVENTIONS.md) first.

## 1. Three layers

1. **Flight** (`core/maneuver_gear.*`): pure C11. Compile it as is; do not edit it to match one game's axes or units.
2. **Moves** (`core/gear_moves.*`): the tap boost, rush, edge launch, wall kick, tow and camera on top of it, also pure C11. Leave it out and call `mg_step` yourself to get Maneuver Gear Classic.
3. **[GAME] adapter** (you write this): converts units, axes and input, answers raycasts, moves the player and draws the cables. `sandbox/src/gear_mode.cpp` is a complete example.

## 2. Axes and units

Right-handed **Z-up meters**, seconds and radians, the same as `rope-swing` and `quake-movement`:

- `cam_yaw_rad = 0` faces `+Y`, positive turns counter-clockwise: `forward = (-sin yaw, cos yaw, 0)`, `right = (cos yaw, sin yaw, 0)`.
- `cam_pitch_rad` is positive looking up.
- `pos` is the **feet**. The cables pull on a point `MG_BODY_HEIGHT` (1.0 m) above them.
- Every pair is left, right.

Convert with one scale constant and one axis remap, in one place. Scale the world so that the character is about 1.8 m to the core.

## 3. Bindings to find first

1. A per-tick hook that can replace the native movement step.
2. Player position and velocity, read and write (or a "move and collide" call).
3. Camera yaw and pitch, with yaw writable if you want camera help.
4. A raycast against solid world geometry that returns point, normal and distance, and ignores the player.
5. Two hook buttons, reel, gas, jump, crouch and move input, and an on-ground flag.
6. States that must cancel it: death, vehicles, cutscenes, menus, loading, ladders, mode switches.

## 4. Per tick

```c
mg_params_t params;  mg_params_defaults(MG_PRESET_FLOW, &params);
mg_state_t  state;   mg_state_init(&state);

/* every tick */
mg_input_t in = {0};
in.dt_sec = dt;
/* pos, vel, wish_forward, wish_right, cam_yaw_rad, cam_pitch_rad, hook_held[2], reel_held, gas_held, jump_pressed, crouch_held */
in.on_ground = host_on_ground;   /* or -1: the core finds the floor by raycast */
in.looking = camera_input_active;
in.raycast = my_raycast;  in.raycast_ctx = world;
mg_step(&params, &in, &state, &state);

/* move by state.move_delta with your own collision, then feed back pos and vel next tick */
camera_yaw += state.camera_yaw_delta_rad;
```

- **Turn off native gravity, friction and air control** while the mode is active, and never run it together with another movement mod.
- **Collision:** the core stops at anything its movement ray meets, but that ray is not a full character shape. Sweep your own shape by `move_delta` and keep whatever speed it took away. Pass that speed and the wall's normal in `wall_speed` and `wall_normal` on the next step, so that the core can bend the flight along the wall. Compare against `state.vel`, not `move_delta / dt`.
- **One button for reel and jump** is fine: with a hook out, `jump_pressed` never jumps.
- **One button for both hooks** (optional): set `both_held`. It follows `hook_mode` and mixes with the two single buttons, so do not OR it into them yourself.
- **Automatic hooks** (optional): set `auto_hooks`, and `auto_look` from 0 to 1 (`MG_AUTO_LOOK` is a good value) for how much the camera pitch steers the height. Both are inputs, not settings, so they work with every preset; store them yourself. The hook and reel buttons are ignored while it is on, and `jump_pressed` lets go with a hop. `state.auto_flying` tells when it is at work.
- **Presets are stored by number.** `MG_PRESET_GLIDE`, `MG_PRESET_NIMBLE`, `MG_PRESET_PULSE` and `MG_PRESET_PENDULUM` come last so that older numbers keep their meaning. `precision` is 0 in all but Nimble; settings saved before it existed should get 0. If you load settings saved before `reel_bite`, `reel_grip`, `cable_steering` and `long_pulls` existed, start from the Glide values so that they stay neutral.
- **Gas in bursts:** `burst_wait` is the time from one burst to the next. It is 0.3 in all presets but Pulse; settings saved before it existed should get 0.3. `mg_burst_ready` tells from 0 to 1 how far the next burst has come: show it near the gas when the wait is long enough to matter. `gas_on` stays off for a press that came too early.
- **Earned speed:** with `earned_speed` on, only gas, reel, jumps and wall kicks add energy in flight. It is 0 in all presets but Pendulum; settings saved before it existed should get 0. The core can only answer for its own steps: if your collision lifts the player or adds speed, that is extra.
- **Two hooks, two places:** `hook_spread` keeps the hooks apart; it is in the settings table like the others. Give settings saved before it existed the value of a preset, or 0 to keep the old targeting. Draw a mark at each ready hook's `aim_point` when `aim_valid`. If one of them has `aim_shared`, there is only one place: draw one mark, in a neutral colour. If `solo_valid`, a hook pressed alone goes to `solo_point` instead; mark that too. Let the marks slide to a new place over about a tenth of a second.
- **Cables and buildings:** by default nothing between the player and a hook ends a cable. Set `cable_blocking = 1` to have buildings cut it. It is an input, so store it yourself and keep it apart from the presets. `state.hook[i].through` tells that something is in between. Draw the cable straight through it and let the depth buffer hide it. Do not add a line-of-sight check of your own.
- **Who lets go:** by default a cable stays until the player lets go. Set `auto_release = 1` to end a reeled one once it is past its hook. It is an input, not a setting; `auto_hooks` always does it. It used to be a field of the presets: drop it from saved settings.
- **Hooks that steer momentum** (optional): set `hook_steer` from 0 to 1, 0.5 to start with. It is an input too, so store it yourself.
- **Air control** (optional): `air_control_extra` and `cable_control_extra` change the steering of the preset, free and hooked. 0 leaves it as it is, -1 is none, 2 is three times. For a slider that shows 1.0x, pass its value minus 1. They are inputs, so store them yourself.
- **Cable bounce** (optional): set `cable_bounce` from 0 to 1. Also an input. A stretched cable is longer than `hook[k].length`; draw it from hip to hook and spread marks over all of it.
- **Hooks that break a fall** (optional): set `fall_brake` from 0 to 1, 0.5 to start with. Also an input.
- **One press, one hook:** feed the real button state. After a cable has ended by itself, the hook waits for a new press unless `rehook` is set. Give analog triggers a lower threshold for letting go than for pressing, or a resting finger counts as many presses.
- **Gas** goes where the stick points, tilted by `cam_pitch_rad` once that is more than about 8 degrees from the usual view.
- **Large steps:** the core splits time to 1/240 s by itself, and treats anything above 0.1 s as 0.1 s.
- **Cancel** with `in.safety_abort = 1` for one tick. It drops both cables and changes neither position nor velocity.
- **Moving geometry:** hooks stay where they landed. Release them yourself when the thing they hold moves away. Vehicles are different with `gm_step`: see below.
- **Rays:** each ready hook searches its side 15 times a second, so use a query against static geometry.

### With the tap boost, rush, edge launch, tow and camera

Sections 4 to 7 hold for both. Call `gm_step` in place of `mg_step`, with the same input:

```c
gm_params_t moves;  gm_params_defaults(&moves);
gm_state_t  rush;   gm_state_init(&rush);
gm_camera_t cine;   gm_camera_init(&cine);

/* every tick; pass NULL for traffic if nothing in [GAME] should tow */
gm_traffic_t traffic = { my_vehicles, vehicle_count }; /* gm_vehicle_t: id, middle of its floor, yaw, half size, velocity */
gm_step(&moves, &params, &in, jump_is_down, &traffic, &rush, &state, &state);
/* once per rendered frame */
gm_camera_step(&moves, &params, &state, hook_events_since_last_frame, cam_yaw_rad, frame_dt, &cine);
```

- **Jump:** `in.jump_pressed` is the press, `jump_is_down` the held button. Pass both.
- **Tap boost:** it changes `vel` in the step with `GM_EVENT_TAP_BOOST`: up to at least `moves.tap_lift`, and up to `moves.tap_push` more along `cam_yaw_rad`, never past `params.top_speed`. Which way the player goes comes from `vel`, and below about 1 m/s from `wish_forward` and `wish_right`. Set `tap_push = 0` for a boost that only goes up. It also works on everything in the traffic list. A tapped hook that catches a car after the button is up never tows; one that caught it before may report `GM_EVENT_TOW` a moment earlier, so end that sound or note with the boost.
- **Wall kick:** while `rush.kick_ready` is 1 a press of jump kicks off the wall with the normal `rush.kick_normal`: show that. The kick is the usual `MG_EVENT_WALL_KICK`. `jump_is_down` tells a tap from reeling, so pass the real button.
- **Vehicles:** list all of them at every tick, or those within 1.2 times the cable's reach, each with an `id` above 0 that stays its own. Leave them out of the raycasts: what lies between you and one counts as a building. Leave one out of the list and it is gone: its hook lets go. More than 25 m in one step counts as gone too.
- **Aiming at them:** while `rush.aim_vehicle` is not 0, a hook would catch that vehicle at `rush.aim_spot`: show the marks there. `rush.towed_by` is the one that tows you.
- **Machines:** set `round` to the radius of a round target whose weak spot looks along its own -Y, with `hold = 1`, and machine aim (`moves.seek_on`) covers it. Leave `round` at 0 for anything else. `practice_carts.h` fills it in `tc_hold()` and `tc_hold_still()`. Keep best times with and without it apart.
- **Bumping into them** is yours to handle, as in `sandbox/src/gear_traffic.cpp`.
- **Camera:** add `cine.back` along the view, `cine.side` to the right and `cine.up`, then multiply the vertical field of view by `cine.fov_scale`. Sweep the result against walls as you do your own camera.
- **Events:** `rush.events` holds `GM_EVENT_*` bits. Do not trigger a second landing or jump sound of your own for them.
- **Menu:** `gm_settings()` is a table like `mg_settings()`. `gm_tap_ready()` is 1 when a tap boosts.
- **Reset** `rush` and `cine` wherever you reset `state`.

## 5. Drawing, sound and feedback

For each hook, draw from that hip to `hook[k].tip` while `phase` is not `MG_HOOK_READY`. While it is ready and `aim_valid`, `aim_point` is where it would land: show a mark there, and something that says "nothing in reach" otherwise.

| Event | Use |
| :--- | :--- |
| `hook[k].events`: `MG_HOOK_FIRED`, `MG_HOOK_CAUGHT` | Shot, impact at `anchor` with `normal` |
| `MG_HOOK_RELEASED` | `release` says why |
| `MG_HOOK_MISSED` | Nothing in reach, once per press |
| `events`: `MG_EVENT_JUMPED`, `MG_EVENT_WALL_KICK` | Jump sounds and poses |
| `MG_EVENT_LANDED`, `MG_EVENT_WALL_HIT` | `impact_speed`; `wall_speed`, `wall_normal` |
| `MG_EVENT_GAS_BURST`, `MG_EVENT_GAS_EMPTY` | A puff along `gas_dir`; an empty click |

`gas_on`, `gas`, `hook[k].taut`, `tension` and `reeling` drive trails, meters and rumble. For a cable that strains, let its sag run out over 0.15 to 0.3 s when `taut` or `reeling` begins and make it quiver with `tension`; `sandbox/src/gear_fx.cpp` does so. Do not delay the reel for it. To show reeling, put marks at fixed distances from the hook along `length`, never on a clock. The reel takes up slack in one step, so let that part run in over the same moment. If you call `mg_step` several times a frame, collect the events of every call.

### The ready-made character

`anim/gear_anim` chooses and places clips of [`mods/swing-poses`](../swing-poses/README.md). Add `gear_anim.c`, `gear_tricks.c`, `swing_poses.c`, `sp_clips_data.c` and `courier.c` to the build. Once per rendered frame, after the last `mg_step()`:

```c
ga_near_t around;
ga_look_around(my_raycast, world, &state, &around); /* six short rays */
ga_step(GA_STYLE_FULL, &params, &state, &around, camera_yaw, dt, &anim);
/* anim.body: joints. anim.hip[2]: draw the cables from here. anim.back: the gas comes out here. */
```

- `anim.effort` runs from -1 (on the way down: small and tucked) to 1 (climbing: big swings). It follows the flight, with a small hint from `state.look_climb`.
- **Release tricks:** set `anim.tricks` from `moves.trick_on`, and `anim.over_edge = 1` in the frame of a `GM_EVENT_EDGE`.
- `GA_STYLE_CALM` leaves out the flips. For Off, do not call `ga_step` and draw your own figure.
- Every movement argument is `const`. Call `ga_init()` once, and `ga_cut()` after a teleport.
- `ga_gear_parts()` gives the shape of the gear, to draw with `courier_parts()`.

### Slashes and targets

`training/gear_strike` is optional and separate. Fill a `gs_target_t` for each thing that can be hit (a capsule, a disc for the weak spot, the way it looks, its speed), then after every move:

```c
gs_hit_t hit[4];
int n = gs_step(&strike, &slash, button_pressed, body_middle, state.vel, targets, count, dt, hit, 4);
if (slash.began) ga_slash(&anim); /* the pose; ga_blade_parts() gives the blade to draw */
```

It takes the damage off `targets[i].health` and never touches the movement. Pass the press only once if you step several times a frame, and call `gs_reset()` after a teleport.

### A cue for a well-timed release

`training/gear_cart` is a target that rolls along a path and turns its shield. Each step: `gc_step()` with the middle of the player and whether the cart can see it, fill the target from its place, `gs_step()`, then `gc_hit()` for each hit. Play the events it returns: `GC_EVENT_SIGN` has to be seen and heard, or the turn feels unfair. `practice_carts.h` shows all of it. To let hooks hold on one, put it into the traffic list with `hold = 1`: then it never tows.

`training/practice_chase.h` puts carts and cars side by side. Before `gm_step()` fill the list with `ch_holds()` and set `under` of its state to `gm_under()`, the id the middle of the screen looks at, or 0: it wins over everything beside it. Leave `under` at 0 where you do not need that. Then `ch_step()` with `towed_by`, `gs_step()`, and `ch_hit()` for each hit. Lead the player round with `ch_lead_round()` and `ch_overlap()`, and do not draw a cart when `ch_gone()`.

`training/gear_walker` is the same on three legs. Each step: `gw_step()`, then `tw_slash()` of `practice_walkers.h` instead of `gs_step()`, which finds hits on plates, shields and knees and tells the walkers. Draw `body`, `hip`, `knee` and `foot` from its state; feet on the ground do not move, so shadows and dust can be put there. Before the player is moved call `gw_lead_round()` on the velocity, and add `gw_overlap()` to the way, at no more than about 12 m/s. `tw_holds()` fills the traffic list. Show `side` while the mood is `GW_SIGN` or `GW_GUARD`, and play a thump for each `GW_EVENT_STEP << leg`. Keep the camera out of the body.

`score/gear_flow` is the optional flow score, just as separate. Call `gf_reset(&flow)` once, then `gf_step(&params, &flow, &state, &moves_state, hits, dt)` after every `gm_step()`, before anything clears its events; `hits` is the number of blows on a weak spot in that step, 0 without a blade. Show `gf_combo()`, `score`, `left` of `GF_TIME` and `gf_move_name(flow.move)`. Set `flow.best` to the saved best before each step and store it when `GF_EVENT_END` comes. Keep one for each preset, and others for automatic hooks. `gf_cut()` after a teleport that goes on with the run, `gf_reset()` for a new one or other flight settings.

`training/gear_release` is just as separate. Call `gt_step(&gt, &params, &judge, &state, automatic, dt)` after every `mg_step()`; it returns 1 when the last cable was let go at the best moment. Play a sound and nothing more. `gt_reset()` after a teleport.

## 6. Menu and settings

`mg_settings()` lists every field with key, label, unit, range, help text and group: build the menu and the config file from it. Call `mg_params_sanitize()` on values from a file. Keep the player's values for Custom yourself.

## 7. Check it

- [ ] Each hook button fires, holds and lets go only its own side.
- [ ] Hold a hook button until its cable ends: nothing fires until the next press.
- [ ] The button for both hooks leaves nothing hooked when it and the single buttons are up.
- [ ] Aim both hooks at one wall: two marks, two places, the left one on the left. At a thin post, Both fires one hook.
- [ ] Automatic hooks: standing still and looking around fire nothing, and letting go of the stick stops the pull.
- [ ] Letting go keeps the speed; reeling adds to it.
- [ ] The same flight at 30, 60 and 144 fps feels the same.
- [ ] Get hauled at a wall with the hook behind it, also into a corner and under a ledge: you slide along it and can always let go.
- [ ] Flying at a wall at full speed never goes through it, also in a corner.
- [ ] Nimble: let go of the stick over a small platform and you stay on it, and a ledge just out of reach is hopped onto.
- [ ] With targets: a slash fires no hook and lets none go, and the fastest pass at 30 fps still hits.
- [ ] Wall kick: slow and fast, with and without a hook, 1 to 2 m off the wall. Holding jump with a hook out still reels, and jumps along the floor beside a wall stay jumps.
- [ ] Towed: round a corner, past a building, and with the vehicle removed meanwhile. Jump and the other hook both leave with the speed.
- [ ] Death, menus and mode switches drop the cables.
- [ ] Without the mod, native movement is exactly as before.
