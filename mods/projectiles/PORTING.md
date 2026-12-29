# Porting Guide: Projectiles (`projectile`)

You are porting projectile flight into **[GAME]** (**[ENGINE]**). Read [docs/PORTING_CONVENTIONS.md](../../docs/PORTING_CONVENTIONS.md) first. `sandbox/src/sandbox_bolts.cpp` is a complete adapter.

## 1. What the core does, and what stays yours

| Core (`core/`, pure C11) | [GAME] adapter |
| :--- | :--- |
| Position, speed, age and distance at any moment | The list of flying projectiles, their owner and look |
| Cutting the path into straight pieces and asking about each | The sweep: a ray or a thick ray against world and bodies |
| Stopping exactly at the hit or the end of the lifetime | Damage, sounds, marks |

## 2. Bindings to find first

1. A hook once per frame with the real frame time.
2. A ray cast against the world.
3. A thick ray (sphere or capsule cast) against bodies, or a ray against enlarged bodies.
4. The gravity vector and the length unit. The core takes any unit, if speed, gravity, size and world agree.

## 3. Launch and step

```c
prj_desc d = {0};
d.speed = 254.0f;                 /* m/s */
d.accel[2] = -4.76f;              /* gravity, this projectile's share */
d.life_sec = 0;                   /* no limit */
d.size[0] = 0.05f;                /* full width; grow_sec all 0 = constant */

prj_state st;
prj_launch(&d, muzzle, dir, owner_velocity, &st);   /* 0 = bad numbers, nothing launched */

static int sweep(void *user, const prj_sweep *s, float *hit_at) {
    /* anything between s->from and s->to? radius s->radius. Write the distance along the piece. */
}
int ev = prj_step(&d, &st, dt, sweep, game);
if (ev & PRJ_EV_HIT)     { /* st.pos, st.vel, st.travelled are those of the hit */ }
if (ev & PRJ_EV_EXPIRED) { /* time is up */ }
```

- **A shot in the middle of a frame:** launch it, then step it by what is left of the frame.
- **Remember what you hit** inside the sweep, through `user`. The core only wants the distance.
- **Sweep the world thin and bodies thick.** First the thin ray against everything, then bodies enlarged by `radius` up to the wall. A thick test against walls catches on doorways.
- **Moving targets** are tested where they are in this frame. At 60 fps that is a few centimetres.
- **Keep the owner out** of the sweep, at least for the first piece.

## 4. Limits

A frame longer than `PRJ_MAX_DT` (0.25 s) is cut to it. A piece is at most 1/60 s: the curve between two pieces is a straight line, less than 0.4 mm off with normal gravity. There is no air resistance.

`max_speed` limits the launch speed with the owner's part added. `inherit` is that part.

## 5. Check your port

1. Fire at a wall 100 m away at 30 and 144 fps: the same height, the same time.
2. Fire the fastest projectile through a 1 cm thick wall at 30 fps: it stops every time.
3. Drop after `t` seconds is `0.5 * accel * t * t`: 0.37 m for the values above at 100 m.
4. Fire past the edge of a body with a large size: it counts, and a wall beside the body does not stop it.

## Credits

- KaboWabo/Kabosune (me :3)
- AI assistance: Claude Opus 5.6
