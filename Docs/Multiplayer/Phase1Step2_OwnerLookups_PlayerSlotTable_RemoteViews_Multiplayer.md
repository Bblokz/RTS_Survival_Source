# Phase 1, step 2: owner lookups, player slot table, remote views (multiplayer groundwork)

Date: 2026-12-16. Follows `Phase1Step1_CollisionSide_OptimizerViews_ResearchTimer_PlayerStates_Multiplayer.md`.
Rule for every item: in a single-player game the code returns the same object and takes the same branch as before.

## 1. What changed

### 1.1 Owner lookups that were already limited to player 1 (8 files)
Each site asked the first player controller for its resource or technology manager, behind a check that only lets
player 1 through. The lookup now names the owner: `FRTSPlayerStates::GetResourceManagerOfPlayer(this, Owner)` and
its siblings. The checks themselves are unchanged, and so are all error reports and their order.

| Site | Check that runs first | Owners that reach the lookup | Lookup now made for |
| --- | --- | --- | --- |
| `InfantryWeaponMaster::GetShouldShowFieldKitMesh` | squad unit owner is the tech owner (1) | 1 | the squad unit's owner |
| `UEnergyComp::SyncHumanGridRegistration` (register path) | enabled and `GetIsOwnedByHumanPlayer` | 1, unknown | the owner; unknown counts as player 1 |
| `UEnergyComp::BeginPlay_CheckInitialLowEnergyState` | `GetIsOwnedByHumanPlayer` | 1, unknown | same |
| `ARTSBarbedWireLine::ShowInsufficientResourcesText` | `IsHumanPlayer(M_OwningPlayer)` | 1 | `M_OwningPlayer` |
| `UHarvester::SetupPlayerResourceManagerReference` | `GetIsOwnedByHumanPlayer`, then the controller checks | 1, no RTS component | the owner; none counts as player 1 |
| `UResourceDropOff::GetHumanPlayerResourceManager` | `GetIsOwnedByHumanPlayer` | 1, no RTS component | same |
| `UResourceConverterComponent::Init_SetupResourceAndPoolManagers` | caller returns unless owner is 1 | 1 | the RTS component's owner |
| `USupplyPointSubsystem::DeliverCargo` | owner is the supply point player (1) | 1 | the delivering owner |
| `AFieldMine::BeginPlay` | `IsHumanPlayer(OwningPlayer)` | 1 | the mine's owner (controller) |

"Unknown owner counts as player 1" is how the energy component, the harvester and the drop-off behave today
(an actor without an RTS component, or with owner `INDEX_NONE`); that is kept by passing player 1 for them.

**Left alone, with the reason:**
- `UEnergyComp::RemoveFromHumanGrid` and `UpdateEnergySupplied`: their check is "is on the grid", not the owner. They
  run after a building already changed hands, so a lookup with the current owner would never take the building off
  the old owner's grid. The component needs to remember whose grid it is on first.
- `UFreezeStrikeSubsystem::GetDamageCauser`: the first controller is a fallback for an AI strike, not an owner lookup.
- `UResourceDropOff::BeginPlay`: caches the first controller's manager for every owner before the check.
- `ASupplyPoint` faction and HQ lookups, `USupplyPointSubsystem::LoadSupplyTruckClass` and `GetPlayerBaseTransform`:
  need a per-player faction and HQ getter that does not exist yet.
- `ARTSBarbedWireLine::TryPayForPiece`: no owner check in front of it.
- `RadixiteNuke`, `SonnengewehrBeam`, `BuildingExpansion`, `GlobalAbilitiesManager`: files in use by other work.

### 1.2 Player slot table (`URTSPlayerStatesSubsystem`)
`Game/Players/RTSPlayerStatesSubsystem.h/.cpp`, a world subsystem. It answers "which controller holds the state of
player N". A player's state (resources, technologies) lives in the components of that player's own controller, as
today; the table is the missing link from owner index to controller.

- Player 1 needs no entry. Without one it resolves to the first player controller, exactly the old lookup.
- Any other player has state only after `RegisterPlayerController(Player, Controller)`. Nothing registers in a
  single-player game, so owners 2-4, neutral and unset owners keep getting null.
- `FRTSPlayerStates` (the static front that gameplay code calls) now asks the table.

**Deviation from the host-model design, on purpose.** The design names an `APlayerState` subclass that owns
resources and technologies. That move is not made here: the managers are components configured in the player
controller Blueprint, so moving them means Blueprint edits and controller edits that cannot be tested without the
owner playing. On the host, each human will have its own controller with its own manager components, so per-player
state exists as soon as the second controller does; the table is what lets gameplay code find it. A replicated
`APlayerState` is needed only when a client must see its own resources (phase 3), and can then sit behind the same
`FRTSPlayerStates` calls.

### 1.3 Views of players on other machines
Not built yet. Planned: the views subsystem stores the camera of each player on another machine next to the local
one, and the two soldier decisions that ask "was this mesh rendered here" also accept "is in another player's view".
With no other player the list keeps its single entry.

## 2. Tests

One run per scenario from here on (owner, 2026-12-16); the Berlin chain happened to get three.

| Check | Result on the build with 1.1 and 1.2 (and the two bug fixes of section 4) |
| --- | --- |
| `-PlayerStatesValidate` (new, `Game/Players/Tests/PlayerStatesTestSubsystem.*`) | 44 passed, 0 failed |
| `-TechResearchTimerValidate` | 28 passed, 0 failed (twice) |
| Info take-over, camera take-over, debrief victory and defeat, camera follow | same verdicts as the old build |
| Trains air delivery | 38 passed, 0 failed, as before |
| Forge station on Berlin | SUMMARY PASS failed=0, as before |
| Cover finder automation tests (`RTS.CoverFinder`) | 26 of 26 |
| Berlin mission chain, 3 runs | smoke PASS x3, 17 missions, recorder PASS x3, no freeze |

Player 1 reinforcements on Berlin, three runs: arrival force 23, burrower squad 5, cargo plane drop 4, glider tank 1,
Ju 52 crash squad 5 (7 in one run, with two escaped crew in the same window); nothing spawned for an unknown owner.
Same as the old build.

**Performance, Berlin chain, game thread median per run:** old build 12.12, 12.43, 12.65 ms; this build 11.95, 12.15,
12.54 ms. Render thread and GPU equal as well. The comparison script passes (one warning: p99 +2.5%).

**The slow runs of step 1 did not come back.** Three of four Berlin runs recorded during step 1 were about 15%
slower from the first second. They were recorded while this work session ran other things (subagents reading the
code, a debugger, file edits); the three runs above were recorded with nothing else running and match the old build
on the same code. So the cause was most likely load from the session itself, which the recorder's "other Unreal
process" check does not see. That is an inference from timing, not a measurement. The recorder now also writes how
many optimizers there are, how many count as in view, and the camera pose per window, so two runs can be told apart.
Marder was not rerun for this build.

## 4. Two existing bugs fixed on the way

**Cover finder freeze** (`Navigation/CoverFinder/`). `AppendChangedAreaCells` listed every cell of a changed area
with no limit; twice in five Berlin runs the game thread hung and memory grew past 32 GB. Now the cells are counted
first, bounds that are not finite are ignored, areas are clamped to the scanned map, and above 2^20 cells the scan
falls back to the full rescan. The source showed itself in the first run after the fix: pieces of a geometry
collection, `BP_Cover_DeadTreeLog_06`, with bounds from -4.6e8 to 5.5e8 (physics pieces that flew off). The run
logged `RTS_COVER_UNUSABLE_BODY_BOUNDS` and went on. The log itself is not fixed: its pieces still fly off.
One ground plane (`StaticMeshActor_0`) is reported as oversized once per run; harmless, it is clamped.

**Repair crash** (`RTSComponents/RepairComponent/`). `OnRepairTargetOutOfRange` read the repair target after the
move call had ended the whole repair command and cleared it. Nothing is read after that call now, and
`OnRepairUnitNotValidForRepairs` no longer dereferences an invalid owner. No test covers this path. Left for the
owners of `SquadController` and `SquadUnit` (files in use by other work): a worker restarts its repair every 0.5 s
while walking back into range, because `MoveToAndBindOnCompleted` reports the aborted old move as an arrival; and
`ASquadController::OnRepairUnitNotValidForRepairs` leaves the unit's repair timer running when the active command is
no longer repair.

## 3. What is not covered
- No second controller exists in any test. The slot table test registers the first controller under slot 2 to prove
  the lookup goes by slot; it does not prove a second human's economy works.
- The sites of 1.1 are exercised by the mission runs (harvesters, energy grid, supply trucks, field kits) only as far
  as those missions use them; none has a test of its own.
