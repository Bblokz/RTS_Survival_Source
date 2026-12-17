# Player command router: move orders (step 1)

## What the router is

`FRTSPlayerCommandRouter` (`RTS_Survival/Player/PlayerCommandRouter/`) is the one door through which a player's
orders reach the units. The player controller no longer calls the unit's order function itself: it fills an
`FRTSPlayerCommand` and calls `FRTSPlayerCommandRouter::Submit(Issuer, Command, OutResult)`.

Today `Submit` carries the order out at once, on this machine, before it returns. There is no network check of
any kind. The caller reads `OutResult` right after the call, exactly as it read the return code before. Later the
same door decides whether an order runs here or travels to the host first.

The router is plain C++: no reflected types, nothing exported from the module, no new members on the controller.

## The command

`FRTSPlayerCommand` (`RTSPlayerCommand.h`):

| Field | Meaning |
|---|---|
| `IssuingPlayer` | Owner index of the player. 0 = the router fills it in from the issuing controller. |
| `Type` | `MoveUnits` or `MoveSquadsPlanned`. |
| `Units` | The units, already filtered and ordered by the issuer. Each entry has its own `Location`, `Rotation` and (planned squad moves) its slice of `SoldierDestinations`. |
| `Target`, `Location`, `Rotation`, `AbilityId`, `CustomType` | Order-wide values. Step 1 only fills `Location` (the clicked location, for the log and for later steps). |
| `Flags` | `ResetQueue`, `AttackMove`, `ForceFinalRotation` (`RTSPlayerCommandFlags`). |
| `SoldierDestinations` | Per-soldier destinations of a planned squad move (`FSquadUnitPlannedDestination`). |

Actors are named through `FRTSCommandActorRef`. Today it holds a weak pointer; `Resolve()` is the one place that
later becomes a lookup by network id.

`FRTSPlayerCommandResult` holds `NumAccepted` and one `ECommandQueueError` per unit, in unit order.

## What moved behind the router in step 1

Only move orders:

- `ACPPController::MoveUnitsToLocation`, formation path: the `MoveToLocation` / `AttackMoveToLocation` call per
  squad and per pawn.
- `USquadMovePreviewComponent::TryIssuePlannedMove`: `SetPlannedMoveDestinations` followed by the move call, per
  squad.

Both submit **one unit per command**, inside the loop they already had. The formation loop hands out a formation
slot and gives the order unit by unit; an accepted order ends what the unit was doing and, when it is first in
the queue, starts at once, and it could not be shown that this never changes what the next unit gets from the
formation controller. So the order of all calls is kept exactly as it was. Grouping the units into one command is
a decision for the networking phase.

The count the controller returns is unchanged: one per unit whose order returned `NoError`.

## What stays with the issuer

- Decoding the input (click, shift, arrow drag, attack-move key).
- Which units get the order and in which order (selection, filtering, validity checks and their error reports).
- Formation choice and formation slots, the rotation arrow, the squads-only move planner.
- Projection onto the navmesh.
- Fallbacks ("could not do X, so move there instead").
- Voice lines, markers and click effects, announcer lines.

## Planned later steps

2. Direct buttons (orders without a location or target).
3. Location orders.
4. Target orders.
5. Rally points, training, research, selling, resource conversions, stances.
6. Global abilities.
7. Placement. The hardest one: preview actors and a building expansion that is spawned before the order are
   passed into the order today.

## Open decision for the networking phase

Several order chains use the result of one order to pick the next ("no unit could repair, so move"). That needs
the result at once. When orders travel to the host this must become either a check on the issuer's side before
the order is sent, or one composite command that carries the fallback with it.

## Logging

Console variable `RTS.PlayerCommands.Log` (default 0), or start with `-RTSLogPlayerCommands`. When on, log
category `LogRTSPlayerCommands` gets one line per command and one per unit:

```
RTS_PLAYER_COMMAND frame=<frame> time=<world seconds> player=<n> type=<name> flags=<hex> units=<n> accepted=<n>
RTS_PLAYER_COMMAND_UNIT <unit name> loc=(x,y,z) rot=(pitch,yaw,roll) result=<ECommandQueueError as int>
```

When off it costs one integer read per command.
