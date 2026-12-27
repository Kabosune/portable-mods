# Design notes

Why Maneuver Gear works the way it does. The code is `core/maneuver_gear.c`.

## Cables

- **Pull, never push.** Each cable is a one-sided limit on the distance to its hook. Inside that distance it does nothing.
- **The winch is a force, not a shrinking length.** Two cables that both insist on getting shorter ask for the impossible as soon as you are between the hooks, and a solver answers with jitter or a yank. Here the winch pushes the body along the sum of the directions to the hooks, and each length only follows the body in. Two hooks simply pull between them.
- **Speed is turned, not lost.** When a cable pulls tight, the part of the speed that pointed away from the hook has to go. A share (**Momentum kept**) is given back along the motion that is left, and never more than was lost, so a catch cannot create speed.
- **A soft catch.** A tightening cable gives way for a moment (**Catch softness**), which spreads the pull over several frames.

## Hauled, not carried

The first Flow felt as if the cables carried the player around. Measured on a cable, they hardly pulled at all: at cruising speed the reel had reached its speed limit and faded out, while steering turned the flight as hard as the winch did, and hooks lasted half a second before the next one took over. Four settings change that, and **Glide** keeps them all neutral:

- **Pull to the hook** splits the pull. The part along the flight still gives way to the speed limit, so nothing gets faster. The part across it stays, and brings you round to the hook at any speed.
- **Reel bite** makes the pull strongest as the reel takes the load, and it swells over a few frames so that neither the body nor the camera jolts.
- **Steering on a cable** leaves the stick a share of its air steering. It comes back in full when the stick asks for quite another way, or turning round would be a fight with your own cable.
- **Long pulls** scores hooks further ahead and closer to the line of flight higher, and walls you would fly straight into lower.

More gravity and air resistance than before make the pull and the flight after it something you can feel, and keep the average speed where it was.

## Cables pass through buildings

Cutting a cable at every corner is realistic and feels like a fault, because you cannot see it coming. So by default only the surface the hook sits in counts: a short ray looks for it from close by. Aiming is separate and still needs a free line, so nothing hooks a place you cannot see.

A cut used to hide some cases, which now need an answer of their own:

- **Pressed against a wall.** The winch would hold you there. After 0.15 s it works along the surface instead: up a wall, out from under a roof, then past the edge. The cable gets a little slack meanwhile, and the stick chooses the side. Automatic hooks let go.
- **Whirling round a hook.** Swinging past at the right speed, you never pass it. With Hooks let go by themselves, once all the way round counts as having passed.
- **Two short cables pulling apart** could fling you. The cables may no longer add more speed than a strong winch would.

With the setting off none of this runs, and flights are identical to the version before it.

## Keeping it flowing

Reeling straight at a hook ends on the wall next to it. What makes the default preset flow:

- **Passing distance** aims the winch beside the hook, away from its wall.
- **Hooks let go by themselves** releases a reeled cable once the hook is behind you. Until then a passed cable slips, or it would turn into an orbit. It is off by default: see below.
- Automatic hooks, or **Re-hook while held**, find the next spot without a press.
- With one hook ahead and one behind, the one behind lets go too.
- Without reeling, a swing takes in just enough cable to clear the ground.
- Facing a wall with nothing else in reach, the search looks up it, so there is a way out.

## Cables that wait for you

Letting go is the skill of this kind of flight, so by default no cable does it for you. Reeling past a hook then needs an answer. The winch keeps pulling and the cable is short, which made a whirl of more than one turn a second, and at the hook itself Nimble shook.

- **The winch gives way.** From the moment the hook is passed, a cable may turn the flight by about 2.6 rad/s and no more. Beyond that it pays out, so the circle gets as wide as the speed needs. What the cable takes out of the speed goes into the swing, never more than was there.
- **It comes to rest.** After about a second, close to the hook or between two that pull apart, the speed fades. Holding on ends in hanging there and not in circling for ever.

This starts only once a hook has been passed or is being circled fast. The way there is the same with the setting on or off.

## When to let go

How far a flight still goes, from a point and a velocity down to some height, is `x + v_ahead * t`, with `t` the time to fall there. Free flight keeps that sum constant. A cable changes it by its pull times the gradient of the sum: a metre per second ahead is worth `t` metres, one upward `v_ahead / g * (1 + v_up / sqrt(v_up² + 2gh))`. So the best moment is where the pull stands square to that gradient, and the judge only has to watch one sign change. No table of angles, and it holds for a swing, a reel, one cable or two.

- **Before the moment** the judge can only estimate how far off it is, from how fast the value falls. After it, the time is known.
- **Only a clear change counts.** If the value creeps through zero, the moment to let go makes no difference, and a cue would teach nothing.
- **Nimble brakes in the air,** so speed ahead is soon gone there and counts for a tenth. Height is what lasts.
- **Checked by flying.** The tests let go at the moment and 0.25 s to each side in the real movement, and compare how far each flight gets. In the ideal case, with the stick at rest and measured in Flow, Pulse, Glide, Heavy and Storm, the moment is within 0.05 s of the best one on average; pushing the stick ahead moves the best a little later.

## One press, one hook

A held button once hooked again a tenth of a second after its cable had ended, and a tapped one did so with no finger down. That flew by itself, which is what automatic hooks are for. Now a cable that ends takes its press with it. The shared button then adds what is missing instead of taking the other cable in, so one press is enough to go on.

## Hook steers momentum

The catch sets a goal and an angle; the turn then eases in and out like a damped spring. Turning a velocity cannot change its size, so chaining hooks cannot gain speed from it. The allowance is shared by both hooks and refills slowly: otherwise two hooks at once, or mashing, would turn on the spot. The goal is flattened along any wall ahead and never points away from the new cable, because either would only turn the speed into a hard pull. The cables and walls are solved after it, as always.

## Air control

Both sliders multiply what the preset gives, so one value fits them all. Turning a velocity adds no speed; the extra push counts only across the flight, except for flight slower than running.

On a cable, multiplying alone did too little for small angles, where Steering on a cable leaves a third of the stick. Each 1x above the preset therefore also gives back a quarter of what is held back. The pull itself is never made weaker. Instead the extra fades out between about 50 and 80 degrees away from the hook, so the top value bends the way there but does not fly sideways past it.

## Hook breaks your fall

During the brake the downward speed is multiplied by a falling factor, whatever gravity or the winch add meanwhile. At the end exactly the chosen share is gone at any frame rate, and a factor below one cannot add energy. A second catch in that time changes nothing, so both hooks count once. The strength then rests: a brake every 1.5 s is the best that tapping can do, and under Flow's gravity that still sinks at about 16 m/s. The turn of Hook steers momentum waits for the brake to end and is planned with the velocity that will be left.

## Cable bounce

A stretched cable is a spring: soft at first, much stiffer beyond the stretch your own weight makes. So a hang dips visibly while a fast swing, which pulls several times as hard, stretches it only a little further. Short cables stretch less than long ones.

The spring is solved for the end of each step, with its damping. That way it can lose energy but not make any, at any frame rate. The tests keep the books: speed and height never hold more than the start and the winch have given. What the damping takes goes into the swing, as in any other catch. The winch pulls on the same cable, so while reeling only the larger of the two pulls counts.

At very low values the spring is kept soft enough that it never catches harder than a cable without it. A cable that has been reeled past its hook slips instead of stretching.

## Two hooks, two places

Each side used to search from the crosshair outward and prefer a spot only a few degrees to its side, without knowing about the other. On one wall both often took nearly the same place, and with Nimble's exact aim they always did.

- **The two are chosen together.** Every place both searches find is kept, and the best pair wins that is at least **Hook spread** apart and has the left one on the left. If there is none, 60% of the angle will do. Height counts half, because two hooks above each other look and pull like one.
- **Hooks already out are left alone.** The other hook looks for the best place far enough from that anchor, first on its own side.
- **No second place, no second hook.** Doubling up would only add pull. A button that is held waits instead, so the press is not lost.
- **Steady marks.** Places already shown are favoured and may come a little closer than new ones, so turning the camera does not make them flicker.
- **Leaning.** On two cables the stick shifts the pull from one to the other without making it stronger.
- **No extra speed.** Hooks far apart waste less of the pull, so two cables reel to 97.5% of the reel speed.
- **Crossed cables.** When a flight carries the left hook over to the right while both are ahead, the nearer one lets go; it was nearly used up.

At 0 none of this runs, and recorded flights are bit-identical to the version before it.

## Precision

Everything that makes Flow travel well gets in the way in a tight place: it looks for hooks far ahead, flies past them, and bends round walls you wanted to land on. **Precision** switches those habits. At 0, as in every preset but Nimble, none of it runs, and recorded flights are identical to the version before it.

- **Aim** scores the spot under the crosshair, and of two alike the nearer. Hooks catch from 2.5 m away instead of 6.
- **Stopping.** With no cable, letting go of the stick brakes in the air, and pushing across takes out the old direction. Fast landings stop sooner.
- **Walls** in free flight are not bent around, so they can be kicked.
- **Ledges.** Pressed toward a wall whose top is less than 1.9 m above the feet, a hop carries you up. Cables tend to end just under an edge, and without this you hang there.
- **Climbing on a cable** past an edge does not count as having passed the hook.

Automatic hooks work the other way round here. They predict where the flight would land, with the stick as it is, let go, or braking. If it lands, no hook fires and a flying one comes back. Only after three misses in a row does one fire, because a single look can miss the edge of a small platform. Two hooks in a row that get nowhere make it back out of the corner first.

## The obstacle course

The rules live in the core, next to the boxes, so the tests and the sandbox share them. In the sandbox the course is a third physics body. A mesh rounds its corners to its own size, so adding boxes to the town would have moved the town a little and changed every recorded flight there.

**The lava** has one height, `PC_LAVA`: the box that is drawn, the floor rays and bodies hit, and the fall all use it. They used to be two numbers. The floor lay at -14 while a fall counted 9 m below the lower of the two platforms, so it ended 5 to 21 m above the floor. It is 20 m below the lowest platforms because a hook that catches 0.7 s after leaving one dips 6 to 8 m as a rule and up to 16 m at worst. A fall from a platform takes 1.4 to 1.9 s.

**Rings** is long because Nimble's gas refills in flight. Held or in bursts it carries about 55 m past the edge; a schedule tuned by a search comes to about the 95 m of the gap. The boards are tall so that nobody lands on them to refill.

The scripted player also runs in the sandbox, against the real character shape. That found faults the simple test world did not, such as hanging under a ledge and beams in the line of flight.

## The training dummies

They exist to give a swing a purpose: speed and the line decide everything, so the flying is the skill and the button is only the full stop.

- **The way, not the frame.** At 60 m/s a body moves 2 m in a frame of 30 fps, so a slash tests the whole way flown since the last step, for 0.34 s after the press. It also looks 0.12 s back, because a press just after the plate feels right to the player. The tests require the same hits at 30, 60 and 144 fps.
- **Closest point.** A hit counts where the way comes nearest to the plate, not where it first comes into reach, so its speed and side are those of the pass.
- **Only the back.** The plate counts from within 60 degrees of the way it looks. Flying straight through it from the front would otherwise be the easiest line.
- **Damage** rises with about the 1.6th power of speed and is full at 28 m/s, or 0.62 of the preset's top speed if that is less, so that Nimble can finish one in a single hit too.
- **No crash.** Drums are not solid bodies. Flight is turned round them a little before, and only what would still go in is taken away. It never adds speed.
- **Down is easy to see.** The drum breaks loose, drops along its mast and leans at the foot. The light goes out and hooks no longer hold.
- **Ready to move.** Targets carry a speed and a hit is judged relative to them. The carts below use that.

With the activity off none of this is called. 252 flights through the sandbox end bit for bit where they did before it existed.

## The moving carts

A target that turns away is only fun when the player can see it coming and beat it. So each cart has moods, and each mood its own light and sound.

- **Sign, then turn.** The lantern flares for 0.5 to 1.1 s before anything moves. The shield then turns with 20 to 46 degrees a second at most; a player 22 m away at 28 m/s goes round at 73. The tests require the back to be open within 5 s for every cart, from both sides.
- **It gives up.** After 3.5 to 6 s of guarding it rests for a while. Without that, a player who misses often would face a shield that always looks at them.
- **Misses help.** A blow on the shield dazes the cart for a moment, and a weak hit for longer, so the next pass is easier than the last.
- **Hold, not tow.** The tow drags the player along the street behind a car. A drum hangs 9 to 19 m up, and flight is what the round is about, so `gm_vehicle_t.hold` makes a hook swing as on a wall, with its spot going along.
- **No crash, moving.** Leading round is done as seen from the cart. A cart can still turn into the way too late; then what would be a bump becomes a slide along the drum. The speed afterwards is never more than before.
- **Machine aim holds on one spot and pulls to another.** Reeling straight at a hook on the drum ends face first on it, and leading round then picks a side by chance. So the hook sits on the hoop, at most 83 degrees round from the player toward the plate, and the reel pulls to a point 2 m off the skin at the side, 3.5 m behind. From dead ahead that reaches the flank only: over all presets the plate came within reach in about a third of such approaches, before that in two thirds. From behind or beside it rose from about half to four in five.
- **Aim forgives, but asks who is in front.** With the crosshair beside a drum, a building more than 4 m nearer wins. The line to the drum's middle must be free in any case.
- **The same round every time.** Where the carts are depends on the clock and the player alone. They wait for the clock.

## The chase by car

The carts do 3 to 9 m/s, a car 20 and a flyer about 45. A car is only worth taking if it gives something that speed does not.

- **It hides you.** A cart that sees somebody in the air flees with its shield turned to them. Whoever is towed is not noticed, so the slow way reaches an open plate. The moment after the tow is part of it, or the jump off the car would give the player away just before the slash.
- **Still a chase by car, not by foot.** Fleeing carts do 11 to 17 m/s: too fast to run after, always slower than a car. The tests ride to every cart with every preset.
- **One lane each.** Cars all do the same speed, so none runs into another. The carts' lane lies 4.5 m inside, the whole way round, so the two never cross. A cart could at any time stop 16 m behind the one ahead, which is also room for one that has fallen; it falls along its lane, never in front of the cars.
- **One hit is enough.** From a tow the pass has only the 3 to 15 m/s between car and cart. The plates are weak enough for that.
- **The crosshair decides.** Aim help prefers what is close to the crosshair, and here a car and a cart pass 4.5 m apart. What the crosshair touches wins over everything beside it, with the same answer for the mark and the hook.
- **No trap.** Between car and cart there is always more than half a meter, and both push away from themselves. The tests put bodies there from all sides.

## The tall walkers

The carts' rules on a machine that is as tall as a house. Size has to come from how it moves, and must never be what beats the player.

- **Feet stand still.** The body follows its street at an even speed, and one foot at a time steps to where it will be needed half a stride later. A foot on the ground is not moved at all, which the tests check to the bit. It rises slowly and drops fast; body and weight lean over the two that stand.
- **It turns with its feet.** The body turns at a limited rate and the feet step after it, so a turn is seen and heard. It never walks and turns to the player at once.
- **Shins slide in brass sleeves.** Legs of fixed length would need knees 12 m out to the side when it kneels, through the houses. So the knee has a set way out, and the sleeve explains the rest.
- **Two stages.** A plate 25 to 36 m up is hard to reach twice. Kneeling brings it down to 11 to 16 m, holds the shield still, and lets it look up a little. A knee does the same, for whoever comes in low. The first version could be felled in one pass by two quick slashes; now it has to reach its knees first.
- **Turning is slow on purpose.** 14 to 24 degrees a second against 67 for a player who flies round it 24 m off at 28 m/s: the back is open within 4 s in the tests.
- **Ten shapes, one rule.** The body, thighs, shins and feet each lead the flight round them as the drums of the carts do, seen from the part that moves. Within 3.5 m of the street nobody is pushed down, only to the side, so a foot cannot pin anybody. What is falling for good touches nobody.
- **Hooks need no new code in the moves.** Each walker is 13 entries in the traffic list with `hold = 1`: the body, and four places along each leg.
- **Eight, each on its own street.** They do not know of each other, so their routes must never meet, wherever each of them happens to be. A test compares the whole ground each one covers. They get harder by number, and near the start there are the easy ones. Eight with three knees each are 32 targets for a slash, which is all `gear_strike` has room for.

## Walls and ground

A few rays look ahead along the flight. **Wall and ground help** turns the speed along a surface before it is reached, or up a wall that is met head on, without changing the speed. It never turns it downward.

## Aim

Each hook searches its own side of the view. Surfaces are scored by angle, distance and height, and by whether the line to them is free. With **Aim assist** at 0 only the crosshair counts. Hooks fly to a real surface and the mark on screen comes from the same search, so it does not promise something else than the button does.

## Automatic hooks

The stick is the whole intent. While it is held in flight, the hooks search where it points; released, they let go. Everything else follows from that:

- **One side at a time**, left and right in turns, or the inner side of a turn.
- **One place at a time.** With **Long pulls** it stays with a hook until about a third of a second before it, then flies free until it falls at a quarter of top speed or 0.9 s have passed. A sharp turn, a wall ahead, low ground or low speed ends that wait. Without long pulls the second hook comes when the first is nearly passed.
- **A wall close ahead** switches long pulls off for that search, so a roof you steer at is not flown past.
- **Letting go early.** A hook that can only pull back, up more steeply than asked, or away from the stick is dropped at once.
- **Round walls.** A few rays along the stick find a wall across the way, and the search turns to the smallest way round it. Looking over a roof goes over it. With nothing in reach for a moment, it looks further round, but never behind. Standing still it keeps looking there until the hook is out; it once lost sight of it again and hopped on the spot.
- **The camera asks for height.** Its pitch, smoothed and with a neutral band, shifts which hooks are liked, how steep a climb is allowed and when to let go. Looking up moves the work of the winch to the bottom of the swing. Looking down turns the pull forward and waits for the drop.
- **No free energy.** The camera only changes what the hooks and the winch do. Without a hook, looking up and down changes nothing; the tests compare the paths bit by bit.

It raises some settings of the preset while it is on (at least 1.2 times gravity of reel power, for example, and up to 2.1 times when nearly still), because a player who cannot time the reel needs a winch that climbs. The floor used to be 2.3 times, which made automatic Heavy as fast as Flow.

## Gas and the camera

Gas once followed the exact view, so the usual slightly lowered camera pushed you down. Now the direction comes from the stick and is tilted by the view outside a small band, which also makes backward and sideways gas rise when you look up.

In Flow gas is nearly free: eight seconds of it, refilled between pulls, so there is little reason not to tap all the time. Pulse asks what gas is like as a decision. A wait alone was not enough: the push of each tap still added up, and weakening it only made tapping duller. So a press during the wait does nothing at all, uses no gas, and the display says when the next one works. A push that began with a burst may be held, which keeps the long climb out of a street.

## The tap boost's push

A tap used to throw you only upward, which broke the flow of a fast flight. Now it also adds speed toward where you look.

- **Only with the flight.** The push follows the angle between movement and look on the level: whole straight ahead, 0.79 of it at 45 degrees, nothing from 90 on. The curve is flat at both ends, so there is no angle at which it switches on. Looking back is for a hop that keeps your speed; a brake there would punish looking round.
- **The stick stands in for the movement** below 0.5 m/s, where velocity has no useful direction, and hands over to it by 1.5 m/s.
- **The upward part does not know about it.** It is the same at any look, and a boost that has nothing to lift still does not fire, so the push is no way round the wait.
- **Moving targets count too.** A tap is a request to go up, whatever the hook is in. A car tows only a hook that stays: one already let go when it catches is on its way off, so the tow never starts and there is a single launch. Holding is not delayed to find out which it will be, as that would make every tow start late.
- **The limit is the top speed,** measured over the whole level speed and not only along the look, so turning the view gains nothing. The push is cut to what is missing. It is never negative.

## Speed that is earned

In most presets a player who never reels still keeps moving, because the gear quietly helps. These add energy without gas or reel:

- **Air push.** The stick pushes slow flight along, free and on a cable. By far the largest.
- **Diving.** Crouch without a hook makes gravity 1.8 times as strong.
- **The take-in near the ground.** Cables get a little shorter by themselves, so that you swing over the street and not into it.
- **Small corrections.** Putting the body back onto its cable, two cables that disagree, lifting it over the floor, and the rounding of each step.

What already gave back no more than it took: catches, flight that bends along walls, hooks that steer momentum, cable bounce. Jumps, wall kicks and legs may add, since those are effort.

`earned_speed` settles it with one rule instead of many exceptions. At the start of each step in the air it adds up speed, height and what stretched cables hold, and takes off what the air costs. If there was no gas, reel, jump or kick in that step, it may not end with more; what is over comes out of the speed. Whatever is added to the movement later has to keep to it too. On top of that:

- **The stick keeps its sideways and backward part** and loses the part along the flight.
- **The take-in works only above 8 m/s,** where speed can pay for the height.
- **The air takes a little from slow flight as well.** Flow's resistance grows with speed, so there a small swing would go on for minutes.

Two details of rounding mattered. A taut cable let out a few thousandths of a millimetre per step, and that height kept a small swing going for ever. And where a swing turns, one step drops the player by less than a position can hold, so a strict budget froze the swing up there; at walking pace and below, the speed tells how far it fell.

## Frame rate

Everything runs in steps of at most 1/240 s. The tests fly the same input at 30, 60, 144 fps and with uneven frames, and compare where it ends.

## Animation and effects

The size of the body's swing comes from the flight: height gained under a pulling cable makes it bigger, with the legs driving through the bottom and a stretched body on the way up, and height given up makes it small and tucked. The camera adds a small, smoothed hint, so glancing around does not move the body.

The cables are tied to the belt, so that is where the pull shows: the hips go first, the torso leans into the line, and the legs hang behind. It follows the load of the reel, so it is strongest at the bite and gone between hooks. The arms aim while a hook flies and then only rest near the line; arms held out along it looked as if they did the carrying.

`anim/` and the sandbox effects read the state as `const`. The sandbox test flies the same 15 s with everything on and everything off and requires the exact same end point.

## Flow score

One number decides everything: how fresh a move is. Each use adds one step of wear and each step halves the worth; every other move takes 0.4 steps off, scaled by its own freshness, and a step goes by itself in 15 s. Freshness scales the points, the growth of the combo and the time that comes back. So there is no list of forbidden repeats: one move, or two in turn, wear out faster than they recover, and the time runs out by itself. Worn moves also refresh the others little, so spamming one does not make another fresh.

- **Time first, then the combo.** Slowing down drains 6 s of time, 2.5 times as fast at a crawl. Only then does the combo fall, one step in about half a second. From x10, standing still takes about 7 s to end a run.
- **Speed is a share of the preset's top speed,** so slow presets are not worth less.
- **Drains are linear and taken exactly over the step,** so frames only decide when an event is seen.
