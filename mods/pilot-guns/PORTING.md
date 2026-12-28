# Porting Guide: Pilot Guns (`pilot_guns`)

Eleven fast movement-shooter guns: 4 SMGs, 3 pistols and 4 rifles, tuned with the multiplayer base values of Titanfall 2 (no attachments). You are porting them into **[GAME]** (**[ENGINE]**). Read [docs/PORTING_CONVENTIONS.md](../../docs/PORTING_CONVENTIONS.md) first.

The module holds tuning numbers and original code. It contains no models, animations, sounds, scripts or code from the game.

## 1. What the core does, and what stays yours

| Core (`core/`, pure C11) | [GAME] adapter |
| :--- | :--- |
| When each bullet leaves, also between two frames | Raycast each `pg_shot`, find what it hit |
| Bursts, magazine, reload with checkpoints, swap times | Buttons, models, animations, sounds |
| Recoil of the camera and of the gun | Add it to the camera, turn the drawn gun |
| Hip cone and its growth | Draw the crosshair |
| Zoom timing and magnification | Field of view and look sensitivity ([`zoom-sens`](../zoom-sens/README.md)) |
| Damage by distance and the headshot rule | Hit zones, health |
| Walk speed while aiming, "do not sprint now" | Movement |

Files: `pilot_guns.h`, `pilot_guns.c`, `pilot_guns_data.c`. `sandbox/src/sandbox_app.cpp` (`step_pilot_gun`, `fire_hitscan`) is a complete adapter.

## 2. Units and angles

Gun data keeps the units it was tuned in, and the field names say which: `_u` is game units, `_sec`, `_deg`, `_per_sec`. **1 unit = 1 inch = 0.0254 m** (`PG_METERS_PER_UNIT`), the same as in `quake-movement`. Everything you pass in or get out is **meters, seconds and degrees**.

Angles are `[0]` pitch, + up; `[1]` yaw, + right; `[2]` roll, + leaning right. Flip them in one place if yours differ. The sandbox's camera yaw, for example, is + left.

## 3. Bindings to find first

1. A hook once per rendered frame with the real frame time.
2. Fire (held and pressed), aim and reload buttons.
3. Camera pitch and yaw, readable and writable, and a roll you can show.
4. Horizontal speed, on ground, crouched, wall running, and whether the player asks to sprint.
5. A raycast that tells the head from the body, and a way to deal damage.
6. Field of view and look sensitivity.
7. States that must put the gun away: death, menus, vehicles, cutscenes, mode switches.

## 4. Per frame

```c
pg_state st;  pg_output out;
pg_init(&st, PG_R201, seed);           /* one state per gun keeps each magazine */

pg_input in = {0};
in.dt_sec = frame_dt;
/* fire_held, fire_pressed, aim_held, reload_pressed, sprinting, crouched, airborne, wallrunning, speed_mps */
pg_step(&st, &in, &out);

for (int i = 0; i < out.shot_count; i++) {
    /* aim = camera direction BEFORE cam_delta_deg is added */
    fire_ray(aim_pitch + out.shots[i].offset_deg[0], aim_yaw + out.shots[i].offset_deg[1]);
    /* damage = pg_damage(gun, distance_m, is_head) */
}
camera_pitch += out.cam_delta_deg[0];  camera_yaw += out.cam_delta_deg[1];
camera_roll   = out.cam_roll_deg;      /* small on purpose, see section 5 */
crosshair     = camera + out.gun_deg;  /* bullets go there, not to the middle of the screen */
```

- **Step once per frame**, not per physics tick. The core places every shot at its exact time and solves the springs exactly, so 30 and 240 fps fire the same string.
- **Fire first, then move the camera.** `offset_deg` already includes the kick of earlier shots in the same frame.
- **The crosshair must follow `gun_deg`.** At the hip a large part of the recoil turns the gun instead of the camera. A crosshair fixed to the middle would lie.
- **The drawn gun:** turn it by `model_deg` at the hip. Aimed, use `gun_deg`, or the sights stop pointing where the bullets go.
- **Cone:** `spread_deg` is the full angle. Its edge on screen is `tan(spread / 2) / tan(fov / 2)` of half the screen.
- **Zoom:** ease from hip to `pg_zoom_magnification(gun)` with `out.zoom_frac`, through tangents, as `zs_magnified_fov` does. The magnification is relative to a 70° view, so it holds for any FOV setting.
- **Movement:** multiply ground speed by `move_scale`, and stop the sprint while `blocks_sprint` is set. Keep `in.sprinting` true meanwhile if the player still asks for it.
- **Swap:** `pg_deploy(&next, pg_holster(&old))`. Take the old gun's leftover recoil (`cam_deg`) back out of the camera first, or the view stays kicked. A reload that is cut off carries on from its last checkpoint.
- **Reserve ammo** is unlimited in multiplayer, so there is none here.
- **Multiplayer:** step with the same seed and input on both sides. All randomness comes from `st.rng`.

## 5. How recoil, spread and aiming work together

1. A shot leaves along the **gun's** direction: camera aim + the gun's own recoil + a random point in the cone.
2. Then it kicks. The kick is `base ± random`, times a scale that depends on how long you have been firing. **Hard** kick moves the view at once; **soft** kick is a push that the spring turns into a swing.
3. The kick is split: one share turns the gun, the rest the camera. Aimed, nearly all of it goes to the camera, so the sights stay on target relative to the eye.
4. Two springs pull both back to zero. Recoil therefore returns by itself, and only a **permanent** kick (Volt, Hemlok, pistols, a little sideways on the Alternator) has to be pulled down by hand.
5. Aiming swaps the springs and the kick scale and closes the cone. **Every gun here has a cone of 0 when aimed**, moving or not. What is left is recoil, which a player can learn.

6. **Roll is the one part shown smaller than the numbers say.** The game's roll springs swing about 20 times a second and hardly fade between shots (constant 20000, damping 20 on the aimed R-201). Taken as a full-size turn of the camera, its hard roll kick of 1.85 swung the view by 2.4° and shook the edges of the screen, while the Flatline, on the same springs with a hard roll kick of 0, looked steady. The core multiplies the hard roll kick of every gun by `PG_FEEL_HARD_ROLL_SCALE` (0.05, in `pilot_guns.h`), which brings them all down to the Flatline's level. Set it to 1.0 for the plain numbers. Do not add a second shake or tilt in [GAME].

| Most camera roll in 1.5 s of fire, standing | Hip, full size | Hip, as shipped | Aimed, full size | Aimed, as shipped |
| :--- | ---: | ---: | ---: | ---: |
| CAR | 0.00° | 0.00° | 0.00° | 0.00° |
| Alternator | 1.50° | 0.25° | 0.72° | 0.07° |
| R-97 | 0.99° | 0.13° | 0.54° | 0.04° |
| Volt | 0.31° | 0.12° | 0.15° | 0.04° |
| RE-45 Auto | 0.79° | 0.05° | 1.75° | 0.11° |
| Hammond P2016 | 0.50° | 0.03° | 1.03° | 0.05° |
| B3 Wingman | 0.61° | 0.03° | 0.53° | 0.03° |
| R-201 | 1.09° | 0.06° | 2.42° | 0.13° |
| V-47 Flatline | 0.06° | 0.06° | 0.13° | 0.13° |
| Hemlok BF-R | 0.43° | 0.02° | 1.01° | 0.05° |
| G2A5 | 0.75° | 0.04° | 0.78° | 0.04° |

What makes them feel the way they do:

- **SMGs have no cone at the hip on the ground**, even at a sprint, and only 1.5° in the air. Hip fire misses because the gun swings, not because of dice, so you can shoot while you move.
- **Rifles pay for reach:** a hip cone of 1° to 11°, half walking speed aimed, 0.25 s to aim. In return 2.2× zoom and full damage to 38 m.
- **The first shot differs from the rest.** The CAR's first aimed shot kicks 1.35×, the others 0.5×: a jolt, then calm.
- **Each kick has its own direction.** The Flatline and the Alternator shake sideways and hardly climb. The Hemlok climbs and stays up a little after each burst. The Wingman throws the view 4° up in one blow. The G2A5 hardly moves.
- **Sprinting lowers the gun:** pulling the trigger raises it first, 0.3 s (pistols 0.2 s).

## 6. The numbers

Damage and firing. Between the distances damage falls in a straight line.

| Gun | Mode | Shots/s | Magazine | Damage near / far / very far | Those distances, m (units) | Head |
| :--- | :--- | ---: | ---: | :--- | :--- | ---: |
| CAR | auto | 14.1 | 30 | 25 / 13 / 10 | 25.4 / 38.1 / 76.2 (1000 / 1500 / 3000) | ×1.5 |
| Alternator | auto | 10 | 20 | 35 / 18 / 14 | 25.4 / 38.1 / 76.2 (1000 / 1500 / 3000) | ×1.5 |
| R-97 | auto | 18 | 40 | 20 / 12 / 10 | 25.4 / 38.1 / 76.2 (1000 / 1500 / 3000) | ×1.5 |
| Volt | auto | 11 | 33 | 25 / 15 / 12 | 25.4 / 38.1 / 76.2 (1000 / 1500 / 3000) | ×1.5 |
| RE-45 Auto | auto | 13 | 20 | 20 / 13 / 9 | 19.0 / 25.4 / 50.8 (750 / 1000 / 2000) | ×1.5 |
| Hammond P2016 | semi | 8 | 12 | 30 / 20 / 15 | 19.0 / 25.4 / 50.8 (750 / 1000 / 2000) | ×2 |
| B3 Wingman | semi | 2.6 | 6 | 40 / 40 / 30 | 25.4 / 38.1 / 63.5 (1000 / 1500 / 2500) | ×2 |
| R-201 | auto | 13.5 | 24 | 25 / 17 / 12 | 38.1 / 50.8 / 88.9 (1500 / 2000 / 3500) | ×1.5 |
| V-47 Flatline | auto | 10 | 30 | 30 / 20 / 15 | 38.1 / 50.8 / 88.9 (1500 / 2000 / 3500) | ×1.5 |
| Hemlok BF-R | burst | 15.5 | 24 | 33 / 25 / 20 | 38.1 / 50.8 / 88.9 (1500 / 2000 / 3500) | ×1.5 |
| G2A5 | semi | 5.5 | 14 | 40 / 35 / – | 38.1 / 50.8 (1500 / 2000) | ×1.5 |

Times in seconds.

| Gun | Reload, rounds left (last checkpoint) | Reload, empty (checkpoints) | Aim in / out | Zoom | Aimed speed | Put away / bring out | Lower / raise |
| :--- | :--- | :--- | :--- | ---: | ---: | :--- | :--- |
| CAR | 1.8 (0.82) | 2.53 (1.46, 0.79) | 0.2 / 0.15 | 1.69× | ×0.8 | 0.5 / 0.66 | 0.25 / 0.3 |
| Alternator | 2.3 (1.03) | 2.7 (1.6, 1) | 0.2 / 0.15 | 1.69× | ×0.8 | 0.4 / 0.63 | 0.25 / 0.3 |
| R-97 | 1.8 (0.76) | 2.35 (1.35, 0.73) | 0.2 / 0.15 | 1.69× | ×0.75 | 0.5 / 0.66 | 0.25 / 0.3 |
| Volt | 1.5 (0.82) | 2 (1.46, 0.79) | 0.2 / 0.15 | 1.69× | ×0.75 | 0.5 / 0.4 | 0.25 / 0.3 |
| RE-45 Auto | 1.74 (1) | 2.12 (1.58, 1.06) | 0.2 / 0.15 | 1.00× | ×0.75 | 0.3 / 0.4 | 0.2 / 0.2 |
| Hammond P2016 | 1.25 (1) | 1.25 (1) | 0.2 / 0.15 | 1.00× | ×0.75 | 0.3 / 0.4 | 0.2 / 0.2 |
| B3 Wingman | 2.1 (1.75) | 2.1 (1.75, 0.65) | 0.2 / 0.15 | 1.35× | ×0.75 | 0.5 / 0.4 | 0.2 / 0.2 |
| R-201 | 2.2 (1.65) | 2.92 (2.38, 1.46) | 0.25 / 0.2 | 2.22× | ×0.5 | 0.5 / 0.7 | 0.25 / 0.3 |
| V-47 Flatline | 2.073 (0.6) | 2.7 (1.4, 0.5) | 0.25 / 0.2 | 2.22× | ×0.5 | 0.5 / 0.7 | 0.25 / 0.3 |
| Hemlok BF-R | 2.52 (1.62) | 3 (2.1, 1.11) | 0.25 / 0.2 | 2.22× | ×0.5 | 0.5 / 1.13 | 0.25 / 0.3 |
| G2A5 | 2.2 (1.16) | 2.64 (1.6, 1.03) | 0.25 / 0.2 | 2.22× | ×0.5 | 0.5 / 0.8 | 0.25 / 0.3 |

Spread: full cone in degrees.

| Gun | Stand | Run | Sprint | Crouch | Air | Aimed | Added per shot, standing (most) | Shrinks per s (after) |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | :--- | :--- |
| CAR | 0 | 0 | 0 | 0 | 1.5 | 0 | 0 (0) | 30 (0.15 s) |
| Alternator | 0 | 0 | 0 | 0 | 1.5 | 0 | 0 (0) | 30 (0.15 s) |
| R-97 | 0 | 0 | 0 | 0 | 1.5 | 0 | 0.5 (2) | 30 (0.3 s) |
| Volt | 0 | 0 | 0 | 0 | 1.5 | 0 | 0 (0) | 2.3 (0.1 s) |
| RE-45 Auto | 3 | 4 | 5 | 2.5 | 7 | 0 | 0.4 (4) | 12 (0.1 s) |
| Hammond P2016 | 2.5 | 3.5 | 4.5 | 2 | 6.5 | 0 | 0.4 (3.5) | 12 (0.17 s) |
| B3 Wingman | 1 | 3 | 4 | 0.5 | 6 | 0 | 2.5 (4.5) | 11 (0.21 s) |
| R-201 | 2 | 2 | 2 | 2 | 2 | 0 | 0.5 (8) | 5 (0.05 s) |
| V-47 Flatline | 1 | 1 | 1 | 1 | 5 | 0 | 0.5 (2) | 4 (0.1 s) |
| Hemlok BF-R | 5.5 | 8 | 11 | 4.5 | 11 | 0 | 0.6 (8) | 4 (0.1 s) |
| G2A5 | 5.5 | 8 | 11 | 4.5 | 11 | 0 | 0.7 (8) | 3 (0.1 s) |

The air cone also counts on a wall, except on the Flatline (5.0 in both). `Added per shot` differs in the air and when aimed on some guns; with `(0)` as the most, nothing is ever added. See `pilot_guns_data.c`.

Kick in degrees, up and right positive.

| Gun | Up ± random | Up soft / hard | Side ± random (hole) | Side soft / hard | Stays: up ± / side ± | Gun share hip / aimed | First / min / max, aimed | Aimed spring, up |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| CAR | 0.2 ± 0.5 | 2 / 1 | 0 ± 1 (0.1) | 1 / 0.2 | 0 ± 0 / 0 ± 0 | 0.35 / 0.1 | 1.35 / 0.5 / 0.5 | k 85, d 15 |
| Alternator | 0 ± 0.2 | 2 / 1 | 0 ± 1.8 (0.1) | 1 / 1 | 0 ± 0 / 0 ± 0.2 | 0.2 / 0.25 | 1 / 0.7 / 0.7 | k 85, d 15 |
| R-97 | 0.2 ± 0.35 | 1.2 / 0.5 | 0.1 ± 0.6 (0) | 1.2 / 0.5 | 0 ± 0 / 0 ± 0 | 0.1 / 0.125 | 0.85 / 1 / 1 | k 85, d 15 |
| Volt | 0.15 ± 0.35 | 1.2 / 0.9 | -0.1 ± 0.4 (0) | 1.2 / 0.9 | 0.06 ± 0.395 / 0 ± 0.795 | 0.1 / 0.3 | 1 / 1.1 / 1.1 | k 85, d 15 |
| RE-45 Auto | 0.34 ± 0.43 | 1.5 / 0.7 | -0.15 ± 0.43 (0) | 1.5 / 0.7 | 0 ± 0 / 0 ± 0 | 0.5 / 0 | 1 / 1 / 1 | k 85, d 15 |
| Hammond P2016 | 0.85 ± 0.5 | 1 / 0.9 | -0.1 ± 0.8 (0) | 1 / 0.9 | -0.1 ± 0.8 / -0.1 ± 0.4 | 0.5 / 0 | 1 / 1 / 1 | k 65, d 9 |
| B3 Wingman | 2.5 ± 1 | 0.4 / 2 | 0.5 ± 1 (0) | 0.5 / 1.5 | 0 ± 1 / -0.1 ± 1 | 0.25 / 0.35 | 1 / 1 / 1 | k 85, d 20 |
| R-201 | 0.25 ± 0.5 | 1 / 0.5 | 0 ± 0.5 (0.15) | 1.2 / 0.8 | 0 ± 0 / 0 ± 0 | 0.5 / 0 | 1.25 / 1.5 / 2.5 | k 160, d 30 |
| V-47 Flatline | 0 ± 0.1 | 1 / 0 | 0.25 ± 1.125 (0.1) | 0.5 / 0.5 | 0 ± 0 / 0 ± 0 | 0.65 / 0 | 0 / 1.5 / 2 | k 160, d 30 |
| Hemlok BF-R | 0.95 ± 0.5 | 0.65 / 1 | -0.1 ± 1.1 (0) | 0.75 / 0.5 | 0.35 ± 0.1 / -0.1 ± 0.4 | 0.65 / 0.1 | 1 / 0.1 / 1 | k 170, d 15 |
| G2A5 | 0.17 ± 0.17 | 0.3 / 1 | -0.1 ± 0.25 (0) | 0.3 / 2 | 0 ± 0 / 0 ± 0 | 0.5 / 0.3 | 0.75 / 0.3 / 0.5 | k 170, d 15 |

`pilot_guns_data.c` has the rest: roll, scales at the hip, in the air and when crouched, spring values at the hip, and how fast the scale builds up.

## 7. Where each number comes from

Read from the installed game's own weapon files, with their shared base files and the multiplayer section applied on top. Files are `scripts/weapons/mp_weapon_<name>.txt`:

| Gun | File name | Spring set in `springs.txt` |
| :--- | :--- | :--- |
| CAR | `car` | `car` |
| Alternator | `alternator_smg` | `car` |
| R-97 | `r97` | `car` |
| Volt | `hemlok_smg` | `car` |
| RE-45 Auto | `autopistol` | `autopistol` |
| Hammond P2016 | `semipistol` | `pistol` |
| B3 Wingman | `wingman` | `magnum` |
| R-201 | `rspn101` | `rspn101` |
| V-47 Flatline | `vinson` | `rspn101` |
| Hemlok BF-R | `hemlok` | `hemlok` |
| G2A5 | `g2` | `hemlok` |

The names were matched through each file's `printname` and the game's English text file.

| Field | Source key |
| :--- | :--- |
| `fire_mode`, `burst_count`, `burst_delay_sec` | `fire_mode`, `burst_fire_count`, `burst_fire_delay` |
| `fire_rate_per_sec`, `clip_size`, `ammo_min_to_fire` | `fire_rate`, `ammo_clip_size`, `ammo_min_to_fire` |
| `damage_near` / `far` / `very_far`, `headshot_scale` | `damage_near_value` / `far_value` / `very_far_value`, `damage_headshot_scale` |
| `near_u` / `far_u` / `very_far_u` | `damage_near_distance` / `far_distance` / `very_far_distance` |
| `reload_sec`, `reload_late_sec` | `reload_time`, `reload_time_late1` |
| `reload_empty_sec`, `reload_empty_late_sec` | `reloadempty_time`, `reloadempty_time_late1`, `_late2` |
| `zoom_in_sec`, `zoom_out_sec`, `zoom_fov_deg`, `ads_move_scale` | `zoom_time_in`, `zoom_time_out`, `zoom_fov`, `ads_move_speed_scale` |
| `holster_sec`, `deploy_sec`, `lower_sec`, `raise_sec` | `holster_time`, `deploy_time`, `lower_time`, `raise_time` |
| `spread_stand_deg`, `run`, `sprint` | `spread_stand_hip`, `spread_stand_hip_run`, `spread_stand_hip_sprint` |
| `spread_crouch_deg`, `air`, `wallrun`, `ads` | `spread_crouch_hip`, `spread_air_hip`, `spread_wallrunning`, `spread_stand_ads` |
| `spread_kick_deg[]`, `spread_kick_ads_deg[]` | `spread_kick_on_fire_<stand, crouch, air>_<hip, ads>` |
| `spread_kick_max_deg[]`, `spread_kick_max_ads_deg[]` | `spread_max_kick_<stand, crouch, air>_<hip, ads>` |
| `spread_decay_per_sec`, `spread_decay_delay_sec` | `spread_decay_rate`, `spread_decay_delay` |
| `kick_pitch_*` | `viewkick_pitch_base` (sign flipped), `_random`, `_softScale`, `_hardScale` |
| `kick_yaw_*` | `viewkick_yaw_base` (sign flipped), `_random`, `_random_innerexclude`, `_softScale`, `_hardScale` |
| `kick_roll_*` | `viewkick_roll_base`, `viewkick_roll_randomMin`, `_randomMax`, `_softScale`, `_hardScale` |
| `perm_*` | `viewkick_perm_pitch_base` / `_random`, `viewkick_perm_yaw_base` / `_random` / `_random_innerexclude` (bases flipped) |
| `gun_fraction_hip`, `_ads` | `viewkick_hipfire_weaponFraction`, `viewkick_ads_weaponFraction` |
| `gun_model_scale_hip`, `_ads` | the same two with `_vmScale` |
| `scale_first_*`, `scale_min_*`, `scale_max_*` | `viewkick_scale_firstshot_<hipfire, ads>`, `_min_`, `_max_` |
| `heat_*` | `viewkick_scale_valuePerShot`, `_valueLerpStart`, `_valueLerpEnd`, `_valueDecayDelay`, `_valueDecayRate` |
| `scale_air_ads`, `scale_duck`, `scale_move` | `viewkick_air_scale_ads`, `viewkick_duck_scale`, `viewkick_move_scale` |
| `spring_hip`, `spring_ads` | `viewkick_spring` names a set in `springs.txt`: `<hipfire, ADS>_<pitch, yaw, roll>_springConstant`, `_damping` |
| `PG_BASE_FOV_DEG`, `PG_RUN_SPEED_U` | the pilot settings: field of view 70, speed 173.5 |

## 8. Exact and inferred

**Exact:** the values above, and the change of units.

**Bullets are instant** for all eleven: their files say `bullet` and set neither a projectile speed nor a projectile model. There is no travel time or drop to port.

**Inferred.** The files give numbers, not formulas. These parts are the core's own reading of the key names, of comments in the files and of names inside the game's program. They have **not** been measured against the running game:

- A soft kick is degrees × scale × **20 per second** as a push. The 20 is **from memory** of the public Source SDK's view punch, not from the game's files.
- A hard kick is an instant turn. The two springs follow `x'' = -constant·x - damping·x'`, which agrees with the notes in `springs.txt`.
- The weapon share splits the kick between camera and gun, and bullets follow the gun. The program has a separate spring for each, and a crosshair that moves.
- **How large the roll is.** The roll kicks and springs are in the files. That a hard roll kick is a full turn of the camera in degrees was this module's own reading, and it was wrong to the eye of someone who knows the game. What the engine does with it is unknown.
- Random parts are even in both directions. Roll adds its random part to a random side of its base, which is 0 on all guns but the Hemlok (0.5).
- The first-shot scale applies once the build-up is back at 0; after that the scale runs from min to max.
- A spread number is the full cone, and bullets fill it evenly. A largest kick of 0 means none.
- Hip and aimed values blend with the zoom, run spread with speed.
- The burst delay counts from the last shot of a burst.
- Damage falls in straight lines. The headshot bonus ends at the last falloff distance: a script names that limit, but its lookup is inside the program. A `headshot_distance` key exists that the program never names.
- The magazine fills at the end of a reload, and an interrupted one resumes at its checkpoint.
- `raise_time` is the wait after a sprint.
- Keys that a file leaves out get neutral values: scale 1, extra 0, wall cone = air cone. This concerns mostly the G2A5.

**Added here, not in the files:** `PG_FEEL_HARD_ROLL_SCALE`, chosen so that the measured roll matches the Flatline, not taken from the game. A trigger pull up to 0.08 s early still counts, the resting cone eases between stances (14 per second), an empty gun reloads by itself, and you may aim while reloading.

**Left out:** the slow drift of the view while an SMG is aimed (`viewdrift_ads_*`: its motion is unknown), the cone while hanging on a wall, damage to Titans, push on hit, weapon sway, bob and shake, attachments, and aim assist.

## 9. Check your port

1. Fire each automatic gun for one second at 30 and 144 fps: the same number of shots.
2. Hold the trigger: the Hemlok fires 3, the G2A5, P2016 and Wingman 1.
3. Hold still and fire a magazine of the R-201 aimed: the view climbs, and comes back when you stop.
4. Strafe with the CAR at the hip: no cone. Jump: the cone opens.
5. Fire at 10 m and 60 m, at body and head: compare with section 6.
6. Start a reload, swap late in it, swap back and reload: the rest is shorter.
7. Swap in the middle of a string: the view does not stay kicked.
8. Fire the R-201 aimed and watch the edges of the screen: no rolling shake. If there is one, look for a second shake in [GAME], or roll applied in radians or twice.

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/pilot-guns/core/pilot_guns.c mods/pilot-guns/core/pilot_guns_data.c mods/pilot-guns/core/test_pilot_guns.c -lm -o test_pilot_guns && ./test_pilot_guns
```

## Credits

- KaboWabo/Kabosune (me :3)
- AI assistance: Claude Opus 5.6
- Tuning values: Titanfall 2 by Respawn Entertainment. This is a fan project with no connection to Respawn or EA.
