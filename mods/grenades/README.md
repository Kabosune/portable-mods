# grenades

The six pilot grenades of Titanfall 2 in plain C11, for any engine: how long the pin and the throw take, how it flies, bounces and sticks, what goes off when, and how grenades come back. The host keeps the camera, the ray casts, health, movement, pictures and sound.

| Grenade | What it does |
| :--- | :--- |
| Frag Grenade | Bounces and rolls. The fuse burns while you hold it, so you can cook it |
| Arc Grenade | Goes off after a touch. A weak blast that slows turning and walking for a moment |
| Firestar | Sticks to walls, floors and people, and burns there |
| Gravity Star | Sticks, rises, pulls everyone in, then goes off |
| Electric Smoke | A cloud that hurts and hides |
| Satchel | Sticks and waits. Throw several, then set them off, one after the other |

## What it does

- **The same at any frame rate.** A throw starts at its exact time inside the frame. Fire and smoke deal the same number of hits at 30 and 240 fps.
- **The hand:** pin, hold, cook, throw, carried grenades and their recharge, or unlimited ones.
- **Reports, not effects.** Each step tells the host: deal this blast here, this many hits of fire, pull like this, block sight this far, shock this strongly.
- **Settings:** a ready list with safe ranges for a menu (`gn_tune`).

It builds on [`projectiles`](../projectiles/README.md) for flight, bounces and blasts.

## Files

- `core/grenades.h`, `grenades.c`: the module and its numbers
- `core/gn_tune.h`, `gn_tune.c`: settings list, optional
- `core/test_grenades.c`: the tests
- [PORTING.md](PORTING.md): how to connect it, every value with its source, and what is still a guess

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror -Imods/projectiles/core -Imods/grenades/core mods/grenades/core/*.c mods/projectiles/core/blast.c mods/projectiles/core/thrown.c mods/projectiles/core/projectile.c -lm -o test_grenades && ./test_grenades
```

It holds tuning numbers and original code. No models, sounds, scripts or code from the game.

## Credits

- KaboWabo/Kabosune (me :3)
- AI assistance: Claude Opus 5.6
- Tuning values: Titanfall 2 by Respawn Entertainment. This is a fan project with no connection to Respawn or EA.
