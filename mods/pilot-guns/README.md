# pilot-guns

The gunplay of 31 Titanfall 2 pilot weapons in plain C11, for any engine: when each shot leaves, where it goes, how the view kicks, how the gun reloads, charges, speeds up or overheats, and how much a hit hurts. The host keeps the camera, the ray casts, models and sound.

## The guns

| Class | Guns |
| :--- | :--- |
| SMGs | CAR, Alternator, R-97, Volt |
| Pistols | RE-45 Auto, Hammond P2016, B3 Wingman, Smart Pistol, Wingman Elite, Mozambique |
| Rifles | R-201, V-47 Flatline, Hemlok BF-R, G2A5, R-101 |
| Machine guns | Spitfire, Devotion, L-STAR |
| Shotguns | EVA-8, Mastiff |
| Snipers | Longbow-DMR, Charge Rifle, Kraber, Double Take |
| Launchers | EPG-1, Softball, Sidewinder, Cold War, MGL, Thunderbolt, Archer |

## What it does

- **The same at any frame rate.** Every shot gets its exact time inside the frame. 30 and 240 fps fire the same string.
- **Recoil on springs,** split between camera and gun, with its own direction and rhythm per gun.
- **Cones** by stance, from the hip and aimed.
- **Ways to fire:** automatic, single, bursts, a rate that climbs while you hold, a charge you let go of, a bolt to work.
- **Several bolts in a fixed pattern,** or one blast that hits everyone in a cone once.
- **Reloads** with checkpoints that survive a swap, shell by shell, or a magazine that cools down by itself and overheats.
- **Launchers:** the numbers of their blasts, fuses, bounces, homing and damage to armour, and firing only when aimed or locked on.
- **Unlimited ammo** as one input: nothing runs out, reloads or overheats, and every other wait stays.
- **Settings:** a ready list with safe ranges for a menu (`pg_tune`).
- **Lock-on** for the Smart Pistol and the Archer (`smart_lock`), usable by other weapons.

Six guns shoot bolts that take time and drop, and the launchers shoot shells. The module says where they start and how they fly; [`projectiles`](../projectiles/README.md) or your own code moves them. [`aim-assist`](../aim-assist/README.md) works with every gun.

## Files

- `core/pilot_guns.h`, `pilot_guns.c`, `pilot_guns_data.c`: the module and its numbers
- `core/smart_lock.h`, `smart_lock.c`: lock-on, optional
- `core/pg_tune.h`, `pg_tune.c`: settings list, optional
- `core/test_*.c`: the tests
- [PORTING.md](PORTING.md): how to connect it, every value with its source, and what is still a guess

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/pilot-guns/core/pilot_guns.c mods/pilot-guns/core/pilot_guns_data.c mods/pilot-guns/core/test_pilot_guns.c -lm -o test_pilot_guns && ./test_pilot_guns
gcc -std=c11 -O2 -Wall -Wextra -Werror -Imods/projectiles/core mods/pilot-guns/core/pilot_guns.c mods/pilot-guns/core/pilot_guns_data.c mods/projectiles/core/projectile.c mods/pilot-guns/core/test_heavy_guns.c -lm -o test_heavy_guns && ./test_heavy_guns
```

It holds tuning numbers and original code. No models, sounds, scripts or code from the game.

## Credits

- KaboWabo/Kabosune (me :3)
- AI assistance: Claude Opus 5.6
- Tuning values: Titanfall 2 by Respawn Entertainment. This is a fan project with no connection to Respawn or EA.
