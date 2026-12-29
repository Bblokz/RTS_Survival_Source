# A soldier who finds no path

A squad ends a move order when every soldier has reported. A soldier who gets no path used to report nothing, so the
squad waited for him for ever and he stayed behind. This happens when he still drops to the ground after spawning, or
stands off the navmesh.

## What happens now

For move orders and attack moves (`EAbilityID::IdMove`), in `SquadUnitUnstartedMove.cpp`:

1. He tries again 3 times, 1 second apart, from the nearest walkable place up to 2 m away. A player's drawn move
   (`ExecutePlannedMove`) keeps its own tries: every 0.1 s for 1.5 s.
2. He is put on the navmesh beside a mate, once per order. `FSquadUnitPlaceNearMates` chooses:
   - first a mate who walks, then the nearest mate who stands on the navmesh;
   - a free place 1.2 to 3 m from him, which he could reach in a straight line over the navmesh. So no wall, water or
     roof edge lies between them;
   - when no mate stands on the navmesh, the nearest free place to the middle of the squad, never more than 2 m higher.
     Places with the whole way to the goal come first.
3. When that fails too, he reports the order as done and stays where he is.

The squad shares one path, so a soldier off the navmesh can also start to walk and then stand against a wall. When his walk
ends as blocked and he is still off the navmesh, step 2 is done at once. A soldier who is blocked while he stands on the
navmesh is not moved.

A path can also be lost on the way: the navmesh is rebuilt and there is no new path from where he stands. The engine ends such
a walk as aborted, which used to count as arrived. Now it counts as a failed try, and the same steps follow.

The path is searched before he is moved. When the goal itself cannot be reached, nobody jumps.

He is never placed while he falls, hangs on a parachute, is held for training, sits in a vehicle, uses an emplacement or
stands within 6 m of his team weapon, which places its crew itself. A crewman who is left behind is placed beside his crew.

A gun repeats the orders to its crew every 1.5 s. Tries from the same spot (1 m) therefore count on over several orders.

A retreat reports as done at once, as before. Other orders (scavenge, capture, enter cargo) are unchanged.

## Floors of a climbable ruin

A walk that ends below the ordered floor, or is blocked on its way over the stairs, is no arrival either: he walks on after a second,
six times at most per order (`TryWalkOnToOrderedFloor`, `Docs/Environment/BerlinClimbableRuins.md`).

## Multiplayer

Only the host decides. A placement of more than 5 m goes out as a teleport (`FRTSNetMeasuredMotion::JumpCm`), so the guest
sees him at the new place at once. No message was added. A shorter one can look like a quick step.

## Log and tests

- `RTS_UNSTARTED_MOVE` in the log: who, from, to, how far, and why.
- `RTS.Squads.UnstartedMove`: the order of the steps.
- `-SquadNoPathValidate` (`Units/Squads/Tests/SquadNoPathMapTest.cpp`): stranded soldiers on a map.
- Paris co-op, case `Held`: orders at the moment of spawning, and what the guest sees.
