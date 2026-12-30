# Titanfall 2 weapons: how the rest of them work

A study of every pilot weapon that [mods/pilot-guns](../../mods/pilot-guns/PORTING.md) does not have yet: 20 guns, the six grenades, melee and the thrown tactical, with short entries for the other tacticals, boosts, attachments and Titan weapons. It is written so that you can build them without the game at hand. **Built since:** the Smart Pistol and the twelve guns of steps 1 to 5 in section 10 ([PORTING.md, section 12](../../mods/pilot-guns/PORTING.md#12-the-twelve-heavier-guns)), the seven launchers ([PORTING.md, section 13](../../mods/pilot-guns/PORTING.md#13-the-seven-launchers)), flight, bounces, explosions and homing in the [projectile module](../../mods/projectiles/README.md), and the six [grenades](../../mods/grenades/README.md). Melee is not built.

| Document | Holds |
| :-- | :-- |
| this one | names, how the machinery works, what to build and in which order, open questions |
| [the 20 guns](titanfall2-weapons-guns.md) | every number per gun, and what makes each feel the way it does |
| [grenades, melee, tacticals, boosts](titanfall2-weapons-grenades.md) | the same for everything thrown or pressed |
| [attachments and Titan weapons](titanfall2-weapons-titans-mods.md) | tables |

## 1. Where it comes from, and how sure it is

Four labels are used everywhere:

- **files:** a value read from the installed game's weapon settings, multiplayer section applied. Exact.
- **script:** read from the game's own scripts, described in my words. Exact for the numbers; the order of steps is as the script has it.
- **program:** worked out from the compiled program without running it. Each has its own "how sure".
- **guess:** neither. Nothing was filled in from memory or a wiki.

Nothing was compared with the running game. All "feel" remarks follow from the numbers.

**Checked by a script** that reads these finished documents and compares them with the game's files through a second, separate reader: every cell of the number tables (guns, grenades, tacticals, melee, attachments' magazine and damage, recoil springs, Titan weapons), the worked-out values (kill distances, recharge, flight times), 16 numbers quoted from scripts, and 27 numbers in the text. 3682 checks, all correct. **Not covered by it:** the rest of the numbers in the text, and everything labelled program or guess.

Units: 1 unit = 1 inch = 0.0254 m. A pilot has 100 health, walks at 173.5 units/s (4.4 m/s) and sprints at 260 (6.6 m/s) [files].

## 2. Names

Matched through each file's `printname` and the game's English text file.

| Name in game | File | Kind |
| :-- | :-- | :-- |
| R-101 Carbine | `mp_weapon_rspn101_og` | rifle |
| SA-3 Mozambique | `mp_weapon_shotgun_pistol` | pistol |
| Smart Pistol | `mp_weapon_smart_pistol` | pistol |
| Wingman Elite | `mp_weapon_wingman_n` | pistol |
| Spitfire | `mp_weapon_lmg` | light machine gun |
| L-STAR | `mp_weapon_lstar` | light machine gun |
| X-55 Devotion | `mp_weapon_esaw` | light machine gun |
| EVA-8 Auto | `mp_weapon_shotgun` | shotgun |
| Mastiff | `mp_weapon_mastiff` | shotgun |
| Kraber-AP Sniper | `mp_weapon_sniper` | sniper |
| D-2 Double Take | `mp_weapon_doubletake` | sniper |
| Longbow-DMR | `mp_weapon_dmr` | sniper |
| Sidewinder SMR | `mp_weapon_smr` | grenadier |
| EPG-1 | `mp_weapon_epg` | grenadier |
| R-6P Softball | `mp_weapon_softball` | grenadier |
| EM-4 Cold War | `mp_weapon_pulse_lmg` | grenadier |
| Charge Rifle | `mp_weapon_defender` | anti-Titan |
| MGL Mag Launcher | `mp_weapon_mgl` | anti-Titan |
| LG-97 Thunderbolt | `mp_weapon_arc_launcher` | anti-Titan |
| Archer | `mp_weapon_rocket_launcher` | anti-Titan |
| Frag Grenade | `mp_weapon_frag_grenade` | grenade |
| Arc Grenade | `mp_weapon_grenade_emp` | grenade |
| Firestar | `mp_weapon_thermite_grenade` | grenade |
| Gravity Star | `mp_weapon_grenade_gravity` | grenade |
| Electric Smoke Grenade | `mp_weapon_grenade_electric_smoke` | grenade |
| Satchel | `mp_weapon_satchel` | grenade |
| Pulse Blade | `mp_weapon_grenade_sonar` | tactical |

The R-101 sits with the pistols only to keep the tables small. In the files but not in normal multiplayer, and left out: a double-barrelled shotgun, a pilot sword, the arena copies of other guns, singleplayer copies (`sp_weapon_*`), Marvin and turret guns, gunship and drone weapons, and older tests (`arc_blast`, `yh803`, `pathchooser`, `timeshift`).

## 3. The findings that matter most for the feel

1. **Shotguns do not roll dice.** The Mastiff and Mozambique always fire the same pattern, and the EVA-8 gives each target one hit by distance. That is why they feel dependable.
2. **Projectiles are simple.** No drag, a plain parabola, and often much less than normal gravity: a quarter for the Kraber and Wingman Elite, none at all for the EPG-1.
3. **Bolts get fatter as they fly.** They leave thin and grow within about 0.2 s, so far shots are forgiven a little and close ones pass gaps.
4. **A throw takes only your forward speed.** Falling or strafing does not bend it, so a throw in mid-air goes where you look.
5. **Fast throws are made to look flat:** the Firestar and Gravity Star leave 2.5 times faster than a Frag and fall under twice the gravity. A lob for area, a snap for stars.
6. **Blast damage falls to zero** in a straight line, with all-or-nothing cover, and comes on top of a direct hit.
7. **The hit is only half of a weapon.** The Arc Grenade, Gravity Star and Smoke barely hurt at first; they take away turning, position and sight.

## 4. Projectiles

*How sure:* solid, unless marked. All program, except where script is named.

**Launch.** Speed = the number the script passes × `projectile_launch_speed`, which counts as 1 when the file does not set it. The Mastiff and Mozambique pass 3000, and the snipers and Wingman Elite pass `bolt_speed` [script]. Nothing may go faster than 12100 units/s.

**Gravity.** Downward acceleration = 750 units/s² (19.05 m/s²) × the script's gravity value × `projectile_gravity_scale`, both 1 when not set. A product of exactly 0 counts as 1 again, which is probably why the EPG-1 has 0.0001. A bolt without `bolt_gravity_enabled` flies dead straight.

**Path.** Per step: `vz' = vz − a·dt`, height changes by `dt·(vz + vz')/2`, the rest by `dt·v`. That is exact, so you can use the formula of a parabola at any frame rate. There is no drag.

The table is worked out from the rules above and the files, without your own speed:

| Weapon | Speed, units/s (m/s) | Acceleration down, units/s² | Time to 50 m, s | Drop at 50 m, m |
| :-- | --: | --: | --: | --: |
| Mastiff, Mozambique | 3000 (76.2) | 67.5 | 0.66 | 0.37 |
| Wingman Elite | 12000 (304.8) | 187.5 | 0.16 | 0.06 |
| Kraber | 10000 (254.0) | 187.5 | 0.20 | 0.09 |
| Double Take | 10000 (254.0) | 67.5 | 0.20 | 0.03 |
| L-STAR | 3500 (88.9) | 75 | 0.56 | 0.30 |
| Sidewinder | 3300 (83.8) | 0 | 0.60 | 0.00 |
| EPG-1 | 2000 (50.8) | 0 | 0.98 | 0.00 |
| Cold War | 3500 (88.9) | 0 | 0.56 | 0.00 |
| Softball | 2500 (63.5) | 750 | – | – |
| Frag, Arc Grenade, Smoke | 1100 (27.9) | 750 | – | – |
| Firestar, Gravity Star | 2800 (71.1) | 1500 | – | – |
| Pulse Blade | 3500 (88.9) | 1500 | – | – |
| Satchel | 750 (19.1) | 750 | – | – |

0 = dead straight. Two of the zeros need care: the EPG-1 and Cold War set a gravity share (0.0001 and 0.9) but never `bolt_gravity_enabled`, so by the rule above it does nothing. For the Cold War that is surprising, since its script is the one "with drop", and it was not settled; with gravity it would fall at 675 units/s². That a Sidewinder rocket has no gravity is likely, not proven.

**Your own speed,** times `projectile_inherit_owner_velocity_scale` (0 when not set):

- Bolts add your full velocity.
- Grenades add only your horizontal speed towards where you look, never less than 0, along the full look direction.
- Missiles add nothing (likely).

**Hit size of bolts.** `t` counts from the launch for all three times:

| Age | Size |
| :-- | :-- |
| before `bolt_hitsize_grow1_time` | `bolt_hitsize` |
| up to `bolt_hitsize_grow2_time` | `bolt_hitsize_grow1_size`, in one jump |
| up to `bolt_hitsize_growfinal_lerptime` | in a straight line from `bolt_hitsize_grow2_size` to `bolt_hitsize_growfinal_size` |
| later | `bolt_hitsize_growfinal_size` |

If one of the three times is 0, it stays at `bolt_hitsize`. Where the last two times are equal, as on the Mozambique, there is no ramp. Whether the size is a radius or a width is open.

**Homing (Archer).** Each step: new direction = `unit(v + H·60·dt·direction to the target)`, the speed stays. `H` is the homing speed, 125 for the Archer [script].

**Rocket wobble** (`projectile_drift_*`, `projectile_straight_*`): the rocket is steered back to its line within a small radius for the first 1.5 to 2 s, then wanders freely. Likely; the wobble itself was not worked out.

## 5. Grenades in the air

*How sure:* solid, unless marked.

**Throw.** Lift the aim by `projectile_launch_pitch_offset × clamp((pitch + 90) / 90, 0, 1)`, pitch counted from −90 straight up to +90 straight down. So the full 8° when looking level or down, and none straight up. Then speed, your own share and gravity as above. The grenade leaves the hand at a mark inside the throw animation; that moment is in the model and was not read, so use `toss_time` as a stand-in [guess].

**Goes off** at launch + fuse left + `grenade_ignition_time`. Cooking shortens the fuse [script].

**Bounce.** `v` = velocity against the surface, `S` its length, `n` the surface's direction, `d` the speed into the surface.

1. Mirror the velocity at the surface.
2. It **rolls** when the surface faces up at all and `S < 200` units/s or `d < 0.1·S`. Otherwise it **bounces**.
3. Bounce factor `f = shallow + (sharp − shallow)·d/S`: a smooth blend from skimming to head-on, not a threshold. Roll factor `f = roll^dt`.
4. Multiply the part along the surface by `f`, and the part away from it by `f × grenade_bounce_vel_frac_along_normal`.
5. Only from the third contact on, add a random sideways part: up to `grenade_bounce_randomness` of the speed, in any direction across the path. The "extra vertical" part uses the sixth power of a random number and is hardly ever seen.

A Frag thrown straight at a wall therefore comes back with 0.3 × 0.5 = 15% of its speed. That is why it drops at the foot of the wall instead of flying back at you.

**Rest.** Speed under 20 units/s on ground of the level that is nearly flat (`n.z > 0.97`): it stops for good.

Sticking is decided in script, not by the program: on first contact, attach and stop.

## 6. Explosions

*How sure:* solid, unless marked.

- **Damage** = `explosion_damage × (1 − t)`, `t = clamp((distance − inner) / (outer − inner), 0, 1)`. Zero at `explosionradius`. If both radii are equal, everyone inside takes all of it.
- **Distance** is measured to the near side of the body, along the line to its middle. Touching = 0.
- **Cover:** a clear line to the body, or else to the eyes, gives the full amount for that distance. No line, no damage. Some loose objects only take a share away (likely).
- **Direct hit:** the target takes the direct damage *and* the blast, as two hits.
- **Armour:** Titans take `explosion_damage_heavy_armor` instead (likely).
- **Push:** change of velocity = force × (1 − t) / mass, from the centre of the blast to the middle of the target, with no upward bias. Force is `impulse_force_explosions`, or `impulse_force` where that is not set. The same in the air and on the ground. A pilot's speed is capped at 1000 units/s after a push, but never below what it was. For `0.003 s × the change in speed` afterwards you slow down less on the ground, so the push carries. Several pushes within 3 s share a budget (likely, not worked out).
- **Mass:** taken from the pilot's model, not read. The program's fallback is 100. With that, a Frag or Gravity Star pushes by up to 500 units/s, an EPG-1 by 175, a Softball or Cold War by 70 and a Sidewinder by 10 [guess].
- **Yourself:** `projectile_damages_owner` 0 (the default) protects you from direct hits only. The blast seems to treat you like anyone else. No reader for `explosion_damages_owner` was found: open.

What that means for a pilot with 100 health: a Frag kills within 162 units (4.1 m), a Satchel within 146 (3.7 m). The EPG-1's blast alone (90) never does.

## 7. Shotguns

- **EVA-8** [script, falloff from the program]: the half-angle of the cone is half the spread × 1.1, so 4.4°. Each target in sight inside it takes one hit. If its body is not squarely hit, 130 units are added to the distance. Damage: 200 up to 100 units, then `200·100 / distance`: 100 at 200 units, 50 at 400, about 27 just before 750, 10 from there on. **So it kills in one shot up to 200 units, 5 m.** What the left-over bullets do was not traced.
- **Mastiff, Mozambique, Double Take** [script]: direction = forward + up·a·k + right·b·k, with the table in [the guns document](titanfall2-weapons-guns.md) and `k` blended by the aim. The bolts die by age, not by distance. The Double Take's middle bolt has reduced effects, so players see two; no bolt of the other two guns has that.
- **Several instant bullets in one shot** each draw their own direction from the cone.

## 8. Areas and the pull

- **Gravity Star:** the pull adds velocity towards the centre, at most acceleration × dt, and only up to the pull speed. Strength rises in a straight line from 0 at the outer radius to 1 at the inner one. Inside the braking radius speed is cut quickly, by up to 20000 units/s². Projectiles have their own lower limit there, 600 units/s, so they are affected as well. Likely.
- **Firestar and Smoke** are ordinary explosions without a push, repeated every 0.2 s and 0.1 s [script].
- **Arc Grenade:** see [its entry](titanfall2-weapons-grenades.md#arc-grenade). How a slow factor enters the walking speed was not traced.

## 9. Charge, speed-up, waits and locks

*How sure:* solid, unless marked.

- **Charge** fills in a straight line over `charge_time`. After letting go it waits `charge_cooldown_delay`, then empties over `charge_cooldown_time`. What is left counts when you charge again.
- **Speed-up (Devotion):** the *rate* is blended, not the time between shots: `rate = 5 + 10 × time firing / 1.75`. With a cooldown of 0 it starts over after every pause.
- **Bolt action (Kraber):** `rechamber_time` comes on top of `1 / fire_rate`: 0.54 + 1.6 = 2.14 s between shots (likely).
- **Bursts:** `burst_fire_delay` replaces the normal wait after the last shot (likely).
- **Refill (L-STAR):** starts `regen_ammo_refill_start_delay + cooldown_time` = 0.8 s after the last shot, then 9 rounds per second.
- **Lock time** = `min + (max − min) × clamp(distance / search distance, 0, 1)`: far targets take longer, the angle does not matter. A lost target is kept for `smart_ammo_unlock_debounce_time`, 0.15 s when not set.
- **Head hits** count up to `damage_very_far_distance`, or `damage_far_distance` where there is none. For projectiles the script uses `damage_far_distance`.

## 10. What we would need to build

### What was there when this was written

- [mods/pilot-guns](../../mods/pilot-guns/PORTING.md) fires instant single bullets: automatic, semi or burst at one fixed rate, three-step damage, a reload with up to three checkpoints, one aimed cone per gun, recoil springs, swaps.
- The sandbox has its own rifle, sniper and eight-pellet shotgun. All are instant hits with an even random spread, and none has a Titanfall-style pattern or a real bolt-action wait. It has **no** launcher, projectile, grenade or explosion. (Its clay-target launcher only throws targets.)
- The sandbox's physics world can already sweep shapes, and its bots and dummies take damage. That is all a projectile needs from a host.

### Data only

| Gun | What it takes |
| :-- | :-- |
| R-101 | one new data entry. Every field exists |
| Spitfire | one new data entry. Every field exists; the growing hip cone and growing aimed kick are already in the core |
| Smart Pistol | **built since**, with its lock-on: [PORTING.md, section 10](../../mods/pilot-guns/PORTING.md#10-lock-on-smart_lock) |

Each new gun also needs an id and a class in `pilot_guns.h`, since the list of guns is fixed there.

### Small additions to `pilot-guns`

| Addition | Guns it unlocks | Size |
| :-- | :-- | :-- |
| aimed cone per stance (stand, crouch, air) instead of one | Longbow-DMR, Devotion, Charge Rifle | very small |
| fire rate that climbs while you hold | Devotion | small |
| a second wait after a shot (`rechamber_time`) | Kraber | small |
| rounds per shot | Double Take | very small |
| up to five reload checkpoints (three today); shell-by-shell reload with start, loop and end | L-STAR, EVA-8, Kraber, MGL; Mastiff, Softball | medium |
| magazine that refills by itself, and the overheat with its own kick | L-STAR | small |
| charge before the shot: hold until full, or fire by itself | Charge Rifle, Cold War | small |
| several bolts per shot in a fixed pattern | Mozambique, Mastiff, Double Take | small |
| "cone blast": one hit per target, by distance | EVA-8 | small, but the host must find everyone in the cone |
| damage to armour as a second number | all, if there is ever something armoured to shoot | small |

### New shared module: projectiles and explosions

Thirteen of the 20 guns and all grenades need one thing the repo lacks. I suggest one plain-C module, separate from `pilot-guns`, with no idea of guns or grenades:

- **Motion:** position, speed, gravity share, lifetime, hit size that grows with time, bounce, roll, stick. The host does the sweep and hands back the surface.
- **Explosion:** damage by distance (inner and outer radius), the push, and the rule for cover. The host lists who is near and answers "is this point in the open".
- **Events:** hit, stuck, bounced, exploded, tick of a lasting area.

`pg_shot` would then carry a projectile description, or nothing for an instant bullet. Homing, the MGL's magnet and the Thunderbolt's zaps are extra forces and ticks on top and can wait.

### Grenades as their own module

Yes, separate: `mods/grenades`, built on the projectile module. They share no state with the guns: they have their own button, their own timing (pin, cook, throw), a recharging tank instead of a magazine, and lasting effects. A project may well want grenades without these guns. The Gravity Star's pull and the shock's slow-down act on the player's movement, so the module should *report* a pull and a slow factor and leave it to the host, for example [quake-movement](../../mods/quake-movement), to apply them.

### Suggested order

Each step can be played by itself.

1. **R-101, Spitfire, Longbow-DMR.** Data, plus the aimed cone per stance. Proves the core stretches to machine guns and snipers.
2. **Devotion, Charge Rifle.** Speed-up and charge. Still instant bullets.
3. **EVA-8.** The cone blast. The first shotgun, no projectiles needed.
4. **Projectile module, with Wingman Elite and Kraber.** Two simple fast bolts to get motion, lead and drop right. Add the Kraber's bolt wait and the checkpoints here.
5. **Mozambique, Mastiff, Double Take, L-STAR.** Fixed patterns and bolts with a short life.
6. **Explosions, with EPG-1 and Softball.** Splash, push on yourself, sticking. Then Sidewinder and Cold War, which add little new.
7. **Grenades module: Frag first,** then Arc Grenade and Satchel, then Firestar and Smoke (areas), then the Gravity Star (pull).
8. **Later, if wanted:** Archer (its lock-on can use `smart_lock`), MGL, Thunderbolt. They only make sense with armoured targets or many bots.

Melee is a movement ability more than a weapon. The lunge fits better next to the grapple and wall-running than in either of these modules.

## 11. Check of the first eleven guns

All 1088 numbers in `pilot_guns_data.c` were compared with the game's files by a script. Nothing was changed. One thing was wrong and is fixed since, one is confirmed and one was left out on purpose:

- **Mistake, small, fixed:** the RE-45, B3 Wingman and G2A5 have a **second checkpoint in the normal reload** that the core did not have. The files set `reload_time_late2` to 0.65, 0.6 and 0.59; the core had 0. Breaking off such a reload late and starting again took longer than in the game: 0.35 s on the RE-45, 1.15 on the Wingman, 0.57 on the G2A5. The RE-45 and G2A5 also have a third one in the empty reload (0.74 and 0.84). The core now has all of them.
- **Confirmed:** [PORTING.md](../../mods/pilot-guns/PORTING.md) calls the range of head hits a guess. The program does what the core does: it uses the last falloff distance.
- **Left out on purpose, for when armour matters:**

| Gun | `damage_near_value_titanarmor` | `damage_far_value_titanarmor` | Near / far distance, units |
| :-- | --: | --: | :-- |
| CAR | 70 | 35 | 1000 / 1500 |
| Alternator | 100 | 60 | 1000 / 1500 |
| R-97 | 65 | 35 | 1000 / 1500 |
| Volt | 90 | 60 | 1000 / 1500 |
| RE-45 Auto | 60 | 30 | 750 / 1000 |
| Hammond P2016 | 100 | 70 | 750 / 1000 |
| B3 Wingman | 250 | 200 | 1000 / 1500 |
| R-201 | 70 | 50 | 1500 / 2000 |
| V-47 Flatline | 100 | 80 | 1500 / 2000 |
| Hemlok BF-R | 75 | 45 | 1500 / 2000 |
| G2A5 | 140 | 110 | 1500 / 2000 |

The other differences are not mistakes: values the files leave out, where the core has the program's default, and three random widths with a minus sign, which means nothing for a random number on either side.

## 12. Open questions

- **How it all looks and plays in the running game.** Nothing was compared.
- The pilot's mass, so how hard explosions really push. Tune it by hand.
- Bolt hit size: radius or width.
- The exact moment a grenade leaves the hand, and when the game picks the underhand throw.
- Whether your own explosions and smoke hurt you in every case.
- Whether the Cold War's bolts drop (section 4).
- How the Cold War joins its charge and its burst. (How the Smart Pistol spreads its shots is answered: all of the first target's, then the next one's.)
- How much faster Quick Swap is.
- The multiplayer server's smoke script is not part of the installed game; the singleplayer copy was used.

## Credits

- KaboWabo/Kabosune (me :3)
- AI assistance: Claude Opus 5.6
- Values: Titanfall 2 by Respawn Entertainment. This is a fan project with no connection to Respawn or EA. No game code or assets are in this repo.
