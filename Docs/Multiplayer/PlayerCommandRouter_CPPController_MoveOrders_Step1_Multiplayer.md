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
5. Rally points, training, research, selling, resource conversions, stances, shell types: done, see "Step 5".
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
  trenches, barbed wire.
- Global abilities.
- (Routed in step 5: `ConvertToVehicle`, the set-to-idle of cancel / construct building, selling, training queue,
  rally points, tech-tree research, aggro stance, target preference, shell types, resource conversion.)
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

## Step 5: the player's actions that are not unit orders

### The rule

The routed point is the statement that changes the game, in the lowest function that only player input reaches.
A function that the AI, missions or tests also call is not touched: its player-side caller submits the command.
So `UTrainerComponent::AddToQueue`, `UPlayerTechManager::TryPayAndStartResearch`, `RTSSellRules::ExecuteSale`,
`UWeaponState::ChangeWeaponShellType` and the others are unchanged, and everything that calls them directly
(tests, the enemy AI, behaviours) works as before and does not show up in the command log.

### New command types

Per-unit settings (`ERTSPlayerCommandType`). They are not orders: no queue and no result code of their own. One
unit per command, in the controller's loop. A unit the setting was applied to reports `NoError`.

| Type | Calls | Values |
|---|---|---|
| `SetUnitToIdle` | `ICommands::SetUnitToIdle` | none |
| `SetAggroStance` | squad: `ASquadController::SetAggroStance`; pawn and actor units: `PropagateNewAggroStance` | `CustomType` = `ERTSAggroBehaviour` |
| `SetTargetPreference` | squad: `SetTargetPreference`; pawn and actor units: `PropagateNewTargetPreference` | `CustomType` = `ETargetPreference` |
| `SetResourceConversionEnabled` | `ICommands::NoQueue_SetResourceConversionTypeEnabled` | `CustomType` = conversion type, flag `Enable` |

The stance and preference loops used to pick the function by the selection array the unit was in. The router picks
it by the unit's class (squad controller, selectable pawn, selectable actor); the three classes share no base, so
the same function runs.

Actions on one object (no units; the result is `FRTSPlayerCommandResult::bActionResult`):

| Type | Calls | Values |
|---|---|---|
| `TrainerQueueAdd` | `UTrainerComponent::AddToQueue` | `TrainingItem` (the whole `FTrainingQueueItem`) |
| `TrainerQueueRemoveLast` | `UTrainerComponent::RemoveLastInstanceOfTypeFromQueue` | `TrainingOption` |
| `TrainerSetOptionOnHold` | `UTrainerComponent::SetOptionOnHold` | `TrainingOption`, flag `Enable` = hold |
| `SetRallyPoint` | `UTrainerComponent::MoveRallyPointToTarget` | `Location`, `Target`, `CustomType` = `ERallyPointAction` |
| `StartResearch` | `UPlayerTechManager::TryPayAndStartResearch` | `CustomType` = `ETechnology`, `ResourceCosts`, `Duration` |
| `SellActor` | `RTSSellRules::ExecuteSale` | `Target`, `SubObject` = the clicked component |
| `SetWeaponShellType` | `UWeaponState::ChangeWeaponShellType` | `CustomType` = `EWeaponShellType`, `WeaponName` |

One more unit order kind: `ERTSUnitOrderKind::ConvertToVehicle` (an `ICommands` order).

The object of an action is named by `FRTSPlayerCommand::SubObject` (`FRTSCommandSubObjectRef`): the owning actor
plus `LocalObjectPointer`, a weak pointer to the trainer component, tech manager, weapon or clicked component.
**The networking phase replaces `LocalObjectPointer` by an id that the host looks up on the owner.**

### Routed now

| Function | Type | Result use |
|---|---|---|
| `ACPPController::PropagateAggroToAllUnits` (squads, pawns, actors) | `SetAggroStance` | none |
| `ACPPController::PropagateTargetPreferenceToAllUnits` (squads, pawns, actors) | `SetTargetPreference` | none |
| `ACPPController::ApplyShellTypeChangeToMatchingWeapons` | `SetWeaponShellType`, one per matching weapon | ignored, as before |
| `ACPPController::CancelBuilding` | `SetUnitToIdle` | none |
| `ACPPController::ConstructBuilding` | `SetUnitToIdle` (the preview that follows is placement and stays local) | none |
| `ACPPController::ConvertBackToVehicle` | `UnitOrder` / `ConvertToVehicle`, reset queue | ignored, as before |
| `ACPPController::CancelVehicleConversion` | `SetUnitToIdle` | none |
| `ACPPController::OrderUnitsToMoveRallyPoint` | `SetRallyPoint`, one per trainer | none; the count is still one per trainer |
| `ACPPController::DirectActionButtonConversion` (pawns, actors) | `SetResourceConversionEnabled` | none; the count is still one per unit |
| `UTrainingMenuManager::AddTrainingItemToQueue` | `TrainerQueueAdd` | stored in the unused `bIsFirstItem`, as before |
| `UTrainingMenuManager::RemoveLastOptionFromQueue` | `TrainerQueueRemoveLast` | ignored, as before |
| `UTrainingMenuManager::HoldOrCancelOption` | `TrainerSetOptionOnHold` (hold) | true plays the "on hold" line |
| `UTrainingMenuManager::OnLeftClickTrainingItem` | `TrainerSetOptionOnHold` (release) | ignored, as before |
| `UTechItem::OnClickedTech` | `StartResearch` | true starts the item's progress bar |
| `USellModeComponent::SellNow` | `SellActor` | ignored, as before |

### Who issues

- The controller's own functions submit with `*this`. `ApplyShellTypeChangeToMatchingWeapons` is a const member, so
  it casts the const away for the call; the router does not change the controller.
- The training menu submits with `M_MainGameUI->GetPlayerController()`.
- The tech item submits with the owner of its tech manager (the tech manager is a component of the controller).
- The sell mode submits with its owner, as the squad move preview does.

When one of the three has no controller it reports an error and does nothing (the call was made regardless
before). That cannot happen in a running game: the menu, the tech manager and the sell mode all hang off the
controller.

### Still direct

- `UTrainerComponent::RegisterRequirementSnapshot` and the `DuplicateObject` before it in
  `UTrainingMenuManager::OnLeftClickTrainingItem`: the issuer makes the requirement snapshot on the trainer and
  puts its key in the queue item.
- `UTrainerComponent::CheckRequirementsAndRefreshUI` at the start of a click on a training item (it can drop and
  refund queue items whose requirement is gone; the trainer's own timer calls the same function).
- Field defenses, trenches, barbed wire and hedgehog rows started from the training menu
  (`OnLeftClickFieldDefenseItem`): placement.
- The nomadic building preview of `ConstructBuilding`, and everything else of placement.
- Sell mode on / off, the confirm dialog, the outline: local UI state.
- There is no "cancel research": a started research cannot be stopped.

### For the networking phase

- `TrainerQueueAdd` trusts the issuer's whole queue item: costs, training time, option index and the
  `RequirementKey` of a snapshot that only exists on the issuer's machine. The host must build the item itself
  from the option (and the trainer), make the snapshot itself, and check the requirement and the mission lock.
- Shift-click queues five items as five commands; the requirement is checked by the issuer between them.
- `StartResearch` trusts `ResourceCosts` and `Duration` from the tech tree widget, and the widget checks the
  required technologies. The host must look all three up from the technology.
- `SetWeaponShellType` names a weapon object. The plain values are there (`WeaponName`, shell type), but the owner
  is the actor the weapon object lives in (`GetTypedOuter<AActor>`; for a squad that is expected to be the soldier,
  not the squad controller), not the selected unit. The host should get the selected unit and apply "this shell
  type to every weapon with this name on this unit" itself.
- `SellActor` sends the clicked component for a trench piece; the host needs the piece index instead.
- `SetRallyPoint`, `SetAggroStance`, `SetTargetPreference`, `SetResourceConversionEnabled` and `SetUnitToIdle`
  need the ownership check that every unit order needs.
- `HoldOrCancelOption` reads `GetIsOptionOnHold` on the issuer's machine to choose between "remove" and "hold".

### Logging

The command line is unchanged for moves and unit orders. The new types append their values after `target=`:

```
... type=SetAggroStance ... target=None stance=<n>
... type=SetTargetPreference ... target=None preference=<n>
... type=SetResourceConversionEnabled ... target=None conversion=<n> enable=<0|1>
... type=TrainerQueueAdd ... target=None object=<component> owner=<actor> option=<unit type>:<subtype> time=<s> optionindex=<n> requirement=<key> fielddefense=<id> actionresult=<0|1>
... type=TrainerQueueRemoveLast ... object=<component> owner=<actor> option=<unit type>:<subtype> actionresult=<0|1>
... type=TrainerSetOptionOnHold ... object=<component> owner=<actor> option=<unit type>:<subtype> hold=<0|1> actionresult=<0|1>
... type=SetRallyPoint ... target=<rally target> object=<component> owner=<actor> loc=(x,y,z) action=<n>
... type=StartResearch ... object=<tech manager> owner=<controller> technology=<n> time=<s> costs=<type>:<amount>,... actionresult=<0|1>
... type=SellActor ... target=<structure> object=<clicked component> owner=<structure> actionresult=<0|1>
... type=SetWeaponShellType ... object=<weapon> owner=<actor> weapon=<EWeaponName as number> shell=<n> actionresult=<0|1>
```

`SetUnitToIdle` and the per-unit settings also write one `RTS_PLAYER_COMMAND_UNIT` line (result 0 = applied).
Action commands have `units=0` and `accepted=0`; read `actionresult`.

Tests that drive the UI (`MapTest_ClickTrainingOption`, `USellModeComponent::TryHandlePrimaryClick`,
`UTechItem::OnClickedTech`, `ACPPController::ConvertBackToVehicle`) now write command lines when the log is on.
