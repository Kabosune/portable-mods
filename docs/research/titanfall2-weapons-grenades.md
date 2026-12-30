# Titanfall 2 weapons: grenades, melee, tacticals and boosts

Part of [the weapons study](titanfall2-weapons.md). Tables are *from the files* (multiplayer values). In the text: [script] = read from the game's scripts, [program] = read from the compiled program, [guess] = my inference. 1 unit = 0.0254 m. How a throw, a bounce and an explosion work in general is in the main document.

## The six grenades and the Pulse Blade

| Key | Frag | Arc Grenade | Firestar | Gravity Star | Electric Smoke | Satchel | Pulse Blade |
| :-- | --: | --: | --: | --: | --: | --: | --: |
| file | `frag_grenade` | `grenade_emp` | `thermite_grenade` | `grenade_gravity` | `grenade_electric_smoke` | `satchel` | `grenade_sonar` |
| **Throw** | | | | | | | |
| `fire_mode` | offhand | offhand | offhand | offhand | offhand | offhand_hybrid | offhand |
| `toss_pullout_time` | 0.35 | 0.3 | 0.25 | 0.25 | 0.3 | – | 0.18 |
| `toss_time` | 0.33 | 0.33 | 0.35 | 0.35 | 0.2 | – | 0.385 |
| `toss_overhead_time` | 0.33 | 0.33 | 0.35 | 0.35 | 0.2 | – | 0.385 |
| `projectile_launch_speed` | 1100 | 1100 | 2800 | 2800 | 1100 | 750 | 3500 |
| `projectile_launch_pitch_offset` | 8 | 8 | 0 | 0 | 8 | 8 | 0 |
| `projectile_gravity_scale` | – | – | 2 | 2 | – | – | 2 |
| `projectile_inherit_owner_velocity_scale` | 1 | 1 | 1 | 1 | – | 1 | 1 |
| `projectile_first_person_offset_fraction` | 2 | 2 | – | – | – | 2 | – |
| `grenade_disc_throw` | – | – | 1 | 1 | 1 | – | – |
| **Fuse** | | | | | | | |
| `max_cook_time` | 3.25 | 4.5 | 4.5 | 4.5 | 4.5 | – | – |
| `grenade_fuse_time` | 3.25 | 0 | 0 | 0 | 0 | – | 0 |
| `grenade_ignition_time` | – | 0.75 | 6 | – | 5 | – | 4.5 |
| **Bounce and stick** | | | | | | | |
| `grenade_bounce_vel_frac_shallow` | 0.5 | 0.53 | 0.5 | 0.5 | 0.53 | – | 0.53 |
| `grenade_bounce_vel_frac_sharp` | 0.3 | 0.32 | 0.3 | 0.3 | 0.32 | – | 0.32 |
| `grenade_bounce_vel_frac_along_normal` | 0.5 | 0.5 | 0.5 | 0.5 | 0.5 | – | 0.5 |
| `grenade_bounce_randomness` | 0.2 | 0.2 | 0.2 | 0.2 | 0.2 | – | 0.2 |
| `grenade_bounce_extra_vertical_randomness` | 0.2 | 0.2 | 0.2 | 0.2 | 0.2 | – | 0.2 |
| `grenade_roll_vel_frac_per_second` | 0.1 | 0.1 | 0.1 | 0.1 | 0.1 | – | 0.1 |
| `stick_pilot` | – | – | 1 | 1 | – | – | – |
| `stick_titan` | – | – | 1 | 1 | – | – | – |
| `stick_npc` | – | – | 1 | 1 | – | – | – |
| **Direct hit** | | | | | | | |
| `damage_near_value` | 10 | 0 | 15 | 75 | 0 | 0 | 100 |
| `damage_near_value_titanarmor` | 0 | 0 | 70 | 150 | 0 | – | 100 |
| `impulse_force` | 500 | 3000 | 3000 | 3000 | 0 | 500 | 0 |
| **Blast** | | | | | | | |
| `explosion_damage` | 200 | 40 | 30 | 25 | 150 | 125 | 0 |
| `explosion_damage_heavy_armor` | 800 | 400 | 60 | 800 | 800 | 2200 | 0 |
| `explosion_inner_radius` | 5 | 75 | 5 | 160 | 50 | 120 | 0 |
| `explosionradius` | 320 | 350 | 120 | 160 | 210 | 250 | 1250 |
| `impulse_force_explosions` | 50000 | – | – | 50000 | – | 50000 | – |
| `explosion_damages_owner` | – | – | – | – | – | – | 0 |
| `projectile_damages_owner` | – | – | – | – | – | – | 0 |
| `damage_heavyarmor_nontitan_scale` | 0.5 | 0.5 | 0.5 | 0.5 | – | 0.5 | – |
| **Number and recharge** | | | | | | | |
| `ammo_clip_size` | 200 | 200 | 100 | 100 | 100 | 200 | 200 |
| `ammo_per_shot` | 100 | 200 | 100 | 100 | 100 | 100 | 200 |
| `ammo_min_to_fire` | 100 | 200 | 100 | 100 | 100 | 100 | 200 |
| `regen_ammo_refill_rate` | 6.66 | 16 | 4.5 | 5.5 | 5.5 | 5 | 8 |
| `regen_ammo_refill_start_delay` | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `cooldown_type` | ammo_instant | ammo_instant | ammo_instant | ammo_instant | ammo_instant | ammo_deployed | ammo_instant |
| **Dropped on death** | | | | | | | |
| `grenade_death_drop_velocity_scale` | – | – | 0.05 | – | – | – | 0.05 |
| `grenade_death_drop_velocity_extraup` | – | – | 0.1 | – | – | – | 0.1 |

How to read it:

- **Speed and angle.** The throw leaves along the view, turned up by `projectile_launch_pitch_offset`. 1100 units/s is 27.9 m/s, 2800 is 71.1 m/s. Where `projectile_inherit_owner_velocity_scale` is 1, your forward speed is added; strafing and falling are not [program]. The Electric Smoke takes nothing.
- **Number and recharge.** The "clip" is a tank of points. `ammo_clip_size / ammo_per_shot` is how many you carry, `ammo_per_shot / regen_ammo_refill_rate` the seconds for one more: Frag 2 and 15 s, Arc 1 and 12.5 s, Firestar 1 and 22.2 s, Gravity Star 1 and 18.2 s, Smoke 1 and 18.2 s, Satchel 2 and 20 s, Pulse Blade 1 and 25 s. The Ordnance Expert kit multiplies the refill by 1.6 [script].
- **Fuse 0** means no timer: something else sets the grenade off.

### Throwing and cooking [script]

1. Press: the pin is out after `toss_pullout_time`. While you hold, the Frag's clock runs.
2. Let go: the throw plays for `toss_time` and the grenade leaves the hand.
3. The time left on the fuse is `grenade_fuse_time` minus the time since the pin was pulled, at least 0.001 s. So cooking counts down fully, but only the Frag has a fuse to count.
4. At `max_cook_time` the throw is forced. For the Frag that equals the fuse, so it goes off as it leaves your hand.
5. Dying with a grenade in hand drops it, with the small speeds in the last rows.

Thrown grenades spin: 3600°/s for round ones; disc-shaped ones (`grenade_disc_throw`) turn flat at 1200 to 2200°/s. This is for the eye only [guess].

### Frag

200 damage in the middle, up to 320 units, with a 5-unit inner zone, so in practice it falls from the centre on: a kill within 162 units (4.1 m). Mechanical enemies take half. It bounces, rolls and can be cooked. *Feel:* the 8° lift makes a short lob from a level aim, and the clock you hear is the game: throw early to push people out, late to kill them.

### Arc Grenade

Sticks to the first thing it touches except its thrower and pilots, then goes off after 0.75 s [script]. 40 damage out to 350 units, so it does not kill; what it does is the shock. The strength is by distance: full up to half of the radius, none at the edge.

| Effect on a pilot [script] | At the edge | Close |
| :-- | --: | --: |
| Screen effect strength | 0.15 | 0.4 |
| Length of the whole effect, s | 1.5 | 2.5 |
| Of that, fading out, s | 0 | 1.0 |

Turning is slowed by 0.35 and walking by 0.5 for that time, and a cloak flickers. A Titan loses up to half of its full shield. *Feel:* the shock takes away what a pilot lives on, speed and turning, for two seconds. The kill is yours to add.

### Firestar

A thrown star: 2800 units/s, twice normal gravity, no lift. Sticks to walls, pilots and Titans, and moves with them. Burns for 6 s and hurts everything within 120 units every 0.2 s: 30 per tick, 150 per second. The first tick is ×1.2 to people and ×2.5 to Titans [script]. The enemy's Electric Smoke puts it out [script]. *Feel:* a direct hit is a kill in most cases, since the target carries the fire along; on a floor it closes a doorway.

### Gravity Star

The same throw as the Firestar. Sequence after it sticks, one game step after the hit [script]:

| Time, s | What happens |
| --: | :-- |
| 0 | gentle pull, before it rises. Reaches 300 units, no full-strength core, acceleration 1500, top speed 600 |
| 0.8 | if it hit the world, it rises 60 units away from the surface, over 0.8 s and slowing. The strong pull starts at once, centred on the high point: full strength to 150 units, fading to 300, acceleration 2000, top speed 400 |
| 2.8 | the last timer starts, 0.1 s |
| 2.9 | blast: 25 damage, 160 units all of it, 800 to Titans |

Both pulls also slow what is close to the centre, fully within 32 units, fading out to 128, so that people hang there and don't swing through. The meaning of these six numbers is given by the script's own notes. *Feel:* the grenade hardly hurts. It decides where the enemy is for two seconds, and projectiles in the pull are affected as well [program, likely].

### Electric Smoke

Bursts on first contact with anything but the thrower. The cloud blocks sight and aim assist for about 4.5 s [script]. Damage starts after 1.0 s and ticks every 0.1 s until 5.0 s: 150 per second to people and 800 to Titans within 50 units, less out to 210 [script, from the singleplayer package: the multiplayer server's copy is not shipped]. Only the level's walls shield you. *Feel:* a curtain first and a weapon second: the one-second delay lets you pass through your own cloud. Whether it hurts the thrower was not settled.

### Satchel

A slow lob, 750 units/s and 8° up, that sticks to all but pilots. Up to two in stock. The detonator sets all of them off, 0.25 s apart, once they have landed [script]. A satchel has 15 health, can be shot, and vanishes when its owner dies [script]. 125 damage to pilots within 120 units, and enough to kill within 146 (3.7 m), and 2200 to a Titan. *Feel:* patience. It is a trap with a remote, and the strongest thing a pilot can put on a Titan.

### Pulse Blade

A thrown knife at 3500 units/s with twice normal gravity: 100 on a direct hit, a kill. Stuck in a wall it sends out a pulse every 1.33 s for 4.5 s that shows enemies within 1250 units through walls [files, script].

## Melee

| Key | Pilot melee | Sword |
| :-- | --: | --: |
| file | `melee_pilot_emptyhanded` | `melee_pilot_sword` |
| **Melee** | | |
| `melee_damage` | 100 | 300 |
| `melee_damage_heavyarmor` | 0 | 300 |
| `melee_range` | 60 | 40 |
| `melee_lunge_target_range` | 110 | 130 |
| `melee_lunge_target_angle` | 30 | 30 |
| `melee_lunge_time` | 0.3 | 0.125 |
| `melee_freezelook_on_hit` | 0.25 | 0 |
| `melee_can_hit_titans` | 0 | 0 |
| `impulse_force` | 35000 | 25000 |
| `viewkick_spring` | melee | melee |
| `viewkick_pitch_base` | -1.75 | -1.75 |
| `viewkick_pitch_random` | 0.75 | 0.75 |
| `viewkick_pitch_softscale` | 0.3 | 0.3 |
| `viewkick_pitch_hardscale` | 5.5 | 10.5 |
| `viewkick_yaw_base` | 1 | -1 |
| `viewkick_yaw_random` | 0.38 | 0.38 |
| `viewkick_yaw_softscale` | 0.38 | 0.38 |
| `viewkick_yaw_hardscale` | 15.5 | 30.5 |
| `viewkick_roll_randommin` | 0.6 | 0.6 |
| `viewkick_roll_randommax` | 0.8 | 0.8 |
| `viewkick_roll_softscale` | 0.2 | 0.2 |
| `viewkick_roll_hardscale` | 20.75 | 10 |

**Pilot melee.** One hit kills. Within 110 units and 30° of the crosshair you are pulled to the target over 0.3 s, and your view is held for 0.25 s on a hit. Past that, the strike itself reaches 60 units. It does nothing to a Titan. The strong push (35000) throws the body, which is most of what you see. *Feel:* the lunge gives you back speed and closes gaps, so it is a movement tool as well. The sword is in the files but no pilot can equip it in normal play [guess].

## Tacticals in short

| Key | Stim | Cloak | Phase Shift | Grapple | Holo Pilot | A-Wall |
| :-- | --: | --: | --: | --: | --: | --: |
| file | `mp_ability_heal` | `mp_ability_cloak` | `mp_ability_shifter` | `mp_ability_grapple` | `mp_ability_holopilot` | `mp_weapon_deployable_cover` |
| **Use** | | | | | | |
| `fire_duration` | 3 | 15 | 2 | 0.001 | – | 15 |
| `ammo_clip_size` | 200 | 200 | 200 | 200 | 200 | 100 |
| `ammo_per_shot` | 200 | 200 | 200 | 100 | 100 | 100 |
| `ammo_min_to_fire` | 200 | 200 | 200 | 100 | 100 | 100 |
| `regen_ammo_refill_rate` | 8 | 10 | 13.333 | – | 8 | 5 |
| `regen_ammo_refill_start_delay` | 0 | 0 | 0 | – | 0 | 0 |
| `cooldown_type` | ammo | ammo | ammo_instant | grapple | ammo_instant | ammo_timed |
| `grapple_power_required` | – | – | – | 50 | – | – |
| `grapple_power_use_rate` | – | – | – | 50 | – | – |
| `grapple_maxlength` | – | – | – | 1100 | – | – |

The recharge works as with grenades: full after `ammo_per_shot / regen_ammo_refill_rate` seconds.

| Tactical | What it does | Recharge, s |
| :-- | :-- | --: |
| Stim | 3.5 s at 1.8 times the speed [script, program] and 3 s of healing at 120 health/s [script]. Details: [Titanfall 2 pilot movement](../../mods/quake-movement/TITANFALL_INTEGRATION.md) | 25, after the 3 s |
| Cloak | 15 s nearly invisible to people, fully to Titans [game's own description] | 20 |
| Phase Shift | 2 s in another space: you can't be hit and can't shoot | 15 |
| Grapple | rope up to 1100 units. Uses "power", at least 50 needed, so a long pull leaves less for the next | – |
| Holo Pilot | sends out a copy that runs on; lives 10 s, 50 health [script]. Two in stock | 12.5 each |
| A-Wall | a shield 84 units in radius, 89 high, 150° wide, 850 health, for 15 s. Your bullets going out do ×1.5 damage [script] | 20 |
| Pulse Blade | see above | 25 |

The grapple itself is already in this repo: [mods/grapple](../../mods/grapple).

## Boosts that act as weapons

- **Amped Weapons:** more damage on both guns. Numbers per gun in [the mods table](titanfall2-weapons-titans-mods.md#magazine-suppressor-and-amped-damage).
- **Smart Pistol:** the gun itself, see [the guns](titanfall2-weapons-guns.md#pistols-and-r-101).
- **Ticks:** two walking bombs. They wake 0.75 s after landing and live 15 s; 200 damage to pilots and 300 to armour, all of it within 200 units, none past 350 [files, script].
- **Pilot and Titan Sentry:** a turret: 14 shots per second, 35 down to 25 damage to people and 120 down to 100 to Titans, between 2100 and 2700 units [files].
- **Hard Cover:** a wall you can shoot from behind. No damage.
- **Arc Trap** (Frontier Defense): shocks within 500 units [script].
