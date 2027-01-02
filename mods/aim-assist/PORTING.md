# Porting Guide: Aim Assist (`aim_assist`)

Aim assist after Titanfall 2's multiplayer for a controller's stick, with our own rules for touch, mouse, trackpad and gyro. You are porting it into **[GAME]** (**[ENGINE]**). Read [docs/PORTING_CONVENTIONS.md](../../docs/PORTING_CONVENTIONS.md) and the [README](README.md) first. The module holds tuning numbers and original code, nothing from the game.

## 1. Bindings to find first

1. A hook once per rendered frame, after the look stick's curve and sensitivity and before the camera turns.
2. Each look device's turn for this frame in degrees, apart from the others: the look stick, touch, mouse, trackpad and gyro. Leave out what the game does not have.
3. Every enemy: middle and size of the collision box, velocity, chest and head. The ids must stay the same from frame to frame.
4. A ray test against the world.
5. Whether the player aims, the zoom from 0 to 1 (straight in time, before any easing) and the current vertical field of view.
6. The player's eye, velocity, and on ground, airborne or wall running.

## 2. Per frame

```c
asst_cfg cfg;  asst_defaults(&cfg, 0.0254f);   /* an inch in your unit: 0.0254 for meters, 1 for Source units */
cfg.strength = setting_on ? setting_strength : 0;
cfg.device_strength[ASST_MOUSE] = mouse_switch_on ? asst_device_usual(ASST_MOUSE) : 0;   /* the same for every device */
asst_state st; asst_reset(&st);                /* also after a teleport or respawn */

asst_input in = {0};                           /* fill it as aim_assist.h says */
asst_step(&cfg, &st, &in, targets, count, &out);

look_from_stick = out.stick_deg;               /* in place of the old one */
look_from_mouse = out.pointer_deg[ASST_MOUSE]; /* and so on for every asst_device */
camera_yaw   += out.turn_deg[0];               /* + right; follow and pull */
camera_pitch += out.turn_deg[1];               /* + up */
```

- **`forward` is where shots go**: with recoil, without spread. `view_pitch_deg` is the look angle without recoil.
- **`center` and `radius`** come from the collision box: the middle, and half of its diagonal. The game's standing pilot is 32 × 32 × 72 units: 42.5 units, or 1.08 m. Crouched it is 47 high: 32.6 units.
- **`visible`** means enemy, drawn, and a clear line from the eye to `center`. The module does not check walls itself.
- **`aiming`** turns on when the zoom starts to come in and off when it starts to go out. Do not derive it from the zoom fraction.
- **`pointer[device]`** is for touch, mouse, trackpad and gyro. `deg` is the turn after sensitivity, acceleration and zoom. `move` is how far the player pushes any move control. `held` means a finger that looks around or pushes the touch move stick, or one on the trackpad; leave it 0 for mouse and gyro. Set `turning` while the turn is not aiming, such as edge turning.
- **`pointer_counts`** is movement in mouse counts of every device *without* assist, by `asst_device_on`. It pauses the stick's assist. Turn degrees into counts with a normal sensitivity. A device with assist must not be counted.
- Set `blocked` in menus, while dead, and with weapons that should have no assist.
- Extra turn speed at full stick should be off while `out.target >= 0`. The game does the same.

## 3. With other aim mods

- **Stick curves and Look Acceleration** (`weighty-aim`): run them first, then the assist. Hold Look Acceleration off while there is a target.
- **Zoom sensitivity** (`zoom-sens`): scale the stick first, then the assist.
- **A loose reticle** (`free-aim`): give it `stick_deg`, and add `turn_deg` straight to the camera afterwards. The follow would otherwise push the reticle to its edge, away from the target. The test line is the reticle, not the middle of the screen.
- **Flick Stick:** never passes through here. Count its turn as pointer movement, and set the stick's `device_strength` to 0 while it is on.
- **Gyro without assist:** count it as pointer movement too. In the sandbox a quick gyro move (more than about 36° per second) therefore switches the stick's assist off for 2 s, as a mouse would. Touch does not wait for that.
- **Touch acceleration:** run it first. Let it start no earlier than the assist has faded: in the sandbox acceleration starts at 210° per second, and the assist is gone at 225°.

## 4. The values

*Files* = the game's settings and weapon files. *Program* = read from the installed game's own program without running it, and written down as a plain description that the core was then written from. *Guess* = neither.

| What | Value | Source |
| :--- | :--- | :--- |
| Which input | look stick only; off for 2 s after a mouse movement of more than 10 counts in one step, and until the stick is used again | program |
| Slowdown area | the aim passes within 0.6 radii of the middle, or of a point 0.4 radii above or below it | program |
| Slowdown | ×0.65, flat; full until 0.1 s after leaving, gone at 0.2 s | program |
| Follow area | 1 radius; up to 1.5 for targets that cross at 2 to 6 radii per second; ×1.1 for the target already held | program |
| Follow | 0.6 of the target's motion around you; needs the look stick past 0.03, the other stick past 0.1, or being in the air | program; that the "other stick" is the move stick: likely |
| Letting go | by the cosine between stick and target motion, from 50° per second of sideways speed at the hip and 30° aimed; only with the target ahead of the aim, moving within 20° of level, at least 5% of the screen in radius | program; that the 5% are of the height: likely |
| Range at the hip | the target's radius looks at least 1.465° big (42 m for a standing pilot); no limit when aimed | program |
| Too close | radius above 23.5° on the ground, 15° in the air, 10° on a wall | program |
| Steep views | nothing above 50° up; follow fades from 60° to 65° down, nothing below | program |
| View limit | target within 30° of the view | program |
| Pull | from 4 chest radii to 1 (precise) or 3 to 1.5 (broad), at most 7°, eased over the zoom, again after 0.6 s; none when already on the chest or head | program; the two classes per weapon: files |
| Pull runs over | zoom 0.2 to 1; 0.05 to 1 for CAR, Alternator, R-97 and Volt; 0.2 to 0.6 for the Spitfire, 0.2 to 0.7 for the Devotion | files |
| Broad pull | CAR, Alternator, R-97, Volt, Smart Pistol, EVA-8, Mastiff, Mozambique. Precise: RE-45, P2016, Wingman, R-201, Flatline, Hemlok, G2A5, R-101, Spitfire, Devotion, Wingman Elite, Double Take, L-STAR | files |
| Longbow, Kraber, Charge Rifle | their files name no class; the sandbox uses the precise one | guess |
| Off in the game | for Longbow, Kraber and Double Take, and for the Charge Rifle, MGL, Thunderbolt and Archer against pilots. The sandbox follows that for the stick, with a switch to turn it on; the other devices keep theirs | files |
| Chest and head | radius 11 and 13 units | program |
| Target choice | keep the held one; else slowdown area, follow area, pull only; the nearest within each | program |

"Program" means static reading. **Nothing was compared with the running game.** Singleplayer uses other numbers, which are not here.

**Added here, not in the game:**

- The overall strength between 0 and 10 (1 by default).
- Frames are walked in pieces of at most 1/240 s, so 30 and 240 fps agree. The game works once per frame.
- The mouse test counts over a 60th of a second, for the same reason.

**Our own design, not in the game** (chosen with simulated swipes, a guess until people have played it):

| What | Value |
| :--- | :--- |
| Assist for touch, mouse, trackpad and gyro at all | the game has none of it |
| Strengths | touch 0.8, trackpad 0.8, mouse 0.5, gyro 0.5; only touch is on in `asst_defaults` |
| Flicks | full assist up to 1 screen height per second, none from 3 (75° and 225° per second at a vertical view of 75°); a flick must slow down on a target before that slows it |
| Speed | smoothed over 0.025 s, because mice and screens report less often than frames are drawn |
| Follow | touch and trackpad while `held`, any of them while moving faster than 2° per second or while the player pushes a move control |

**Still open:**

- One small extra camera term in the aim direction, not identified.
- Whether cloaked pilots or smoke block the assist.
- Whether anything else, such as bigger hit areas for controllers, exists. None was found, but the search was not complete.
- The game's other stick curves. Only the default one, squared, is built (section 6).

## 5. Check your port

1. Turn slowly across a standing target: the view slows on the body and is free again 0.2 s after.
2. Stand still, hands off, while a target runs past: the view does not move.
3. Walk sideways past a standing target: the view turns towards it, a bit less than needed.
4. Aim down sights 3° beside a target 12.7 m (500 units) away: a rifle ends 0.75° beside it. Start at 6°: nothing happens.
5. Do the same with a wall in between: nothing.
6. Move the mouse on a target with its assist off: no slowdown at all, and the stick has none for 2 s.
7. With touch: swipe slowly across a target, then flick across it. The first turns less than without assist, the second exactly as much. Rest the finger on a target that runs past: the view follows about half of it. Lift the finger: the view stands still.
8. Repeat 1, 4 and 7 at 30 and 144 fps.

## 6. Stick speeds (`look_stick`)

The assist was tuned for the game's own turn speeds. `look_stick.h` has them, separate and optional, in place of [GAME]'s stick curve.

```c
ls_cfg ls;  ls_defaults(&ls);                 /* level 2 of 0 to 6 = the game's default */
ls_step(&ls, &ls_st, x, y, dt, aiming, out.target >= 0, base, extra);
/* base  * zoom scale: into asst_input as the stick's turn */
/* extra * zoom scale: straight to the camera. The slowdown must not touch it */
cfg.cutoff_hip_deg = ls_speed_of(ls.level, 0)->cutoff_deg;   /* the same row of the game's table */
cfg.cutoff_aim_deg = ls_speed_of(ls.level, 1)->cutoff_deg;
```

| What | Value | Source |
| :--- | :--- | :--- |
| Full push, default level | 160° / 120° per second at the hip, 110° / 75° aimed (yaw / pitch) | files |
| Extra at a full push | at the hip +220° yaw over 0.33 s; aimed +30° / +30° after 0.25 s over 1 s; none while the assist has a target | files, program |
| Curve | push squared, after a round deadzone of 0.075 | program |
| Counts as a full push | from 0.98 | our choice; the game uses 0.96 to 0.99 by controller |

It replaces other stick curves and Look Acceleration, so do not run it together with `weighty-aim`'s stick part. The sandbox has it as an option, off by default. The game's eighth level is left out because it switches the assist off.

## 7. Player settings

`asst_info`, `asst_get` and `asst_set` are a list for a settings page, straight on an `asst_cfg`. The three part strengths multiply with the overall `strength` (0 to 10) and with `device_strength[device]` (0 to 1), which are not in the list. All ranges are safe at 30 to 240 fps and while a target is held. The other fields of `asst_cfg` have no tested range.

| Key | Setting | Range |
| :--- | :--- | :--- |
| `slow` | Slowdown | 0 to 2 x |
| `follow` | Follow | 0 to 1.65 x |
| `pull` | Pull When Aiming | 0 to 2 x |
| `hip_range` | Range From the Hip | 5 to 200 m |
| `area` | Area Size | 0.25 to 3 x |
| `slow_hold` | Slowdown Stays For | 0 to 1 s |
| `slow_end` | Slowdown Gone After | 0 to 2 s |
| `pull_near_precise` | Pull Ends At (rifles, pistols) | 0.1 to 4 x |
| `pull_far_precise` | Pull Starts At (rifles, pistols) | 0.1 to 12 x |
| `pull_near_broad` | Pull Ends At (SMGs, Smart Pistol) | 0.1 to 4 x |
| `pull_far_broad` | Pull Starts At (SMGs, Smart Pistol) | 0.1 to 12 x |
| `pull_limit` | Widest Pull | 0.5 to 30 deg |
| `pull_again` | Pull Again After | 0 to 3 s |
| `pointer_off` | Stick Off After Other Device | 0.1 to 10 s |
| `flick` | Flicks Are Free From (touch, mouse, trackpad, gyro) | 1 to 12 screens/s |

## Credits

- KaboWabo/Kabosune (me :3)
- AI assistance: Claude Opus 5.6
