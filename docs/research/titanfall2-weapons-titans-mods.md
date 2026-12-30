# Titanfall 2 weapons: attachments, boosts and Titan weapons

Part of [the weapons study](titanfall2-weapons.md). Tables are *from the files* (multiplayer values); [script] marks what was read from the game's scripts.

## Attachments and kits

A change marked × multiplies the gun's own value. "All" means all 31 pilot guns unless named otherwise.

| Name in game | Key in the files | What it changes |
| :-- | :-- | :-- |
| Extra Ammo | `extended_ammo` | bigger magazine, see the next table; more in reserve for the anti-Titan guns: Charge Rifle 25, MGL 40, Thunderbolt and Archer 9 |
| Speed Reload | `pas_fast_reload` | every reload time and its first checkpoint ×0.7 (Hemlok ×0.75). Later checkpoints are not scaled, except on the L-STAR, where all five are. Mastiff and Softball: the per-shell times too |
| Gun Ready | `pas_fast_ads` | aim in ×0.5, aim out ×0.6. All |
| Quick Swap | `pas_fast_swap` | sets `fast_swap_to`: the swap to this gun is fast. All. By how much is not in the files |
| Gunrunner | `pas_run_and_gun` | may fire while sprinting. All but the three snipers |
| Tactikill | `tactical_cdr_on_kill` | a pilot kill refills part of the tactical [script]. All |
| Suppressor | `silencer` | less damage (next table), no radar mark when firing. The six pistols; the Smart Pistol also locks slower: 0.45 to 0.8 s, 0.22 s before a new target |
| HCOG, Holosight, Redline, AOG, Threat Scope | `hcog`, `holosight`, `redline_sight`, `aog`, `threat_scope` | the sight, and on some guns the zoom. Redline `zoom_fov` 25 (2.22 becomes 3.16 times); AOG 20 (3.97 times); HCOG 35 on G2A5, Alternator and both Wingmans; Holosight 35 on the Alternator, 38 on the Spitfire, 45 on L-STAR and Devotion; Threat Scope 30 on the L-STAR |
| Variable Zoom | `scope_4x` | a key switches the zoom to `zoom_fov` 7 (11.4 times) and back, in 0.2 s. Snipers |
| Stabilizer | `stabilizer` | less sway when aimed. Snipers |
| Ricochet | `ricochet` | bolts bounce up to 2 times, keep 0.7 of their speed and all their damage, and cannot hurt the shooter. Kraber, Double Take (not its faint middle bolt), Wingman Elite |
| Charge Hack | `quick_charge` | Charge Rifle: charge time ×0.33, cooldown ×0.66, 250 less damage to pilots and 325 less to Titans, no cone at all, push 50000 |
| Pro Screen | `pro_screen` | shows a kill counter. No effect on the gun |

Also in the files, but with no sign of use in normal multiplayer: `jump_kit` (much stronger blast push on the grenadiers), `delayed_shot`, `slammer`, `smart_lock`, `old_kick`, `alt_spread`, and settings for other modes.

## Magazine, suppressor and amped damage

The boost "Amped Weapons" is the `burn_mod_*` section of each gun. It changes damage only. "–" under Suppressor: the gun cannot take one.

| Gun | Magazine | Extra Ammo | Suppressor damage, near / far / very far | Amped (boost) damage, near / far | Amped, to Titans near / far |
| :-- | --: | --: | :-- | :-- | :-- |
| CAR | 30 | 36 | – | 35 / 16 | 170 / 135 |
| Alternator | 20 | 25 | – | 45 / 20 | 200 / 160 |
| R-97 | 40 | 48 | – | 25 / 15 | 165 / 135 |
| Volt | 33 | 40 | – | 35 / 18 | 190 / 160 |
| RE-45 Auto | 20 | 25 | 15 / 12 / 6 | 25 / 15 | 160 / 130 |
| Hammond P2016 | 12 | 16 | 20 / 18 / 13 | 35 / 25 | 200 / 170 |
| B3 Wingman | 6 | 8 | 30 / 30 / 25 | 50 / 55 | 350 / 300 |
| R-201 | 24 | 30 | – | 35 / 21 | 170 / 150 |
| V-47 Flatline | 30 | 36 | – | 35 / 25 | 200 / 180 |
| Hemlok BF-R | 24 | 30 | – | 43 / 35 | 175 / 145 |
| G2A5 | 14 | 18 | – | 50 / 50 | 240 / 210 |
| R-101 | 24 | 30 | – | 35 / 21 | 170 / 150 |
| Mozambique | 6 | 8 | 20 / 21 | 35 / 35 | 60 / 50 |
| Smart Pistol | 12 | 16 | 20 / 12 | 55 / 55 | 215 / 195 |
| Wingman Elite | 6 | 8 | 65 / 45 / 25 | 95 / 75 | 450 / 400 |
| Spitfire | 80 | 96 | – | 45 / 35 | 180 / 160 |
| L-STAR | 35 | 40 | – | 35 / 25 | 185 / 165 |
| Devotion | 55 | 66 | – | 35 / 25 | 180 / 160 |
| EVA-8 | 6 | 10 | – | 250 / 20 | 400 / 20 |
| Mastiff | 4 | 6 | – | 25 / 16 | 100 / 60 |
| Kraber | 4 | 7 | – | 450 / 450 | 580 / 580 |
| Double Take | 12 | 16 | – | 35 / 35 | 265 / 265 |
| Longbow | 6 | 10 | – | 75 / 75 | 580 / 580 |
| Sidewinder | 20 | 25 | – | 90 / 90 | 250 / 250 |
| EPG-1 | 5 | 8 | – | 120 / 120 | 900 / 900 |
| Softball | 6 | 8 | – | blast 150 | blast 530 |
| Cold War | 12 | 16 | – | 45 / 45 | 300 / 300 |
| Charge Rifle | – | – | – | 320 / 320 | 1400 / 1100 |
| MGL | 6 | 8 | – | 50 / 50 | 480 / 480 |
| Thunderbolt | 1 | 1 | – | 90 / 90 | 1350 / 1350 |
| Archer | 1 | 1 | – | 200 / 200 | 3250 / 3250 |

Amped blast damage, where the gun has a blast as well: EPG-1 90 (900 to Titans), Cold War 45 (300), MGL 45 (125), Thunderbolt 60 (350), Archer 150 (700). The Sidewinder's blast stays the same.

## Titan weapons and ordnance

Main numbers only; no further study. Damage "Direct" is to pilots and other soft targets. `0` or a dash usually means a script sets the real number while the weapon runs (Firewall, the traps, shields), so read those rows with care. Charge times of the Arc Wave (30) and shields are upper limits, not waits [guess]. For the two melee rows the damage comes from `melee_damage` and `melee_damage_heavyarmor`.

| Weapon | File | Shots/s | Mag | Reload | Direct | Direct, Titan near | Direct, Titan far | Near, units | Far, units | Blast | Blast, Titan | Blast radius, units | Launch speed, units/s | Charge, s | Weak-spot × |
| :-- | :-- | --: | --: | --: | --: | --: | --: | --: | --: | --: | --: | --: | --: | --: | --: |
| *source key* | | `fire_rate` | `ammo_clip_size` | `reload_time` | `damage_near_value` | `damage_near_value_titanarmor` | `damage_far_value_titanarmor` | `damage_near_distance` | `damage_far_distance` | `explosion_damage` | `explosion_damage_heavy_armor` | `explosionradius` | `projectile_launch_speed` | `charge_time` | `critical_hit_damage_scale` |
| XO-16 | `mp_titanweapon_xo16` | 12 | 30 | 2.6 | 100 | 120 | 100 | 1200 | 2000 | 50 | 0 | 100 | – | – | 1.5 |
| XO-16 | `mp_titanweapon_xo16_shorty` | 12 | 30 | 2.6 | 100 | 120 | 100 | 1200 | 2000 | 50 | 0 | 100 | – | – | 1.5 |
| XO-16 | `mp_titanweapon_xo16_vanguard` | 12 | 40 | 2.6 | 45 | 120 | 100 | 1200 | 1800 | – | – | – | – | – | 1.5 |
| Splitter Rifle | `mp_titanweapon_particle_accelerator` | 9 | 40 | 4 | 25 | 80 | 60 | 1000 | 1700 | 0 | 0 | 0 | – | – | 1.5 |
| T-203 Thermite Launcher | `mp_titanweapon_meteor` | 1.7 | 1 | 2.4 | 310 | 800 | 800 | 1500 | 3000 | 50 | 200 | 150 | 2200 | – | 1 |
| Plasma Railgun | `mp_titanweapon_sniper` | 0.9 | 6 | 2 | 250 | 250 | 250 | 800 | 3000 | 0 | 0 | 0 | – | 2.25 | 1.5 |
| Leadwall | `mp_titanweapon_leadwall` | 2.5 | 4 | 2.25 | 60 | 100 | 75 | 600 | 1000 | – | – | 32 | – | – | 1.5 |
| 40mm Tracker Cannon | `mp_titanweapon_sticky_40mm` | 1.75 | 12 | 3 | 200 | 330 | 330 | 1500 | 3000 | 75 | 200 | 150 | – | – | 1.5 |
| Predator Cannon | `mp_titanweapon_predator_cannon` | 15 | 100 | 4.6 | 35 | 100 | 72 | 1200 | 1800 | 0 | 0 | 0 | – | – | 1.5 |
| Quad Rocket | `mp_titanweapon_rocketeer_rocketstream` | 1.5 | 20 | 3 | 50 | 350 | 300 | 1000 | 2000 | 50 | 200 | 125 | – | – | 1.25 |
| Laser Shot | `mp_titanweapon_laser_lite` | 1.5 | 120 | 3.5 | 300 | 1200 | 1200 | 4000 | 4000 | 300 | 1200 | 30 | – | 3 | 1.5 |
| Energy Siphon | `mp_titanweapon_stun_laser` | 1.5 | 120 | 3.5 | 20 | 100 | 100 | 4000 | 4000 | 20 | 100 | 50 | – | 3 | 1.5 |
| Rocket Salvo | `mp_titanweapon_salvo_rockets` | 12 | 120 | 0 | 250 | – | – | 800 | 1200 | 100 | 250 | 120 | – | 0.01 | – |
| Multi-Target Missile System | `mp_titanweapon_shoulder_rockets` | 12 | 400 | 0 | 250 | 350 | 350 | 800 | 1200 | 100 | 350 | 120 | – | -1 | – |
| Cluster Missile | `mp_titanweapon_dumbfire_rockets` | 1.75 | 180 | 0 | 300 | – | – | 800 | 1200 | 66 | 150 | 220 | – | 0.01 | – |
| Slaved Warheads | `mp_titanweapon_homing_rockets` | 1.5 | 400 | 0 | 125 | – | – | 800 | 1200 | 1 | 2 | 120 | – | – | – |
| Tracking Rockets | `mp_titanweapon_tracker_rockets` | 14 | 200 | 0 | 350 | – | – | 800 | 1200 | 100 | 250 | 120 | – | 0.01 | – |
| Flight Core Salvo | `mp_titanweapon_flightcore_rockets` | 12 | 500 | 3.5 | 300 | 300 | 300 | 800 | 1200 | 55 | 300 | 150 | 2000 | – | – |
| Arc Wave | `mp_titanweapon_arc_wave` | 1.5 | 100 | – | 75 | 1000 | 1000 | – | – | – | – | – | – | 30 | – |
| Firewall | `mp_titanweapon_flame_wall` | 1.25 | 200 | – | 0 | 0 | 0 | 1000 | 3000 | 0 | 0 | 100 | – | 0.2 | – |
| Vortex Shield | `mp_titanweapon_vortex_shield` | 2 | -1 | – | 35 | 140 | 140 | 800 | 2000 | 0 | 0 | 175 | – | -1 | – |
| Vortex Shield | `mp_titanweapon_vortex_shield_ion` | 2 | -1 | – | 35 | 140 | 140 | 800 | 2000 | 0 | 0 | 175 | – | -1 | – |
| Thermal Shield | `mp_titanweapon_heat_shield` | 5 | -1 | – | 25 | 200 | 200 | 200 | 200 | – | – | 175 | – | 4 | – |
| Power Shot | `mp_titanability_power_shot` | 9 | 80 | – | 200 | 2000 | 2000 | 800 | 1200 | 200 | 2000 | 150 | – | – | 1.5 |
| Electric Smoke | `mp_titanability_smoke` | 1 | 100 | 0 | 900 | – | – | 800 | 1200 | 100 | 250 | 120 | – | – | – |
| Tripwire | `mp_titanability_laser_trip` | 1 | 200 | 0 | 0 | 0 | 0 | 800 | 1200 | 0 | 0 | 320 | – | – | – |
| Incendiary Trap | `mp_titanability_slow_trap` | 4 | 90 | 0 | 0 | 0 | 0 | 800 | 1200 | 0 | 0 | 320 | – | – | – |
| Tether Trap | `mp_titanability_tether_trap` | 1000 | 200 | – | 0 | 0 | 0 | 800 | 1200 | 0 | 0 | 320 | 1 | – | – |
| Laser Core | `mp_titancore_laser_cannon` | 8 | 200 | 3.5 | 325 | 325 | 325 | 15000 | 15000 | 325 | 325 | 100 | – | 1.1 | 2.7 |
| Salvo Core | `mp_titancore_salvo_core` | 12 | 30 | 3.5 | 60 | 140 | 140 | 800 | 1200 | 60 | 140 | 150 | 1000 | 0.5 | – |
| Flame Core | `mp_titancore_flame_wave` | – | 200 | – | 300 | 4500 | 4500 | – | – | – | – | – | – | 0.75 | – |
| Burst Core | `mp_titancore_amp_core` | 20 | 200 | 2.6 | 150 | 150 | 150 | 1800 | 3000 | 100 | 100 | 50 | – | 0.1 | 1.1 |
| Titan Melee | `melee_titan_punch` | – | – | – | 500 | 500 | – | – | – | – | – | – | – | – | – |
| Sword Core | `melee_titan_sword` | – | – | – | 800 | 800 | – | – | – | – | – | – | – | – | – |

The three XO-16 files are Expedition's gun in its forms: `_vanguard` is the one Vanguard-class Titans (BT, Monarch) carry [guess, from the file name].
