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
| `Type` | `MoveUnits`, `MoveSquadsPlanned` or `UnitOrder` (see "Steps 2-4"). |
| `Units` | The units, already filtered and ordered by the issuer. Each entry has its own `Location`, `Rotation` and (planned squad moves) its slice of `SoldierDestinations`. |
| `Target`, `Location`, `Rotation`, `AbilityId`, `CustomType` | Order-wide values. Move orders only fill `Location` (the clicked location, for the log); unit orders use `Target` and `CustomType` (see "Steps 2-4"). |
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

## Steps

2. Direct buttons (orders without a location or target): done, see "Steps 2-4".
3. Location orders: done, see "Steps 2-4".
4. Target orders: done, see "Steps 2-4".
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
RTS_PLAYER_COMMAND frame=<frame> time=<world seconds> player=<n> type=<name> flags=<hex> units=<n> accepted=<n> order=<order kind> target=<actor name>
RTS_PLAYER_COMMAND_UNIT <unit name> loc=(x,y,z) rot=(pitch,yaw,roll) result=<ECommandQueueError as int>
```

`order` is `None` for the move types; `target` is `None` when the order has no target actor.

When off it costs one integer read per command.

## Steps 2-4: every other unit order of the player controller

### The command

A third command type, `UnitOrder`, carries any single `ICommands` order. `FRTSPlayerCommand::UnitOrderKind`
(`ERTSUnitOrderKind`, a plain enum) names the order function; every value has the name of the function it calls.
The router casts the unit to `ICommands` and calls exactly that function with the stored values.

| Field | Used by a unit order as |
|---|---|
| `Units[i].Unit` | The unit that gets the order. Always one unit per command today. |
| `Units[i].Location` | The location parameter (attack ground, reverse, patrol, march, grapple, grenade, aim, attached weapon, retreat). |
| `Units[i].Rotation` | The rotation parameter of `RotateTowards`. |
| `Target` | The target actor (attack, repair, heal, harvest, scavenge, pick up, capture, enter cargo, man team weapon, tow, return cargo to drop-off). |
| `CustomType` | The subtype enum as an integer; the comment on each `ERTSUnitOrderKind` value names the enum. For `ResearchTechnology` it is the `ETechnology`. |
| `RequiredTechnologies` | `ResearchTechnology` only: the required technologies, copied from the unit's research component. **The networking phase must drop this field**: the host has to look the requirements up itself from the technology and the unit. |
| `Flags` | `ResetQueue` = the order function's `bSetUnitToIdle`. |

Unit and target are resolved with `FRTSCommandActorRef::ResolveEvenIfDestroyed`, so the order function gets the
same pointer the controller held, also for an actor that is marked destroyed but still in memory. The order
functions keep doing their own validity checks, as before.

In `CPPController.cpp` the file-local helper `PlayerUnitOrderHelpers::FPlayerUnitOrder` holds one command and one
result. A function makes one per order, sets the order-wide values (target, subtype) once and calls
`SubmitTo(Unit[, Location[, Rotation]])` at the exact place where the order function was called. `SubmitTo` returns
the unit's `ECommandQueueError`, so every call site uses the result the way it used the return value: most compare
with `NoError` and count, some read the code (`AbilityNotInCastRange`, `MissingTechRequirement`,
`MissingBuildingRequirement`), some ignore it.

Loops, filters, validity checks, error reports, counters, `break` / first-accepted-wins, fallbacks, voice lines,
announcer lines and markers are untouched. One unit per submit, same frame, same order of calls.

### Routed now

Step 2, direct buttons:

| Controller function | Order kind |
|---|---|
| `DirectActionButtonStop` | `StopCommand` (result ignored) |
| `DirectActionButtonDigIn` | `DigIn` |
| `DirectActionButtonReinforce` | `Reinforce` (result ignored) |
| `DirectActionButtonResearchTechnology` | `ResearchTechnology` (reads the error code) |
| `DirectionActionButtonFireRockets`, `DirectActionButtonCancelRocketFire` | `FireRockets`, `CancelFireRockets` |
| `DirectActionButtonReturnToBase`, `IssueOrderAlliedAirfield` | `ReturnToBase` |
| `DirectActionButtonRetreat` | `RetreatToLocation` (still loops over a copy of the squads) |
| `DirectActionButtonExitCargo` | `ExitCargo` |
| `DirectActionButtonDetachTow` | `DetachTow` |
| `DirectActionButtonActivateShield` | `ActivateShield` |
| `DirectActionButtonBreakCover`, `DirectActionButtonEnterCoverAndHold` | `BreakCover`, `EnterCoverAndHold` |
| `DirectActionButtonCancelThrowGrenade`, `DirectActionButtonCancelAimAbility` | `CancelThrowingGrenade`, `CancelAimAbility` |
| `DirectActionButtonSwapTurret` | `SwapTurret` |
| `DirectActionButtonBehaviourAbility` | `ActivateBehaviourAbility` |
| `DirectActionButtonActivateModeAbility`, `DirectActionButtonDisableModeAbility` | `ActivateModeAbility`, `DisableModeAbility` |
| `DirectActionButtonReturnCargo` | `ReturnCargo` |
| `DirectActionButtonSwitchWeapon` | `SwitchWeapons` (result ignored) |
| `DirectActionButtonCrewRepair` | `CrewRepair` |
| `DirectActionButtonCancelHeal` | `CancelHeal` |

Step 3, location orders:

| Controller function | Order kind |
|---|---|
| `OrderUnitsAttackGround` | `AttackGround` |
| `ActionButtonReverse` | `ReverseUnitToLocation` (formation slot per unit) |
| `ActionButtonPatrol` | `PatrolToLocation` or `MarchToLocation` (formation slot per unit) |
| `ExecuteActionButtonSecondClick`, grapple case | `GrappleToLocation` (result ignored) |
| `ActionButtonThrowGrenade` | `ThrowGrenade` |
| `ActionButtonAimAbility` | `AimAbility` |
| `ActionButtonAttachedWeaponAbility` | `FireAttachedWeaponAbility` (reads `AbilityNotInCastRange`) |
| `RotateUnitsToDirection`, `RotateUnitsToLocation` | `RotateTowards` |

Step 4, target orders:

| Controller function | Order kind |
|---|---|
| `OrderUnitsToAttackActor` | `AttackActor` |
| `IssueOrderRepairToAllSelectedUnits` | `RepairActor` |
| `ActionButtonHeal` | `HealTarget` |
| `IssueOrderHarvestResource` | `HarvestResource` |
| `IssueOrderScavengeItem`, `IssueOrderScavengeItem_Harvester` | `ScavengeObject` (first squad / first accepting harvester) |
| `IssueOrderPickUpItem` | `PickupItem` (first squad that can pick up) |
| `OrderUnitsCaptureActor` | `CaptureActor` |
| `IssueOrderEnterCargo` | `EnterCargo` |
| `IssueOrderManTeamWeapon` | `ManAbandonedTeamWeapon` (first accepted wins) |
| `IssueOrderTowActor_ClickedTowVehicle`, `ActionButtonTowActorSecondClick_DefaultTeamWeapon` | `TowActor`; the **clicked** vehicle is the unit, the selected unit is the target |
| `IssueOrderTowActor_ClickedTowableActor`, `ActionButtonTowActorSecondClick_VehicleHook` | `TowActor`; the selected vehicle is the unit |
| `TryIssueOrderReturnCargoToDropOff` | `ReturnCargoToDropOff` |

### Still direct in `CPPController.cpp`

- Placement and building: `CreateBuildingAtLocation`, `FieldConstruction`, field defenses, building expansions,
  trenches, barbed wire, `ConvertToVehicle`, cancel / construct building, selling.
- Training queue, rally points (`MoveRallyPointToTarget`), tech-tree research, global abilities.
- Aggro stance, target preference and shell type propagation.
- `NoQueue_SetResourceConversionTypeEnabled` (resource conversion toggle).
- `ChangeOwnerForAircraft` in `IssueOrderAlliedAirfield`: not an `ICommands` order.
- The `MoveToLocation` given to a freshly spawned unit in the file-local spawn helper at the top of the file: not a
  player order to the selection.
- Cheats.

### For the networking phase

- A tow order can name a unit the player has **not** selected (the clicked tow vehicle). The host must check that
  the issuer owns that unit too.
- `ResearchTechnology` trusts `RequiredTechnologies` from the issuer; see the field table.
- Chains that pick the next order from a result (enter cargo, man team weapon, harvest, pick up, scavenge, repair,
  tow, return cargo: "nobody accepted, so move there") still need the result at once.
- The queue flag is read from the shift key once per order object, before the loop (it was read per unit before);
  nothing inside an order function changes the shift state.
