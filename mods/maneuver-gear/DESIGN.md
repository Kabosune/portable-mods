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
- **Hook again while held** lets a held button find the next spot.
- With one hook ahead and one behind, the one behind lets go; otherwise the winches work against each other.
- Without reeling, a swing takes in just enough cable to clear the ground.
- Facing a wall with nothing else in reach, the search looks up it, so there is a way out.

**Heavy** turns the first group mostly off, for players who want to do it themselves.

## Walls and ground

A few rays look ahead along the flight. **Wall and ground help** turns the speed along a surface before it is reached, or up a wall that is met head on, without changing the speed. It never turns it downward.

## Aim

Each hook searches its own side of the view. Surfaces are scored by angle, distance and height, and by whether the line to them is free. With **Aim assist** at 0 only the crosshair counts. Hooks fly to a real surface and the mark on screen comes from the same search, so it does not promise something else than the button does.

## Frame rate

Everything runs in steps of at most 1/240 s. The tests fly the same input at 30, 60, 144 fps and with uneven frames, and compare where it ends.

## Animation and effects

`anim/` and the sandbox effects read the state as `const`. The sandbox test flies the same 15 s with everything on and everything off and requires the exact same end point.
