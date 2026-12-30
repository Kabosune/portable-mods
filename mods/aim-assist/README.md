# aim-assist

Aim assist in plain C11, for any gun, any camera and any look device, after the multiplayer aim assist of Titanfall 2. The host passes in the view, what each device would turn it by and the targets, and gets those turns back changed, plus a turn to add. It knows nothing about guns and does not need `pilot-guns`.

## What it does

For a controller's stick, as in the game:

1. **Slowdown.** While the aim is on a target, the stick turns the view at 65% speed. After leaving, that lasts 0.1 s and fades over the next 0.1 s.
2. **Letting go.** If the target crosses fast and your stick moves along with it, you get the stick's full speed back.
3. **Follow.** While you use a stick or are in the air, the view turns along with 60% of the target's motion around you, yours included. You track the rest.
4. **Pull.** While the zoom comes in, the view closes in on the chest: to a quarter of the error for rifles and most pistols, to half for SMGs and the Smart Pistol. It needs a start within 7° at most, and works again 0.6 s after the last zoom.

It does not bend bullets, and it never moves the view for a player who stands still and touches nothing, apart from the pull.

## Touch, mouse, trackpad and gyro

**These are our own design.** The game has no touch version, and it switches the assist off for a mouse. They use the same slowdown, follow and pull, with rules of their own, because they give a distance moved and not a turning speed:

- **Flicks are free.** The assist fades out from one screen height per second and is gone at three. A flick across a target ends exactly where it would without assist, and what is left of it behind the target is not slowed either.
- **Touch:** the view follows a target only while a finger looks around or pushes the touch move stick. **Mouse and gyro:** only while they move or the player walks. **Trackpad:** while a finger is on it or the player walks. Nothing moves after letting go.
- **The pull** works for each device that is on.
- **Edge turning** goes past the assist, and lets go of the target.

| Device | At the start | Strength |
| :--- | :--- | :--- |
| Controller stick | on | 1 |
| Touch | on | 0.8 |
| Mouse | off | 0.5 when switched on |
| Trackpad | off | 0.8 when switched on |
| Gyro | on in the sandbox | 0.5 |

**Why 0.8 for touch:** with a simulated thumb, a slow swipe stays on the body about 35% longer and the error behind a strafing target falls by about 40%. The follow then does 48% of the tracking. More than 0.8 would do over half of it, which comes close to aiming by itself.

The device used last counts. Changing it keeps the target and never moves the view. A clear movement of a device *without* assist switches the stick's off for 2 s and until the stick is used again, as the mouse does in the game. Its own turns stay exactly as they are, and so do those of Flick Stick.

## Strength

For the stick, strength 1 is the game. 0 is off. In between every part gets weaker together. Up to 10x is available for extra help. At steady aim, follow is complete from about 1.7x and slowdown from about 2.6x; above that only the zoom pull grows. Slowdown leaves at least 10% of input, follow covers at most the target movement, and zoom pull closes a larger fraction of the remaining gap. Slowdown, follow and pull also have a strength of their own, and range, area size and timing can be changed ([PORTING.md](PORTING.md#7-player-settings)).

## Files

- `core/aim_assist.h`, `core/aim_assist.c`: the module
- `core/look_stick.h`, `core/look_stick.c`: the game's stick turn speeds, optional and usable alone
- `core/test_aim_assist.c`, `core/test_look_stick.c`: the tests
- [PORTING.md](PORTING.md): how to connect it, every value with its source, and what is still open

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/aim-assist/core/aim_assist.c mods/aim-assist/core/test_aim_assist.c -lm -o test_aim_assist && ./test_aim_assist
gcc -std=c11 -O2 -Wall -Wextra -Werror mods/aim-assist/core/look_stick.c mods/aim-assist/core/test_look_stick.c -lm -o test_look_stick && ./test_look_stick
```

## Credits

- KaboWabo/Kabosune (me :3)
- AI assistance: Claude Opus 5.6
