# Maneuver Gear Classic

**Archived.** This is the original Maneuver Gear. It is kept working and tested, but new features go into the current one: [Maneuver Gear](../maneuver-gear/README.md).

Two hooks on cables, one from each hip, a winch and a bottle of gas. Fire left and right, reel in, let go, and fly between buildings.

- **Two real cables:** each side fires, holds, reels and lets go on its own. A cable can only pull.
- **Hooks that haul you in:** the reel bites, pulls you to the place you picked, and you fly on from there on your own speed.
- **Speed you keep:** reeling and gas add speed, and letting go keeps all of it.
- **You time the release:** the gear picks good spots, and a cable holds until you let go. Let go early and you fly on; hold on and you swing round the hook.
- **Automatic hooks, if you want them:** you steer, jump and use gas, and the gear fires, reels and lets go.
- **Clear aim:** a mark per side shows where that hook would land. No mark means nothing is in reach on that side.
- **Walls and ground are soft:** flight bends along them, and a jump kicks off a wall.
- **Optional animation:** a ready-made character layer that cannot change how you move.
- **No code of its own:** this is the flight in [`mods/maneuver-gear/core/maneuver_gear.h`](../maneuver-gear/core/maneuver_gear.h), which the current mod uses too, without the moves that one adds.
- **Pure C11:** no engine or OS code. You supply raycasts, input, delta time and player state; you get movement and events back.

It is separate from [`rope-swing`](../rope-swing/README.md) (one line, pendulum arcs) and `grapple` (pulls you to one point).

## Try it

Start the [sandbox](../../sandbox/README.md) with `--mode gear-classic`, or add `?mode=gear-classic` to the address in the browser. It has no key and no menu entry of its own; while it runs, the **Maneuver Gear** tab shows its settings. Its settings and best times are kept apart from those of Maneuver Gear, and anything saved before the two were split belongs here.

| Action | Keyboard / mouse (`WASD`) | Controller | Touch |
| :--- | :--- | :--- | :--- |
| Left hook | `LMB` or `Q` | `LT` | Hook L |
| Right hook | `RMB` or `E` | `RT` | Hook R |
| Both hooks | `F` or middle mouse | `Y` | Both |
| Automatic hooks on / off | `G` | D-pad Right | Auto |
| Reel in | `Space` | `RB` or `A` | By itself |
| Jump, wall kick (no hook out) | `Space` | `A` | Jump |
| Gas | `Shift` | `LB` or `X` | Gas |
| Let cable out, dive, slide | `Ctrl` or `C` | `B` | — |
| Steer | `WASD` | Left stick | Left stick |
| Look | Mouse | Right stick | Drag anywhere, also from the buttons |
| First person | `V` | — | View |
| Slash, with the training dummies | `X` or a mouse side button | D-pad Left or `L3` | Slash |
| Restart | `R` | — | Restart |
| Leave | `M` | D-pad Up | Exit |

With the sandbox's **ESDF** keyboard layout the clashing keys move one to the right: `W` left hook, `R` right hook, `G` both, `B` automatic hooks, `T` restart, `Z` or `C` to let cable out. `Shift`, `Space`, `X`, `V` and `M` stay. The help line on the screen shows the keys of the active layout.

**One press, one hook.** After a cable has ended, for whatever reason, that hook stays in until you press again. A button held with nothing in reach waits for the first spot; a tap into nothing is over. **Re-hook while held**, off by default, makes a held button hook the next spot by itself.

The hook buttons mix freely: a hook stays out while its own button or the one for both holds it.

**Two hooks, two places.** The left hook looks to the left of your aim and the right one to the right. Aim at one wall and you get two places on it; aim down a street and you get one on each side.

- **One hook already out:** the other looks away from it, on its own side first.
- **Only one place,** such as a thin post: Both fires one hook. If you press the second hook yourself, it clicks and the screen says so. Keep the button down and it fires as soon as there is a place of its own.
- **Between two hooks** you fly through the middle. Push the stick to a side and that cable pulls harder, or let one go to swing round the other. With **Hooks let go by themselves** on, the nearer cable lets go when they would cross.
- **The marks** show the places before you fire: blue for left, orange for right, white when there is only one.
- **Nimble,** or any preset with aim assist below 0.3: one hook alone goes where the crosshair is, shown by a small white mark. Two at once go to either side of it.

**Hook spread** sets how far apart they look. At 0 each hook looks for itself, as in earlier versions.

Gas pushes where you steer. Looking far up or down tilts it; around the usual view it pushes level.

On touch, a tap on a hook stays hooked until the next tap, and a longer press lets go with the thumb. Turn off **Easy touch controls** in the menu to use the settings below instead.

**First flight:** run off the roof, look at a building well ahead, hold one hook and `Space`, and let it haul you there. Let go, fly, and hook the next place as you start to fall.

## Presets

| Preset | Character |
| :--- | :--- |
| **Flow** (default) | Strong pulls to hooks far ahead, then free flight on the speed they gave you. Flight bends around walls |
| **Pulse** | Flow, but gas is one strong burst every few seconds. Time it well and let the hooks make the speed |
| **Pendulum** | Speed is earned. Without gas or reel every swing gets a little lower: drop to get fast, and let go in time |
| **Nimble** | For tight places. Short, quick hooks right where you aim, strong control in the air, quick stops, and more use of your legs |
| **Glide** | The Flow of earlier versions: light and even, steered mostly by the stick, with many short hooks |
| **Heavy** | Physical. Gas is shorter, gravity heavier, and swings and timing make the speed. The reel bites, but gravity stays in charge |
| **Storm** | Very fast: long cables, a violent winch, plenty of gas |
| **Custom** | Your own values, starting from Flow. Changing any setting switches to it |

What a pull does, in every preset but Glide and Nimble:

- **It bites.** The reel is strongest in the first quarter second, then settles. **Reel bite** sets how much stronger.
- **It goes to the hook,** also when you are already fast. With two cables it goes to the place between them.
- **The stick bends the way there** instead of replacing it. Steer hard to another side, or let go, and you have full control again.
- **Hooks look far ahead,** so there are fewer of them and each takes you further.

**Pulse** is Flow with a different bottle of gas, and nothing else changed. Pressing gas gives twice the burst, then the gear needs 3 s for the next one:

- A press during the wait does nothing and costs nothing, so quick tapping is no way to travel. Keep the burst for a corner, a late hook or a fall.
- A push you hold after a burst goes on at full strength, for as long as the 8 s tank lasts.
- The strip under the gas bar fills up during the wait. It lights up when the next burst is ready.

**Pendulum** is Flow without free speed. In the air and on a cable only gas, the reel, jumps and wall kicks add energy. Without them speed and height together never rise, and slowly run down:

- **Height is your fuel.** Drop to get fast, swing up to get high, and let go at the right moment to go far.
- **Each swing gets a little lower,** by about a tenth to a sixth on short and middle cables and a fifth to a quarter on long ones. It ends with you hanging still.
- **The stick steers and brakes,** but no longer pushes you along. Nor does holding crouch make you fall faster than you should.
- **Gas and reel are as strong as in Flow,** so a pull or a puff of gas brings the speed back.
- The sliders for air control, bounce and hooks that steer keep to the same rule.
- Automatic hooks and the easy touch controls reel by themselves, so there you fly about as fast as in Flow. To feel the rule, use the normal hook buttons and leave the reel alone.

Swings without touching anything, and scripted players in the practice town (40 s each at 30, 60 and 144 fps):

| Cable | Starts at | The next swings reach | Swings | Hangs still after |
| ---: | ---: | :--- | ---: | ---: |
| 15 m | 3.5 m | 3.1, 2.7, 2.4, 2.1, 1.9 m | 22 | 74 s |
| 15 m | 12.4 m | 10.9, 9.7, 8.6, 7.6, 6.8 m | 32 | 105 s |
| 30 m | 7.0 m | 6.0, 5.1, 4.3, 3.6, 3.1 m | 20 | 92 s |
| 30 m | 24.8 m | 20.7, 17.3, 14.6, 12.3, 10.5 m | 27 | 121 s |
| 60 m | 14.0 m | 11.1, 8.9, 7.0, 5.6, 4.4 m | 17 | 109 s |
| 60 m | 49.6 m | 37.5, 28.8, 22.4, 17.6, 13.9 m | 22 | 138 s |

| Average speed | Pendulum | Flow |
| :--- | ---: | ---: |
| Hooks only, no gas or reel | 7 m/s | 21 m/s |
| One side after the other, reel | 45 m/s | 43 m/s |
| Rides every pull in, reel | 40 m/s | 39 m/s |
| Plays well, reel and gas | 45 m/s | 45 m/s |
| Automatic hooks | 45 m/s | 43 m/s |
| Automatic hooks and gas | 46 m/s | 45 m/s |

**Nimble** is a different way to play. The others travel; this one goes round corners, through gaps and onto small platforms:

- Hooks reach 34 m instead of Flow's 95, take near spots, and go where the crosshair is.
- A quick, short tug, then you fly on. Cables get short enough for tight swings.
- Let go of the stick and you stop, in the air and on your feet. Push it across and you turn.
- Run and jump first. At a ledge just out of reach, hold toward it and you hop up.
- Gas is for corrections: a second and a half of it, in small bursts.
- It is slow over open ground, and in the wide streets of the town few places are in reach.

Settings saved by an older version as **Custom** keep flying as they did, except that their two hooks now look for two places. Set **Hook spread** to 0 to undo that.

Scripted players flying the practice town for 60 s at 60 fps. Those that never press twice need re-hook and **Hooks let go by themselves**, the others let go on their own; "presses again" takes 0.2 s to do so:

| Preset | Player | To 30 m/s | Average | Peak | Under 12 m/s | On foot | Crashes |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| Flow | Holds both, reels, re-hook on | 0.4 s | 45 m/s | 52 m/s | 0% | 0% | 0 |
| Flow | Left, right, left | 0.5 s | 44 m/s | 52 m/s | 0% | 0% | 0 |
| Flow | One hook, re-hook on | 0.4 s | 43 m/s | 52 m/s | 0% | 0% | 0 |
| Flow | Both and gas, re-hook on | 0.4 s | 45 m/s | 53 m/s | 0% | 0% | 0 |
| Flow | No reel, no gas | 1.9 s | 26 m/s | 50 m/s | 14% | 1% | 0 |
| Flow | Presses both again | 0.6 s | 41 m/s | 53 m/s | 1% | 0% | 0 |
| Flow | Plays well | 0.5 s | 45 m/s | 55 m/s | 0% | 0% | 0 |
| Flow | Rides in, flies on | 0.7 s | 39 m/s | 52 m/s | 0% | 0% | 0 |
| Flow | Automatic | 0.7 s | 42 m/s | 51 m/s | 0% | 0% | 0 |
| Flow | Automatic and gas | 0.8 s | 46 m/s | 50 m/s | 0% | 0% | 0 |
| Heavy | Holds both, reels, re-hook on | 1.0 s | 30 m/s | 43 m/s | 1% | 1% | 0 |
| Heavy | Left, right, left | 1.1 s | 29 m/s | 48 m/s | 4% | 3% | 0 |
| Heavy | One hook, re-hook on | 1.2 s | 25 m/s | 47 m/s | 11% | 1% | 0 |
| Heavy | Both and gas, re-hook on | 1.0 s | 25 m/s | 47 m/s | 23% | 0% | 0 |
| Heavy | No reel, no gas | 1.7 s | 8 m/s | 39 m/s | 81% | 82% | 1 |
| Heavy | Presses both again | 1.2 s | 25 m/s | 47 m/s | 9% | 0% | 0 |
| Heavy | Plays well | 1.1 s | 33 m/s | 48 m/s | 2% | 0% | 0 |
| Heavy | Rides in, flies on | 1.3 s | 25 m/s | 45 m/s | 9% | 0% | 0 |
| Heavy | Automatic | 1.0 s | 32 m/s | 45 m/s | 0% | 1% | 0 |
| Heavy | Automatic and gas | 1.0 s | 34 m/s | 46 m/s | 0% | 1% | 0 |
| Storm | Holds both, reels, re-hook on | 0.3 s | 76 m/s | 82 m/s | 0% | 0% | 0 |
| Storm | Left, right, left | 0.3 s | 73 m/s | 82 m/s | 0% | 0% | 0 |
| Storm | One hook, re-hook on | 0.3 s | 71 m/s | 81 m/s | 0% | 0% | 0 |
| Storm | Both and gas, re-hook on | 0.2 s | 75 m/s | 82 m/s | 0% | 0% | 0 |
| Storm | No reel, no gas | 1.7 s | 21 m/s | 61 m/s | 36% | 1% | 0 |
| Storm | Presses both again | 0.5 s | 72 m/s | 82 m/s | 0% | 0% | 0 |
| Storm | Plays well | 0.3 s | 75 m/s | 84 m/s | 0% | 0% | 0 |
| Storm | Rides in, flies on | 0.5 s | 67 m/s | 83 m/s | 0% | 0% | 0 |
| Storm | Automatic | 0.6 s | 69 m/s | 80 m/s | 0% | 0% | 0 |
| Storm | Automatic and gas | 0.7 s | 74 m/s | 81 m/s | 0% | 0% | 0 |

## Obstacle course

A small course of its own, made for Nimble. In the **Maneuver Gear** tab press **Go to the obstacle course**, start the sandbox with `--mode gear-classic-course`, or add `?mode=gear-classic-course` to the address. The same button takes you back to the town.

| Section | What it asks for |
| :--- | :--- |
| Slot | Small steps and a gap 1.8 m wide, or up through a window |
| Corner | Round the end of a long block, with a ledge at the turn |
| Tunnel | Two gaps under a low ceiling, or over the roof |
| Shaft | Straight up between four walls, by hook or by wall kicks |
| Kicks | Two walls and no floor |
| Rings | 95 m with no floor, too far for Nimble's gas: go from one hanging board to the next |
| Finish | Small steps down, or one long jump |

- **The lava** lies 20 m below the lowest platforms, so there is room for low swings and late hooks. A fall ends when your feet touch it.
- **Falls** put you back on the last platform you stood on. `R` or **Restart** begins a new run.
- **The clock** starts when you leave the first platform and stops on the last. Best times are kept, one for playing by hand and one with automatic hooks.
- **No skipping:** platforms count in order, and only when you stand on them.
- Every preset can be used, but the others are built for more room. Their gas can carry them over the rings; for Nimble that takes perfect timing.

A scripted player with a reaction time of 0.12 s and an unsteady aim, at 30, 60 and 144 fps. It was written for Nimble, so Flow's numbers show how the two differ, not how well a person could do with Flow:

| Obstacle course, 30 runs each | Preset | Finished within 90 s | Time | Falls per run | Off the middle | Slides on | Past the corner |
|---|---|---|---|---|---|---|---|
| By hand | Nimble | 30 of 30 | 31.5 s | 0.0 | 0.28 m | 0.22 m | 1.4 m |
| By hand | Flow | 0 of 30 | 89.5 s | 14.0 | 0.35 m | 0.67 m | 18.0 m |
| By hand, other line | Nimble | 30 of 30 | 33.0 s | 0.1 | 0.25 m | 0.43 m | 3.2 m |
| By hand, other line | Flow | 21 of 30 | 68.4 s | 2.8 | 0.23 m | 0.86 m | 26.3 m |
| Automatic | Nimble | 30 of 30 | 26.6 s | 0.9 | 0.28 m | 0.35 m | 1.4 m |
| Automatic | Flow | 9 of 30 | 81.1 s | 4.3 | 0.42 m | 0.24 m | 4.0 m |

## Training dummies

Seven training machines in the town: canvas drums on tall timber masts, with shield boards in front and a glowing rose plate on the back. Swing round behind them, line up, and slash as you fly past. In the **Maneuver Gear** tab press **Start the training dummies**, start the sandbox with `--mode gear-classic-dummies`, or add `?mode=gear-classic-dummies` to the address. The same button stops them, and the town is free flight again.

- **Speed is the strength of your hit.** One fast hit on the plate takes a dummy down. A slow one breaks part of the plate and the rest stays for the next pass. Anywhere else the blade bounces off.
- **Slashing is generous:** it cuts for a third of a second along the whole way you fly, reaches further the faster you are, and forgives a press that is a little early or late. It never fires or lets go of a hook.
- **They face different ways.** The first shows its back to the start roof. The boom on top points to the plate's side and carries a lantern, and a thin light above each one that still stands shows over the roofs. The arrow at the crosshair points to the nearest.
- **Hooks hold on the drum and the mast,** and you never crash into a drum: flight is led round it.
- **The clock** starts when you leave the start and stops when all are down. Best times are kept for each preset, with and without automatic hooks. Changing the preset or its settings on the way gives no best time. `R` or **Restart** puts them all up again; a fall out of the town does not.
- **Hit pause,** in the same tab while they stand, slows time for a blink on a good hit. It is on by default.

A scripted player with a slow reaction and an unsteady aim, at 30, 60 and 144 fps, 12 rounds each. It flies straight at the next one with one or two hooks and turns round when it misses, so a person who plans the way will be quicker:

| Preset | Hooks | All seven down in 3 min | Time, middle | Down on average | Speed of the hits | Slashes for one hit |
|---|---|---|---|---|---|---|
| Flow | By hand | 5 of 12 | 180 s | 6.1 | 45 m/s | 1.5 |
| Flow | Automatic | 12 of 12 | 89 s | 7.0 | 45 m/s | 1.6 |
| Pulse | By hand | 1 of 12 | 180 s | 4.2 | 44 m/s | 1.9 |
| Pulse | Automatic | 7 of 12 | 180 s | 6.3 | 44 m/s | 1.8 |
| Pendulum | By hand | 5 of 12 | 180 s | 5.6 | 46 m/s | 1.7 |
| Pendulum | Automatic | 12 of 12 | 106 s | 7.0 | 46 m/s | 1.6 |
| Nimble | By hand | 1 of 12 | 180 s | 4.2 | 24 m/s | 1.9 |
| Nimble | Automatic | 10 of 12 | 168 s | 6.8 | 25 m/s | 1.4 |
| Glide | By hand | 11 of 12 | 116 s | 6.9 | 45 m/s | 1.3 |
| Glide | Automatic | 10 of 12 | 137 s | 6.8 | 46 m/s | 1.5 |
| Heavy | By hand | 1 of 12 | 180 s | 5.4 | 39 m/s | 1.5 |
| Heavy | Automatic | 12 of 12 | 130 s | 7.0 | 40 m/s | 1.5 |
| Storm | By hand | 1 of 12 | 180 s | 4.7 | 76 m/s | 2.5 |
| Storm | Automatic | 11 of 12 | 144 s | 6.9 | 73 m/s | 2.1 |

## Automatic hooks

Off by default. Switch it on with `G`, D-pad Right, the **Auto** button or the menu; it works with every preset, and the screen shows **AUTO HOOKS ON**.

- **Start:** jump while moving, run off a roof, or use gas. Standing, walking and looking around never fire a hook.
- **Turn:** push the stick where you want to go. The next hooks come from that side.
- **Stop:** let go of the stick. Both hooks let go and you slow down. Pulling back turns you round. `Ctrl` also lets go.
- **Jump on a cable:** lets go with a hop, and the hooks wait for about half a second.
- **Look up** to climb: harder reeling at the bottom of each swing and a later release. **Look down** to come lower on flat arcs. Small looks change nothing. **Camera steers height** sets how strong this is, 0 turns it off.
- **One place at a time:** in Flow, Heavy and Storm it picks a hook ahead, stays with it until you are nearly there, and lets you fly until you start to fall.
- **With Nimble** your legs come first: a jump that would land gets no hook, one that falls short gets a short pull that ends as soon as you would land.
- **Nothing in reach:** you fall and run on as usual, until there is something to hook.

The same course with the camera held up or down:

| Preset | Looking | Average height | Average speed | Under 12 m/s |
| :--- | :--- | ---: | ---: | ---: |
| Flow | 35 degrees down | 5 m | 45 m/s | 2% |
| Flow | 20 degrees down | 47 m | 42 m/s | 0% |
| Flow | level | 54 m | 42 m/s | 0% |
| Flow | 20 degrees up | 73 m | 43 m/s | 0% |
| Flow | 35 degrees up | 70 m | 39 m/s | 0% |
| Heavy | 35 degrees down | 2 m | 29 m/s | 4% |
| Heavy | 20 degrees down | 4 m | 31 m/s | 1% |
| Heavy | level | 9 m | 32 m/s | 0% |
| Heavy | 20 degrees up | 25 m | 30 m/s | 0% |
| Heavy | 35 degrees up | 47 m | 28 m/s | 4% |
| Storm | 35 degrees down | 40 m | 62 m/s | 1% |
| Storm | 20 degrees down | 67 m | 58 m/s | 0% |
| Storm | level | 69 m | 69 m/s | 0% |
| Storm | 20 degrees up | 77 m | 67 m/s | 0% |
| Storm | 35 degrees up | 80 m | 62 m/s | 0% |

Height is paid for with speed. The same moments of level flight, 3 s later:

| Preset | Looking | Height | Forward speed | Speed |
| :--- | :--- | ---: | ---: | ---: |
| Flow | 35 degrees down | 22 m | 45.9 m/s | 48.1 m/s |
| Flow | level | 47 m | 43.6 m/s | 45.2 m/s |
| Flow | 35 degrees up | 66 m | 34.9 m/s | 39.3 m/s |
| Flow | 3 s up, then 5 s down | 29 m | 45.3 m/s | 47.6 m/s |
| Flow | up and down once a second | 53 m | 38.4 m/s | 41.8 m/s |
| Heavy | 35 degrees down | 1 m | 29.7 m/s | 30.4 m/s |
| Heavy | level | 6 m | 30.2 m/s | 30.9 m/s |
| Heavy | 35 degrees up | 19 m | 23.0 m/s | 26.4 m/s |
| Heavy | 3 s up, then 5 s down | 2 m | 31.8 m/s | 32.5 m/s |
| Heavy | up and down once a second | 9 m | 29.0 m/s | 29.9 m/s |
| Storm | 35 degrees down | 56 m | 63.6 m/s | 67.6 m/s |
| Storm | level | 75 m | 64.8 m/s | 68.0 m/s |
| Storm | 35 degrees up | 81 m | 60.0 m/s | 63.0 m/s |
| Storm | 3 s up, then 5 s down | 55 m | 56.5 m/s | 60.8 m/s |
| Storm | up and down once a second | 73 m | 66.6 m/s | 69.3 m/s |

## Cables pass through buildings

A checkbox above the presets, **on by default**. It is not part of a preset, so switching presets leaves it alone.

- **On:** once a hook is out, a building in the way never cuts, bends or shortens its cable. It still ends when you let go, when its wall is gone, or when you climb over a ledge.
- **Off:** a building between you and the hook ends the cable after about a third of a second, as in earlier versions.

You still aim at places you can see, and your body still hits everything. If a cable pulls you against a wall, you slide up and around it, or out from under a roof. Letting go or kicking off always works, and automatic hooks look for another way. Heavy climbs slowly: from under a ledge on a tall wall it can take about 9 seconds.

## Hooks let go by themselves

A checkbox above the presets, **off by default**, also for people with older settings. Switching presets leaves it alone.

- **Off:** a cable holds until you let go. Besides you, only four things end it: its wall is gone, a building cuts it while **Cables pass through buildings** is off, you climb over a ledge, or you leave the mode or start over.
- **On:** a cable you are reeling lets go once you are past its hook. With two, the one behind you or the nearer of two crossed ones goes first. This is how it was before, for every preset but Heavy, which now follows the checkbox too.
- **Automatic hooks** let go for you either way.

If you keep reeling past a hook, the winch gives way instead of whirling you round on a few metres of cable. You swing round the hook, about 10 m from it with Flow, and can let go in any direction. Hold on longer and you slow down and end up hanging at the hook, or between two of them. On touch the cables reel by themselves, so the same happens there until you tap the hook again.

## Well-timed release

Let the last cable go at the best moment and you hear two soft notes and see a small flash at your hip. That moment is where the cable stops helping: before it the pull still carries you further, after it the hook behind you already holds you back. Letting go there flies further than a bit earlier or later.

- It needs a real swing or pull: 0.45 s and 10 m on the cable, and half the top speed. The window is 0.1 s to each side.
- **It only tells you.** It never changes your speed or your flight.
- No cue for cables that end by themselves, for quick taps, for swings where the moment makes no difference, or with automatic hooks.
- Turn it off with **Cue for a well-timed release** in the **Maneuver Gear** tab.

Swings and pulls in the town, let go at that moment and a quarter of a second to each side, then flown on until 10 m below the swing:

| Preset | Reeling | Swings | Further than 0.25 s earlier | Further than 0.25 s later | Gain on average, over earlier and later | Part of the swing that gets the cue |
|---|---|---|---|---|---|---|
| Flow | No | 100 | 96% | 95% | 6 m, 4 m | 7% |
| Flow | Yes | 106 | 96% | 82% | 13 m, 16 m | 11% |
| Pulse | No | 100 | 96% | 95% | 6 m, 4 m | 7% |
| Pulse | Yes | 106 | 96% | 82% | 13 m, 16 m | 11% |
| Pendulum | No | 94 | 93% | 98% | 5 m, 7 m | 7% |
| Pendulum | Yes | 104 | 95% | 90% | 15 m, 20 m | 11% |
| Nimble | No | 9 | 100% | 100% | 6 m, 4 m | 10% |
| Nimble | Yes | 19 | 100% | 74% | 4 m, 5 m | 9% |
| Glide | No | 111 | 100% | 99% | 15 m, 7 m | 8% |
| Glide | Yes | 84 | 100% | 93% | 41 m, 28 m | 13% |
| Heavy | No | 97 | 100% | 84% | 7 m, 3 m | 9% |
| Heavy | Yes | 97 | 96% | 84% | 10 m, 6 m | 10% |
| Storm | No | 87 | 98% | 90% | 28 m, 12 m | 8% |
| Storm | Yes | 96 | 98% | 81% | 43 m, 48 m | 14% |

Scripted players that do not aim for it get it on 1 to 8 % of their releases.

## Hook steers momentum

A slider above the presets, 0 by default. Each hook that catches bends your flight toward where you look, or halfway between that and the stick when you steer.

- It only turns your speed and never adds any.
- One hook turns you by up to 50 degrees at full strength, 25 at half, eased over about 0.3 s. Hooks in quick succession share that allowance, which comes back at 60 degrees per second.
- It never turns you round to straight behind, into a wall, or away from the cable that caught.
- It works by hand and with automatic hooks, with every preset. **0.5** is a good first value.

## Air control

Two sliders above the presets, from 0 to 3.0x. They multiply the steering of whatever preset you fly: 1.0x is the preset as it is, 0 is none. Neither makes you faster, and switching presets leaves them alone.

- **Air control** is for free flight, with no hook attached. It does not change where gas pushes.
- **Air control while hooked** is for flying on a cable. The hook still pulls you in; more control lets you swing out further on the way. When the flight points across the way to the hook, the extra fades. On two cables, 0 also stops the stick from choosing between them.

Flow, one second of holding forward and right at 45 m/s while one hook reels you in:

| Air control while hooked | 0 | 1.0x | 2.0x | 3.0x |
| :--- | ---: | ---: | ---: | ---: |
| Turned | 0° | 11° | 32° | 38° |
| To the side | 0 m | 6 m | 17 m | 26 m |

For Flow, **1.5x** in the air and **2.0x** while hooked are good first values. With automatic hooks the stick still picks where the hooks go, also at 0.

## Hook breaks your fall

Another slider above the presets, 0 by default. Each hook that catches takes this share out of your falling speed: 0.5 halves it, 1 stops the fall.

- Only the downward speed changes, eased over 0.15 s. Speed ahead, sideways and upward stays, and nothing is added.
- Two hooks at once count as one. After a catch it does nothing for 0.3 s and is back at full strength after 1.5 s, or at once on the ground, so tapping hooks does not make you hover.
- It leaves falls slower than 3 m/s alone, and dives with crouch held.
- With Hook steers momentum the fall is broken first; then what is left of the flight turns.
- It works by hand and with automatic hooks, with every preset. **0.5** is a good first value. In the practice town it changed the average speed of Flow by at most 1% and made it fly up to 3 m higher. Automatic Nimble flew at 25 instead of 14 m and 5% faster.

## Cable bounce

Another slider above the presets, 0 by default. Above 0 the cables are springy: they stretch when they take your weight and lift you back.

- You dip at the bottom of a swing and rise after it, and a fall ends in a soft catch.
- It gives back what it took and adds nothing: speed and height never hold more than the winch and gravity put in. In the practice town Flow's average speed changed by 1 m/s or less, and no preset's rose by more than 1.3 m/s. Because less speed is lost when a cable catches, reeling in time with the bounce can swing higher than without it.
- You feel it most when you swing or fall into a cable. A reel that hauls you straight in takes up the cable as you come, so there is little to stretch.
- It works with one or two hooks, the reel, letting cable out, the sliders above and automatic hooks, with every preset. The marks on a cable move apart as it stretches.
- **Catch softness** is something else: how long a cable takes to pull tight. The more bounce, the less of it is used.

Flow, falling at 20 m/s into 40 m of cable:

| Cable bounce | 0 | 0.5 | 1 |
| :--- | ---: | ---: | ---: |
| Stretches | 0 m | 2.5 m | 6.4 m |
| Lifts you back by | 0 m | 2.8 m | 8.0 m |
| Calm after | 0.2 s | 2.2 s | 7.2 s |

**0.4** is a good first value.

## Settings

| Main | Range | Flow | Pulse | Pendulum | Nimble | Glide | Heavy | Storm | What it does |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :--- |
| Top speed | 15–120 m/s | 46 | 46 | 46 | 26 | 46 | 44 | 78 | Speed that gas can reach. Dives and good reeling may pass it and ease back. |
| Reel power | 0–120 m/s² | 56 | 56 | 56 | 62 | 44 | 34 | 84 | How hard the winch pulls you toward your hooks. |
| Reel speed | 5–110 m/s | 48 | 48 | 48 | 22 | 42 | 31 | 76 | Speed the winch can pull you to. Faster than that it only holds on. |
| Gas power | 0–120 m/s² | 34 | 34 | 34 | 8 | 34 | 22 | 60 | Push while you hold gas, toward your move direction or where you look. |
| Gas burst | 0–30 m/s | 7 | 14 | 7 | 4 | 7 | 5 | 12 | Speed added at once each time you press gas. |
| Burst wait | 0.3–6 s | 0.3 | 3 | 0.3 | 0.3 | 0.3 | 0.3 | 0.3 | Time from one burst of gas to the next. A press before that does nothing, but a push you hold goes on. At 0.3 every press pushes. |
| Gas tank | 0.5–20 s | 8 | 8 | 8 | 1.5 | 8 | 4.5 | 10 | How long a full tank lasts. |
| Gas refill | 0–5 x | 1 | 1 | 1 | 0.35 | 1 | 0.5 | 1.7 | Seconds of gas regained per second in the air. Four times that on the ground. |
| Unlimited gas | on / off | off | off | off | off | off | off | off | The tank never empties. |
| Gravity | 4–40 m/s² | 20 | 20 | 20 | 22 | 17 | 25 | 20 | Higher feels heavier, lower gives more hang time. |
| Cable reach | 20–160 m | 95 | 95 | 95 | 34 | 80 | 70 | 120 | Farthest surface a hook can catch. |
| Aim assist | 0–1 | 0.75 | 0.75 | 0.75 | 0.25 | 0.75 | 0.45 | 0.85 | 0 hooks exactly where you point. Higher searches more of each side for a good spot. |
| Hook spread | 0–60 deg | 26 | 26 | 26 | 18 | 28 | 26 | 26 | How far apart the two hooks look for their places. In tight spots they may come closer, but never share one. 0: each hook looks for itself. |
| Hook buttons | Hold / Press / Tap or hold | Hold | Hold | Hold | Hold | Hold | Hold | Hold | Hold: hooked while pressed. Press: again to let go. Tap or hold: a tap stays hooked, a longer press lets go with the button. |
| Reel by itself | on / off | off | off | off | off | off | off | off | Cables reel in as soon as they catch, without the reel button. |

| Cables | Range | Flow | Pulse | Pendulum | Nimble | Glide | Heavy | Storm | What it does |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :--- |
| Hook speed | 60–1000 m/s | 340 | 340 | 340 | 400 | 340 | 200 | 600 | How fast a hook flies out. |
| Catch softness | 0.02–0.5 s | 0.12 | 0.12 | 0.12 | 0.06 | 0.14 | 0.1 | 0.1 | How gently a cable pulls tight. |
| Momentum kept | 0–1 | 0.95 | 0.95 | 0.95 | 0.9 | 0.95 | 0.8 | 0.97 | Share of your speed that survives when a cable pulls tight. |
| Passing distance | 0–12 m | 4 | 4 | 4 | 1.2 | 5 | 1.5 | 5.5 | Reeling flies past a hook this far from its wall. 0 pulls straight at it. |
| Search width | 10–85 deg | 55 | 55 | 55 | 35 | 60 | 50 | 55 | How far to its own side each hook looks at full aim assist. |
| Reel bite | 0–2 | 1.2 | 1.2 | 1.2 | 1 | 0 | 1.2 | 1.2 | Extra pull at the moment the reel takes the load. Gone after about half a second. |
| Pull to the hook | 0–1 | 0.8 | 0.8 | 0.8 | 0.8 | 0 | 0.8 | 0.8 | How much the reel pulls you round toward the hook when you are already fast. |
| Steering on a cable | 0–1 | 0.35 | 0.35 | 0.35 | 0.7 | 1 | 0.3 | 0.35 | Share of air steering and air push that is left while hooked. Air control while hooked multiplies the result, with any preset. |
| Long pulls | 0–1 | 1 | 1 | 1 | 0 | 0 | 1 | 1 | Hooks look further ahead. Automatic hooks stay with one until you get there, then let you fly. |
| Re-hook while held | on / off | off | off | off | off | off | off | off | Off: one press, one hook. On: a held button hooks the next spot after a cable ended by itself. |

| Body and camera | Range | Flow | Pulse | Pendulum | Nimble | Glide | Heavy | Storm | What it does |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :--- |
| Air steering | 0–240 deg/s | 65 | 65 | 65 | 170 | 80 | 40 | 95 | How fast flight turns toward the direction you hold. Costs no speed. The two Air control sliders multiply it, with any preset. |
| Air push | 0–40 m/s² | 9 | 9 | 9 | 26 | 11 | 7 | 14 | How hard holding a direction pushes you in the air. The two Air control sliders multiply it, but add no speed. |
| Air resistance | 0–0.6 /s | 0.1 | 0.1 | 0.03 | 0.15 | 0.05 | 0.07 | 0.09 | Share of your speed lost every second at top speed. |
| Run speed | 3–20 m/s | 9 | 9 | 9 | 10 | 9 | 8 | 11 | Speed on foot. |
| Jump speed | 3–20 m/s | 9 | 9 | 9 | 10 | 9 | 8.5 | 11 | Upward speed of a jump. |
| Wall kick | 0–20 m/s | 10 | 10 | 10 | 10 | 10 | 8 | 14 | Push off a wall when you jump against it. 0 turns it off. |
| Wall and ground help | 0–1 | 0.85 | 0.85 | 0.85 | 0.25 | 0.85 | 0.35 | 0.95 | How much flight bends along walls and the ground instead of crashing. |
| Slide braking | 1–40 m/s² | 7 | 7 | 7 | 22 | 7 | 9 | 6 | How quickly you slow down after a fast landing. |
| Camera help | 0–1 | 0.3 | 0.3 | 0.3 | 0.1 | 0.3 | 0.2 | 0.3 | How strongly the view drifts toward your travel direction. |
| Precision | 0–1 | 0 | 0 | 0 | 1 | 0 | 0 | 0 | For tight courses: hooks take near spots right where you aim, cables get shorter, and you stop quickly when you let go of the stick. |
| Speed is earned | on / off | off | off | on | off | off | off | off | Without gas or reel, speed and height together never rise in flight and slowly run down. The stick steers and brakes, but does not push. |

## Files

All in [`mods/maneuver-gear`](../maneuver-gear):

| File | What it is |
| :--- | :--- |
| `core/maneuver_gear.h/.c` | The mod: hooks, cables, winch, gas, flight, ground, settings, presets, events |
| `anim/gear_anim.h/.c` | Optional character animation, using the clips of [`swing-poses`](../swing-poses/README.md) |
| `core/practice_town.h` | The town of the sandbox as a list of boxes, also used by the tests |
| `core/practice_course.h` | The obstacle course: its boxes, platforms, and the rules of a run |
| `core/course_run.h` | A scripted player for it, for the tests |
| `training/gear_strike.h/.c` | Optional: what a slash meets along the way flown, and how hard. Knows nothing of the movement; targets may move |
| `training/gear_release.h/.c` | Optional: whether a cable was let go at the best moment. Reads the state and changes nothing |
| `training/practice_dummies.h` | The training dummies: places, sizes, hooks on them, the way round them, and the rules of a round |
| `training/dummy_pilot.h`, `training/test_gear_training.c` | A scripted player for them and the tests. `--report` prints the table above, `--release` that of the well-timed release |
| `core/flight.h` | Scripted players for the tests |
| `core/test_maneuver_gear.c` | Tests. `--report` prints the flight tables above |
| `anim/test_gear_anim.c` | Tests of the animation. `--report` prints what was measured |
| [`PORTING.md`](../maneuver-gear/PORTING.md) | Putting it in a game |
| [`DESIGN.md`](../maneuver-gear/DESIGN.md) | Why it works the way it does |

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/maneuver-gear/core/maneuver_gear.c mods/maneuver-gear/core/test_maneuver_gear.c -lm -o test_maneuver_gear && ./test_maneuver_gear
```

## Credits

- **Author & Maintainer:** KaboWabo/Kabosune (me :3)
- **AI Assistance:** Claude Opus 5.6

[MIT](../../LICENSE)
