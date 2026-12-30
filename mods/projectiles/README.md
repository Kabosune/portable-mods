# projectiles

Flight of small fast projectiles in plain C11: bolts, pellets, arrows, thrown things. It knows nothing about guns, targets or worlds. You describe a projectile, launch it, and give it a function that answers "is anything between these two points?".

## What it does

- **The same path at any frame rate.** Speed, gravity and lifetime are solved exactly, not added up frame by frame.
- **Nothing is skipped.** The whole path is swept end to end, however fast the projectile is.
- **Gravity** as a vector, so any axis can be up, and each projectile can have its own share.
- **Lifetime,** and a **hit size** that changes with age: thin at the muzzle, wider later.
- **Events:** it hit something, or its time was up. It stops at that exact point, with position, speed, age and distance flown.

Two more files build on that, both optional:

- **`thrown`:** things that bounce, roll, come to rest, stick, burn a fuse or bend towards a magnet.
- **`blast`:** damage by an inner and an outer radius, cover that blocks all or nothing, push, damage that repeats in an area, and a pull towards a point.

**Homing** is in the flight itself: a rocket turns towards its target at a fixed rate and speeds up. The host lists who is near and answers whether the way is clear.

## Files

- `core/projectile.h`, `core/projectile.c`: the module
- `core/thrown.h`, `thrown.c`: bouncing, rolling and sticking, optional
- `core/blast.h`, `blast.c`: explosions, areas and pulls, optional
- `core/test_*.c`: the tests
- [PORTING.md](PORTING.md): how to connect it

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/projectiles/core/projectile.c mods/projectiles/core/test_projectile.c -lm -o test_projectile && ./test_projectile
```

## Credits

- KaboWabo/Kabosune (me :3)
- AI assistance: Claude Opus 5.6
