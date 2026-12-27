# Maneuver Gear

Two hooks on cables, one from each hip, a winch and a bottle of gas. Fly between buildings, pop up with a tap, and carry your speed along the floor from jump to jump.

- **Two real cables:** each side fires, holds, reels and lets go on its own. Letting go keeps your speed.
- **Tap boost:** tap a hook instead of holding it, and it throws you upward, and forward if you move toward where you look.
- **Rush:** land fast and you skid. Jump in time and you keep all of it, as often as you like.
- **Edge launch:** let go in front of a wall and you fly over its top.
- **Release tricks:** letting go shows a trick that fits the place in the arc.
- **Easy wall kick:** jump close to a wall and you kick off it, without having to touch it.
- **Towing:** hook a moving vehicle and skid along behind it.
- **Flow score:** chain different moves at speed for a combo that fades when you slow down.
- **Training machines:** standing dummies, moving carts, a chase by car and tall walkers to bring down with a slash, against the clock.
- **Cinematic camera:** it falls back with speed, leans into turns and widens the view.
- **Clear aim:** a mark per side shows where that hook would land.
- **Pure C11:** no engine or OS code. You supply raycasts, input, delta time and player state; you get movement and events back.

The original, without the tap boost, rush, edge launch, easy wall kick, towing and camera, is kept as [Maneuver Gear Classic](../maneuver-gear-classic/README.md).

## Try it

Run the [sandbox](../../sandbox/README.md) and press `M`, or start it with `--mode gear`. In the browser add `?mode=gear` to the address, or tap Menu, then Play Maneuver Gear.

| Action | Keyboard / mouse (`WASD`) | Controller | Touch |
| :--- | :--- | :--- | :--- |
| Left hook | `LMB` or `Q` | `LT` | Hook L |
| Right hook | `RMB` or `E` | `RT` | Hook R |
| Both hooks | `F` or middle mouse | `Y` | Both |
| **Tap boost** | Tap a hook button | Tap a hook button | Double tap a hook button |
| **Rush:** keep speed on the floor | `Space` at each landing, or hold it | `A`, the same | Jump, the same |
| **Edge launch** | Let go of a hook in front of a wall | The same | Tap the hook to let go |
| **Wall kick** | `Space` near a wall; tap it with a hook out | `A`, the same | Jump, when it says Kick |
| **Tow** | Hook a vehicle in the crosshair; `Space` to leave | The same; `A` | The same; Jump |
| Reel in | `Space` | `RB` or `A` | By itself |
| Jump | `Space` | `A` | Jump |
| Gas | `Shift` | `B` or `LB` | Gas |
| Let cable out, dive, slide | `Ctrl` or `C` | Hold `R3` | — |
| Automatic hooks on / off | `G` | D-pad Right | Auto |
| Steer | `WASD` | Left stick | Left stick |
| Look | Mouse | Right stick | Drag anywhere, also from the buttons |
| First person | `V` | — | View |
| Slash, with the training dummies | `X` or a mouse side button | `X` | Slash |
| Restart | `R` | — | Restart |
| Enter / leave | `M` | `L3` + D-pad Down / D-pad Up | Menu, Play Maneuver Gear / Exit |

With the sandbox's **ESDF** keyboard layout the clashing keys move one to the right: `W` left hook, `R` right hook, `G` both, `B` automatic hooks, `T` restart, `Z` or `C` to let cable out.

Controller buttons have their Xbox names. On a PlayStation controller `X` is Square, `B` Circle, `A` Cross and `Y` Triangle. Classic keeps its own [layout](../maneuver-gear-classic/README.md).

## Tap boost

Let go of a hook within 0.3 s of firing it. The hook still flies on and catches, then throws you up at 13 m/s, about 4 m under Flow's gravity.

**It also pushes you forward,** by 6 m/s toward where you look, if you are moving that way. Looking up or down makes no difference.

- At an angle it pushes less, sideways not at all. Looking back, you only go up and keep your speed as it is.
- Almost standing still, the stick decides: hold forward for the push.
- It stops at the preset's top speed (46 m/s in Flow, 26 in Nimble, 78 in Storm), as gas does. If you are faster already, you stay so.
- **Tap push** sets how strong it is. At 0 a boost only goes up.

- Two hooks tapped together give one boost.
- The next one is ready after 1.5 s; a strip on the screen shows it. **Only the boost waits.** Hooks always fire at once.
- It raises you to that speed and never adds to a faster climb, so it cannot be stacked into flying.
- **It works on everything a hook holds on to,** also on carts and walkers, and on cars: tap one to jump up and forward off it, hold the hook to be towed.
- Where a tap already means "stay hooked" (touch, and the hook buttons set to Press or Tap or hold), a quick double tap boosts instead.
- Automatic hooks do not boost.

## Rush

Land faster than you can run and you skid, losing speed quickly until you are down to a run.

- **Jump** during the skid and you leave with the speed you have. In the first 0.15 s nothing is lost yet.
- A jump pressed up to 0.2 s before touchdown counts, so you need not hit the frame.
- **Hold jump** to keep hopping by itself. Turn that off with **Hold to keep hopping**.
- These jumps are low, 7 m/s, so you are soon back on the floor. The screen counts them as RUSH x2, x3 and so on.
- **Fire a hook** out of a skid and it lifts you off with your speed.

## Edge launch

Let go of your last hook with a wall in front of you and its top within reach (12 m), and you rise along the wall, over the edge and onto the roof.

- You cross the edge with at least 18 m/s. If you were faster, you keep what the climb did not need, and land in a skid: jump and the rush goes on.
- It takes a wall you fly at within 14 m, or one within 6 m that the stick points to.
- **Pull the stick back** while letting go to drop instead. Taps and automatic hooks do not launch.
- A hook, gas or a dive on the way up ends it. On a narrow ledge under a higher wall you arrive slowly.

## Wall kick

Press jump close to a wall and you kick away from it and up, with your speed along it kept. Two yellow arrows show when it works and which way you will go. On a touch screen the Jump button lights up and says Kick.

- **No touch needed:** 1.5 m from the wall is close enough, and up to 3 m at high speed. **Kick distance** sets how forgiving it is.
- **Early or late is fine:** a press up to 0.3 s before the wall is near still counts, and so does one 0.15 s after.
- **With a hook out,** tap jump. That lets the hook go and kicks. Holding it longer than about 0.2 s reels, as always.
- **At an edge,** letting go of a hook goes over the top and jump kicks off the wall, also on the way up. In the last 2 m below the edge jump is for the landing on the roof.
- **Just above the floor** jump stays a rush jump, also beside a wall.
- A second kick off the same wall gives half the height, and more give none, until you touch the ground, hook something or kick off a wall on the other side.

The flight still bends along walls by itself. How hard you kick is **Wall kick** among the flight settings.

## Flow score

Chain moves and the combo grows, up to x10; every move brings its points times the combo. A small display names the last one and shows the combo, the points and the time left. Your best run is saved.

- **What counts:** hooks that hold a moment, letting go in the air, tap boosts, rush jumps, wall kicks, edge launches, tows, and slashes that hit a plate.
- **Mix them.** Each repeat halves what a move is worth, in points, in combo and in time. It recovers while you do others. The faster you fly, the more points.
- **It fades, it does not fail.** The bar holds 6 seconds and runs out up to 2.5 times as fast when you are slow or stand. Then the combo falls step by step. One fresh move stops that and brings time back; the points of the run are never taken away.
- **It only watches.** It never changes the flight.
- **Where:** in the town, and with the training machines, which have a best of their own, as has the chase by car. Not on the course, where the clock is the score, and not in Classic.
- **Bests are kept apart** for each preset, and for runs in which automatic hooks were on at any time. Changing the flight settings begins a new run.
- **On by default,** because it shows nothing until you chain something. Turn it off with **Show the flow score** at the top of the moves in the **Maneuver Gear** tab.

What scripted players score in the town, the middle best run of five flights of two minutes:

| Style | Flow | Glide | Heavy | Nimble | Pendulum | Pulse | Storm |
|---|---|---|---|---|---|---|---|
| Stands | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| Tap boosts only | 460 | 300 | 573 | 409 | 449 | 438 | 340 |
| Rush jumps only | 188 | 219 | 197 | 206 | 190 | 183 | 60 |
| Wall kicks only | 777 | 950 | 600 | 582 | 838 | 874 | 612 |
| Holds both hooks | 660 | 691 | 522 | 1066 | 569 | 660 | 722 |
| Hooks and lets go | 1693 | 1144 | 1054 | 2401 | 964 | 1769 | 843 |
| Automatic hooks, only steers | 693 | 570 | 462 | 446 | 616 | 693 | 560 |
| Automatic hooks, with kicks and jumps | 3487 | 3186 | 2561 | 503 | 2920 | 3487 | 3702 |
| **Mixes everything** | **11555** | **12121** | **15723** | **18931** | **9339** | **23031** | **6194** |

## Release tricks

Let go of your last cable and the character does a trick: a dive forward early in the arc, a roll or a long leap at the bottom, a flip on the way up, and the big somersaults at the end or over an edge. With little time in the air it is a quick one.

Each place in the arc has its own small deck. No trick comes back before the others had their turn, and none comes twice in a row. They are only shown and never change the flight. They need **Animation: Full**. Turned off, you see a flip now and then, as in Classic.

## Towing

Put the crosshair on a vehicle, or just beside it, and fire a hook. Both marks jump to the vehicle when it would catch, up to 40 m away on the level and as far as the cable reaches from above. It reels you in to 7.5 m and pulls you along in a skid, round corners too.

- **Jump** to leave with its speed. That counts in the rush, so keep hopping.
- **Fire the other hook** at a building and it takes you up with the speed, or at another vehicle to change over.
- **Let go** and you skid on by yourself.
- If the vehicle disappears, the hook lets go and you keep your speed. If it passes behind a building, the cable holds for about a third of a second.
- Hitting a wall hard ends it. Automatic hooks leave vehicles alone.

Cars and vans drive round the town at 20 m/s. They are solid: one shoves you aside, running into one costs speed, and landing on a roof makes you hop. There are none on the course, with the training machines or in Classic; the [chase by car](#chase-by-car) has its own. Turning **Hook vehicles** off removes them.

## Cinematic camera

On by default. It only watches the flight and never changes it. A catch or release gives a small kick; kicks replace each other and never add up. **Cinematic camera** turns it off and leaves a plain camera behind you.

## Presets and settings

**Flow** (default), **Pulse**, **Pendulum**, **Nimble**, **Glide**, **Heavy**, **Storm** and **Custom**. They set the flight, which is that of Classic: its README has [what each is like](../maneuver-gear-classic/README.md#presets) and [every value](../maneuver-gear-classic/README.md#settings). The settings below belong to no preset.

| Setting | Range | Default |
| :--- | :--- | ---: |
| Tap boost | on / off | on |
| Tap length | 0.1–0.6 s | 0.3 |
| Tap lift | 4–30 m/s | 13 |
| Tap wait | 0.5–5 s | 1.5 |
| Tap push | 0–20 m/s | 6 |
| Rush | on / off | on |
| Landing grace | 0–0.5 s | 0.15 |
| Early jump | 0–0.5 s | 0.2 |
| Rush jump | 3–20 m/s | 7 |
| Skid braking | 0.1–6 /s | 2 |
| Hold to keep hopping | on / off | on |
| Edge launch | on / off | on |
| Edge height | 2–25 m | 12 |
| Edge speed | 5–40 m/s | 18 |
| Release tricks | on / off | on |
| Easy wall kick | on / off | on |
| Kick distance | 0–4 m | 1.5 |
| Machine aim | on / off | on |
| Show the flow score | on / off | on |
| Hook vehicles | on / off | on |
| Tow length | 5–20 m | 7.5 |
| Cinematic camera | on / off | on |
| Camera movement | 0–1.5 | 1 |
| Speed view | 0–1.5 | 1 |
| Hook kick | 0–1.5 | 1 |

Maneuver Gear and Classic keep separate settings and best times. Those saved before the split stay with Classic; **Copy my Classic settings** in the **Maneuver Gear** tab takes them over, without the times.

## Practice places

The town, the [obstacle course](../maneuver-gear-classic/README.md#obstacle-course) and the [training dummies](../maneuver-gear-classic/README.md#training-dummies) are all here. Use the buttons in the **Maneuver Gear** tab, or start with `--mode gear-course` or `--mode gear-dummies` (`?mode=` in the browser). The course was built for the Nimble preset.

## Machine aim

Look straight at a training machine, standing, on a cart or on legs, and your hooks want it.

- **The marks jump to it** and grow, and four white corners stand round it, before you fire. The crosshair may be about 5 degrees beside it close by, and 3 at 70 m, the furthest it works.
- **Each hook button sends its own hook;** both send both. The machine wins over walls behind it and beside it.
- **Walls stay yours.** Look at a building in front of a machine, or anywhere away from it, and the hook goes there. Nothing is hooked through a wall.
- **The reel brings you past, not into it.** The hook bites the upper hoop on the plate's side, as far round as it reaches, and you are pulled to a point beside or behind the drum. From behind or beside, keep reeling and slash as the plate goes by. From dead ahead you come out at its side with the plate still turned away: a cart that sees you is no free hit.
- **No added speed.** The reel pulls as hard as it always does, and drums never stop you dead.
- **Automatic hooks do not use it.** Turn it off under **Training machines** in the **Maneuver Gear** tab.
- **Best times are kept apart.** A round in which it was on at any time by hand counts as one with machine aim, and says so. Times saved before stay as they are, and count as without.

A scripted player that hooks the machines themselves, by hand, 24 rounds each, without and with machine aim:

| Preset | Machines | Hooks them | All down in 3 min, without | With | Down on average, without | With |
|---|---|---|---|---|---|---|
| Flow | Carts (6) | From behind or beside | 7 of 24 | 11 of 24 | 4.3 | 4.9 |
| Flow | Carts (6) | From anywhere | 5 of 24 | 12 of 24 | 3.8 | 4.9 |
| Flow | Standing (7) | From behind or beside | 0 of 24 | 3 of 24 | 2.5 | 4.0 |
| Flow | Standing (7) | From anywhere | 0 of 24 | 2 of 24 | 2.9 | 3.9 |
| Glide | Carts (6) | From behind or beside | 0 of 24 | 9 of 24 | 2.7 | 4.2 |
| Glide | Carts (6) | From anywhere | 1 of 24 | 5 of 24 | 3.1 | 4.2 |
| Glide | Standing (7) | From behind or beside | 0 of 24 | 0 of 24 | 2.3 | 3.0 |
| Glide | Standing (7) | From anywhere | 1 of 24 | 3 of 24 | 2.7 | 4.3 |
| Heavy | Carts (6) | From behind or beside | 0 of 24 | 1 of 24 | 2.0 | 3.2 |
| Heavy | Carts (6) | From anywhere | 2 of 24 | 9 of 24 | 3.1 | 4.5 |
| Heavy | Standing (7) | From behind or beside | 1 of 24 | 3 of 24 | 2.9 | 3.6 |
| Heavy | Standing (7) | From anywhere | 1 of 24 | 6 of 24 | 3.3 | 5.0 |
| Nimble | Carts (6) | From behind or beside | 9 of 24 | 23 of 24 | 4.5 | 5.9 |
| Nimble | Carts (6) | From anywhere | 7 of 24 | 20 of 24 | 4.5 | 5.7 |
| Nimble | Standing (7) | From behind or beside | 13 of 24 | 13 of 24 | 6.1 | 6.1 |
| Nimble | Standing (7) | From anywhere | 12 of 24 | 13 of 24 | 6.0 | 6.1 |

It is not a master of it: with Flow, Glide and Heavy, the same player does better when it swings on buildings only and lines up behind each machine, as in the table of the carts below.

## Moving carts

Six training drums on carts that roll through the streets, against the clock. Press **Start the moving carts** in the **Maneuver Gear** tab, start with `--mode gear-carts`, or add `?mode=gear-carts` to the address. Slash works as with the standing dummies. The carts never attack.

The light on the boom and the beam above each cart show what it is about to do:

| Light | The cart |
| :--- | :--- |
| Rose | Calm. The plate looks back along its way |
| A yellow flare and a rising note | Has seen you. For half a second to a second nothing turns yet |
| Yellow, blinking | Turns its shield to you, never faster than its limit, and rolls slower |
| Green, and a falling note | Has given up for 3.5 to 7 s: it sees nobody. Go for the plate |

- **A good hit topples it.** A weak one breaks part of the plate, stops the cart and dazes it for 2.6 s; after that it rests as well.
- **A blow on the shield is no waste:** it rattles the cart for 1.4 s, and then it rests.
- **Easy ones first.** The first cart rolls away from the start roof at 3 m/s, is the largest, and falls to about half the damage a standing dummy takes. The last one is small and does 9 m/s.
- **Hooks hold on the drum** and go along with it. You swing on it as on anything else; it does not tow you. That works with **Hook vehicles** off too. Automatic hooks leave carts alone.
- **You never crash into one.** Flight is led round the drum, and a hard bump becomes a slide along it. Neither adds speed.
- **The carts wait until you leave the roof,** so every round begins alike. Best times are kept for each preset, with and without automatic hooks, apart from those of the standing dummies. There is no other traffic meanwhile, and none of this in Classic.

The scripted player of the standing dummies, which never hooks a machine, 12 rounds each. Its numbers there are in the [Classic README](../maneuver-gear-classic/README.md#training-dummies); with seven targets instead of six, it finished 5 of 12 rounds with Flow by hand, and took 89 s with automatic hooks:

| Preset | Hooks | All six down in 3 min | Time, middle | Down on average | Speed of the hits | Slashes for one hit |
|---|---|---|---|---|---|---|
| Flow | By hand | 10 of 12 | 128 s | 5.7 | 46 m/s | 1.4 |
| Flow | Automatic | 12 of 12 | 66 s | 6.0 | 46 m/s | 1.3 |
| Pulse | By hand | 2 of 12 | 180 s | 3.2 | 45 m/s | 2.0 |
| Pulse | Automatic | 6 of 12 | 180 s | 4.7 | 44 m/s | 2.0 |
| Pendulum | By hand | 9 of 12 | 150 s | 5.8 | 47 m/s | 1.4 |
| Pendulum | Automatic | 12 of 12 | 82 s | 6.0 | 46 m/s | 1.4 |
| Nimble | By hand | 0 of 12 | 180 s | 3.6 | 21 m/s | 1.7 |
| Nimble | Automatic | 9 of 12 | 147 s | 5.8 | 26 m/s | 1.6 |
| Glide | By hand | 12 of 12 | 62 s | 6.0 | 45 m/s | 1.1 |
| Glide | Automatic | 12 of 12 | 68 s | 6.0 | 47 m/s | 1.4 |
| Heavy | By hand | 7 of 12 | 171 s | 4.8 | 42 m/s | 1.5 |
| Heavy | Automatic | 12 of 12 | 59 s | 6.0 | 42 m/s | 1.2 |
| Storm | By hand | 9 of 12 | 163 s | 5.8 | 76 m/s | 1.8 |
| Storm | Automatic | 12 of 12 | 92 s | 6.0 | 74 m/s | 1.9 |

## Chase by car

Six low carts to run down with a round of traffic beside them, against the clock. Press **Start the chase by car** in the **Maneuver Gear** tab, start with `--mode gear-chase`, or add `?mode=gear-chase` to the address. The carts never attack.

**The line:** hook a car, be towed up to a cart, jump off beside it, lean over and slash the glowing plate as you slide past. One clean hit topples it.

- **Carts flee whoever they see in the air.** The lights are those of the moving carts: a yellow flare first, then yellow, blinking, with the shield turned to you. It speeds up from 5 to 7.5 m/s to 11 to 17 m/s for 8 to 13 s, tires, and rests with a green light.
- **Behind a car no cart notices you,** nor for 2.5 s after you let go, as long as you stay below 9 m. The line under the crosshair then says "unseen".
- **Every cart can be caught by car.** The cars do 20 m/s, always more than a cart, in the lane next to it. Two one-way loops share the avenue, with 16 cars each.
- **Flying is allowed, and harder.** You are faster, but seen: come from behind, wait for the green light, or slip in low.
- **What is under the crosshair wins** when a car and a cart are close together. A car glows; a cart gets four corners round it. Hooks on a cart hold and do not tow. Automatic hooks take neither.
- **Nobody is in the way.** Cars and carts have a lane each, a cart keeps its distance to the next, and one that is down falls along its lane and is cleared away after 5 s.
- **Easy ones first.** The first cart rolls away from the start roof, is the slowest to notice and to flee, and rests the longest.
- **Best times** are kept for each preset, with and without automatic hooks and machine aim, apart from all other rounds. The flow score counts tows and slashes, for a best of its own. There are always cars here, also with **Hook vehicles** off. None of this is in Classic.

A scripted player that rides against the one that only flies, 12 rounds each:

| Preset | Player | All six down in 3 min | Time, middle | Down on average | Speed of the hits |
|---|---|---|---|---|---|
| Flow | Rides | 12 of 12 | 106 s | 6.0 | 20 m/s |
| Flow | Only flies | 8 of 12 | 171 s | 5.2 | 43 m/s |
| Flow | Only flies, automatic hooks | 10 of 12 | 134 s | 5.8 | 41 m/s |
| Pulse | Rides | 12 of 12 | 104 s | 6.0 | 20 m/s |
| Pulse | Only flies | 3 of 12 | 180 s | 4.2 | 38 m/s |
| Pulse | Only flies, automatic hooks | 1 of 12 | 180 s | 3.9 | 38 m/s |
| Pendulum | Rides | 12 of 12 | 100 s | 6.0 | 20 m/s |
| Pendulum | Only flies | 6 of 12 | 180 s | 5.1 | 44 m/s |
| Pendulum | Only flies, automatic hooks | 9 of 12 | 147 s | 5.6 | 43 m/s |
| Nimble | Rides | 12 of 12 | 75 s | 6.0 | 15 m/s |
| Nimble | Only flies | 0 of 12 | 180 s | 2.8 | 15 m/s |
| Nimble | Only flies, automatic hooks | 2 of 12 | 180 s | 3.8 | 24 m/s |
| Glide | Rides | 12 of 12 | 87 s | 6.0 | 20 m/s |
| Glide | Only flies | 10 of 12 | 131 s | 5.8 | 42 m/s |
| Glide | Only flies, automatic hooks | 12 of 12 | 111 s | 6.0 | 44 m/s |
| Heavy | Rides | 12 of 12 | 86 s | 6.0 | 19 m/s |
| Heavy | Only flies | 2 of 12 | 180 s | 3.6 | 39 m/s |
| Heavy | Only flies, automatic hooks | 11 of 12 | 138 s | 5.8 | 38 m/s |
| Storm | Rides | 8 of 12 | 126 s | 5.5 | 22 m/s |
| Storm | Only flies | 6 of 12 | 180 s | 4.8 | 72 m/s |
| Storm | Only flies, automatic hooks | 7 of 12 | 179 s | 5.2 | 71 m/s |

The flying player does not hook machines or cars, and does not wait for a green light on purpose. A good human flyer may do better than it.

## Tall walkers

Eight big three-legged training machines, 30 to 44 m tall, that stomp up and down the streets, against the clock. Each has a stretch of street of its own, all over the town. Press **Start the tall walkers** in the **Maneuver Gear** tab, start with `--mode gear-walkers`, or add `?mode=gear-walkers` to the address. They never attack.

**To beat one:** slash a glowing knee, or the glowing plate on its back. It goes down on its knees for 5.7 to 9 s and brings the plate down with it. Slash the plate once more and it buckles.

- **It has to kneel first.** No hit fells one before its knees have reached the street, however fast. If it gets up again, a cracked plate stays cracked, and the next good hit on it is the last. Slow hits add up.
- **The lights are those of the carts.** Rose: calm. A yellow flare and a rising note: it has seen you, stops and plants its feet. The lantern swings, and arrows run round its roof, to the side it will turn to. Yellow, blinking: it turns, stepping round with 14 to 24 degrees a second at most. Green: it does not follow you.
- **A blow on the shield** makes it sway for 1.6 s, and then it rests.
- **Fly round it.** Hooks hold on the body and on all three legs and go along with them. Machine aim works on both, and pulls you past on the plate's side. They never tow, and automatic hooks leave them alone.
- **Legs only push.** Flight is led round legs, feet and body, and somebody standing where a foot comes down is moved aside. One that is down is no obstacle.
- **The first is the easiest:** slow, with the widest plate, and it walks away from the start roof with its back to you. It notices you late and falls to a slower hit.
- **Best times** are kept for each preset, with and without automatic hooks and machine aim, apart from all other rounds. Those from when there were four walkers are not comparable, so they are no longer read. The flow score counts hits on knees and plates. None of this is in Classic.

The scripted player, 12 rounds each. It only goes for the plates, never on purpose for a knee, so each walker takes it two good passes. The rows with machine aim are the player that hooks the machines from anywhere:

| Preset | Hooks | All eight down in 6 min | Time, middle | Down on average | Speed of the hits |
|---|---|---|---|---|---|
| Flow | By hand | 12 of 12 | 282 s | 8.0 | 48 m/s |
| Flow | Automatic | 12 of 12 | 186 s | 8.0 | 47 m/s |
| Flow | With machine aim | 5 of 12 | 360 s | 6.7 | 46 m/s |
| Pulse | By hand | 0 of 12 | 360 s | 3.8 | 46 m/s |
| Pulse | Automatic | 8 of 12 | 294 s | 7.4 | 45 m/s |
| Pulse | With machine aim | 7 of 12 | 356 s | 7.2 | 46 m/s |
| Pendulum | By hand | 9 of 12 | 291 s | 7.8 | 48 m/s |
| Pendulum | Automatic | 12 of 12 | 173 s | 8.0 | 48 m/s |
| Pendulum | With machine aim | 6 of 12 | 360 s | 6.4 | 46 m/s |
| Nimble | By hand | 0 of 12 | 360 s | 3.3 | 23 m/s |
| Nimble | Automatic | 11 of 12 | 271 s | 7.9 | 25 m/s |
| Nimble | With machine aim | 10 of 12 | 261 s | 7.7 | 22 m/s |
| Glide | By hand | 12 of 12 | 226 s | 8.0 | 48 m/s |
| Glide | Automatic | 12 of 12 | 196 s | 8.0 | 49 m/s |
| Glide | With machine aim | 2 of 12 | 360 s | 5.6 | 45 m/s |
| Heavy | By hand | 3 of 12 | 360 s | 5.8 | 38 m/s |
| Heavy | Automatic | 12 of 12 | 141 s | 8.0 | 40 m/s |
| Heavy | With machine aim | 8 of 12 | 351 s | 7.5 | 37 m/s |
| Storm | By hand | 6 of 12 | 360 s | 6.5 | 77 m/s |
| Storm | Automatic | 12 of 12 | 193 s | 8.0 | 75 m/s |
| Storm | With machine aim | 0 of 12 | 360 s | 2.7 | 70 m/s |

So a round takes about 3 to 5 minutes. With Storm it cannot hook a machine and still line up in time. The aim itself makes no difference there: of 208 pulls toward a walker at 43 m/s, 183 bring the plate into reach, and 182 without it.

## Files

| File | What it is |
| :--- | :--- |
| `core/gear_moves.h/.c` | Tap boost, rush, edge launch, wall kick, tow and camera, as a layer over the flight |
| `core/maneuver_gear.h/.c` | The flight: hooks, cables, winch, gas, ground, settings, presets, events. Classic is this alone |
| `core/test_gear_moves.c`, `core/test_maneuver_gear.c` | Tests of each |
| `core/practice_town.h`, `core/practice_traffic.h`, `core/practice_course.h`, `training/` | The practice places and their rules |
| `core/flight.h`, `core/course_run.h` | Scripted players for the tests |
| `training/practice_chase.h` | The chase by car. `training/test_gear_chase.c` tests it, and prints the table above with `--report` and a preset; `training/chase_pilot.h` is its scripted player |
| `training/gear_walker.h/.c`, `training/practice_walkers.h` | The tall walkers, and their round. `training/test_gear_walkers.c` tests them, and prints the table above with `--report` |
| `score/gear_flow.h/.c` | Optional flow score. `score/test_gear_flow.c` tests it, and prints the table above with `--table` and a preset |
| `anim/gear_anim.h/.c` | Optional character animation, using the clips of [`swing-poses`](../swing-poses/README.md) |
| `anim/gear_tricks.h/.c` | Which trick to show for a release |
| [`PORTING.md`](PORTING.md) | Putting it in a game |
| [`DESIGN.md`](DESIGN.md) | Why the flight works the way it does |

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/maneuver-gear/core/maneuver_gear.c mods/maneuver-gear/core/gear_moves.c mods/maneuver-gear/core/test_gear_moves.c -lm -o test_gear_moves && ./test_gear_moves
```

## Credits

- **Author & Maintainer:** KaboWabo/Kabosune (me :3)
- **AI Assistance:** Claude Opus 5.6
- **From Web Swing** (MIT, Copyright (c) 2026 Web Swing contributors): the tap boost, the skid with the jump out of it, the launch over an edge, the tow behind vehicles, how release tricks are picked, and the camera's movement, view and kick. Rewritten in C and retuned for the gear. No animations or other assets were taken.

[MIT](LICENSE)
