# Titanfall 2 weapons: the other 20 pilot guns

Part of [the weapons study](titanfall2-weapons.md). The first eleven guns are in [mods/pilot-guns/PORTING.md](../../mods/pilot-guns/PORTING.md). How projectiles, explosions, recoil and spread turn these numbers into motion is explained in the main document; this one holds the numbers.

**Label for the tables:** everything in them is *from the files* (multiplayer values, shared base files applied). A dash means the file does not set the key. Keys keep the file's units: 1 unit = 1 inch = 0.0254 m, seconds, degrees. Text outside the tables carries its own label: [script] = read from the game's scripts, [program] = read from the compiled program, [guess] = my inference. The "feel" sentences are my reading of the numbers, not measurements of the running game.

## At a glance

Zoom is `tan(35°) / tan(zoom_fov / 2)`, from the game's 70° base view. Damage is per bullet, bolt or pellet. The hip cone is the full angle.

| Gun | Mode | Shots/s | Mag | Damage near / far / very far | At, m | Head | To Titans, near / far | Reload / empty, s | Aim in, s | Zoom | Hip cone stand / air | Aimed speed |
| :-- | :-- | --: | --: | :-- | :-- | --: | :-- | :-- | --: | --: | :-- | --: |
| R-101 | auto | 13.5 | 24 | 25 / 17 / 12 | 38.1 / 50.8 / 88.9 | ×1.5 | 70 / 50 | 2.2 / 2.92 | 0.25 | 2.22× | 2 / 2° | ×0.5 |
| Mozambique | auto | 3 | 6 | 30 / 25 | 19.1 / 25.4 | ×1.5 | 30 / 20 | 2.1 / 2.1 | 0.2 | 1.35× | 0 / 0° | ×0.5 |
| Smart Pistol | semi | 8 | 12 | 40 / 40 | 31.8 / 35.6 | none | 115 / 95 | 1.45 / 1.49 | 0.2 | 1.35× | 2.5 / 6.5° | ×0.75 |
| Wingman Elite | semi | 2.6 | 6 | 75 / 55 / 35 | 38.1 / 50.8 / 88.9 | ×2 | 300 / 250 | 2.1 / 2.1 | 0.2 | 2.22× | 0 / 0° | ×0.75 |
| Spitfire | auto | 9 | 80 | 35 / 25 / 20 | 45.7 / 50.8 / 76.2 | ×1.5 | 80 / 60 | 2.8 / 3.33 | 0.3 | 2.61× | 1.5 / 5° | ×0.35 |
| L-STAR | auto | 12 | 35 | 25 / 18 | 45.7 / 50.8 | ×1.5 | 85 / 65 | – / 6.03 | 0.3 | 2.22× | 1 / 3° | ×0.5 |
| Devotion | auto | 5 → 15 | 55 | 25 / 20 / 15 | 38.1 / 45.7 / 55.9 | ×1.5 | 80 / 60 | 2.8 / 3.63 | 0.3 | 2.61× | 2 / 5° | ×0.3 |
| EVA-8 | auto | 2.75 | 6 | 200 / 10 | 2.5 / 19.1 | ×1.25 | 300 / 10 | 2.75 / 3 | 0.25 | 1.50× | 8 / 8° | ×0.5 |
| Mastiff | semi | 1.3 | 4 | 20 / 12 | 8.9 / 19.1 | ×1.5 | 33 / 10 | 1.03 / 2.2 | 0.25 | 1.50× | 0 / 0° | ×0.65 |
| Kraber | semi | 1.85 | 4 | 350 / 350 | 50.8 / 381.0 | ×1.5 | 430 / 430 | 2.5 / 3.61 | 0.4 | 3.00× | 10 / 12° | ×0.5 |
| Double Take | semi | 2 | 12 | 30 / 30 | 114.3 / 381.0 | ×2 | 165 / 165 | 2.4 / 3.4 | 0.4 | 3.00× | 8 / 8° | ×0.5 |
| Longbow | semi | 3 | 6 | 55 / 55 | 114.3 / 114.3 | ×2 | 430 / 430 | 2.66 / 3.66 | 0.4 | 2.61× | 8 / 10° | ×0.5 |
| Sidewinder | auto | 9 | 20 | 50 / 50 | 45.7 / 381.0 | ×1.25 | 115 / 115 | 3 / 3 | 0.2 | 1.69× | 0.5 / 0.5° | – |
| EPG-1 | semi | 1 | 5 | 100 / 100 | 50.8 / 63.5 | ×1.25 | 700 / 700 | 2.9 / 3.2 | 0.2 | 1.69× | 0 / 0° | – |
| Softball | semi | 2 | 6 | 10 / 10 | 2.5 / 38.1 | none | 0 / 0 | 0.95 / 0.95 | 0.2 | 1.69× | 0.25 / 0.25° | – |
| Cold War | burst of 4 | 12 | 12 | 30 / 30 | 31.8 / 381.0 | ×1.25 | 175 / 175 | 4 / 4.6 | 0.2 | 1.69× | 0.5 / 5.5° | ×0.75 |
| Charge Rifle | semi | 1 | – | 300 / 300 | 121.9 / 134.6 | none | 1025 / 725 | 3.5 / 3.5 | 0.2 | 1.69× | 3 / 3° | – |
| MGL | burst of 2 | 6 | 6 | 20 / 20 | 1.8 / 38.1 | none | 330 / 330 | 3.75 / 3.75 | 0.2 | 1.35× | 0.25 / 0.25° | – |
| Thunderbolt | auto | 2 | 1 | 70 / 70 | 30.5 / 381.0 | none | 1000 / 1000 | 3.35 / 3.35 | 0.35 | 1.69× | 3 / –° | ×0.5 |
| Archer | auto | 1 | 1 | 100 / 100 | 30.5 / 381.0 | none | 2250 / 2250 | 3 / 3 | 0.35 | 1.69× | 3 / –° | ×0.5 |

- Thunderbolt and Archer load one round at a time into the hand from a reserve that does run out: 6 and 7 shots. The Charge Rifle (20 shots) never reloads: its file switches reloading off, so the 3.5 s in the tables is never used. The MGL has a reserve of 30 and the Smart Pistol 24. All other guns have an endless reserve.
- The Sidewinder, EPG-1, Softball, Cold War, MGL, Thunderbolt and Archer also have blast damage; see their table.

## Pistols and R-101

| Key | R-101 | Mozambique | Smart Pistol | Wingman Elite |
| :-- | --: | --: | --: | --: |
| file | `rspn101_og` | `shotgun_pistol` | `smart_pistol` | `wingman_n` |
| **Firing** | | | | |
| `fire_mode` | auto | auto | semi-auto | semi-auto |
| `fire_rate` | 13.5 | 3 | 8 | 2.6 |
| `burst_fire_delay` | – | – | 0.125 | – |
| `ammo_clip_size` | 24 | 6 | 12 | 6 |
| `ammo_min_to_fire` | 1 | 1 | 1 | 1 |
| `ammo_stockpile_max` | 240 | 60 | 24 | 160 |
| `ammo_no_remove_from_stockpile` | 1 | 1 | 0 | 1 |
| **Damage** | | | | |
| `damage_near_value` | 25 | 30 | 40 | 75 |
| `damage_far_value` | 17 | 25 | 40 | 55 |
| `damage_very_far_value` | 12 | – | – | 35 |
| `damage_near_distance` | 1500 | 750 | 1250 | 1500 |
| `damage_far_distance` | 2000 | 1000 | 1400 | 2000 |
| `damage_very_far_distance` | 3500 | – | – | 3500 |
| `damage_headshot_scale` | 1.5 | 1.5 | – | 2 |
| `allow_headshots` | 1 | 1 | 1 | 1 |
| `damage_near_value_titanarmor` | 70 | 30 | 115 | 300 |
| `damage_far_value_titanarmor` | 50 | 20 | 95 | 250 |
| `critical_hit_damage_scale` | 1 | 1 | 1 | 1 |
| `damage_heavyarmor_nontitan_scale` | 0.35 | 0.35 | 0.35 | 0.35 |
| `damage_rodeo` | 100 | – | 200 | 350 |
| `impulse_force` | – | 0 | – | 10 |
| **Splash** | | | | |
| `explosion_damage` | 0 | – | – | – |
| `explosion_inner_radius` | – | 16 | – | – |
| `explosionradius` | 0 | 32 | 250 | – |
| **Projectile** | | | | |
| `bolt_speed` | – | – | – | 12000 |
| `bolt_gravity_enabled` | – | 1 | – | 1 |
| `bolt_gravity_amount` | – | – | – | 0.25 |
| `projectile_inherit_owner_velocity_scale` | – | 0 | – | – |
| `bolt_hitsize` | – | 0.5 | – | 0 |
| `bolt_hitsize_grow1_time` | – | 0.055 | – | 0.035 |
| `bolt_hitsize_grow1_size` | – | 5 | – | 0.5 |
| `bolt_hitsize_grow2_time` | – | 0.18 | – | 0.08 |
| `bolt_hitsize_grow2_size` | – | 7.5 | – | 1 |
| `bolt_hitsize_growfinal_lerptime` | – | 0.18 | – | 0.18 |
| `bolt_hitsize_growfinal_size` | – | 7.5 | – | 2 |
| **Lock-on** | | | | |
| `smart_ammo_search_distance` | – | – | 1250 | – |
| `smart_ammo_search_angle` | – | – | 35 | – |
| `smart_ammo_targeting_time_min` | – | – | 0.25 | – |
| `smart_ammo_targeting_time_max` | – | – | 0.45 | – |
| `smart_ammo_new_target_delay` | – | – | 0.1 | – |
| `smart_ammo_max_targeted_burst` | – | – | 12 | – |
| `smart_ammo_target_max_locks_normal` | – | – | -1 | – |
| `smart_ammo_allow_ads_lock` | – | – | 1 | – |
| `smart_ammo_allow_hip_fire_lock` | – | – | 1 | – |
| **Reload, aim, swap** | | | | |
| `reload_time` | 2.2 | 2.1 | 1.45 | 2.1 |
| `reload_time_late1` | 1.65 | 1.05 | 1 | 1.75 |
| `reload_time_late2` | – | – | – | 0.6 |
| `reloadempty_time` | 2.92 | 2.1 | 1.49 | 2.1 |
| `reloadempty_time_late1` | 2.38 | 1.05 | 1 | 1.75 |
| `reloadempty_time_late2` | 1.46 | – | – | 0.65 |
| `zoom_time_in` | 0.25 | 0.2 | 0.2 | 0.2 |
| `zoom_time_out` | 0.2 | 0.15 | 0.15 | 0.15 |
| `zoom_fov` | 35 | 55 | 55 | 35 |
| `ads_move_speed_scale` | 0.5 | 0.5 | 0.75 | 0.75 |
| `holster_time` | 0.5 | 0.3 | 0.5 | 0.5 |
| `deploy_time` | 0.7 | 0.4 | 0.4 | 0.4 |
| `lower_time` | 0.25 | 0.2 | 0.2 | 0.2 |
| `raise_time` | 0.3 | 0.2 | 0.2 | 0.2 |
| `primary_fire_does_not_block_sprint` | 0 | 0 | 1 | 0 |
| **Spread (full cone, degrees)** | | | | |
| `spread_stand_hip` | 2 | 0 | 2.5 | 0 |
| `spread_stand_hip_run` | 2 | 0 | 3.5 | 0 |
| `spread_stand_hip_sprint` | 2 | 0 | 4.5 | 0 |
| `spread_crouch_hip` | 2 | 0 | 2 | 0 |
| `spread_air_hip` | 2 | 0 | 6.5 | 0 |
| `spread_wallhanging` | 6.5 | – | – | – |
| `spread_stand_ads` | 0 | 0 | 0 | 0 |
| `spread_crouch_ads` | 0 | 0 | 0 | 0 |
| `spread_air_ads` | 0 | 0 | 0 | 0 |
| `spread_kick_on_fire_stand_hip` | 0.5 | – | 0.4 | 0 |
| `spread_kick_on_fire_crouch_hip` | 0.5 | – | 0.4 | 0 |
| `spread_kick_on_fire_air_hip` | 0.5 | – | 0.4 | 0 |
| `spread_kick_on_fire_stand_ads` | 0 | – | 0 | 0 |
| `spread_kick_on_fire_crouch_ads` | 0 | – | 0 | 0 |
| `spread_kick_on_fire_air_ads` | 0 | – | 0 | 0 |
| `spread_max_kick_stand_hip` | 8 | – | 3.5 | 0 |
| `spread_max_kick_crouch_hip` | 5 | – | 3 | 0 |
| `spread_max_kick_air_hip` | 8 | – | 4.5 | 0 |
| `spread_max_kick_stand_ads` | 0 | – | 0 | 0 |
| `spread_max_kick_crouch_ads` | 0 | – | 0 | 0 |
| `spread_max_kick_air_ads` | 0 | – | 0 | 0 |
| `spread_decay_rate` | 5 | – | 12 | 11 |
| `spread_decay_delay` | 0.05 | – | 0.17 | 0.21 |
| **Kick (file signs: pitch − is up, yaw + is left)** | | | | |
| `viewkick_spring` | rspn101 | shotgun | pistol | magnum |
| `viewkick_pitch_base` | -0.25 | -2.25 | -1 | -0.5 |
| `viewkick_pitch_random` | 0.5 | 1 | -0.5 | 0.2 |
| `viewkick_pitch_softscale` | 1 | 1.4 | 1 | 0.4 |
| `viewkick_pitch_hardscale` | 0.5 | 0.5 | 0.9 | 2 |
| `viewkick_yaw_base` | 0 | -0.95 | 0.15 | 0.05 |
| `viewkick_yaw_random` | 0.5 | 0.5 | 1 | 0 |
| `viewkick_yaw_random_innerexclude` | 0.15 | – | – | – |
| `viewkick_yaw_softscale` | 1.2 | 1.5 | 1 | 0.5 |
| `viewkick_yaw_hardscale` | 0.8 | 0.5 | 0.9 | 1.5 |
| `viewkick_roll_base` | 0 | 0 | 0 | 0 |
| `viewkick_roll_randommin` | 0.3 | 0.6 | 0.2 | 0.2 |
| `viewkick_roll_randommax` | 0.4 | 0.8 | 0.4 | 0.4 |
| `viewkick_roll_softscale` | 0.2 | 0.2 | 0.2 | 0.2 |
| `viewkick_roll_hardscale` | 1.85 | 2.75 | 1.4 | 2.25 |
| `viewkick_hipfire_weaponfraction` | 0.5 | 0.1 | 0 | 0.25 |
| `viewkick_hipfire_weaponfraction_vmscale` | 1.5 | 0 | 0.5 | 0 |
| `viewkick_ads_weaponfraction` | 0 | 1 | 0 | 0.35 |
| `viewkick_ads_weaponfraction_vmscale` | 1 | 0.15 | 0.5 | 0 |
| `viewkick_perm_pitch_base` | 0 | 0 | 0 | 0 |
| `viewkick_perm_pitch_random` | 0 | 0 | 1 | 0 |
| `viewkick_perm_yaw_base` | 0 | – | 0.1 | 0 |
| `viewkick_perm_yaw_random` | 0 | – | 1 | 0 |
| `viewkick_scale_firstshot_ads` | 1.25 | – | – | – |
| `viewkick_scale_min_hipfire` | 1.5 | – | – | – |
| `viewkick_scale_max_hipfire` | 2 | – | – | – |
| `viewkick_scale_min_ads` | 1.5 | – | – | – |
| `viewkick_scale_max_ads` | 2 | – | – | – |
| `viewkick_scale_valuepershot` | 1 | – | – | – |
| `viewkick_scale_valuelerpstart` | 0 | – | – | – |
| `viewkick_scale_valuelerpend` | 2 | – | – | – |
| `viewkick_scale_valuedecaydelay` | 0.3 | – | – | – |
| `viewkick_scale_valuedecayrate` | 25 | – | – | – |
| `viewkick_duck_scale` | 0.9 | – | – | – |
| `viewkick_air_scale_ads` | 2 | – | – | – |

**R-101.** The same gun as the R-201 in every number that matters except one: its kick grows to 2.0 times when aimed, where the R-201 grows to 2.5. It feels like an R-201 that stays calmer late in the magazine. Bullets are instant.

**SA-3 Mozambique.** A three-pellet pistol. Each shot sends three bolts in a fixed triangle: one in the middle and two below it, one to each side [script]. The offsets are 0.2 down and 0.4 sideways, times 0.05 from the hip and 0.025 aimed, as a share of the aim direction: about 1.1° sideways from the hip, half that aimed [script]. Bolts fly at 3000 units/s and die after 0.5 to 0.75 s, a quarter later when aimed [script]. Three hits do 90, so a kill takes two shots or a head hit. It feels exact rather than random, because the pattern never changes: aim closes it, distance opens it.

**Smart Pistol.** Pulls its own shots: targets inside 1250 units and the 35° search angle collect locks, 0.25 to 0.45 s each, up to three on a pilot, and one trigger pull then fires at all locks 0.125 s apart [files, script]. Three locked hits of 40 kill. It has no headshot bonus and only 24 rounds in reserve. It feels like a gun you point with your movement, not your aim: the work is keeping the target in the box until the last lock. It can also be fired without a lock, as an ordinary pistol with a wide cone [script].

**Wingman Elite.** Two body hits or one head hit kill at any range up to 1500 units. The hip cone is zero in every stance, so a jump shot goes exactly where the gun points; the price is a real projectile (12000 units/s, light gravity) and a slow 2.6 shots per second. The kick is a firm push on a slow spring at the hip (`magnum`), so each shot has time to come down.

## Light machine guns

| Key | Spitfire | L-STAR | Devotion |
| :-- | --: | --: | --: |
| file | `lmg` | `lstar` | `esaw` |
| **Firing** | | | |
| `fire_mode` | auto | auto | auto |
| `fire_rate` | 9 | 12 | 5 |
| `fire_rate_max` | – | – | 15 |
| `fire_rate_max_time_speedup` | – | – | 1.75 |
| `fire_rate_max_time_cooldown` | – | – | 0 |
| `ammo_clip_size` | 80 | 35 | 55 |
| `ammo_min_to_fire` | 1 | 9 | 1 |
| `ammo_stockpile_max` | 800 | 140 | 550 |
| `ammo_no_remove_from_stockpile` | 1 | 1 | 1 |
| `regen_ammo_refill_rate` | – | 9 | – |
| `regen_ammo_refill_start_delay` | – | 0.2 | – |
| `cooldown_time` | – | 0.6 | – |
| **Damage** | | | |
| `damage_near_value` | 35 | 25 | 25 |
| `damage_far_value` | 25 | 18 | 20 |
| `damage_very_far_value` | 20 | – | 15 |
| `damage_near_distance` | 1800 | 1800 | 1500 |
| `damage_far_distance` | 2000 | 2000 | 1800 |
| `damage_very_far_distance` | 3000 | – | 2200 |
| `damage_headshot_scale` | 1.5 | 1.5 | 1.5 |
| `allow_headshots` | 1 | 1 | 1 |
| `damage_near_value_titanarmor` | 80 | 85 | 80 |
| `damage_far_value_titanarmor` | 60 | 65 | 60 |
| `critical_hit_damage_scale` | 1 | 1 | 1 |
| `damage_heavyarmor_nontitan_scale` | 0.35 | 0.35 | 0.35 |
| `damage_rodeo` | 200 | 100 | 200 |
| `impulse_force` | – | 3000 | – |
| **Splash** | | | |
| `explosion_damage` | – | 30 | – |
| `explosion_inner_radius` | – | 24 | – |
| `explosionradius` | – | 0 | – |
| `explosion_damages_owner` | – | 1 | – |
| **Projectile** | | | |
| `projectile_launch_speed` | – | 3500 | – |
| `projectile_gravity_scale` | – | 0.1 | – |
| `bolt_gravity_enabled` | – | 1 | – |
| `bolt_hitsize` | – | 0 | – |
| `bolt_hitsize_grow1_time` | – | 0.075 | – |
| `bolt_hitsize_grow1_size` | – | 5 | – |
| `bolt_hitsize_grow2_time` | – | 0.18 | – |
| `bolt_hitsize_grow2_size` | – | 7 | – |
| `bolt_hitsize_growfinal_lerptime` | – | 0.18 | – |
| `bolt_hitsize_growfinal_size` | – | 7 | – |
| **Reload, aim, swap** | | | |
| `reload_time` | 2.8 | – | 2.8 |
| `reload_time_late1` | 1.8 | – | 1.8 |
| `reloadempty_time` | 3.33 | 6.03 | 3.63 |
| `reloadempty_time_late1` | 2.33 | 4.7 | 2.63 |
| `reloadempty_time_late2` | 1.23 | 3.5 | 1.2 |
| `reloadempty_time_late3` | – | 2.5 | – |
| `reloadempty_time_late4` | – | 1.43 | – |
| `reloadempty_time_late5` | – | 0.56 | – |
| `zoom_time_in` | 0.3 | 0.3 | 0.3 |
| `zoom_time_out` | 0.3 | 0.3 | 0.3 |
| `zoom_fov` | 30 | 35 | 30 |
| `ads_move_speed_scale` | 0.35 | 0.5 | 0.3 |
| `holster_time` | 0.6 | 0.5 | 0.5 |
| `deploy_time` | 0.9 | 1 | 0.7 |
| `lower_time` | 0.2 | 0.35 | 0.2 |
| `raise_time` | 0.3 | 0.4 | 0.3 |
| `primary_fire_does_not_block_sprint` | – | 0 | – |
| **Spread (full cone, degrees)** | | | |
| `spread_stand_hip` | 1.5 | 1 | 2 |
| `spread_stand_hip_run` | 1.5 | 1 | 2 |
| `spread_stand_hip_sprint` | 1.5 | 1 | 2 |
| `spread_crouch_hip` | 1.5 | 1 | 2 |
| `spread_air_hip` | 5 | 3 | 5 |
| `spread_wallrunning` | – | 3 | – |
| `spread_wallhanging` | – | 3 | – |
| `spread_stand_ads` | 0 | 1 | 0.4 |
| `spread_crouch_ads` | 0 | 1 | 0.2 |
| `spread_air_ads` | 0 | 1 | 0.5 |
| `spread_kick_on_fire_stand_hip` | 1.5 | 0 | 0 |
| `spread_kick_on_fire_crouch_hip` | 1.5 | 0 | 0 |
| `spread_kick_on_fire_air_hip` | 1.5 | 0 | 0 |
| `spread_kick_on_fire_stand_ads` | 0 | 0 | 0 |
| `spread_kick_on_fire_crouch_ads` | 0 | 0 | 0 |
| `spread_kick_on_fire_air_ads` | 0 | 0 | 0 |
| `spread_max_kick_stand_hip` | 7 | 1 | 0 |
| `spread_max_kick_crouch_hip` | 7 | 1 | 0 |
| `spread_max_kick_air_hip` | 8 | 1 | 0 |
| `spread_max_kick_stand_ads` | 0 | 1 | 0 |
| `spread_max_kick_crouch_ads` | 0 | 1 | 0 |
| `spread_max_kick_air_ads` | 0 | 1 | 0 |
| `spread_decay_rate` | 15 | – | 25 |
| `spread_decay_delay` | 0.2 | – | 0.2 |
| **Kick (file signs: pitch − is up, yaw + is left)** | | | |
| `viewkick_spring` | lmg | lstar | lmg |
| `viewkick_pitch_base` | -1 | 0.25 | -0.17 |
| `viewkick_pitch_random` | 0.65 | 0.1 | 0.36 |
| `viewkick_pitch_softscale` | 1 | 1 | 1.4 |
| `viewkick_pitch_hardscale` | 0.2 | 0.1 | 0.35 |
| `viewkick_yaw_base` | 0 | 0 | 0 |
| `viewkick_yaw_random` | 0.92 | 0.6 | 0.6 |
| `viewkick_yaw_random_innerexclude` | – | 0.1 | – |
| `viewkick_yaw_softscale` | 1 | 0.1 | 0.9 |
| `viewkick_yaw_hardscale` | 0.5 | 1 | 1.35 |
| `viewkick_roll_base` | 0 | 0 | 0 |
| `viewkick_roll_randommin` | 0.5 | 0.06 | 0.4 |
| `viewkick_roll_randommax` | 0.55 | 0.08 | 0.45 |
| `viewkick_roll_softscale` | 0.2 | 0.2 | 0.2 |
| `viewkick_roll_hardscale` | 2.1 | 5 | 2.1 |
| `viewkick_hipfire_weaponfraction` | 0 | 0.8 | 0.65 |
| `viewkick_hipfire_weaponfraction_vmscale` | 1 | 2 | 1 |
| `viewkick_ads_weaponfraction` | 0.05 | 0.4 | 0.1 |
| `viewkick_ads_weaponfraction_vmscale` | 1 | 3 | 0.5 |
| `viewkick_perm_pitch_base` | 0 | 0 | 0 |
| `viewkick_perm_pitch_random` | 0 | 0.2 | 0 |
| `viewkick_perm_yaw_base` | 0 | 0 | 0 |
| `viewkick_perm_yaw_random` | 0 | 0.15 | 0 |
| `viewkick_perm_yaw_random_innerexclude` | 0 | – | 0.2 |
| `viewkick_scale_firstshot_hipfire` | 0 | – | 0 |
| `viewkick_scale_firstshot_ads` | 0 | – | 0.5 |
| `viewkick_scale_min_hipfire` | 1 | 1 | 3 |
| `viewkick_scale_max_hipfire` | 1 | 1 | 1 |
| `viewkick_scale_min_ads` | 0.3 | 0.75 | 1 |
| `viewkick_scale_max_ads` | 1.5 | 0.75 | 0.5 |
| `viewkick_scale_valuepershot` | 0.3 | 0 | 1 |
| `viewkick_scale_valuelerpstart` | 0 | 0 | 0 |
| `viewkick_scale_valuelerpend` | 10 | 0 | 25 |
| `viewkick_scale_valuedecaydelay` | 0.22 | 0 | 0.22 |
| `viewkick_scale_valuedecayrate` | 30 | 40 | 30 |
| `viewkick_duck_scale` | 0.8 | 1 | 0.8 |
| `viewkick_air_scale_ads` | 3 | 2 | 2 |
| `cooldown_viewkick_pitch_base` | – | 5 | – |
| `cooldown_viewkick_pitch_random` | – | 0.5 | – |
| `cooldown_viewkick_yaw_base` | – | 0 | – |
| `cooldown_viewkick_yaw_random` | – | 2 | – |
| `cooldown_viewkick_softscale` | – | 0.2 | – |
| `cooldown_viewkick_hardscale` | – | 0.2 | – |
| `cooldown_viewkick_adsscale` | – | 1.35 | – |

**Spitfire.** The only gun here whose hip cone grows by 1.5° with every shot, up to 7° more. When aimed there is no cone at all, and the kick starts at 0.3 of its size and climbs to 1.5 over about 33 shots. It feels loose for the first moment and then like a hose you have to hold down. Aiming cuts your speed to 0.35.

**L-STAR.** Glowing bolts instead of bullets, with a small constant cone, aimed or not. No reserve: the 35 rounds grow back at 9 per second, starting 0.8 s after the last shot [program]. Run it dry and you pay a 6.03 s venting reload with five checkpoints. Its normal kick is tiny and even points down a little; there is a separate, larger kick when it overheats (`cooldown_viewkick_*`). The feel is rhythm: fire just short of empty, let go, repeat.

**X-55 Devotion.** Starts at 5 shots per second and speeds up to 15 over 1.75 s of holding the trigger. The speed falls back at once when you stop (`fire_rate_max_time_cooldown` 0). Hip kick starts at three times its size and *shrinks* to normal with the build-up, so it bucks first and then settles into a smooth stream. It keeps a small cone even when aimed: 0.4° standing, 0.2° crouched, 0.5° in the air.

## Shotguns

| Key | EVA-8 | Mastiff |
| :-- | --: | --: |
| file | `shotgun` | `mastiff` |
| **Firing** | | |
| `fire_mode` | auto | semi-auto |
| `fire_rate` | 2.75 | 1.3 |
| `ammo_clip_size` | 6 | 4 |
| `ammo_min_to_fire` | 1 | 1 |
| `ammo_stockpile_max` | 60 | 40 |
| `ammo_no_remove_from_stockpile` | 1 | 1 |
| **Damage** | | |
| `damage_near_value` | 200 | 20 |
| `damage_far_value` | 10 | 12 |
| `damage_near_distance` | 100 | 350 |
| `damage_far_distance` | 750 | 750 |
| `damage_falloff_type` | inverse | – |
| `damage_inverse_distance` | 100 | – |
| `damage_headshot_scale` | 1.25 | 1.5 |
| `allow_headshots` | 1 | 1 |
| `damage_near_value_titanarmor` | 300 | 33 |
| `damage_far_value_titanarmor` | 10 | 10 |
| `critical_hit_damage_scale` | 1 | 1 |
| `damage_heavyarmor_nontitan_scale` | 0.35 | – |
| `damage_rodeo` | 550 | – |
| `impulse_force` | 800 | 0 |
| **Splash** | | |
| `explosion_inner_radius` | – | 16 |
| `explosionradius` | – | 32 |
| **Projectile** | | |
| `bolt_gravity_enabled` | – | 1 |
| `projectile_inherit_owner_velocity_scale` | – | 0 |
| `bolt_hitsize` | – | 0.5 |
| `bolt_hitsize_grow1_time` | – | 0.025 |
| `bolt_hitsize_grow1_size` | – | 5 |
| `bolt_hitsize_grow2_time` | – | 0.18 |
| `bolt_hitsize_grow2_size` | – | 10 |
| `bolt_hitsize_growfinal_lerptime` | – | 0.18 |
| `bolt_hitsize_growfinal_size` | – | 10 |
| **Reload, aim, swap** | | |
| `reload_time` | 2.75 | 1.03 |
| `reload_time_late1` | 1.45 | – |
| `reload_time_late2` | 0.25 | – |
| `reloadempty_time` | 3 | 2.2 |
| `reloadempty_time_late1` | 2 | – |
| `reloadempty_time_late2` | 1 | – |
| `reloadempty_time_late3` | 0.8 | – |
| `reload_is_segmented` | – | 1 |
| `reloadsegment_time_loop` | – | 0.53 |
| `reloadsegment_time_end` | – | 0.67 |
| `reloadsegmentempty_time_end` | – | 0.67 |
| `zoom_time_in` | 0.25 | 0.25 |
| `zoom_time_out` | 0.2 | 0.2 |
| `zoom_fov` | 50 | 50 |
| `ads_move_speed_scale` | 0.5 | 0.65 |
| `holster_time` | 0.5 | 0.5 |
| `deploy_time` | 0.8 | 0.8 |
| `lower_time` | 0.25 | 0.25 |
| `raise_time` | 0.3 | 0.3 |
| `primary_fire_does_not_block_sprint` | 0 | 0 |
| **Spread (full cone, degrees)** | | |
| `spread_stand_hip` | 8 | 0 |
| `spread_stand_hip_run` | 8 | 0 |
| `spread_stand_hip_sprint` | 8 | 0 |
| `spread_crouch_hip` | 8 | 0 |
| `spread_air_hip` | 8 | 0 |
| `spread_wallrunning` | 8 | – |
| `spread_wallhanging` | 8 | – |
| `spread_stand_ads` | 8 | 0 |
| `spread_crouch_ads` | 8 | 0 |
| `spread_air_ads` | 8 | 0 |
| **Kick (file signs: pitch − is up, yaw + is left)** | | |
| `viewkick_spring` | shotgun | rspn101 |
| `viewkick_pitch_base` | -1.75 | -1.25 |
| `viewkick_pitch_random` | 0.75 | 1 |
| `viewkick_pitch_softscale` | 0.3 | 1.4 |
| `viewkick_pitch_hardscale` | 1.5 | 0.5 |
| `viewkick_yaw_base` | -0.65 | -0.35 |
| `viewkick_yaw_random` | 0.38 | 0.5 |
| `viewkick_yaw_softscale` | 0.38 | 1.5 |
| `viewkick_yaw_hardscale` | 1.5 | 0.5 |
| `viewkick_roll_base` | 0 | 0 |
| `viewkick_roll_randommin` | 0.6 | 0.6 |
| `viewkick_roll_randommax` | 0.8 | 0.8 |
| `viewkick_roll_softscale` | 0.2 | 0.2 |
| `viewkick_roll_hardscale` | 2.75 | 3.75 |
| `viewkick_hipfire_weaponfraction` | 0.1 | 0.1 |
| `viewkick_hipfire_weaponfraction_vmscale` | 0 | 0 |
| `viewkick_ads_weaponfraction` | 0.35 | 1 |
| `viewkick_ads_weaponfraction_vmscale` | 0.25 | 0.15 |
| `viewkick_perm_pitch_base` | -0.5 | 0 |
| `viewkick_perm_pitch_random` | 1.1 | 0 |
| `viewkick_perm_pitch_random_innerexclude` | 0.5 | – |
| `viewkick_perm_yaw_base` | 0 | – |
| `viewkick_perm_yaw_random` | 1.5 | – |
| `viewkick_perm_yaw_random_innerexclude` | 0.5 | – |

**EVA-8 Auto.** Not eight damage rolls. The game sweeps a cone, 8° wide, and every target in it takes **one** hit whose size depends on distance: up to 200 close, falling with the distance [script]. Past 750 units nothing is hit; the 10 is the least a hit can do, which happens to targets that are only grazed. The visible pellets are decoration. The cone is the same standing, jumping and aimed. That makes it dependable: if the crosshair covers someone close, they are hit fully. One shot kills up to 200 units (5 m), two up to 400. Automatic fire at 2.75 per second lets you just hold the trigger while passing.

**Mastiff.** Eight glowing bolts in a **flat horizontal line**, at 0.15, 0.3, 0.6 and 1.2 to either side, times 0.05 from the hip and 0.025 aimed [script]: about 7° across from the hip and 3.4° aimed. They fly at 3000 units/s and die after 0.65 to 0.85 s, a quarter later when aimed [script]. Each does 20, so five of eight must hit. Wide and flat means it forgives sideways errors and punishes vertical ones. Reloads shell by shell (0.53 s each) and can be broken off with a shot.

## Snipers

| Key | Kraber | Double Take | Longbow |
| :-- | --: | --: | --: |
| file | `sniper` | `doubletake` | `dmr` |
| **Firing** | | | |
| `fire_mode` | semi-auto | semi-auto | semi-auto |
| `fire_rate` | 1.85 | 2 | 3 |
| `rechamber_time` | 1.6 | – | – |
| `ammo_clip_size` | 4 | 12 | 6 |
| `ammo_per_shot` | – | 2 | – |
| `ammo_min_to_fire` | 1 | 2 | 1 |
| `projectiles_per_shot` | – | 3 | – |
| `ammo_stockpile_max` | 40 | 120 | 60 |
| `ammo_no_remove_from_stockpile` | 1 | 1 | 1 |
| **Damage** | | | |
| `damage_near_value` | 350 | 30 | 55 |
| `damage_far_value` | 350 | 30 | 55 |
| `damage_near_distance` | 2000 | 4500 | 4500 |
| `damage_far_distance` | 15000 | 15000 | 4500 |
| `damage_headshot_scale` | 1.5 | 2 | 2 |
| `allow_headshots` | 1 | 1 | 1 |
| `damage_near_value_titanarmor` | 430 | 165 | 430 |
| `damage_far_value_titanarmor` | 430 | 165 | 430 |
| `critical_hit_damage_scale` | 1 | 1 | 1 |
| `damage_heavyarmor_nontitan_scale` | 0.35 | 0.35 | 0.35 |
| `damage_rodeo` | 900 | 80 | 400 |
| `impulse_force` | 10 | 2500 | 5000 |
| **Projectile** | | | |
| `bolt_speed` | 10000 | 10000 | – |
| `bolt_gravity_enabled` | 1 | 1 | – |
| `bolt_gravity_amount` | 0.25 | 0.09 | – |
| `projectile_inherit_owner_velocity_scale` | – | 0 | – |
| `bolt_hitsize` | 0 | 0 | – |
| `bolt_hitsize_grow1_time` | 0.035 | 0.035 | – |
| `bolt_hitsize_grow1_size` | 0.5 | 3 | – |
| `bolt_hitsize_grow2_time` | 0.08 | 0.08 | – |
| `bolt_hitsize_grow2_size` | 1 | 4 | – |
| `bolt_hitsize_growfinal_lerptime` | 0.18 | 0.18 | – |
| `bolt_hitsize_growfinal_size` | 2 | 6 | – |
| `bolt_spread_max` | – | 0.015 | – |
| `bolt_spread_min` | – | 0.015 | – |
| **Reload, aim, swap** | | | |
| `reload_time` | 2.5 | 2.4 | 2.66 |
| `reload_time_late1` | 1.52 | 1.26 | 1.23 |
| `reload_time_late2` | 0.63 | – | – |
| `reloadempty_time` | 3.61 | 3.4 | 3.66 |
| `reloadempty_time_late1` | 2.63 | 2.26 | 2.25 |
| `reloadempty_time_late2` | 1.75 | 1.26 | 1.26 |
| `reloadempty_time_late3` | 0.55 | – | – |
| `zoom_time_in` | 0.4 | 0.4 | 0.4 |
| `zoom_time_out` | 0.3 | 0.3 | 0.3 |
| `zoom_fov` | 26.26 | 26.26 | 30 |
| `ads_move_speed_scale` | 0.5 | 0.5 | 0.5 |
| `holster_time` | 0.5 | 0.45 | 0.5 |
| `deploy_time` | 0.8 | 0.6 | 0.8 |
| `lower_time` | 0.25 | 0.25 | 0.25 |
| `raise_time` | 0.3 | 0.3 | 0.3 |
| **Spread (full cone, degrees)** | | | |
| `spread_stand_hip` | 10 | 8 | 8 |
| `spread_stand_hip_run` | 12 | 8 | 10 |
| `spread_crouch_hip` | 8 | 6 | 6 |
| `spread_air_hip` | 12 | 8 | 10 |
| `spread_wallrunning` | – | 8 | – |
| `spread_wallhanging` | – | 11.75 | – |
| `spread_stand_ads` | 0 | 0 | 0.05 |
| `spread_crouch_ads` | 0 | 0 | 0 |
| `spread_air_ads` | 0 | 0 | 0.15 |
| `spread_kick_on_fire_stand_hip` | – | 4 | – |
| `spread_kick_on_fire_crouch_hip` | – | 4 | – |
| `spread_kick_on_fire_air_hip` | – | 4 | – |
| `spread_max_kick_stand_hip` | – | 18 | – |
| `spread_max_kick_crouch_hip` | – | 15 | – |
| `spread_max_kick_air_hip` | – | 18 | – |
| `spread_decay_rate` | – | 4 | – |
| `spread_decay_delay` | – | 0.1 | – |
| **Kick (file signs: pitch − is up, yaw + is left)** | | | |
| `viewkick_spring` | sniper | semisniper | semisniper |
| `viewkick_pitch_base` | -0.5625 | -0.61 | -0.61 |
| `viewkick_pitch_random` | 0.0225 | 0.12 | 0.12 |
| `viewkick_pitch_softscale` | 0.8 | 1.2 | 1.2 |
| `viewkick_pitch_hardscale` | 2 | 0.9 | 0.9 |
| `viewkick_yaw_base` | -0.135 | 0.05 | -0.5 |
| `viewkick_yaw_random` | 0.045 | 0.14 | 0.14 |
| `viewkick_yaw_softscale` | 1 | 1.3 | 1.3 |
| `viewkick_yaw_hardscale` | 1.5 | 1 | 1 |
| `viewkick_roll_base` | 0 | 0 | 0 |
| `viewkick_roll_randommin` | 0.5 | 0.5 | 0.5 |
| `viewkick_roll_randommax` | 0.5 | 0.5 | 0.5 |
| `viewkick_roll_softscale` | 0.2 | 0.2 | 0.2 |
| `viewkick_roll_hardscale` | 3 | 1.75 | 1.75 |
| `viewkick_hipfire_weaponfraction` | 0.4 | 0.4 | 0.4 |
| `viewkick_hipfire_weaponfraction_vmscale` | 0.55 | 0.55 | 0.55 |
| `viewkick_ads_weaponfraction` | 0 | 0 | 0 |
| `viewkick_ads_weaponfraction_vmscale` | 0 | 0 | 0 |
| `viewkick_perm_pitch_base` | 0 | -0.47 | -0.47 |
| `viewkick_perm_pitch_random` | 0 | 0.23 | 0.23 |
| `viewkick_perm_pitch_random_innerexclude` | 0 | 0 | 0 |
| `viewkick_perm_yaw_base` | 0 | 0 | 0 |
| `viewkick_perm_yaw_random` | 0 | 0 | 0 |
| `viewkick_perm_yaw_random_innerexclude` | 0 | 0 | 0 |
| `viewkick_scale_min_ads` | – | – | 0.65 |
| `viewkick_scale_max_ads` | – | – | 0.65 |

**Kraber-AP.** One hit kills. The bolt leaves at 10000 units/s and drops with 0.25 of normal gravity, so at 100 m it needs 0.39 s and falls by 0.37 m. After a shot the bolt must be worked: `rechamber_time` 1.6 s comes on top of the normal wait, 2.14 s from shot to shot [program, likely]. The hip cone is 10°, 12° when running, so it is an aimed weapon only in practice.

**D-2 Double Take.** Two visible bolts and a faint one between them for two rounds: one 0.25 to each side, one straight, times 0.015: 0.43° between left and right [script]. The middle bolt is set to reduced effects and never ricochets, not even with the Ricochet mod, but does the same damage [script]. What reduced effects leave visible is not known. All three hits do 90; with one head hit it kills. The kick has a part that stays (`viewkick_perm_pitch_base`), so you re-aim after every shot.

**Longbow-DMR.** Instant bullets, no falloff at any range, two body hits or one head hit. The aimed cone is 0.05° standing, 0 crouched and 0.15° in the air. It has the Double Take's kick, cut to 0.65 when aimed, which is why it can be fired at three per second and still track.

## Grenadiers

| Key | Sidewinder | EPG-1 | Softball | Cold War |
| :-- | --: | --: | --: | --: |
| file | `smr` | `epg` | `softball` | `pulse_lmg` |
| **Firing** | | | | |
| `fire_mode` | – | semi-auto | semi-auto | semi-auto |
| `fire_rate` | 9 | 1 | 2 | 12 |
| `burst_fire_count` | – | – | – | 4 |
| `burst_fire_delay` | – | – | – | 0.5 |
| `ammo_clip_size` | 20 | 5 | 6 | 12 |
| `ammo_min_to_fire` | – | 1 | – | 4 |
| `ammo_stockpile_max` | 200 | 50 | 60 | 200 |
| `ammo_no_remove_from_stockpile` | 1 | 1 | 1 | 1 |
| `regen_ammo_refill_rate` | – | – | – | 0 |
| `cooldown_time` | – | 0 | – | 0 |
| `charge_time` | – | – | – | 0.5 |
| `charge_cooldown_time` | – | – | – | 0.5 |
| `charge_cooldown_delay` | – | – | – | 0 |
| `charge_end_forces_fire` | – | – | – | 1 |
| **Damage** | | | | |
| `damage_near_value` | 50 | 100 | 10 | 30 |
| `damage_far_value` | 50 | 100 | 10 | 30 |
| `damage_near_distance` | 1800 | 2000 | 100 | 1250 |
| `damage_far_distance` | 15000 | 2500 | 1500 | 15000 |
| `damage_headshot_scale` | 1.25 | 1.25 | – | 1.25 |
| `allow_headshots` | 1 | 1 | 0 | 1 |
| `damage_near_value_titanarmor` | 115 | 700 | 0 | 175 |
| `damage_far_value_titanarmor` | 115 | 700 | 0 | 175 |
| `critical_hit_damage_scale` | 1.5 | 1.5 | 1.5 | 1.5 |
| `damage_heavyarmor_nontitan_scale` | 0.5 | 0.5 | 0.5 | 0.5 |
| `damage_rodeo` | – | 100 | – | 125 |
| `impulse_force` | 1000 | 17500 | 7000 | 7000 |
| **Splash** | | | | |
| `explosion_damage` | 15 | 90 | 90 | 30 |
| `explosion_damage_heavy_armor` | 150 | 700 | 330 | 175 |
| `explosion_inner_radius` | 1 | 30 | 50 | 96 |
| `explosionradius` | 16 | 150 | 150 | 150 |
| `explosion_damages_owner` | – | 1 | – | 1 |
| **Projectile** | | | | |
| `projectile_launch_speed` | 3300 | 2000 | 2500 | 3500 |
| `projectile_gravity_scale` | – | 0.0001 | – | 0.9 |
| `projectile_inherit_owner_velocity_scale` | – | – | 1 | – |
| `projectile_first_person_offset_fraction` | 0.5 | – | 2 | – |
| `bolt_hitsize` | – | 0 | – | – |
| `bolt_hitsize_grow1_time` | – | 0.075 | – | – |
| `bolt_hitsize_grow1_size` | – | 3 | – | – |
| `bolt_hitsize_grow2_time` | – | 0.18 | – | – |
| `bolt_hitsize_grow2_size` | – | 5 | – | – |
| `bolt_hitsize_growfinal_lerptime` | – | 0.18 | – | – |
| `bolt_hitsize_growfinal_size` | – | 5 | – | – |
| `projectile_drift_windiness` | 10 | 0.4 | – | – |
| `projectile_drift_intensity` | 0.5 | 0.1 | – | – |
| `projectile_straight_time_min` | 1.5 | 1.2 | – | – |
| `projectile_straight_time_max` | 2 | 1.45 | – | – |
| `projectile_straight_radius_min` | 2 | 0 | – | – |
| `projectile_straight_radius_max` | 4 | 0 | – | – |
| `grenade_bounce_vel_frac_shallow` | – | – | 0.47 | – |
| `grenade_bounce_vel_frac_sharp` | – | – | 0.28 | – |
| `grenade_bounce_vel_frac_along_normal` | – | – | 0.5 | – |
| `grenade_bounce_randomness` | – | – | 0.2 | – |
| `grenade_bounce_extra_vertical_randomness` | – | – | 0.2 | – |
| `grenade_roll_vel_frac_per_second` | – | – | 0.1 | – |
| **Reload, aim, swap** | | | | |
| `reload_time` | 3 | 2.9 | 0.95 | 4 |
| `reload_time_late1` | 1.98 | 2 | – | 2.4 |
| `reload_time_late2` | 1.36 | 1.1 | – | – |
| `reload_time_late3` | 0.8 | – | – | – |
| `reloadempty_time` | 3 | 3.2 | 0.95 | 4.6 |
| `reloadempty_time_late1` | 1.98 | 2.3 | – | 3.2 |
| `reloadempty_time_late2` | 1.36 | 1.1 | – | 1.7 |
| `reloadempty_time_late3` | 0.8 | – | – | – |
| `reload_is_segmented` | – | – | 1 | – |
| `reloadsegment_time_loop` | – | – | 0.82 | – |
| `reloadsegment_time_end` | – | – | 0.57 | – |
| `reloadsegmentempty_time_end` | – | – | 0.57 | – |
| `zoom_time_in` | 0.2 | 0.2 | 0.2 | 0.2 |
| `zoom_time_out` | 0.15 | 0.15 | 0.15 | 0.15 |
| `zoom_fov` | 45 | 45 | 45 | 45 |
| `ads_move_speed_scale` | – | – | – | 0.75 |
| `holster_time` | 0.5 | – | 0.5 | 0.5 |
| `deploy_time` | 0.8 | – | 0.63 | 0.66 |
| `lower_time` | 0.25 | – | 0.25 | 0.25 |
| `raise_time` | 0.3 | – | 0.3 | 0.3 |
| `primary_fire_does_not_block_sprint` | – | – | – | 0 |
| **Spread (full cone, degrees)** | | | | |
| `spread_stand_hip` | 0.5 | 0 | 0.25 | 0.5 |
| `spread_stand_hip_run` | 0.5 | 0 | 0.25 | 2.5 |
| `spread_stand_hip_sprint` | 0.5 | 0 | 0.25 | 4.5 |
| `spread_crouch_hip` | 0.5 | 0 | 0.25 | 0.5 |
| `spread_air_hip` | 0.5 | 0 | 0.25 | 5.5 |
| `spread_wallrunning` | – | 0 | – | 0.75 |
| `spread_wallhanging` | – | 0 | – | 0.75 |
| `spread_stand_ads` | 0 | 0 | 0.35 | 0 |
| `spread_crouch_ads` | 0 | 0 | 0.35 | 0 |
| `spread_air_ads` | 0 | 0 | 0.35 | 0 |
| `spread_kick_on_fire_stand_hip` | 0.5 | 0 | 0.1 | 0.075 |
| `spread_kick_on_fire_crouch_hip` | 0.5 | 0 | 0.1 | 0.05 |
| `spread_kick_on_fire_air_hip` | 0.5 | 0 | 0.1 | 0.15 |
| `spread_kick_on_fire_stand_ads` | 0 | 0 | 0.075 | 0.075 |
| `spread_kick_on_fire_crouch_ads` | 0 | 0 | 0.05 | 0.05 |
| `spread_kick_on_fire_air_ads` | 0 | 0 | 0.1 | 0.15 |
| `spread_max_kick_stand_hip` | 3 | 0 | 2 | 8 |
| `spread_max_kick_crouch_hip` | 3 | 0 | 1 | 5 |
| `spread_max_kick_air_hip` | 5 | 0 | 5 | 8 |
| `spread_max_kick_stand_ads` | 5 | 0 | 0 | 6 |
| `spread_max_kick_crouch_ads` | 5 | 0 | 0 | 3 |
| `spread_max_kick_air_ads` | 5 | 0 | 0 | 6 |
| `spread_decay_rate` | 15 | 40 | 5 | 40 |
| `spread_decay_delay` | 0.2 | 0.1 | 0.1 | 0.1 |
| **Kick (file signs: pitch − is up, yaw + is left)** | | | | |
| `viewkick_spring` | low_springconstant_launcher | lstar | launcher | lstar |
| `viewkick_pitch_base` | -0.25 | -0.05 | -0.3 | -0.05 |
| `viewkick_pitch_random` | 0.35 | 0.2 | 0.1 | 0.2 |
| `viewkick_pitch_softscale` | 0.65 | 2 | 1.2 | 2 |
| `viewkick_pitch_hardscale` | 1 | 1 | 6.75 | 1 |
| `viewkick_yaw_base` | 0.1 | 0 | 0 | 0 |
| `viewkick_yaw_random` | 0.65 | 0.4 | 0.15 | 0.4 |
| `viewkick_yaw_random_innerexclude` | 0.2 | 0.15 | – | 0.15 |
| `viewkick_yaw_softscale` | 0.75 | 2.2 | 1.3 | 2.2 |
| `viewkick_yaw_hardscale` | 0.5 | 0.8 | 1 | 0.8 |
| `viewkick_roll_base` | 0 | 0 | 0 | 0 |
| `viewkick_roll_randommin` | 0.2 | 0.2 | 0.5 | 0.2 |
| `viewkick_roll_randommax` | 0.25 | 0.3 | 0.7 | 0.3 |
| `viewkick_roll_softscale` | 0.2 | 0.2 | 0.2 | 0.2 |
| `viewkick_roll_hardscale` | 1.75 | 1.85 | 1.7 | 1.85 |
| `viewkick_hipfire_weaponfraction` | 0.2 | 0.75 | 0.8 | 0.75 |
| `viewkick_hipfire_weaponfraction_vmscale` | 1 | 0.75 | 1 | 0.75 |
| `viewkick_ads_weaponfraction` | 0.1 | 0.9 | 0.3 | 0.9 |
| `viewkick_ads_weaponfraction_vmscale` | 0.5 | 0.5 | 0.5 | 0.5 |
| `viewkick_perm_pitch_base` | – | -0.05 | 0 | -0.05 |
| `viewkick_perm_pitch_random` | – | 0 | 0.3 | 0 |
| `viewkick_perm_yaw_base` | – | 0.025 | 0 | 0.025 |
| `viewkick_perm_yaw_random` | – | 0.05 | 0.2 | 0.05 |
| `viewkick_scale_firstshot_hipfire` | 0 | – | – | – |
| `viewkick_scale_firstshot_ads` | 0 | – | – | – |
| `viewkick_scale_min_hipfire` | 0.65 | 1.3 | – | 3.5 |
| `viewkick_scale_max_hipfire` | 0.65 | 2.5 | – | 3.5 |
| `viewkick_scale_min_ads` | 0.5 | 0.5 | – | 2.5 |
| `viewkick_scale_max_ads` | 0.5 | 1.5 | – | 2.5 |
| `viewkick_scale_valuepershot` | 0.65 | 1 | – | 1 |
| `viewkick_scale_valuelerpstart` | 0 | 0 | – | 0 |
| `viewkick_scale_valuelerpend` | 15 | 5 | – | 5 |
| `viewkick_scale_valuedecaydelay` | 0.3 | 0.3 | – | 0.3 |
| `viewkick_scale_valuedecayrate` | 20 | 40 | – | 40 |
| `viewkick_duck_scale` | – | 1 | – | 1 |
| `cooldown_viewkick_pitch_base` | – | -6 | – | -6 |
| `cooldown_viewkick_pitch_random` | – | 0.5 | – | 0.5 |
| `cooldown_viewkick_yaw_base` | – | -0.5 | – | -0.5 |
| `cooldown_viewkick_yaw_random` | – | 1 | – | 1 |
| `cooldown_viewkick_softscale` | – | 1.5 | – | 1.5 |
| `cooldown_viewkick_hardscale` | – | 1 | – | 1 |

**Sidewinder SMR.** A stream of small rockets, nine per second at 3300 units/s, with a wobble in flight. A hit does 50 plus up to 15 from the blast, so two kill. The blast reaches only 16 units and hardly pushes, so it plays like an automatic rifle that must be led.

**EPG-1.** One big slow ball per second: 2000 units/s, no drop to speak of (gravity share 0.0001), no cone. A direct hit kills; the blast does up to 90 within 30 units, nothing past 150. The feel is prediction: at 25 m the ball needs half a second.

**R-6P Softball.** A sticky grenade launcher. The grenade falls with full gravity, takes your forward speed along, sticks to what it touches (not to your own team) and goes off 0.5 s later [script]. The hit itself does 10; the blast does the work. Fire at the ground ahead of someone rather than at them.

**EM-4 Cold War.** Hold for half a second and it fires four energy bolts by itself, 12 per second, then waits 0.5 s (`charge_end_forces_fire`). Each bolt does 30 on a hit and up to 30 more in the blast, so two hits kill. The feel is commitment: you decide half a second before the shots, and sweep the burst across the target.

## Anti-Titan

| Key | Charge Rifle | MGL | Thunderbolt | Archer |
| :-- | --: | --: | --: | --: |
| file | `defender` | `mgl` | `arc_launcher` | `rocket_launcher` |
| **Firing** | | | | |
| `fire_mode` | semi-auto | semi-auto | – | – |
| `fire_rate` | 1 | 6 | 2 | 1 |
| `burst_fire_count` | – | 2 | – | – |
| `burst_fire_delay` | – | 0.7 | – | – |
| `ammo_clip_size` | 0 | 6 | 1 | 1 |
| `ammo_min_to_fire` | – | 1 | 1 | 1 |
| `ammo_stockpile_max` | 20 | 30 | 6 | 7 |
| `ammo_no_remove_from_stockpile` | 0 | 0 | 0 | 0 |
| `charge_time` | 1.3 | – | – | – |
| `charge_cooldown_time` | 1 | – | – | – |
| `charge_cooldown_delay` | 0 | – | – | – |
| `charge_end_forces_fire` | 0 | – | – | – |
| **Damage** | | | | |
| `damage_near_value` | 300 | 20 | 70 | 100 |
| `damage_far_value` | 300 | 20 | 70 | 100 |
| `damage_near_distance` | 4800 | 70 | 1200 | 1200 |
| `damage_far_distance` | 5300 | 1500 | 15000 | 15000 |
| `allow_headshots` | 0 | 0 | 0 | 0 |
| `damage_near_value_titanarmor` | 1025 | 330 | 1000 | 2250 |
| `damage_far_value_titanarmor` | 725 | 330 | 1000 | 2250 |
| `critical_hit_damage_scale` | 1.25 | – | – | – |
| `damage_heavyarmor_nontitan_scale` | 0.5 | 0.5 | 0.5 | 0.5 |
| `damage_rodeo` | 2000 | – | – | – |
| `impulse_force` | 5000 | 700 | 1 | 10000 |
| **Splash** | | | | |
| `explosion_damage` | – | 35 | 40 | 100 |
| `explosion_damage_heavy_armor` | – | 70 | 250 | 500 |
| `explosion_inner_radius` | – | 50 | 150 | 96 |
| `explosionradius` | – | 100 | 250 | 180 |
| `explosion_damages_owner` | – | – | – | 0 |
| **Projectile** | | | | |
| `projectile_launch_speed` | – | 1200 | – | – |
| `bolt_gravity_enabled` | – | – | 0 | – |
| `projectile_launch_pitch_offset` | – | 6 | – | – |
| `projectile_first_person_offset_fraction` | – | 2 | 1 | – |
| `bolt_hitsize` | – | – | 0 | – |
| `bolt_hitsize_grow1_time` | – | – | 0.075 | – |
| `bolt_hitsize_grow1_size` | – | – | 1 | – |
| `bolt_hitsize_grow2_time` | – | – | 0.5 | – |
| `bolt_hitsize_grow2_size` | – | – | 4 | – |
| `bolt_hitsize_growfinal_lerptime` | – | – | 1.5 | – |
| `bolt_hitsize_growfinal_size` | – | – | 25 | – |
| `projectile_drift_windiness` | – | – | – | 2.25 |
| `projectile_drift_intensity` | – | – | – | 0.8 |
| `projectile_straight_time_min` | – | – | 0.5 | 0.4 |
| `projectile_straight_time_max` | – | – | 20 | 1.2 |
| `projectile_straight_radius_min` | – | – | 0 | 40 |
| `projectile_straight_radius_max` | – | – | 1 | 65 |
| `grenade_fuse_time` | – | 1.2 | – | – |
| `grenade_bounce_vel_frac_shallow` | – | 0.47 | – | – |
| `grenade_bounce_vel_frac_sharp` | – | 0.28 | – | – |
| `grenade_bounce_vel_frac_along_normal` | – | 0.5 | – | – |
| `grenade_bounce_randomness` | – | 0.2 | – | – |
| `grenade_bounce_extra_vertical_randomness` | – | 0.2 | – | – |
| `grenade_roll_vel_frac_per_second` | – | 0.1 | – | – |
| **Lock-on** | | | | |
| `smart_ammo_search_distance` | – | – | – | 6500 |
| `smart_ammo_search_angle` | – | – | – | 9 |
| `smart_ammo_targeting_time_min` | – | – | – | 1.05 |
| `smart_ammo_targeting_time_max` | – | – | – | 1.55 |
| `smart_ammo_max_targets` | – | – | – | 1 |
| `smart_ammo_unlock_debounce_time` | – | – | – | 0.5 |
| `smart_ammo_allow_ads_lock` | – | – | – | 1 |
| `smart_ammo_screen_min_x` | – | – | – | 0.31 |
| `smart_ammo_screen_max_x` | – | – | – | 0.68 |
| `smart_ammo_screen_min_y` | – | – | – | 0.38 |
| `smart_ammo_screen_max_y` | – | – | – | 0.63 |
| **Reload, aim, swap** | | | | |
| `reload_time` | 3.5 | 3.75 | 3.35 | 3 |
| `reload_time_late1` | – | 2.75 | – | – |
| `reload_time_late2` | – | 2 | – | – |
| `reload_time_late3` | – | 1.5 | – | – |
| `reloadempty_time` | 3.5 | 3.75 | 3.35 | 3 |
| `reloadempty_time_late1` | – | 2.75 | 1.8 | 3 |
| `reloadempty_time_late2` | – | 2 | 1.35 | 1.5 |
| `reloadempty_time_late3` | – | 1.08 | – | – |
| `zoom_time_in` | 0.2 | 0.2 | 0.35 | 0.35 |
| `zoom_time_out` | 0.15 | 0.15 | 0.35 | 0.35 |
| `zoom_fov` | 45 | 55 | 45 | 45 |
| `ads_move_speed_scale` | – | – | 0.5 | 0.5 |
| `move_speed_modifier` | – | – | 1 | – |
| `holster_time` | 0.5 | 0.5 | 0.5 | 0.5 |
| `deploy_time` | 0.8 | 0.8 | 0.8 | 0.8 |
| `lower_time` | 0.25 | 0.25 | 0.25 | 0.25 |
| `raise_time` | 0.3 | 0.3 | 0.3 | 0.3 |
| **Spread (full cone, degrees)** | | | | |
| `spread_stand_hip` | 3 | 0.25 | 3 | 3 |
| `spread_stand_hip_run` | 3 | 0.25 | – | – |
| `spread_stand_hip_sprint` | 3 | 0.25 | – | – |
| `spread_crouch_hip` | 3 | 0.25 | – | – |
| `spread_air_hip` | 3 | 0.25 | – | – |
| `spread_stand_ads` | 0.35 | 0.35 | 0.2 | 0.2 |
| `spread_crouch_ads` | 0.35 | 0.35 | – | – |
| `spread_air_ads` | 0.5 | 0.35 | – | – |
| `spread_kick_on_fire_stand_hip` | – | 0.1 | – | – |
| `spread_kick_on_fire_crouch_hip` | – | 0.1 | – | – |
| `spread_kick_on_fire_air_hip` | – | 0.1 | – | – |
| `spread_kick_on_fire_stand_ads` | – | 0.075 | – | – |
| `spread_kick_on_fire_crouch_ads` | – | 0.05 | – | – |
| `spread_kick_on_fire_air_ads` | – | 0.1 | – | – |
| `spread_max_kick_stand_hip` | – | 2 | – | – |
| `spread_max_kick_crouch_hip` | – | 1 | – | – |
| `spread_max_kick_air_hip` | – | 5 | – | – |
| `spread_max_kick_stand_ads` | – | 0 | – | – |
| `spread_max_kick_crouch_ads` | – | 0 | – | – |
| `spread_max_kick_air_ads` | – | 0 | – | – |
| `spread_decay_rate` | – | 5 | – | – |
| `spread_decay_delay` | – | 0.1 | – | – |
| **Kick (file signs: pitch − is up, yaw + is left)** | | | | |
| `viewkick_spring` | titan_arc | launcher | launcher | launcher |
| `viewkick_pitch_base` | -1 | -0.3 | -0.2 | -4 |
| `viewkick_pitch_random` | 1.5 | 0.1 | 3 | 3 |
| `viewkick_pitch_softscale` | 0 | 1.2 | 1.3 | 1.3 |
| `viewkick_pitch_hardscale` | 3 | 6.75 | 5 | 5 |
| `viewkick_yaw_base` | 0 | 0 | -1 | 0 |
| `viewkick_yaw_random` | 0.5 | 0.15 | 0 | 3 |
| `viewkick_yaw_softscale` | 1 | 1.3 | 1.3 | 1.3 |
| `viewkick_yaw_hardscale` | 0 | 1 | 1 | 1 |
| `viewkick_roll_base` | 0 | 0 | 0 | 0 |
| `viewkick_roll_randommin` | 0.6 | 0.5 | 0.5 | 0.5 |
| `viewkick_roll_randommax` | 0.9 | 0.7 | 0.7 | 0.7 |
| `viewkick_roll_softscale` | 0.5 | 0.2 | 0.2 | 0.2 |
| `viewkick_roll_hardscale` | 2.6 | 1.7 | 6 | 6 |
| `viewkick_hipfire_weaponfraction` | 0.5 | 0.8 | 0.5 | 0.5 |
| `viewkick_hipfire_weaponfraction_vmscale` | 0.75 | 1 | 0.5 | 0.5 |
| `viewkick_ads_weaponfraction` | 0.6 | 0.3 | 0.3 | 0.3 |
| `viewkick_ads_weaponfraction_vmscale` | 0.2 | 0.5 | 0.5 | 0.5 |
| `viewkick_perm_pitch_base` | – | 0 | 0 | 0 |
| `viewkick_perm_pitch_random` | – | 0.3 | 2 | 2 |
| `viewkick_perm_yaw_base` | – | 0 | 0 | 0 |
| `viewkick_perm_yaw_random` | – | 0.2 | 2.5 | 2.5 |

**Charge Rifle.** 1.3 s to charge, then one instant beam: 300 to a pilot, 1025 to a Titan. It fires only at full charge and does not go off by itself, so you may hold the charge [script]. The cone is 3° at the hip and 0.35° aimed.

**MGL.** Two magnetic grenades per pull. They leave at 1200 units/s, 6° upward, and are pulled towards enemy Titans that come near [files, script]. Easy to use against a Titan, close to useless against a pilot.

**LG-97 Thunderbolt.** A slow ball of lightning: 500 units/s plus the forward part of your own speed [script]. While it flies it strikes everything near it every 0.4 s, within 400 units for Titans and 200 for people: 350 to heavy armour, 8 to pilots, line of sight needed [script]. The ball passing by does most of the damage, so you want it to pass slowly. It only fires at full aim [script].

**Archer.** Must be aimed and locked: 1.05 to 1.55 s within 6500 units. The rocket starts at 1200 units/s, speeds up to 1400, and turns towards the target by up to 125 (`homing_speed` in the script) [script]. 2250 on a hit. All of the skill is in staying in view for the lock.

## Recoil springs these guns use

Each cell is `springConstant / damping`, from `springs.txt`. The rule is the one the first eleven guns use: `x'' = -constant·x - damping·x'`.

| Set | Used by | Hip pitch | Hip yaw | Hip roll | Aimed pitch | Aimed yaw | Aimed roll |
| :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- |
| `rspn101` | R-101, Mastiff | 110 / 10 | 85 / 7 | 12500 / 15 | 160 / 30 | 160 / 30 | 20000 / 20 |
| `shotgun` | Mozambique, EVA-8 | 350 / 22 | 350 / 18 | 45000 / 25 | 65 / 20 | 45 / 10 | 45000 / 22 |
| `pistol` | Smart Pistol | 70 / 12 | 60 / 10 | 7500 / 15 | 65 / 9 | 65 / 9 | 18000 / 15 |
| `magnum` | Wingman Elite | 35 / 12 | 45 / 8 | 7500 / 15 | 85 / 20 | 60 / 10 | 17000 / 15 |
| `lmg` | Spitfire, Devotion | 35 / 12 | 35 / 12 | 18000 / 23 | 55 / 15 | 55 / 15 | 18000 / 25 |
| `lstar` | L-STAR, EPG-1, Cold War | 60 / 20 | 95 / 20 | 20000 / 20 | 60 / 20 | 95 / 20 | 20000 / 20 |
| `sniper` | Kraber | 15 / 4 | 40 / 6 | 15000 / 15 | 25 / 5 | 28 / 2 | 28000 / 10 |
| `semisniper` | Double Take, Longbow | 75 / 25 | 110 / 20 | 12500 / 15 | 85 / 10 | 105 / 12 | 28000 / 10 |
| `low_springconstant_launcher` | Sidewinder | 20 / 5 | 40 / 5 | 10000 / 15 | 45 / 9 | 45 / 9 | 20000 / 15 |
| `launcher` | Softball, MGL, Thunderbolt, Archer | 30 / 9 | 40 / 9 | 6000 / 15 | 65 / 9 | 65 / 9 | 20000 / 15 |
| `titan_arc` | Charge Rifle | 60 / 27 | 20 / 13.5 | 16000 / 7 | 50 / 20 | 40 / 13.5 | 16000 / 7 |
| `melee` | melee | 65 / 9 | 65 / 9 | 5000 / 15 | 65 / 9 | 65 / 9 | 5000 / 15 |
