# Porting Guide: Grenades (`grenades`)

You are porting six grenades into **[GAME]** (**[ENGINE]**). Read [docs/PORTING_CONVENTIONS.md](../../docs/PORTING_CONVENTIONS.md) first, then the [projectiles guide](../projectiles/PORTING.md): flight, bounces, blasts and pulls come from there. `sandbox/src/sandbox_nades.cpp` is a complete adapter.

## 1. What the core does, and what stays yours

| Core (`core/`, pure C11) | [GAME] adapter |
| :--- | :--- |
| Pin, holding, cooking, throw time, how many are left, recharge | The button, the arm, putting the gun away |
| Flight, bounces, sticking, fuses | What is in the way (`prj_touch_fn`), moving a stuck one with its target |
| When a blast, a hit of fire, a pull or a shock is due, and how strong | Who is near, cover, health, velocity |
| How far smoke hides | Sight checks of bots, lock-on and aim assist |

## 2. Units

Data in `gn_type` keeps the units it was tuned in, marked `_u` (1 unit = 0.0254 m), `_sec`, `_deg`. Everything in a `gn_report` is **meters, seconds, m/s**. Z is up.

## 3. The hand, once per frame

```c
gn_hand hand;  gn_hand_init(&hand, NULL);        /* NULL = the module's numbers, or GN_COUNT changed copies */
hand.kind = GN_FRAG;
gn_hand_input in = {.dt_sec = dt, .held = button, .pressed = button_went_down, .stop = dead || in_menu};
gn_hand_output out;
gn_hand_step(&hand, NULL, &in, &out);
if (out.events & GN_HEV_THROW) {
    gn_live g;
    gn_throw(gn_get(hand.kind), hand.kind, eye, aim, velocity, out.fuse_left_sec, seed, &g);
    /* then step it by out.left_in_frame_sec at once: it left in the middle of the frame */
}
```

- While `hand.phase` is not `GN_READY` the other hand's gun should not fire.
- `out.cook_frac` is for the display. Held too long, the grenade is thrown by itself (`GN_HEV_FORCED`), and a frag then goes off in the hand.
- `stop` puts a pulled one back and uses nothing up.
- **Unlimited ammo:** set `in.unlimited`. All grenades are there again at once and a throw takes none away. Pin, cooking and throw time stay. It can change at any time, also with a grenade in the hand. `pg_input.unlimited` in [`pilot-guns`](../pilot-guns/PORTING.md) is the same for guns, so one switch can drive both.

## 4. Each one in the world, once per frame

```c
gn_report r;
gn_step(gn_get(g.kind), &g, dt, touch, game, &r);
```

`touch` answers what lies on a piece of the way. Its `action` says what was met: `GN_ON_WORLD`, `GN_ON_PERSON` or `GN_ON_ARMOUR`. The module decides whether that bounces, sticks or goes off.

| In the report | Do this |
| :--- | :--- |
| `GN_EV_BLAST` | `prj_blast_body(&r.blast, r.at, ...)` for everyone near: damage and push |
| `GN_EV_TICK` | Deal `r.blast` `r.ticks` times. The first hit of all counts `first_scale` |
| `GN_EV_SHOCK` | `gn_shock_at()` by distance, then `gn_shock_strength()` each frame: slow turning and walking by that share |
| `pulling` | `prj_pull_step(&r.pull, r.pull_at, ...)` on the velocity of everyone near, in your movement's own steps |
| `smoking` | Nothing sees through a ball of `smoke_m` around `at` |
| `GN_EV_STUCK` | Remember the target and its offset. Write `g.t.st.pos` each frame as the target moves; when it is gone, call `prj_let_go(&g.t)` |
| `GN_EV_GONE` | Remove it |

- **Satchels** wait for `gn_set_off()`, which takes all of them and spaces the blasts out. Limit how many may lie around.
- **Direct hits** are yours to deal: `hit_damage` once, at the first person touched.
- **Clean up** all of them at a teleport, death, round end or map change. A push or pull that was not used yet must go, too.

## 5. The numbers

| | Frag | Arc | Firestar | Gravity Star | Smoke | Satchel |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| Pin / throw, s | 0.35 / 0.33 | 0.30 / 0.33 | 0.25 / 0.35 | 0.25 / 0.35 | 0.30 / 0.20 | 0.20 / 0.25 |
| Carried, seconds for one more | 2, 15 | 1, 12.5 | 1, 22.2 | 1, 18.2 | 1, 18.2 | 2, 20 |
| Speed, units/s; aimed higher by | 1100, 8° | 1100, 8° | 2800, 0° | 2800, 0° | 1100, 8° | 750, 8° |
| Gravity | ×1 | ×1 | ×2 | ×2 | ×1 | ×1 |
| Goes off | 3.25 s after the pin | 0.75 s after contact | burns 6 s | 2.9 s after sticking | 1 to 5 s after contact | when told |
| Direct hit | 10 | – | 15 | 75 | – | – |
| Damage | 200 | 40 | 30 every 0.2 s | 25 | 15 every 0.1 s | 125 |
| Full up to / none from, units | 5 / 320 | 75 / 350 | 5 / 120 | 160 / 160 | 50 / 210 | 120 / 250 |
| Damage to armour | 800 | 400 | 60 | 800 | 80 | 2200 |

The Arc Grenade takes up to 35% of the turning speed and 50% of the walking speed, for 1.5 to 2.5 s by distance.

## 6. How sure is it?

| What | How sure |
| :--- | :--- |
| Damage, radii, fuses, speeds, bounce values, recharge | files |
| Times of fire, smoke and pull, the order of the Gravity Star's phases, satchels one after the other | script |
| How a bounce, a roll and a blast are worked out | program |
| The Satchel's pin and throw times: its own are not usable, these are set by feel | guess |
| The hand opens at the end of the throw time | guess |
| Size while flying, 2 to 6 units | guess |
| Smoke hides within 180 units, growing at the start | guess |
| How far a blast throws a pilot: the force is from the files, the pilot's mass (100) is not known | guess |
| People caught by the Gravity Star hang about 90 units from its middle, because it brakes harder there than it pulls | follows from the numbers, not compared |

Nothing was compared with the running game. More in [docs/research](../../docs/research/titanfall2-weapons-grenades.md).

**Left out:** picking satchels up again, shooting grenades in flight (`gn_damage()` is there for satchels), Titans' own reactions.

## 7. Settings (`gn_tune`)

`gn_tune.h` is a ready list like `pg_tune.h`: key, label, unit, help, range. `gnt_apply()` writes a changed copy; the module's numbers stay. `gnt_has()` says which settings a grenade has, `gnt_label()` what it is called there. Save only what differs, under `key`.

Blast damage, radius, inner radius, push, direct hit, damage to armour, fuse, cooking, duration, time between hits, start, sight, pull strength and radius, shock time and slowdown, satchel spacing, speed, gravity, upward aim, stickiness, bounce, throw time, carried, recharge.

## 8. Check your port

1. Throw a frag level from 1.5 m at 30 and 144 fps: the same place, the same time.
2. Cook a frag for 2.5 s and throw: it goes off about 0.4 s after leaving the hand.
3. Stand in fire for its whole life at 30 and 240 fps: the same damage.
4. Throw every grenade at a wall 1 cm thick at 30 fps: nothing gets through, and nobody behind it is hurt.
5. Throw three satchels at different places and set them off: three blasts, a quarter second apart.
6. Switch unlimited on and off while cooking: the throw still happens, and nothing sticks.

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror -Imods/projectiles/core -Imods/grenades/core mods/grenades/core/*.c mods/projectiles/core/blast.c mods/projectiles/core/thrown.c mods/projectiles/core/projectile.c -lm -o test_grenades && ./test_grenades
```

## Credits

- KaboWabo/Kabosune (me :3)
- AI assistance: Claude Opus 5.6
- Tuning values: Titanfall 2 by Respawn Entertainment. This is a fan project with no connection to Respawn or EA.
