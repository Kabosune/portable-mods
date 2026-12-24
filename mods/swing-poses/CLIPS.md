# Clips

Each picture shows a clip from start to end, left to right: from the side (it faces right), and below that from the front.

**Kinds.** A *loop* goes round. A *one-shot* stops on its last pose. A *sweep* has no length: its time is a place from 0 to 1 that you
move along yourself, forward or back, as fast as you like. The sweeps cover an arc under a line: 0 is the back end, 0.5 the lowest
point, 1 the front end.

**Hands holding on** are drawn reaching up along the body; the player puts them exactly on your line. `sp_clip_sample(..., mirrored, ...)`
and `sp_layer_t.mirrored` change left and right over, so every one-handed clip also exists for the left hand.

**Turns.** One-shots that turn over end the way up they began, so whatever comes next blends in without unwinding.

<!-- table -->
| Clip | Length | Kind | Hands holding on | What it looks like |
| :--- | :--- | :--- | :--- | :--- |
| `hang_arch_kick` | 0..1 | sweep | right | chest out, one long line at the bottom, then both legs kick up in front |
| `hang_air_run` | 0..1 | sweep | right | long running strides through the air, the free arm against the leg |
| `hang_tuck_open` | 0..1 | sweep | right | rolls into a ball at the bottom, then bursts open wide |
| `hang_ankle_on_knee` | 0..1 | sweep | right | lounges side on with an ankle over the other knee; a small salute at the front end |
| `hang_split_leap` | 0..1 | sweep | right | one leg stretched far back, then a dancer's split |
| `hang_full_twist` | 0..1 | sweep | right | arches, then turns once around the line on the way up |
| `hang_legs_ahead` | 0..1 | sweep | right | both legs held up straight ahead, so the body stays short below the hips |
| `hang_leg_folded` | 0..1 | sweep | right | one leg folded under, one straight ahead, the free hand trailing low |
| `hang_still` | 6.8 s | loop | right | one hand, ankles crossed, turning slowly and looking around |
| `hang_still_both` | 5.2 s | loop | both | both hands, the knees drawn up and let down again |
| `reach_up_lunge` | 0.55 s | one-shot | right | the right arm shoots up, shoulder first, and the left knee follows |
| `reach_up_knees_snap` | 0.55 s | one-shot | right | both knees snap up with the reach, then shoot out behind |
| `reach_up_side_whip` | 0.55 s | one-shot | right | turned half away, the hips come round after the arm |
| `reach_up_both` | 0.55 s | one-shot | both | arches, both arms up, then a pull that folds the body |
| `push_off_reach_up` | 0.6 s | one-shot | right | from a crouch, a long push off one leg with the right arm up |
| `flip_back_straight` | 1.45 s | one-shot | - | one slow back flip, stretched out, arms wide |
| `flip_back_two_twists` | 1.5 s | one-shot | - | one back flip with two twists, arms crossed over the chest |
| `flip_back_kick_tuck` | 1.3 s | one-shot | - | a back flip kicked round by one straight leg, ending in a tuck |
| `flip_front_scissor` | 1.35 s | one-shot | - | one front flip, legs split like scissors |
| `flip_back_double_tuck` | 1.7 s | one-shot | - | two tight back flips holding the shins; needs a lot of air |
| `cartwheel_split` | 1.45 s | one-shot | - | a sideways turn, legs split wide, then snapped together |
| `barrel_roll_flat` | 1.25 s | one-shot | - | stretched out flat with one fist ahead, once around the long axis |
| `leap_long_reach` | 1.2 s | one-shot | - | no turn: thrown out long and flat, one hand ahead, then gathered in |
| `spin_shoe_grab` | 1.35 s | one-shot | - | a flat spin, one hand holding a shoe |
| `recline_midair` | 1.4 s | one-shot | - | leans back with hands behind the head and legs crossed |
| `hop_knee_up` | 0.8 s | one-shot | - | short: one knee and one fist up, and ready again |
| `leap_off_ground` | 0.6 s | one-shot | - | both arms swing up out of a crouch, one knee leads |
| `air_rise` | 2.2 s | loop | - | going up: chest open, arms trailing, one knee forward |
| `air_float` | 3.2 s | loop | - | weightless: gathers itself in and spreads out again |
| `fall_pedal` | 1.5 s | loop | - | falling upright, legs pedalling, arms circling against them |
| `fall_side_on` | 2.6 s | loop | - | falling half side on, one arm high, one knee up |
| `fall_spread` | 2.0 s | loop | - | falling flat on the belly, elbows bent, arms and legs wide |
| `dive_arms_ahead` | 1.1 s | loop | - | head first, both hands leading, a slow kick of the feet |
| `air_legs_down` | 1.0 s | loop | - | legs reaching down for the ground, arms out |
| `land_soft` | 0.62 s | one-shot | - | the knees give and come up again |
| `land_kneel` | 1.15 s | one-shot | - | down on one knee, one hand low, a breath, and up |
| `land_roll` | 0.85 s | one-shot | - | over one shoulder and back onto the feet, ending in a step |
| `wall_hold` | 2.4 s | loop | - | facing a wall, hands and feet on it, looking around |
| `wall_brace` | 0.7 s | one-shot | - | arms and legs take the push of a wall and open again |
| `wall_slam` | 1.0 s | one-shot | - | flat against a wall, the head turned away, then shaken off |
| `wall_climb` | 0.62 s | loop | - | running steps up a wall, the hands pulling in turn |
| `wall_run_beside` | 0.6 s | loop | - | running along a wall on the right, that hand on it |
| `wall_back_crouch` | 1.8 s | loop | - | a wall behind, the feet up on it, ready to go |
| `wall_kick_off` | 0.85 s | one-shot | - | wound up with the back to a wall, one long push, and open |
| `line_haul_up` | 0.75 s | one-shot | - | both hands haul down on the line and the knees shoot up |
| `slide_low` | 1.3 s | loop | - | on one hip, a leg ahead, the other folded, a hand trailing |
| `run_brake` | 0.5 s | one-shot | - | heels in, leaning back, and upright again |
| `quick_back_tuck` | 0.82 s | one-shot | - | a pull on the arms, one tight back flip, and open |
| `quick_back_split` | 0.86 s | one-shot | - | a back flip laid out long, one leg thrown over after the other |
| `quick_back_twist` | 0.9 s | one-shot | - | one back flip with one twist, arms crossed over the chest |
| `quick_front_pike` | 0.84 s | one-shot | - | one front flip folded over straight legs |
| `quick_side_tuck` | 0.82 s | one-shot | - | a sideways turn over the right shoulder, one knee held, one leg out |
| `quick_screw` | 0.88 s | one-shot | - | thrown out flat, once around the long axis, feet down again |
<!-- table -->

The three landings carry their own height: with the hips' rest place given as usual, the lowest point of the body is on the ground.
In `land_roll` that is the back; something worn on the back dips a few centimeters into the ground.

## Hanging, over an arc

![hanging 1](sheets/hanging_1.png)
![hanging 2, and hanging still](sheets/hanging_2.png)

## An arm shoots up

![reaching up](sheets/reaching_up.png)

## Free in the air, once

![tricks 1](sheets/tricks_1.png)
![tricks 2](sheets/tricks_2.png)

## Free in the air, once, and quick

The turn is over after about half a second, so they fit between two short swings.

![quick tricks](sheets/tricks_quick.png)

## Free in the air, for as long as it takes

![in the air](sheets/in_the_air.png)

## Landing

![landing](sheets/landing.png)
