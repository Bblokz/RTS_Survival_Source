# Haul (Lasher): wiring

## What it does
While the Lasher is coiled on a hostile vehicle, a toggle button drags that vehicle slowly towards the owner's lines.

- Target: the owner's headquarters. Without one (AI, Purple Death): the nearest own standing building, deployed
  nomadic building or growth nest.
- Speed 130 cm/s (about 4.5 km/h). Cooldown 3 s, counted from the start.
- Ends on: button again, the Lasher letting go (any new order except attack), either one dying, arrival (within 12 m of
  home or at the end of the path), or about 9 s without getting on.
- Refused when: not coiled, no home, already at home, prey dug in or otherwise held still, or a deployed nomadic.
- All numbers are at the top of `PDAbility_Haul.cpp`.

## Works now (no art needed)
- The button, added at runtime to every `APDLasher` by the ability subsystem.
- The Lasher's own coil, immobilise, weapon lock and ride-along (`APDLasher`). Nothing in the unit changed.
- Movement: the prey's physics hull gets a velocity along the navmesh path for its size. Walls and other hulls block it.
- The track brace is held off with `UTrackPhysicsMovement::StartKnockback`.
- The prey's navmesh block (`URTSNavCollision`) is off while it is dragged.

## Still to do in Unreal
- **Lasher Blueprint**: `APDWorm` setup, anim class `UPDWormSnakeAnimInstance`, mesh
  `/Game/RTS_Survival/Units/PurpleDeath/Lasher/SK_PD_Lasher`. Haul needs no property and no graph.
- **Card**: one free ability slot on the Lasher's card (the button is added at runtime; a full card reports an error).
- **Icon**: a "Haul" action icon for `IdPDAbility` subtype Haul (hook coil pulling a hull).
- **Sockets**: none required. Optional later: a tail-anchor point on `SK_PD_Lasher` (last tail bone) for a tail that
  claws into the ground behind the drag.
- **Animation (optional)**: coiled "heave" loop, tail digging in on the pull side. The coil is procedural, so this is a
  change in the worm anim code, not a montage.
- **Effects (optional)**: scrape dust and torn earth under the dragged hull, along its trailing end.
- **Sound (optional)**: looping metal scrape plus wet strain; a start creak.

## Still to do in code
- **Effects and sound**: there is no place to assign assets on a component made at runtime. When assets exist, add soft
  paths in the .cpp (or `UPROPERTY`s on `APDLasher`) and start and stop them in `Activate` / `OnDeactivated`.
- **Button state**: the card does not show that the toggle is on, and does not grey out while not coiled.
- **Co-op guest**: no button (shared hook is host only). The dragged vehicle moves for guests by normal replication.
- **AI use**: the Purple Death AI never presses it. Simple rule: after coiling, haul if an own building is within reach.
- **Saving**: the toggle is not saved; a loaded game starts with it off.
- **Prey tracks**: they do not roll while dragged, unless live tracks already follow the hull's own speed (check).
- Uses `StartKnockback` as "brace off". If that ever gets other effects, give `UTrackPhysicsMovement` its own call.

## To test by playing
1. Coil on a tracked tank, press Haul: it moves at a walking pace towards the HQ, bow or stern first.
2. Same on a wheeled vehicle (truck, armoured car, half-track). Brakes are the main risk: it should still reach about
   walking pace. If it crawls or jerks, tune `MostBoost` / `BoostGainPerSecond`.
3. A heavy tank (mass and friction differ): speed stays about the same, no hopping.
4. A route with walls, a gate, a bridge and a slope: never through a wall, no flipping, no hanging on corners.
5. Press again, give the Lasher a move order, kill the Lasher, kill the prey: the vehicle stops at once and can drive
   again (when freed) and its navmesh block is back.
6. A prey that had a move order when grabbed, and one that is dug in (button must refuse).
7. Without an HQ (AI or Purple Death owner): goes to the nearest own building or nest.
8. Drag it through own and enemy infantry: check whether the dragged hull crushes your own soldiers.
9. Camera far away from the drag: it keeps moving.
