# Design notes

Why Maneuver Gear works the way it does. The code is `core/maneuver_gear.c`.

## Cables

- **Pull, never push.** Each cable is a one-sided limit on the distance to its hook. Inside that distance it does nothing.
- **The winch is a force, not a shrinking length.** Two cables that both insist on getting shorter ask for the impossible as soon as you are between the hooks, and a solver answers with jitter or a yank. Here the winch pushes the body along the sum of the directions to the hooks, and each length only follows the body in. Two hooks simply pull between them.
- **Speed is turned, not lost.** When a cable pulls tight, the part of the speed that pointed away from the hook has to go. A share (**Momentum kept**) is given back along the motion that is left, and never more than was lost, so a catch cannot create speed.
- **A soft catch.** A tightening cable gives way for a moment (**Catch softness**), which spreads the pull over several frames.

## Keeping it flowing

Reeling straight at a hook ends on the wall next to it. What makes the default preset flow:

- **Passing distance** aims the winch beside the hook, away from its wall.
- **Let go when past** releases a reeled cable once the hook is behind you. Until then a passed cable slips, or it would turn into an orbit.
- Automatic hooks, or **Re-hook while held**, find the next spot without a press.
- With one hook ahead and one behind, the one behind lets go; otherwise the winches work against each other.
- Without reeling, a swing takes in just enough cable to clear the ground.
- Facing a wall with nothing else in reach, the search looks up it, so there is a way out.

**Heavy** turns the first group mostly off, for players who want to do it themselves.

## One press, one hook

A held button once hooked again a tenth of a second after its cable had ended, and a tapped one did so with no finger down. That flew by itself, which is what automatic hooks are for. Now a cable that ends takes its press with it. The shared button then adds what is missing instead of taking the other cable in, so one press is enough to go on.

## Hook steers momentum

The catch sets a goal and an angle; the turn then eases in and out like a damped spring. Turning a velocity cannot change its size, so chaining hooks cannot gain speed from it. The allowance is shared by both hooks and refills slowly: otherwise two hooks at once, or mashing, would turn on the spot. The goal is flattened along any wall ahead and never points away from the new cable, because either would only turn the speed into a hard pull. The cables and walls are solved after it, as always.

## Walls and ground

A few rays look ahead along the flight. **Wall and ground help** turns the speed along a surface before it is reached, or up a wall that is met head on, without changing the speed. It never turns it downward.

## Aim

Each hook searches its own side of the view. Surfaces are scored by angle, distance and height, and by whether the line to them is free. With **Aim assist** at 0 only the crosshair counts. Hooks fly to a real surface and the mark on screen comes from the same search, so it does not promise something else than the button does.

## Automatic hooks

The stick is the whole intent. While it is held in flight, the hooks search where it points; released, they let go. Everything else follows from that:

- **One side at a time**, left and right in turns, or the inner side of a turn. The second hook comes when the first is nearly passed, or while there is speed to gain.
- **Letting go early.** A hook that can only pull back, up more steeply than asked, or away from the stick is dropped at once.
- **Round walls.** A few rays along the stick find a wall across the way, and the search turns to the smallest way round it. Looking over a roof goes over it. With nothing in reach for a moment, it looks further round, but never behind.
- **The camera asks for height.** Its pitch, smoothed and with a neutral band, shifts which hooks are liked, how steep a climb is allowed and when to let go. Looking up moves the work of the winch to the bottom of the swing. Looking down turns the pull forward and waits for the drop.
- **No free energy.** The camera only changes what the hooks and the winch do. Without a hook, looking up and down changes nothing; the tests compare the paths bit by bit.

It raises some settings of the preset while it is on (at least 2.3 times gravity of reel power, for example), because a player who cannot time the reel needs a winch that climbs.

## Gas and the camera

Gas once followed the exact view, so the usual slightly lowered camera pushed you down. Now the direction comes from the stick and is tilted by the view outside a small band, which also makes backward and sideways gas rise when you look up.

## Frame rate

Everything runs in steps of at most 1/240 s. The tests fly the same input at 30, 60, 144 fps and with uneven frames, and compare where it ends.

## Animation and effects

The size of the body's swing comes from the flight: height gained under a pulling cable makes it bigger, with the legs driving through the bottom and a stretched body on the way up, and height given up makes it small and tucked. The camera adds a small, smoothed hint, so glancing around does not move the body.

`anim/` and the sandbox effects read the state as `const`. The sandbox test flies the same 15 s with everything on and everything off and requires the exact same end point.
