# Shield rail base: tracks where carts can pass each other

**Built 2026-12-25: design 1 (passing bay) and a smaller one (siding), with carts that wait in them.** Designs 2 and 3 are
only drawings. All numbers are unreviewed proposals.
Pictures: `Saved/Concepts/ShieldRailPassing/`. How the base works today: [ShieldRailBuilt](ShieldRailBuilt.md).

## What is built

| | Passing bay | Siding |
|---|---|---|
| Straight track it needs | 48 m: fits on one side of the loop round a plate | 28 m |
| Joined to the line | At both ends | At one end; a buffer stop at the other |
| Carts that wait | 1 | 1 |
| Price | About 41 m of track | About 26 m of track |

- **Placing** (Depot, tab Barriers): move the mouse along your track; the bay slides to the nearest place where it fits, on the side
  of the mouse, or on the other side when there is no room. One click buys it. `<` and `>` turn a siding round.
- It needs straight track. Bends, the track out of the HQ and other passing tracks do not count.
- **Across a branch (2026-12-30):** a bay or siding may cross the branch of a Y, T or X junction. The two tracks cross with plain
  frogs: a cart drives straight over and cannot turn there. The junction beside it draws the crossing together with its own bends,
  from the pieces of the kit; there is no extra mesh.
  - Still refused: crossing the track out of the HQ, a spur, the supply line or another passing track; a crossing less than 13 m from
    the switches of the bay; and any place where a junction would lose a bend or no cart could wait clear of the crossing.
  - Near a junction every line within reach of the mouse is tried, the nearest first.
- **Carts look ahead.** Every second the traffic drives all carts 60 seconds ahead in thought. When two would meet head-on, or
  one stands in the way of the other, one gets a place to wait: the nearest one in time that is off the other cart's way. That can be a bay,
  a siding, or any other track, such as the far side of a loop.
- The one that gets there soonest waits. A cart that a player gave an order counts as 10 seconds slower, a crane as 6.
- The other cart holds at the switch until the first one is in. Then it drives by, and the first one goes on. When the
  next cart comes right behind, it stays where it is.
- **Driving back:** for a corner that is too sharp, a cart drives past the switch, stops, and goes back over it. That is how it
  leaves a siding for the other side. Because it costs time, a cart only does this without a direct way.
- A parked cart that has to make way comes back to where it stood. Carts are never parked in a bay.
- **Not where another cart is about to stop.** A place counts as taken when a cart stands there, waits there, or will stop there within
  40 seconds.
- **Two carts that wait for a third one** and stand before each other: one of them gets another place.
- A cart looks at the 8 nearest places. When it already stands before the other one it looks at 40, because the nearest ones
  may all be behind that one.
- **A gun car that a player parked** in the way moves aside and stays aside. It does not go back, or it would block the same carts again.
- **A gun car without an order** that was in the way picks no guard post within 25 m of that place for 10 minutes.
- **Who goes first:** a cart with an order before one without. Between two of them, the one that has already waited longer.
- **Waiting is not being stuck:** the time that a shell cart or ore cart makes way does not count for giving up its trip.
- **A shell cart that unloads** is only sent away for the armoured train. Others wait up to 60 seconds behind a busy cart.
- **A digging bucket wheel cart** folds in first. If the only free track is behind the other cart, it drives off, lets that one by and returns.
- **The armoured train:** a cart brakes for it in time, also a fast ore cart (it needs more than 8 m). A cart that is kept back
  for 45 seconds is let by: the train stops for up to 30 seconds, then drives on for at least 20.
- **Safety net:** without any place to wait, carts swap goals or move aside as before, and drive through each other after 5
  seconds. While a cart is on its way to a waiting place that is 20 seconds, and behind a cart that the train keeps there 100.
  In a crowded base with a train this can still happen now and then.
- **The enemy AI** lays a bay where its carts met without a place to wait, or a siding when a bay does not fit. Only beside
  links to islands, at most 4, and only when it can pay for it.

Code: `ShieldRailPassing` (shape and place), `GetIsPlainCrossing` and `GetCrossingsOver` in `ShieldRailJunctions` (the crossing), `ShieldRailMeetings` (who meets whom, and where to wait),
`ShieldRailTrafficComponent` (the carts), `SkirmishShieldRailComponent::ThinkPassing` (the AI). Log: `SHIELD_RAIL_WAIT`,
`SHIELD_RAIL_THROUGH`, `SKIRMISH_RAIL_PASSING`. Tests: `RTS.ShieldRail.Passing...`, and the player match sends two carts past each other.

### The whole base in one match

`Tools/ShieldRail/run_shield_rail_train_test.ps1 -Joint -Map SK_Greenhouse` buys everything through the menu: roundhouse with a full
train, magazine, crane yard, cannons, passing tracks, both bays and all carts. It parks a gun car before a cannon and wants: every cannon
two loads, shells from the magazine, ore from the cart to the HQ, 400 m of train, and no drive-through. Log `RTS_SHIELD_JOINT`.
For one layout again: `SHIELD_TRAIN_TRIES="B32=55 B130=79"` (building type = try). A unit on that one place makes the test fail.
`SHIELD_JOINT_LAYOUT_ONLY=1` only builds the base and logs the track at the cannons.

2026-12-26: SK_Domruine passes. On SK_Greenhouse 2 of 3 matches still had 1 or 2 drive-throughs, so the test says FAIL there now and then.

**Known limit:** an ore cart whose stop is on a busy track often makes way. Harvesters then unload at the crane yard or the HQ.

## Before that

- Two carts that meet stop. A gun car moves aside if there is other track near. Two gun cars swap places instead.
- When neither helps, a cart waits 5 seconds and then **drives through the other one** (`KeepDistance` in
  `ShieldRailTrafficComponent.cpp`). So today there is no real jam, but it looks wrong.
- With goods carts, ammo carts and an armoured train there will be far more meetings. Then this matters.

The player can already lay a second track by hand from one place to another. Carts do use it to go round a **cut**, but
not to go round another **cart**: the way they pick is always the shortest one.

## The three designs

| | 1 Passing bay | 2 Double track | 3 Sorting yard |
|---|---|---|---|
| What | A short second track beside the line | A second track beside the whole line | A plate with three lanes and a signal box |
| Player | One click on a straight piece | Drag along a track you own | Place it like an empty plate |
| Size | About 51 m of straight track, 6.5 m to one side | From about 40 m, 6.5 m to one side | 54 x 25 m |
| Carts | One waits, one drives by | No waiting: one track out, one home | Up to 4 wait, the middle stays free |
| Price | Low: its track | High: twice the track | Plate and signal box |
| When cut | Carts wait for each other again | Both ways over the good side, through the crossover | Lanes are cut one by one |
| Best place | Long link to an island | Busy link: HQ to factory or to the front | Before the HQ, the shell works or a busy junction |
| Weak point | Only one meeting at a time | Takes room, twice as easy to hit | Large, and a good target |
| Effort | Small | Medium | Medium to large |

Why these sizes: a cart is 5.32 m wide, so the middles of two tracks must be 6.5 m apart. Bends stay at 12 m, the smallest
the track kit has. A track then needs about 11 m to move over to the other side.

### 1. Passing bay
- Click on a straight piece. The preview shows the bay on the side of the mouse. It flips to the other side when there is no room.
- The game picks who waits: a cart without an order lets a cart with an order by; an empty cart lets a loaded cart by.
- The armoured train does not fit in it. Carts go into the bay and let the train by.

### 2. Double track
- Each track has one direction. Arrows on the ground show it while you place track.
- A crossover sits in the middle, and one more for about every 80 m. Without a cut nobody uses it.
- An existing single track is not lost: the second one is laid beside it, and the old one gets its direction.

### 3. Sorting yard
- Carts that have to wait for a place at a building wait here and not on the line.
- The signal box decides the order. The player can choose a building that is served first.
- When the signal box is destroyed, the lanes still work, but every cart waits its turn.
- A train of up to about 20 m can stand in a lane.

## Next step

Double track is the upgrade for a busy line. Build the sorting yard when there are carts that queue, so after the shell works.

## Not chosen

- **Bridge over the track:** a ramp needs at least 50 m on each side, and tanks could not see or drive under it well.
- **Sliding platform that moves a cart sideways:** small, but slow, and a cart must stop for it.
- **Turntable:** carts drive both ways already.

## For the owner to decide

1. Should long links get one free passing bay by themselves? Now the player buys every one.
2. Is it right that carts still drive through each other when there is nowhere to wait?
