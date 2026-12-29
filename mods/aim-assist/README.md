# aim-assist

Controller aim assist in plain C11, for any gun and any camera, after the multiplayer aim assist of Titanfall 2. The host passes in the view, the stick's turn and the targets, and gets back the changed stick turn plus a turn to add. It knows nothing about guns and does not need `pilot-guns`.

## What it does

1. **Slowdown.** While the aim is on a target, the stick turns the view at 65% speed. After leaving, that lasts 0.1 s and fades over the next 0.1 s.
2. **Letting go.** If the target crosses fast and your stick moves along with it, you get the stick's full speed back.
3. **Follow.** While you use a stick or are in the air, the view turns along with 60% of the target's motion around you, yours included. You track the rest.
4. **Pull.** While the zoom comes in, the view closes in on the chest: to a quarter of the error for rifles and most pistols, to half for SMGs and the Smart Pistol. It needs a start within 7° at most, and works again 0.6 s after the last zoom.

It does not bend bullets, and it never moves the view for a player who stands still and touches nothing, apart from the pull.

**Only the look stick gets it.** A clear mouse movement switches it off for 2 s and until the stick is used again. Mouse, trackpad, touch, gyro and Flick Stick turns go around the module and stay exactly as they are.

Strength 1 is the game, 0 is off. In between every part gets weaker together. Slowdown, follow and pull also have a strength of their own, and range, area size and timing can be changed ([PORTING.md](PORTING.md#7-player-settings)).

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
