# Porting Guide: Pilot Guns (`pilot_guns`)

31 fast movement-shooter guns: SMGs, pistols, rifles, machine guns, shotguns, snipers and launchers, tuned with the multiplayer base values of Titanfall 2 (no attachments). You are porting them into **[GAME]** (**[ENGINE]**). Read [docs/PORTING_CONVENTIONS.md](../../docs/PORTING_CONVENTIONS.md) first.

The module holds tuning numbers and original code. It contains no models, animations, sounds, scripts or code from the game.

Sections 5 to 9 describe the first twelve, whose bullets are all instant. [Section 12](#12-the-twelve-heavier-guns) adds what the other twelve need: flying bolts, patterns, charging, speed-up, shell-by-shell reloads and overheating. [Section 13](#13-the-seven-launchers) adds the launchers.

Grenades are a module of their own: [`grenades`](../grenades/README.md). Melee is studied but not built: [docs/research/titanfall2-weapons.md](../../docs/research/titanfall2-weapons.md).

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

Files: `pilot_guns.h`, `pilot_guns.c`, `pilot_guns_data.c`; for lock-on also `smart_lock.h`, `smart_lock.c` ([section 10](#10-lock-on-smart_lock)); for a settings page `pg_tune.h`, `pg_tune.c` ([section 11](#11-player-settings-pg_tune)). `sandbox/src/sandbox_app.cpp` (`step_pilot_gun`, `fire_hitscan`) is a complete adapter.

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
camera_roll   = out.cam_roll_deg;      /* the gun turns back by it, see section 5 */
crosshair     = camera + out.gun_deg;  /* bullets go there, not to the middle of the screen */
```

- **Step once per frame**, not per physics tick. The core places every shot at its exact time and solves the springs exactly, so 30 and 240 fps fire the same string.
- **Fire first, then move the camera.** `offset_deg` already includes the kick of earlier shots in the same frame.
- **The crosshair must follow `gun_deg`.** At the hip a large part of the recoil turns the gun instead of the camera. A crosshair fixed to the middle would lie.
- **The drawn gun:** turn it by `model_deg`, relative to the camera. Its roll is the camera's, undone: turn the whole gun around the middle of the view, not around its own barrel.
- **Comfort:** offer a setting for `in.roll_cut`. Leave it at 0 by default.
- **Cone:** `spread_deg` is the full angle. Shots scatter in a bell curve around the middle: about 6 in 7 land inside the edge, 2 in 5 in the inner half, and a few outside. Its edge on screen is `tan(spread / 2) / tan(fov / 2)` of half the screen.
- **Zoom:** work out the aimed field of view from `pg_zoom_magnification(gun)` (relative to a 70° view, so it holds for any FOV setting). In between, blend the **angle** itself with `t * t * (3 - 2 * t)`, `t = out.zoom_frac`.
- **Movement:** multiply ground speed by `move_scale`, and stop the sprint while `blocks_sprint` is set. Keep `in.sprinting` true meanwhile if the player still asks for it.
- **Swap:** `pg_deploy(&next, pg_holster(&old))`. Take the old gun's leftover recoil (`cam_deg`) back out of the camera first, or the view stays kicked. After a teleport or reset, call `pg_still`. A reload that is cut off carries on from its last checkpoint.
- **Reserve ammo** is unlimited in multiplayer, so `spare_ammo` is 0 (endless) everywhere. The game limits only the Smart Pistol (24) and the Charge Rifle (20) among these guns. A host may set it ([section 11](#11-player-settings-pg_tune)).
- **Multiplayer:** step with the same seed and input on both sides. All randomness comes from `st.rng`.

## 5. How recoil, spread and aiming work together

1. A shot leaves along the player's own aim + the **whole** recoil spring + a random offset from the cone. Then it kicks.
2. **Up and sideways:** the kick is `base ± random`, times a scale: build-up over the string (or the first-shot scale) × crouch × air × movement. **Hard** kick moves the spring at once, in degrees. **Soft** kick pushes it, by 20 times its degrees per second.
3. **Roll:** `base ± random` on a side of its own coin toss, with its own hard and soft scale. It is **not** multiplied by any of the scales in 2, so it is as large on the first shot as on the last, on the ground as in the air.
4. One damped spring per axis pulls all of it back to zero. Only a **permanent** kick (Volt, Hemlok, G2A5, pistols, a little sideways on the Alternator) has to be pulled down by hand.
5. The camera shows `1 - gun share` of up and side; the drawn gun turns by the rest, enlarged for show. The share follows the aim at that moment. Bullets always follow the whole spring.
6. **All of the roll goes to the camera, and the drawn gun turns back by the same amount.** The gun therefore stays level with the world, and gun, sights and scenery tilt together on the screen. A gun that stays fixed to the tilting camera can make the same roll look rougher.
7. Aiming swaps the springs and the kick scale and closes the cone. **Each of the first twelve guns has a cone of 0 when aimed**, moving or not. What is left is recoil, which a player can learn, and on the SMGs a slow drift of the view of about half a degree.

**The roll is a real shake.** The roll springs swing about 20 times a second, so guns with a large hard roll kick visibly rattle the edges of the screen. That is what the game's program does with these numbers. Players who do not like it can turn it down: `roll_cut` (0 = full, 1 = none) changes the camera and the drawn gun only, never the aim or the bullets. The game uses full strength, and so does the core unless you say otherwise. The sandbox has the setting as **Screen Tilt** in its Titanfall 2 tab (1 = as in the game, 0 = level) and starts at 0.5, half strength, by the owner's choice. Do not add a second shake or tilt in [GAME].

| Camera, degrees | First shot, aimed: up / side / roll | Most in 1.5 s, aimed: up / side / roll | Most in 1.5 s, hip: up / side / roll |
| :--- | :--- | :--- | :--- |
| CAR | 0.64 / 0.32 / 0.00 | 1.44 / 0.55 / 0.00 | 1.60 / 0.56 / 0.00 |
| Alternator | 0.10 / 0.60 / 0.74 | 0.32 / 1.27 / 1.35 | 0.23 / 1.81 / 1.27 |
| R-97 | 0.21 / 0.17 / 0.27 | 1.66 / 1.36 / 0.62 | 0.97 / 0.87 / 0.73 |
| Volt | 0.27 / 0.28 / 0.13 | 2.00 / 1.50 / 0.20 | 1.75 / 1.67 / 0.27 |
| RE-45 Auto | 0.64 / 0.27 / 0.89 | 2.68 / 1.43 / 1.75 | 1.45 / 0.78 / 1.58 |
| Hammond P2016 | 1.51 / 0.44 / 0.70 | 3.47 / 1.87 / 1.02 | 1.78 / 1.44 / 1.00 |
| B3 Wingman | 3.46 / 0.63 / 0.66 | 4.53 / 1.07 / 0.81 | 6.52 / 1.19 / 0.81 |
| R-201 | 0.30 / 0.26 / 0.64 | 2.64 / 1.46 / 0.98 | 1.28 / 1.02 / 1.09 |
| V-47 Flatline | 0.02 / 0.36 / 0.04 | 0.07 / 1.71 / 0.07 | 0.05 / 0.79 / 0.09 |
| Hemlok BF-R | 0.14 / 0.03 / 0.99 | 3.50 / 0.90 / 1.40 | 3.78 / 1.00 / 1.87 |
| G2A5 | 0.10 / 0.12 / 1.47 | 0.15 / 0.28 / 1.88 | 0.11 / 0.14 / 1.79 |

Means over 100 strings, standing, at the game's full roll. The sandbox's default shows half of the roll and all of the rest.

What makes them feel the way they do:

- **SMGs have no cone at the hip on the ground**, even at a sprint, and only 1.5° in the air. Hip fire misses because the gun swings, not because of dice, so you can shoot while you move.
- **Rifles pay for reach:** a hip cone of 1° to 11°, half walking speed aimed, 0.25 s to aim. In return 2.2× zoom and full damage to 38 m.
- **The first shot differs from the rest.** The CAR's first aimed shot kicks 1.35×, the others 0.5×: a jolt, then calm.
- **Each kick has its own direction.** The Flatline and the Alternator shake sideways and hardly climb. The Hemlok's first burst from rest hardly climbs when aimed, and quick bursts climb more and more. The Wingman throws the view 4° up in one blow. The G2A5 hardly moves.
- **Sprinting lowers the gun:** pulling the trigger raises it first, 0.3 s (pistols 0.2 s). The Smart Pistol fires right out of a sprint.

The Smart Pistol is newer than this table and was not measured for it.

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
| Smart Pistol | semi, one shot per lock | 8 | 12 | 40 / 40 / – | 31.8 / 35.6 (1250 / 1400) | ×1 |
| R-201 | auto | 13.5 | 24 | 25 / 17 / 12 | 38.1 / 50.8 / 88.9 (1500 / 2000 / 3500) | ×1.5 |
| V-47 Flatline | auto | 10 | 30 | 30 / 20 / 15 | 38.1 / 50.8 / 88.9 (1500 / 2000 / 3500) | ×1.5 |
| Hemlok BF-R | burst | 15.5 | 24 | 33 / 25 / 20 | 38.1 / 50.8 / 88.9 (1500 / 2000 / 3500) | ×1.5 |
| G2A5 | semi | 5.5 | 14 | 40 / 35 / – | 38.1 / 50.8 (1500 / 2000) | ×1.5 |

Times in seconds.

| Gun | Reload, rounds left (checkpoints) | Reload, empty (checkpoints) | Aim in / out | Zoom | Aimed speed | Put away / bring out | Lower / raise |
| :--- | :--- | :--- | :--- | ---: | ---: | :--- | :--- |
| CAR | 1.8 (0.82) | 2.53 (1.46, 0.79) | 0.2 / 0.15 | 1.69× | ×0.8 | 0.5 / 0.66 | 0.25 / 0.3 |
| Alternator | 2.3 (1.03) | 2.7 (1.6, 1) | 0.2 / 0.15 | 1.69× | ×0.8 | 0.4 / 0.63 | 0.25 / 0.3 |
| R-97 | 1.8 (0.76) | 2.35 (1.35, 0.73) | 0.2 / 0.15 | 1.69× | ×0.75 | 0.5 / 0.66 | 0.25 / 0.3 |
| Volt | 1.5 (0.82) | 2 (1.46, 0.79) | 0.2 / 0.15 | 1.69× | ×0.75 | 0.5 / 0.4 | 0.25 / 0.3 |
| RE-45 Auto | 1.74 (1, 0.65) | 2.12 (1.58, 1.06, 0.74) | 0.2 / 0.15 | 1.00× | ×0.75 | 0.3 / 0.4 | 0.2 / 0.2 |
| Hammond P2016 | 1.25 (1) | 1.25 (1) | 0.2 / 0.15 | 1.00× | ×0.75 | 0.3 / 0.4 | 0.2 / 0.2 |
| B3 Wingman | 2.1 (1.75, 0.6) | 2.1 (1.75, 0.65) | 0.2 / 0.15 | 1.35× | ×0.75 | 0.5 / 0.4 | 0.2 / 0.2 |
| Smart Pistol | 1.45 (1) | 1.49 (1) | 0.2 / 0.15 | 1.35× | ×0.75 | 0.5 / 0.4 | 0.2 / 0.2 |
| R-201 | 2.2 (1.65) | 2.92 (2.38, 1.46) | 0.25 / 0.2 | 2.22× | ×0.5 | 0.5 / 0.7 | 0.25 / 0.3 |
| V-47 Flatline | 2.073 (0.6) | 2.7 (1.4, 0.5) | 0.25 / 0.2 | 2.22× | ×0.5 | 0.5 / 0.7 | 0.25 / 0.3 |
| Hemlok BF-R | 2.52 (1.62) | 3 (2.1, 1.11) | 0.25 / 0.2 | 2.22× | ×0.5 | 0.5 / 1.13 | 0.25 / 0.3 |
| G2A5 | 2.2 (1.16, 0.59) | 2.64 (1.6, 1.03, 0.84) | 0.25 / 0.2 | 2.22× | ×0.5 | 0.5 / 0.8 | 0.25 / 0.3 |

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
| Smart Pistol | 2.5 | 3.5 | 4.5 | 2 | 6.5 | 0 | 0.4 (3.5) | 12 (0.17 s) |
| R-201 | 2 | 2 | 2 | 2 | 2 | 0 | 0.5 (8) | 5 (0.05 s) |
| V-47 Flatline | 1 | 1 | 1 | 1 | 5 | 0 | 0.5 (2) | 4 (0.1 s) |
| Hemlok BF-R | 5.5 | 8 | 11 | 4.5 | 11 | 0 | 0.6 (8) | 4 (0.1 s) |
| G2A5 | 5.5 | 8 | 11 | 4.5 | 11 | 0 | 0.7 (8) | 3 (0.1 s) |

On a wall the cone is 0.9 of the air cone, except on the Flatline (5.0 in both). `Added per shot` differs in the air and when aimed on some guns; with `(0)` as the most, nothing is ever added. See `pilot_guns_data.c`.

Kick in degrees, up and right positive. The random parts of up, side and "stays" are shown as they work, half of the file's full width to each side.

| Gun | Up ± random | Up soft / hard | Side ± random (hole) | Side soft / hard | Roll ± random, from to | Roll soft / hard | Stays: up ± / side ± | Gun share hip / aimed | First / min / max, aimed | Aimed spring, up |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| CAR | 0.2 ± 0.25 | 2 / 1 | 0 ± 0.5 (0.05) | 1 / 0.2 | 0 ± 0 to 0 | 1 / 1.65 | 0 ± 0 / 0 ± 0 | 0.35 / 0.1 | 1.35 / 0.5 / 0.5 | k 85, d 15 |
| Alternator | 0 ± 0.1 | 2 / 1 | 0 ± 0.9 (0.05) | 1 / 1 | 0 ± 0.35 to 0.55 | 1 / 1.65 | 0 ± 0 / 0 ± 0.1 | 0.2 / 0.25 | 1 / 0.7 / 0.7 | k 85, d 15 |
| R-97 | 0.2 ± 0.175 | 1.2 / 0.5 | 0.1 ± 0.3 (0) | 1.2 / 0.5 | 0 ± 0.1 to 0.35 | 0.5 / 1.25 | 0 ± 0 / 0 ± 0 | 0.1 / 0.125 | 0.85 / 1 / 1 | k 85, d 15 |
| Volt | 0.15 ± 0.175 | 1.2 / 0.9 | -0.1 ± 0.2 (0) | 1.2 / 0.9 | 0 ± 0.45 to 0.55 | 0.5 / 0.25 | 0.06 ± 0.1975 / 0 ± 0.3975 | 0.1 / 0.3 | 1 / 1.1 / 1.1 | k 85, d 15 |
| RE-45 Auto | 0.34 ± 0.215 | 1.5 / 0.7 | -0.15 ± 0.215 (0) | 1.5 / 0.7 | 0 ± 0.4 to 0.6 | 0.4 / 1.8 | 0 ± 0 / 0 ± 0 | 0.5 / 0 | – / 1 / 1 | k 85, d 15 |
| Hammond P2016 | 0.85 ± 0.25 | 1 / 0.9 | -0.1 ± 0.4 (0) | 1 / 0.9 | 0 ± 0.2 to 0.4 | 0.2 / 2.4 | -0.1 ± 0.4 / -0.1 ± 0.2 | 0.5 / 0 | – / 1 / 1 | k 65, d 9 |
| B3 Wingman | 2.5 ± 0.5 | 0.4 / 2 | 0.5 ± 0.5 (0) | 0.5 / 1.5 | 0 ± 0.2 to 0.4 | 0.2 / 2.25 | 0 ± 0.5 / -0.1 ± 0.5 | 0.25 / 0.35 | – / 1 / 1 | k 85, d 20 |
| Smart Pistol | 1 ± 0.25 | 1 / 0.9 | -0.15 ± 0.5 (0) | 1 / 0.9 | 0 ± 0.2 to 0.4 | 0.2 / 1.4 | 0 ± 0.5 / -0.1 ± 0.5 | 0 / 0 | – / 1 / 1 | k 65, d 9 |
| R-201 | 0.25 ± 0.25 | 1 / 0.5 | 0 ± 0.25 (0.075) | 1.2 / 0.8 | 0 ± 0.3 to 0.4 | 0.2 / 1.85 | 0 ± 0 / 0 ± 0 | 0.5 / 0 | 1.25 / 1.5 / 2.5 | k 160, d 30 |
| V-47 Flatline | 0 ± 0.05 | 1 / 0 | 0.25 ± 0.5625 (0.05) | 0.5 / 0.5 | 0 ± 0.2 to 0.5 | 1 / 0 | 0 ± 0 / 0 ± 0 | 0.65 / 0 | – / 1.5 / 2 | k 160, d 30 |
| Hemlok BF-R | 0.95 ± 0.25 | 0.65 / 1 | -0.1 ± 0.55 (0) | 0.75 / 0.5 | 0.5 ± 0.2 to 0.25 | 0.2 / 1.95 | 0.35 ± 0.05 / -0.1 ± 0.2 | 0.65 / 0.1 | – / 0.1 / 1 | k 170, d 15 |
| G2A5 | 0.17 ± 0.085 | 0.3 / 1 | -0.1 ± 0.125 (0) | 0.3 / 2 | 0 ± 0.4 to 0.6 | 0.25 / 3 | 0 ± 0.025 / 0 ± 0.1 | 0.5 / 0.3 | 0.75 / 0.3 / 0.5 | k 170, d 15 |

A dash as the first-shot scale means the file gives none: the first shot then uses the build-up like any other.

`pilot_guns_data.c` has the rest: scales at the hip, in the air and when crouched, spring values at the hip, and how fast the scale builds up.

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
| Smart Pistol | `smart_pistol` | `pistol` |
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
| `reload_sec`, `reload_late_sec` | `reload_time`, `reload_time_late1`, `_late2` |
| `reload_empty_sec`, `reload_empty_late_sec` | `reloadempty_time`, `reloadempty_time_late1`, `_late2`, `_late3` |
| `zoom_in_sec`, `zoom_out_sec`, `zoom_fov_deg`, `ads_move_scale` | `zoom_time_in`, `zoom_time_out`, `zoom_fov`, `ads_move_speed_scale` |
| `holster_sec`, `deploy_sec`, `lower_sec`, `raise_sec` | `holster_time`, `deploy_time`, `lower_time`, `raise_time` |
| `spread_stand_deg`, `run`, `sprint` | `spread_stand_hip`, `spread_stand_hip_run`, `spread_stand_hip_sprint` |
| `spread_crouch_deg`, `air`, `wallrun`, `ads` | `spread_crouch_hip`, `spread_air_hip`, `spread_wallrunning` (0.9 × the air cone when not given), `spread_stand_ads` |
| `drift_pitch_deg[]`, `drift_yaw_deg[]`, `drift_*_speed` | `viewdrift_ads_<stand, crouch, air>_scale_<pitch, yaw>`, `viewdrift_ads_speed_<pitch, yaw>` |
| `spread_kick_deg[]`, `spread_kick_ads_deg[]` | `spread_kick_on_fire_<stand, crouch, air>_<hip, ads>` |
| `spread_kick_max_deg[]`, `spread_kick_max_ads_deg[]` | `spread_max_kick_<stand, crouch, air>_<hip, ads>` |
| `spread_decay_per_sec`, `spread_decay_delay_sec` | `spread_decay_rate`, `spread_decay_delay` |
| `kick_pitch_*` | `viewkick_pitch_base` (sign flipped), `_random`, `_softScale`, `_hardScale` |
| `kick_yaw_*` | `viewkick_yaw_base` (sign flipped), `_random`, `_random_innerexclude`, `_softScale`, `_hardScale` |
| `kick_roll_*` | `viewkick_roll_base`, `viewkick_roll_randomMin`, `_randomMax`, `_softScale`, `_hardScale` |
| `perm_*` | `viewkick_perm_pitch_base` / `_random`, `viewkick_perm_yaw_base` / `_random` / `_random_innerexclude` (bases flipped; the Windows value where a line is marked for one platform) |
| `gun_fraction_hip`, `_ads` | `viewkick_hipfire_weaponFraction`, `viewkick_ads_weaponFraction` |
| `gun_model_scale_hip`, `_ads` | the same two with `_vmScale` |
| `scale_first_*`, `scale_min_*`, `scale_max_*` | `viewkick_scale_firstshot_<hipfire, ads>`, `_min_`, `_max_` |
| `heat_*` | `viewkick_scale_valuePerShot`, `_valueLerpStart`, `_valueLerpEnd`, `_valueDecayDelay`, `_valueDecayRate` |
| `scale_air_ads`, `scale_duck`, `scale_move` | `viewkick_air_scale_ads`, `viewkick_duck_scale`, `viewkick_move_scale` |
| `spring_hip`, `spring_ads` | `viewkick_spring` names a set in `springs.txt`: `<hipfire, ADS>_<pitch, yaw, roll>_springConstant`, `_damping` |
| `PG_BASE_FOV_DEG`, `PG_RUN_SPEED_U` | the pilot settings: field of view 70, speed 173.5 |

## 8. Exact, studied and inferred

**From the files, exact:** the values above, and the change of units. **Bullets are instant** for the first twelve: their files say `bullet` and set neither a projectile speed nor a projectile model.

**From studying the program.** How the numbers are used was read from the installed game's own program, without running it, and written down as a plain description of the behaviour. The core was then written from that description alone; it contains no code from the game. *Solid* means read directly, and for the kick and the camera share found the same in two separate parts of the program.

| Behaviour | How sure |
| :--- | :--- |
| Soft kick = 20 per second; hard kick = degrees at once | solid |
| Random up and side are full widths around the base, on a random side; roll's is not halved and has its own side | solid |
| Roll is not scaled by first shot, build-up, crouch, air or movement | solid |
| All roll reaches the camera, no option reduces it, and the drawn gun turns back by it | solid in the program, never compared with a recording |
| Spring `x'' = -constant·x - damping·x'`, solved exactly, constants as in the file, hip and aimed blended by the aim, full stop below 0.001 (sum of squares) | solid |
| Camera `1 - share`, drawn gun `share × vmScale`, bullets the whole spring | solid |
| Build-up: linear, capped at `valueLerpEnd`; a first-shot scale of 0 means "not given" | solid |
| First shot = first since the trigger was let go; not in the middle of a burst | solid |
| Crouch scale eases over 0.2 s; air scale only when aimed; movement scale is a switch at half the top speed | solid |
| Spread is the full cone; shots scatter in a bell curve with the edge at two standard deviations | solid |
| Hip growth only rises below half aim; stance changes move the cone by up to 1.25° per frame | solid |
| Damage in straight lines, whole points only | solid |
| Zoom blends the angle, eased | solid |
| Aimed drift of the SMGs: a sum of slow sines | solid |
| `burst_fire_delay` counts from the last shot of a burst; `_late` times are the time still needed | likely |

**Still a guess:**

- **How it looks in the running game.** Nothing here was compared with the game on screen. The last drawing step after the camera is set up was not read, so something there could still soften the roll.
- The cone's 1.25° per frame is taken at 60 frames per second, to be the same at any frame rate.
- `PG_RUN_SPEED_U` as the speed at which the run cone and the movement scale count, also when crouched. The sprint cone comes in as the gun is lowered.
- The headshot bonus ends at the last falloff distance: a script names that limit, but its lookup is inside the program. The bonus multiplies the damage after it is cut to whole points.
- The magazine fills at the end of a reload. `raise_time` is the wait after a sprint.

**Added here, not in the game:** `roll_cut`; shots and springs placed at their exact time inside a frame, where the game does both once per frame; the drift easing over 0.2 s when leaving the ground. A trigger pull up to 0.08 s early still counts, an empty gun reloads by itself, and you may aim while reloading.

**Smart Pistol:** the numbers are from its file, multiplayer section applied. That it fires in a sprint without raising the gun first is our reading of `primary_fire_does_not_block_sprint`. The file gives it 24 spare rounds; here they are endless like everyone's unless the player switches the limit on.

**Left out:** the small push of the drawn gun by roll (`viewmodel_shake_*`), the cone while hanging on a wall, the Flatline's hover scale, damage to Titans, push on hit, weapon sway and bob, and attachments. Aim assist has its own module, [`aim-assist`](../aim-assist/README.md), which works with any gun.

## 9. Check your port

1. Fire each automatic gun for one second at 30 and 144 fps: the same number of shots.
2. Hold the trigger: the Hemlok fires 3, the G2A5, P2016 and Wingman 1.
3. Hold still and fire a magazine of the R-201 aimed: the view climbs, and comes back when you stop.
4. Strafe with the CAR at the hip: no cone. Jump: the cone opens.
5. Fire at 10 m and 60 m, at body and head: compare with section 6.
6. Start a reload, swap late in it, swap back and reload: the rest is shorter.
7. Swap in the middle of a string: the view does not stay kicked.
8. Fire the R-201 aimed: the screen tilts by about 1° at most in a usual string (half of that in the sandbox by default) and settles right after the last shot; the Flatline stays level. If the R-201 tilts by more, look for a second shake in [GAME], roll applied twice, or roll multiplied by the kick scale.
9. Set `roll_cut` to 1: the view stays level and the bullets land in the same places.

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/pilot-guns/core/pilot_guns.c mods/pilot-guns/core/pilot_guns_data.c mods/pilot-guns/core/test_pilot_guns.c -lm -o test_pilot_guns && ./test_pilot_guns
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/pilot-guns/core/smart_lock.c mods/pilot-guns/core/test_smart_lock.c -lm -o test_smart_lock && ./test_smart_lock
```

## 10. Lock-on (`smart_lock`)

The Smart Pistol's lock-on, in its own two files. It knows nothing about guns, only "who is near the crosshair, how many locks do they have, who gets which shot". It lives next to the guns because only guns use it, and apart from them so that a rocket launcher such as the Archer can use the same code with its own numbers.

```c
sl_cfg cfg;  sl_cfg_smart_pistol(&cfg, 0.0254f);   /* an inch in your unit */

/* before pg_step, once per frame */
int ev = sl_step(&cfg, &locks, &view_and_state, targets, count);  /* SL_EV_LOCK, SL_EV_FULL: sounds */
in.volley = sl_shots(&cfg, &locks);
pg_step(&st, &in, &out);

/* for each shot */
if (shot->burst_index == 0) sl_begin_burst(&cfg, &locks);
int id = sl_burst_target(&locks, shot->burst_index);   /* -1: an ordinary shot */
/* id >= 0: fire straight at that target's lock point, no spread. Anything in the way stops the bullet. */
if (shot->burst_index + 1 >= locks.burst_count && locks.burst_count > 0) sl_clear(&locks);
```

Set `searching` to 0 while reloading, empty, or not up: that drops every lock. Call `sl_clear` when the gun is put away.

| What | Value | Source |
| :--- | :--- | :--- |
| Range | 1250 units (31.8 m), 50 more for a target already held | files, program |
| Search angle | 35° in the file: a circle 15.8° around the crosshair to keep a target, 13.4° to start one; the same when aimed | files; the shape: program |
| Locks for a kill | maximum health / damage, rounded up: 3 for a pilot | program |
| Time per lock | 0.25 s point blank to 0.45 s at full range; three locks at 10 m take 0.94 s | files |
| Several targets | up to 5 at once, started 0.1 s apart | files, program |
| Lost from sight | holds 0.15 s, then drains in 0.25 s (far) to 0.45 s (near) | files, program |
| Burst | one shot per whole lock, 0.125 s apart, all of the first target's, then the next; at most 12 | files, program |
| No whole lock | one normal shot with the normal cone; part locks stay | program |
| Lock point | the chest | likely: pilots may have a special point in the model |
| When it may search while the gun comes up | once it is up | guess |

The server's own copy of the lock rules was only partly compared. Nothing was compared with the running game.

## 11. Player settings (`pg_tune`)

`pg_tune.h` is a ready list for a settings page: key, label, unit, help text, range, group and whether it belongs under "Advanced". The numbers in `pilot_guns_data.c` are never changed; the host fires a changed copy.

```c
float v[PGT_COUNT];  pgt_defaults(PG_R201, v);
pgt_set(PG_R201, v, PGT_CLIP, 40);            /* clamps; ignores NaN and settings this gun lacks */
static pg_gun mine;  pgt_apply(PG_R201, v, &all_guns, &mine);   /* all_guns: damage, recoil, spread, 0 to 3 */
st.data = &mine;                              /* NULL = the module's numbers */
```

- Use `pg_data(&st)` wherever you read a gun's numbers, not `pg_gun_get()`: display, damage, zoom, crosshair.
- `mine` may change at any time, also in the middle of a burst or reload. It must outlive the state.
- A value at its default changes no bit of the copy. One within half of the last digit shown snaps to the default.
- Save only the values that differ, under `key`. Keys never change.
- `spare_ammo` above 0 limits the spare rounds (the Smart Pistol's 24 in the game); `pg_refill()` gives them back at a respawn.
- **Unlimited ammo** is not in this list, because it belongs to all guns at once: set `pg_input.unlimited`. Magazine and spare rounds stay full, so nothing reloads, runs dry or overheats. Turning it on ends a running reload (`PG_EV_RELOAD_DONE`), turning it off leaves a full magazine. It wins over `spare_ammo`. Fire rate, bursts, bolt, charge, speed-up and lock-on stay. Holstered guns are not stepped: call `pg_refill()` on them when the switch changes. `gn_hand_input.unlimited` in [`grenades`](../grenades/PORTING.md) does the same there. Keep it out of modes with saved scores.

These ranges are safe at 30 to 240 fps; the tests run every setting at both ends, and random mixes while firing. Everything else in `pg_gun` (spring constants, kick shares, checkpoints) has no safe range, so leave it alone. `recoil_settle` moves the spring's constant and damping together, which keeps it stable.

| Key | Setting | Range | Group |
| :--- | :--- | :--- | :--- |
| `damage_near` | Damage Up Close | 1 to 500 | Damage |
| `damage_far` | Damage Far Away | 1 to 500 | Damage |
| `headshot` | Headshot Damage | 1 to 5 x | Damage |
| `near_m` | Full Damage Up To | 1 to 150 m | Damage |
| `far_m` | Drop Ends At | 1 to 400 m | Damage |
| `damage_very_far` | Damage Very Far | 1 to 200 | Damage |
| `very_far_m` | Second Drop Ends At | 1 to 250 m | Damage |
| `fire_rate` | Fire Rate | 60 to 1800 rounds/min | Firing |
| `shot_gap` | Time Between Shots | 0.04 to 1 s | Firing |
| `rate_max` | Top Fire Rate | 60 to 1800 rounds/min | Firing |
| `speedup` | Time to Top Rate | 0.05 to 6 s | Firing |
| `bolt_wait` | Working the Bolt | 0 to 4 s | Firing |
| `charge` | Charge Time | 0.05 to 5 s | Firing |
| `charge_auto` | Fire by Itself When Charged | on / off | Firing |
| `charge_fade` | Charge Fades Over | 0 to 5 s | Firing |
| `clip` | Magazine | 1 to 200 rounds | Firing |
| `limited_spare` | Limited Spare Ammo | on / off | Firing |
| `refill_rate` | Cooling Speed | 0.5 to 60 rounds/s | Firing |
| `refill_delay` | Cooling Starts After | 0 to 5 s | Firing |
| `burst_count` | Burst Size | 1 to 8 rounds | Firing |
| `burst_delay` | Pause After Burst | 0 to 1 s | Firing |
| `pattern` | Pattern Size | 0 to 4 x | Bolts |
| `bolt_speed` | Bolt Speed | 10 to 307 m/s | Bolts |
| `bolt_drop` | Bolt Drop | 0 to 10 x | Bolts |
| `bolt_size` | Bolt Size | 0 to 4 x | Bolts |
| `bolt_life` | Bolt Range | 0.25 to 5 x | Bolts |
| `recoil_up` | Recoil Up | 0 to 3 x | Recoil |
| `recoil_side` | Recoil Sideways | 0 to 3 x | Recoil |
| `recoil_settle` | Settle Speed | 0.25 to 4 x | Recoil |
| `blast_width` | Blast Width | 0.5 to 40 deg | Spread |
| `spread_stand` | Hip Spread | 0 to 15 deg | Spread |
| `spread_air` | In the Air | 0 to 15 deg | Spread |
| `spread_run` | Running | 0 to 15 deg | Spread |
| `spread_sprint` | Sprinting | 0 to 15 deg | Spread |
| `spread_crouch` | Crouched | 0 to 15 deg | Spread |
| `spread_wallrun` | Wall Running | 0 to 15 deg | Spread |
| `spread_aimed` | While Aiming | 0 to 5 deg | Spread |
| `spread_grow` | Growth Per Shot | 0 to 4 deg | Spread |
| `spread_grow_max` | Most Growth | 0 to 20 deg | Spread |
| `spread_shrink` | Shrink Speed | 1 to 60 deg/s | Spread |
| `zoom` | Aim Zoom | 1 to 8 x | Aiming |
| `aim_in` | Time to Aim | 0.02 to 1 s | Aiming |
| `aim_move` | Walk Speed While Aiming | 0.1 to 1 x | Aiming |
| `aim_out` | Time to Stop Aiming | 0.02 to 1 s | Aiming |
| `reload` | Reload | 0.1 to 10 s | Reload |
| `reload_empty` | Reload When Empty | 0.1 to 10 s | Reload |
| `reload_round` | Each Further Shell | 0.05 to 3 s | Reload |
| `reload_end` | After the Last Shell | 0 to 3 s | Reload |
| `deploy` | Take Out | 0.05 to 3 s | Reload |
| `holster` | Put Away | 0.05 to 3 s | Reload |
| `raise` | Raise After Sprint | 0.02 to 1.5 s | Reload |

The lock-on has the same kind of list in `smart_lock.h`: `sl_info`, `sl_get`, `sl_set`, straight on an `sl_cfg`. Safe while locking.

| Key | Setting | Range |
| :--- | :--- | :--- |
| `range` | Lock Range | 5 to 100 m |
| `angle` | Search Angle | 10 to 60 deg |
| `lock_near` | Lock Time Up Close | 0.02 to 3 s |
| `lock_far` | Lock Time Far Away | 0.02 to 3 s |
| `locks` | Locks Per Target | 0 (as many as kill) to 12 |
| `targets` | Targets at Once | 1 to 8 |
| `burst` | Most Shots Per Pull | 1 to 12 |
| `hold` | Keep Locks Out of Sight | 0 to 3 s |
| `next` | Pause Between Targets | 0 to 1 s |

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/pilot-guns/core/pg_tune.c mods/pilot-guns/core/pilot_guns.c mods/pilot-guns/core/pilot_guns_data.c mods/pilot-guns/core/test_pg_tune.c -lm -o test_pg_tune && ./test_pg_tune
```

## 12. The twelve heavier guns

R-101, Spitfire, Longbow-DMR, Devotion, Charge Rifle, EVA-8, Wingman Elite, Kraber, Mozambique, Mastiff, Double Take and L-STAR. They use the same `pg_step`; the first twelve guns behave exactly as before.

### What is new for the host

| Gun | What to add |
| :--- | :--- |
| R-101, Spitfire, Longbow-DMR | nothing |
| Devotion | show `speedup_frac` if you like. The rate climbs from 5 to 15 shots per second while the trigger is held |
| Charge Rifle | show `charge_frac`. It fires when the trigger is let go at full charge. When a menu opens, set `st.charge = 0`, or that counts as letting go |
| Kraber | play the bolt with `bolt_frac` (0 just fired, 1 closed, -1 not being worked) |
| Wingman Elite, Kraber, Mozambique, Mastiff, Double Take, L-STAR | `bolt_speed_u > 0`: launch bolts instead of a ray, below |
| EVA-8 | `cone_scale > 0`: hit everyone in a cone once, below |
| Mastiff | `PG_EV_ROUND_IN` for every shell. A shot breaks the reload off |
| L-STAR | show `heat_frac`; `PG_EV_OVERHEAT` when it runs dry. No reload button: the magazine fills up by itself |

**Bolts.** `mods/projectiles` flies them ([its guide](../projectiles/PORTING.md)), but any projectile code will do.

```c
const pg_gun *g = pg_data(&st);
pg_bolt bolt[PG_MAX_BOLTS];
int n = pg_shot_bolts(g, &out.shots[i], bolt);
for (int b = 0; b < n; b++) {
    /* aim = the shot's own direction, offset_deg included */
    dir = normalize(aim + right * bolt[b].right + up * bolt[b].up);
    /* speed bolt_speed_u, falls bolt_fall_u, inherits bolt_inherit of the shooter's velocity,
       size bolt_size_u / bolt_grow_sec, gone after bolt[b].life_sec. It has flown dt - time_sec already.
       bolt[b].faint: it hits like the others, but show and sound it barely or not at all */
}
/* damage = pg_damage(g, distance_flown_m, is_head) */
```

Test bolts against the world as a thin line and against bodies with half of the size at that moment. A bolt that is thick against walls gets stuck in doorways.

**Cone blast.** `pg_cone_half_deg(g, spread_deg)` is the half angle, `pg_cone_range_m(g)` the reach. Every target in sight inside it takes one hit of `pg_cone_damage(g, distance, squarely, head)`. The visible pellets are decoration.

### Firing and damage

| Gun | Mode | Shots/s | Magazine | Damage near / far / very far | Those distances, m (units) | Head |
| :--- | :--- | ---: | ---: | :--- | :--- | ---: |
| R-101 | auto | 13.5 | 24 | 25 / 17 / 12 | 38.1 / 50.8 / 88.9 (1500 / 2000 / 3500) | ×1.5 |
| Spitfire | auto | 9 | 80 | 35 / 25 / 20 | 45.7 / 50.8 / 76.2 (1800 / 2000 / 3000) | ×1.5 |
| Longbow-DMR | semi | 3 | 6 | 55 / 55 | 114.3 / 114.3 (4500 / 4500) | ×2 |
| Devotion | auto | 5 | 55 | 25 / 20 / 15 | 38.1 / 45.7 / 55.9 (1500 / 1800 / 2200) | ×1.5 |
| Charge Rifle | semi | 1 | none | 300 / 300 | 121.9 / 134.6 (4800 / 5300) | none |
| EVA-8 | auto | 2.75 | 6 | 200 / 10 | 2.5 / 19.1 (100 / 750) | ×1.25 |
| Wingman Elite | semi | 2.6 | 6 | 75 / 55 / 35 | 38.1 / 50.8 / 88.9 (1500 / 2000 / 3500) | ×2 |
| Kraber | semi | 1.85 | 4 | 350 / 350 | 50.8 / 381.0 (2000 / 15000) | ×1.5 |
| Mozambique | auto | 3 | 6 | 30 / 25 | 19.1 / 25.4 (750 / 1000) | ×1.5 |
| Mastiff | semi | 1.3 | 4 | 20 / 12 | 8.9 / 19.1 (350 / 750) | ×1.5 |
| Double Take | semi | 2 | 12 | 30 / 30 | 114.3 / 381.0 (4500 / 15000) | ×2 |
| L-STAR | auto | 12 | 35 | 25 / 18 | 45.7 / 50.8 (1800 / 2000) | ×1.5 |

- **Devotion:** 5 shots per second at first, 15 after 1.75 s. Letting go starts over.
- **Charge Rifle:** 1.3 s to charge, then at least 1 s to the next shot. An early release drains the charge over 1 s. It has no magazine and never reloads.
- **EVA-8:** 200 damage up to 100 units (2.5 m), then 20000 divided by the distance in units: 100 at 5 m, 50 at 10 m. A target that is only grazed counts as 130 units further away, and never takes less than 10. Beyond 750 units (19 m) nothing is hit.
- **Kraber:** 1.6 s for the bolt on top of the 0.54 s between shots: 2.14 s.
- **Double Take:** 2 rounds per shot, 3 bolts: two visible ones and a faint one between them (`faint`), all with the same damage. **Mozambique** 3 bolts, **Mastiff** 8, one round per shot. Damage is per bolt.
- **L-STAR:** starts to refill 0.8 s after the last shot, 9 rounds per second. It needs 9 rounds to start a string. Run dry, it overheats and is out for 6.03 s.

### Bolts

| Gun | Speed, m/s (units/s) | Falls, m/s² (units/s²) | Lifetime | Hit width, units | Bolts |
| :--- | :--- | :--- | :--- | :--- | ---: |
| Wingman Elite | 304.8 (12000) | 4.76 (187.5) | no limit | 0, 0.5 after 0.035 s, 1 after 0.08 s, 2 at 0.18 s | 1 |
| Kraber | 254.0 (10000) | 4.76 (187.5) | no limit | 0, 0.5 after 0.035 s, 1 after 0.08 s, 2 at 0.18 s | 1 |
| Mozambique | 76.2 (3000) | 1.71 (67.5) | 0.5 to 0.75 s, ×1.25 aimed | 0.5, 5 after 0.055 s, 7.5 after 0.18 s, 7.5 at 0.18 s | 3 |
| Mastiff | 76.2 (3000) | 1.71 (67.5) | 0.65 to 0.85 s, ×1.25 aimed | 0.5, 5 after 0.025 s, 10 after 0.18 s, 10 at 0.18 s | 8 |
| Double Take | 254.0 (10000) | 1.71 (67.5) | no limit | 0, 3 after 0.035 s, 4 after 0.08 s, 6 at 0.18 s | 3 |
| L-STAR | 88.9 (3500) | 1.91 (75) | no limit | 0, 5 after 0.075 s, 7 after 0.18 s, 7 at 0.18 s | 1 |

Patterns, as a share of the aim direction (right, up): Mozambique (±0.4, -0.2) and (0, 0); Mastiff ±0.15, ±0.3, ±0.6, ±1.2 in a flat line; Double Take ±0.25 and a faint one at 0. Mozambique and Mastiff times 0.05 from the hip and 0.025 aimed; Double Take always times 0.015. They do not turn with a tilted view.

### Handling, times in seconds

| Gun | Reload, rounds left (checkpoints) | Reload, empty (checkpoints) | Aim in / out | Zoom | Aimed speed | Put away / bring out | Lower / raise |
| :--- | :--- | :--- | :--- | ---: | ---: | :--- | :--- |
| R-101 | 2.2 (1.65) | 2.92 (2.38, 1.46) | 0.25 / 0.2 | 2.22× | ×0.5 | 0.5 / 0.7 | 0.25 / 0.3 |
| Spitfire | 2.8 (1.8) | 3.33 (2.33, 1.23) | 0.3 / 0.3 | 2.61× | ×0.35 | 0.6 / 0.9 | 0.2 / 0.3 |
| Longbow-DMR | 2.66 (1.23) | 3.66 (2.25, 1.26) | 0.4 / 0.3 | 2.61× | ×0.5 | 0.5 / 0.8 | 0.25 / 0.3 |
| Devotion | 2.8 (1.8) | 3.63 (2.63, 1.2) | 0.3 / 0.3 | 2.61× | ×0.3 | 0.5 / 0.7 | 0.2 / 0.3 |
| Charge Rifle | none | none | 0.2 / 0.15 | 1.69× | ×1 | 0.5 / 0.8 | 0.25 / 0.3 |
| EVA-8 | 2.75 (1.45, 0.25) | 3 (2, 1, 0.8) | 0.25 / 0.2 | 1.50× | ×0.5 | 0.5 / 0.8 | 0.25 / 0.3 |
| Wingman Elite | 2.1 (1.75, 0.6) | 2.1 (1.75, 0.65) | 0.2 / 0.15 | 2.22× | ×0.75 | 0.5 / 0.4 | 0.2 / 0.2 |
| Kraber | 2.5 (1.52, 0.63) | 3.61 (2.63, 1.75, 0.55) | 0.4 / 0.3 | 3.00× | ×0.5 | 0.5 / 0.8 | 0.25 / 0.3 |
| Mozambique | 2.1 (1.05) | 2.1 (1.05) | 0.2 / 0.15 | 1.35× | ×0.5 | 0.3 / 0.4 | 0.2 / 0.2 |
| Mastiff | 1.03, then 0.53 per shell, then 0.67 | 2.2, then the same | 0.25 / 0.2 | 1.50× | ×0.65 | 0.5 / 0.8 | 0.25 / 0.3 |
| Double Take | 2.4 (1.26) | 3.4 (2.26, 1.26) | 0.4 / 0.3 | 3.00× | ×0.5 | 0.45 / 0.6 | 0.25 / 0.3 |
| L-STAR | none; overheated: 6.03 (4.7, 3.5, 2.5, 1.43, 0.56) | the same | 0.3 / 0.3 | 2.22× | ×0.5 | 0.5 / 1 | 0.35 / 0.4 |

### Spread: full cone in degrees

| Gun | Stand | Run | Sprint | Crouch | Air | Aimed (stand / crouch / air) | Added per shot, standing (most) | Shrinks per s (after) |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | :--- | :--- |
| R-101 | 2 | 2 | 2 | 2 | 2 | 0 | 0.5 (8) | 5 (0.05 s) |
| Spitfire | 1.5 | 1.5 | 1.5 | 1.5 | 5 | 0 | 1.5 (7) | 15 (0.2 s) |
| Longbow-DMR | 8 | 10 | 10 | 6 | 10 | 0.05 / 0 / 0.15 | 0 (0) | 30 (0 s) |
| Devotion | 2 | 2 | 2 | 2 | 5 | 0.4 / 0.2 / 0.5 | 0 (0) | 25 (0.2 s) |
| Charge Rifle | 3 | 3 | 3 | 3 | 3 | 0.35 / 0.35 / 0.5 | 0 (0) | 30 (0 s) |
| EVA-8 | 8 | 8 | 8 | 8 | 8 | 8 | 0 (0) | 30 (0 s) |
| Wingman Elite | 0 | 0 | 0 | 0 | 0 | 0 | 0 (0) | 11 (0.21 s) |
| Kraber | 10 | 12 | 12 | 8 | 12 | 0 | 0 (0) | 30 (0 s) |
| Mozambique | 0 | 0 | 0 | 0 | 0 | 0 | 0 (0) | 30 (0 s) |
| Mastiff | 0 | 0 | 0 | 0 | 0 | 0 | 0 (0) | 30 (0 s) |
| Double Take | 8 | 8 | 8 | 6 | 8 | 0 | 4 (18) | 4 (0.1 s) |
| L-STAR | 1 | 1 | 1 | 1 | 3 | 1 | 0 (1) | 30 (0 s) |

Kick, springs and drift are in `pilot_guns_data.c`. The Charge Rifle is the only gun whose view also wanders when it is **not** aimed.

### What makes them feel the way they do

- **R-101:** the R-201's twin in every number except its look.
- **Spitfire:** 80 rounds and 35 damage, slow to aim and slow to walk with. From the hip every shot opens the cone.
- **Devotion:** weak for the first half second, a buzz saw after one and a half. You win by starting early and never letting go.
- **L-STAR:** glowing bolts slow enough to need lead, and no reload as long as you stop before it runs dry.
- **Longbow-DMR:** quick two-shot sniper, instant hits.
- **Double Take:** looks like two bolts side by side, with a faint third between them. Forgiving to the left and right. Muzzle flash, sound and crosshair read as two. If you build the Ricochet mod, the faint bolt never bounces.
- **Kraber:** one hit kills, one miss costs two seconds.
- **Charge Rifle:** a decision made 1.3 seconds early.
- **EVA-8:** no pellet luck. If the ring covers someone near, they are hit fully.
- **Mastiff:** wide and flat. Five of eight bolts must hit, so the height has to be right.
- **Mozambique:** a pistol-sized triangle for close range.
- **Wingman Elite:** no cone at all from the hip, so it rewards aim alone.

### Where the numbers come from

Files are `scripts/weapons/mp_weapon_<name>.txt`: `rspn101_og`, `lmg`, `dmr`, `esaw`, `defender`, `shotgun`, `wingman_n`, `sniper`, `shotgun_pistol`, `mastiff`, `doubletake`, `lstar`, in the order at the top.

| What | How sure |
| :--- | :--- |
| Every number in the tables, change of units included | files |
| The Double Take's middle bolt has reduced effects and never ricochets. The Mastiff and Mozambique have no such bolt | script |
| How little of that bolt is seen and heard. The sandbox: a short, thin, dim streak, no trail, no sparks, a quieter hit sound if it hits alone | guess |
| Patterns, their scales, bolt lifetimes, the EVA-8's cone, reach and falloff, charge and release | script |
| Bolts fall with 750 units/s² times their own share; hit width jumps twice, then grows in a line | program |
| Rate, not time between shots, climbs in a straight line; charge drains in a line; rounds refill one by one | program |
| Hit size is the full width. If it is the half width, bolts are twice as forgiving: Bolt Size 2x shows that | guess |
| "Squarely" in the EVA-8's cone means within its inner half | guess |
| Longbow, Kraber and Double Take have no sprint cone in the files: they use the run cone | guess |
| Wall-run cone 0.9 of the air cone where the files give none | program, applied to these guns: guess |
| The Mastiff's first shell goes in when the start of the reload ends, and a shot breaks the reload off at once | guess |
| The Kraber's bolt wait is skipped after the last round, and swapping does not skip it | guess |
| The L-STAR fires down to 0 once a string has started | guess |

Nothing was compared with the running game. The Charge Rifle's file has a reload time of 3.5 s that is never used, because the same file switches reloading off.

**Left out:** damage to Titans, push on hit, bolts passing through bodies, and the glow and sound of the originals.

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror -Imods/projectiles/core mods/pilot-guns/core/pilot_guns.c mods/pilot-guns/core/pilot_guns_data.c mods/projectiles/core/projectile.c mods/pilot-guns/core/test_heavy_guns.c -lm -o test_heavy_guns && ./test_heavy_guns
```

## 13. The seven launchers

EPG-1, Softball, Sidewinder, Cold War, MGL, Thunderbolt and Archer: `PG_CLASS_LAUNCHER`. They fire like the other guns; what flies and what goes off is new. [`projectiles`](../projectiles/PORTING.md) has the flight (`prj_step`, `prj_step_homing`, `prj_thrown_step`) and the blast (`prj_blast_body`). `sandbox/src/sandbox_blasts.cpp` is a complete adapter.

### What is new for the host

- `shell` says how it flies: `PG_SHELL_BOLT` straight, `PG_SHELL_ROCKET` straight with a wobble for the eye, `PG_SHELL_GRENADE` thrown, with bounces.
- A direct hit deals `pg_damage()`. Then the blast deals its own damage to everyone near, the one who was hit as well.
- Against armour use `pg_armour_damage()` and `blast_damage_armour`.
- `needs_aim`: fires only with the sights fully up. `needs_lock`: also only while `pg_input.locked` is set. `sl_cfg_launcher()` sets [`smart_lock`](#10-lock-on-smart_lock) up for it: one target, one lock. Clear the lock after each rocket.
- `charge_fires_itself`: the Cold War fires its burst as soon as it is charged.
- `zap_*`: the Thunderbolt's ball strikes everyone it can see near its way, every `zap_sec`.
- `magnet_*`: the MGL's grenades bend towards armour only.

### Numbers

| | EPG-1 | Softball | Sidewinder | Cold War | MGL | Thunderbolt | Archer |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| Fires | single | single | full auto | charge 0.5 s, burst of 4 | burst of 2 | aimed only | locked only |
| Shots/s | 1 | 2 | 9 | 12 | 6 | 2 | 1 |
| Magazine | 5 | 6 | 20 | 12 | 6 | 1 | 1 |
| Reload / empty, s | 2.9 / 3.2 | 0.95 | 3.0 | 4.0 / 4.6 | 3.75 | 3.35 | 3.0 |
| Speed, units/s | 2000 | 2500 | 3300 | 3500 | 1200 | 500 | 1200, up to 1400 |
| Falls | – | ×1 | – | – | ×1, aimed 6° higher | – | – |
| Direct hit | 100 | 10 | 50 | 30 | 20 | 70 | 100 |
| Blast | 90 | 90 | 15 | 30 | 35 | 40 | 100 |
| Full up to / none from, units | 30 / 150 | 50 / 150 | 1 / 16 | 96 / 150 | 50 / 100 | 150 / 250 | 96 / 180 |
| Direct hit on armour | 700 | 0 | 115 | 175 | 330 | 1000 | 2250 |
| Blast on armour | 700 | 330 | 150 | 175 | 70 | 250 | 500 |
| Goes off | on contact | 0.5 s after sticking | on contact | on contact | after 1.2 s, or on armour | on contact | on contact |

The Thunderbolt's ball strikes every 0.4 s: 8 to people within 200 units, 350 to armour within 400. The Archer locks within 9 degrees and 6500 units, in 1.05 s up close to 1.55 s far away.

### How sure is it?

| What | How sure |
| :--- | :--- |
| Every number in the table | files |
| Aim assist on the stick: off with the MGL, Thunderbolt and Archer against people, none of the pull with the EPG-1 | files |
| How blasts, bounces, sticking and homing are worked out | program |
| Push: the force is from the files, the mass of a pilot (100) is not known, so a rocket jump's height is by feel | guess |
| The MGL's magnet: 1600 units/s² within 400 units | guess |
| The Archer speeds up by 200 units/s² to 1400 | guess |
| How far rockets wobble, and the hit size of thrown shells (4 units) | guess |
| Times to take the EPG-1 out and put it away; the Thunderbolt's and Archer's cone in other stances | guess |
| The Cold War's bolts do not fall; every shell ends after 8 s at the latest | guess |

Nothing was compared with the running game.

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/pilot-guns/core/pilot_guns.c mods/pilot-guns/core/pilot_guns_data.c mods/pilot-guns/core/pg_tune.c mods/pilot-guns/core/smart_lock.c mods/pilot-guns/core/test_launchers.c -lm -o test_launchers && ./test_launchers
```

## Credits

- KaboWabo/Kabosune (me :3)
- AI assistance: Claude Opus 5.6
- Tuning values: Titanfall 2 by Respawn Entertainment. This is a fan project with no connection to Respawn or EA.
