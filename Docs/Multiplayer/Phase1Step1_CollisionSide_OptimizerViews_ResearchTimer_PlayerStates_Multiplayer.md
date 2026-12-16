# Phase 1, step 1: FRTSPlayers collision side, URTSOptimizer view list, UPlayerTechManager research timer, FRTSPlayerStates (multiplayer)

Status: code built and tested in single-player, 2026-12-16. No networking. Paths relative to `Source/RTS_Survival/`.
Plan: `HostModel_Design_Multiplayer.md` section 9. Call-site inventory for the next steps:
`FRTSPlayers_RTSStatics_PlayerOneCallSites_Classification_Multiplayer.md`.

Phase 1 is not finished by this step. Section 6 lists what is left.

## 1. What changed

Four items, each written so that single-player computes the same results.

| Item | Files | What it does | Why single-player is the same |
| --- | --- | --- | --- |
| Collision side | `Game/Players/RTSPlayers.h`, `Utils/CollisionSetup/RTSPlayerCollision.cpp`, `Utils/CollisionSetup/FRTS_CollisionSetup.cpp`, `Units/Tanks/TankMaster.cpp`, `RTSComponents/NavCollision/RTSNavCollision.cpp`, `Units/Squads/Reinforcement/ReinforcementPoint.cpp`, `Buildings/FieldTrench/RTSFieldTrench.cpp` | New `FRTSPlayers::IsCollisionSideA` / `IsCollisionSideB` and `RTSPlayers::CollisionSideAPlayer`. 15 call sites that pick a collision channel, a weapon trace channel, a hull blocker or a nav area now ask for the side, not for "is the human" | `IsCollisionSideA(x)` is `x == 1`, `IsCollisionSideB(x)` is `x != 1`: the same comparison as before at every site |
| Optimizer views | `Game/Players/RTSPlayerViewsSubsystem.h/.cpp` (new), `RTSComponents/RTSOptimizer/RTSOptimizer.h/.cpp`, `Units/Squads/SquadUnit/SquadUnit.cpp` | The in-view test of `URTSOptimizer` reads a list of player views from a world subsystem. A unit is in view when any view sees it. The two `WasRecentlyRendered` tests in `SquadUnit.cpp` are wrapped in `GetWasSquadUnitMeshRecentlySeenByAnyPlayer` | The list has one entry, read from the same controller at the same moment with the same arithmetic. `SetAllUnitOptimizationEnabled` is untouched. The wrapper's body is the old expression |
| Research timer | `Player/PlayerTechManager/PlayerTechManager.h/.cpp`, `TechTree/TechItem/TechItem.h/.cpp` | `UPlayerTechManager::TryPayAndStartResearch` pays and runs the research timer. `UTechItem` only shows progress and reacts to the manager's two events | Same checks in the same order, same resource manager, same world timer (0.1 s steps, stops while paused), same completion calls in the same order |
| Player state lookups | `Game/Players/RTSPlayerStates.h/.cpp` (new), `RTSComponents/RTSComponent.cpp` | `FRTSPlayerStates`: controller, resource manager and tech manager of a given player, and `GetLocalPlayer`. The five "apply researched techs to a new unit" hooks in `URTSComponent` use it with the unit's owner | Player 1 gets the first controller's managers, as before. The five hooks were already gated to owner 1 |

Not changed: `FRTS_Statics::GetRTSController` and the other local-viewer getters, anything under `Missions/`,
`GameUI/InfoTakeover`, `GameUI/CameraTour`, `Player/Camera`, `Player/CPPController.*`, any Blueprint, any
Blueprint-facing function or property.

## 2. Known differences in single-player

All three are in the research item and none can be reached by normal play as far as the C++ shows. The tech tree
widget Blueprint was not opened.

1. A tech item widget destroyed during its research no longer loses the research. Today the tech tree is only
   collapsed, never destroyed (`TechTree.cpp` `GoBackToMainGameUI`, `MainGameUI.cpp:1435/1505`).
2. Two widgets with the same `Technology`: a click on the second while the first researches is now refused without
   payment. Before, it paid a second time and its completion did nothing.
3. A Blueprint that rewrites `Technology` during research: the technology at click time is researched, not the one
   at completion time.

Added cost per optimizer query (each unit, every 0.25 to 0.5 s): one null check, one non-virtual call, a store of
two vectors and a float, one loop iteration. No allocation and no extra lookup.

## 3. Things found on the way

- **The game module is at the DLL export limit** (LNK1189, 65,535 symbols). The first build failed on it. New classes
  that nothing outside the module uses must not carry `RTS_SURVIVAL_API`; the two new classes do not.
- **A third local-view decision feeds gameplay:** `TankMaster.cpp` `OnUnitDies_GetIsSeen` (optimizer `GetIsInFOV`)
  decides crew escape and wreck variants. A host must answer it for both players' views, like the two soldier
  tests.
- **`ICommands::InitAbilityArray` hands every unit, AI units too, the first controller's resource manager**, and
  `UCommandData::PayForAbilityCosts` has no owner check. Not changed. Whether an AI unit ever uses a costed ability
  was not traced.
- **AI buildings carry `UTrainerComponent`** and cache the player's resource manager at BeginPlay
  (`TrainerComponent.cpp:1180`). Not changed.
- **Three building-placement sites** (`FRTS_CollisionSetup.cpp` ~381 and ~1006, `TankMaster.cpp` ~2309) were moved to
  the side test. They may turn out to mean "the builder's own units" once a second human builds.
- **Left as they are because they belong to one rule:** the wall breach sites (`WallTankBreachComponent.cpp:302,
  311, 1747`, `WallGateNavigation.cpp:162`): "only player 1's tanks break walls" may be a side rule or a human
  rule.
- **Stale line references:** `PlayerIdentity_Orders_Economy_Multiplayer.md` and `HostModel_Design_Multiplayer.md`
  cite `TechItem.cpp:147,174,208` and `RTSPlayers.h:15,57`; the code moved.

## 4. How it was tested

Old binaries = Development editor build of 12:24 on 2026-12-16. New binaries = build of 16:23, same day.
The new build also holds other sessions' uncommitted work that was in `Source` at that time (Skirmish AI files,
`FuelDeliveryDepotComponent`, veterancy camo tests), so a difference is not automatically from this step.

### 4.1 Mission checks, before and after
`Tools/SinglePlayerBaseline/run_sp_mission_checks.ps1` runs seven existing headless validators one after another;
`compare_sp_mission_checks.py` compares two labels. Output: `Saved/SinglePlayerBaseline/<label>/checks/`.

| Check | Map | What it proves | Before | After |
| --- | --- | --- | --- | --- |
| `-InfoTakeoverValidate` | RTS_ToCopySmall | Info take-overs queue, open, pause, lock, close | 10 seen, 0 failures | 10 seen, 0 failures |
| `-CameraControlsTakeoverValidate` | RTS_ToCopySmall | Take-over started from a mission node, start-screen wait, pages | 0 failures | 0 failures |
| `-MissionDebriefValidate` | RTS_ToCopySmall | Mission victory screen: pause lock, cinematic take-over, view target | 0 failures | 0 failures |
| `-MissionDebriefValidate -MissionDebriefDefeat` | RTS_ToCopySmall | Mission defeat screen | 0 failures | 0 failures |
| `-CameraTerrainFollowValidate` | RTS_ToCopySmall | Camera found through the statics, pawn moves, locked camera, tour pose | 20 passed, 0 failed | 20 passed, 0 failed |
| `-NomadicAirDeliveryTrainsMission` | Ger_Trains | The start mission's four air deliveries arrive and are **owned by player 1** | 38 passed, 0 failed | 38 passed, 0 failed |
| `-ForgeStationValidate` | Ger_Berlin | Forge station mission; reinforcements launched, drop aircraft flying | failed=0 | failed=0 |

The comparison script printed FAIL for two checks because of error texts that differ between any two runs:
- soldier object names in a "variable uninitialised" report raised when knocked-down soldiers are cleaned up at
  shutdown (1, 2 and 4 reports in three runs);
- "Crush impulse: target primitive is not simulating physics" and "Move to self path finding failed" on Berlin, both
  present in the baseline runs (the second one 59 to 113 times per run).

### 4.2 Mission chains and reinforcements for player 1
`run_sp_baseline.ps1 -Scenarios berlin_chain,marder_chain` (mission chain audit plus map smoke test, 12 minutes
per run). Before = label `before_phase1_quiet` (3 runs each, old binaries). After = label `after_phase1_step1`
(Berlin 3 runs, Marder 1 run by owner's choice).

| | Berlin before | Berlin after | Marder before | Marder after |
| --- | --- | --- | --- | --- |
| Map smoke test | PASS x3 | PASS x3 | PASS x3 | PASS |
| Counter mismatches, energy grid drift | 0, 0 | 0, 0 | not printed | not printed |
| Missions seen / triggers fired | 17 / 11 | 17 / 11 | 2 / 0 | 2 / 0 |
| Missions completed | 11, 8, 8 | 8, 11, 8 | 2, 2, 2 | 2 |
| Recorder result | PASS x3 | PASS x3 | PASS x3 | PASS |
| Chain audit "a player damaged its own units" | FAIL in 1 of 3 | FAIL in 1 of 3 | FAIL in 2 of 3 | FAIL |

The chain audit failure is the known unstable one from the first baseline (enemy or own splash damage); it is not
new.

**Reinforcements for player 1 on Berlin** (units spawned for player 1 per 10 s window, read after spawn, so a wrong
owner would show under another player):

| Window | What arrives | Before (3 runs) | After (3 runs) |
| --- | --- | --- | --- |
| w0 | Arrival force after the first 5 s | 23, 23, 23 | 23, 23, 23 |
| w14 | Cellar People burrower squad | 5, 5, 5 | 5, 5, 5 |
| w15 | Soviet counterattack: cargo plane drop | 4, 4, 4 | 4, 4, 4 |
| w18 | Soviet counterattack: glider tank | 1, 1, 1 | 1, 1, 1 |
| w29 | Ju 52 crash squad | 5, 5, 5 | 5, 5, 5 |
| later windows | crew escaping from destroyed vehicles (varies with combat) | 5 to 15 | 9 to 14 |
| spawned for an unknown owner | | 0 | 0 |

Log lines present in every run after the change: `RTS_ARRIVAL HQ deployed`, `Soviet counterattack: 2 base
reinforcements flying in + 1 glider tank`, `RTS_MISSION completed Mission_Berlin_CellarPeople_C`. None of "found no
async spawner", "async spawner is invalid", "Could not get player controller in mission manager".

The Field Hospital medic spawn fails in every run, before and after (`Train_Squad_Ger_Medic` is not in the spawner's
map). That is an existing mission bug.

**One run froze, not because of this step.** The first attempt of Berlin run 3 on the new build stopped at game
second ~540 with memory growing to 34 GB. The game thread was in `FCoverFinderAlgorithms::AppendChangedAreaCells`
(`Navigation/CoverFinder/CoverFinderWorker.cpp` ~413), which loops over every cell of a changed area without a size
limit. The run was stopped and repeated. The old-build baseline also lost one run, to a crash in
`URepairComponent::OnRepairTargetOutOfRange` (`RepairComponent.cpp:418`). Both are open bugs outside this work.

### 4.3 Performance
Game thread milliseconds per frame, median over the run (lower is better).

| Scenario | Before, quiet PC (3 runs) | After |
| --- | --- | --- |
| Berlin chain | 12.12, 12.43, 12.65 | 12.71, 13.87, 14.91 |
| Marder chain | 9.91, 10.28, 11.99 | 10.13 |

The comparison script fails Berlin (+12% on the median). Per run it looks like this:
- Berlin run 1 after: 12.71 ms, animation 0.90 ms per frame. Same as the quiet baseline (animation 0.86 to 0.91).
- Berlin runs 2 and 3 after: 13.9 and 14.9 ms, animation 1.6 to 1.7 ms. This is the pattern of the first baseline,
  recorded on the old binaries with another editor open (animation 1.1 to 2.2 ms, total up to 24 ms).
- No other Unreal process ran beside runs 2 and 3. During run 3 a code-reading subagent and a debugger session of
  this work ran; what loaded the PC during run 2 is not known.

Reading: the new build is as fast as the old one when the PC is quiet (one Berlin run, one Marder run). This is one
run per map, not a spread. The 5% rule cannot be met on this PC unless nothing else at all runs; Marder alone varied
20% between three quiet runs on the old binaries.

### 4.4 Research timer
`-TechResearchTimerValidate` (new, `Player/PlayerTechManager/Tests/TechResearchTimerTestSubsystem.*`) on
Ger_MarderStugMission: 28 checks passed, 0 failed. It covers: an unaffordable research is refused and pays nothing;
a research pays once (700 to 650); a second start of the same research is refused; progress is reported on each of
the 20 steps; a 2.0 s research completes after 2.01 s of game time; the technology counts as researched; a paused
game holds a running research; it completes after unpausing. It does not click the tech tree widget.

## 5. What these tests cannot show

- **Human or local viewer.** In single-player both are player 1, so a site that was given the wrong one of the two
  behaves the same. Only a second human can show it.
- **Research through the tech tree widget.** No headless test clicks a tech item. The tech manager side is tested
  (4.4); the widget side was reviewed line by line. The click path needs one manual research in a mission or
  skirmish: pay, bar fills after the tree is closed, effect applied, item shows researched.
- **Camera tours and Sequencer cinematics** have no automated test with assertions (see the two protection notes).
  This step did not touch their code or the getters they use.
- **Blueprints** were not recompiled as a set. No reflected member was removed or renamed, so their compile state
  cannot have changed through this step.
- **Skirmish** was not run. The collision and optimizer changes are shared with skirmish.

## 6. Left in phase 1

In the order suggested by the classification note (its section 6):
1. More owner lookups through `FRTSPlayerStates`: the sites that are already gated to player 1 (energy grid,
   harvester, drop-off, converter, supply points, wire and trench refunds). Two of them treat "owner unknown" as the
   human; that must be kept.
2. The ungated sites (`ICommands`, `UTrainerComponent`, nomadic vehicle, pickups, scavenging). These change what AI
   units see and need a decision per site.
3. A real per-player state object that holds resources, tech, abilities and upgrade tables; `FRTSPlayerStates`
   then finds it by slot. Storage has not moved: the managers are still members of `ACPPController`.
4. Per-player stat and upgrade tables (`CPPGameState.cpp`; another session is working in that file).
5. Split human / local viewer at the ~130 HUMAN and ~240 LOCAL sites.
6. Command router; training, abilities, sell, rally and expansion placement through it. Research has its entry
   point (`TryPayAndStartResearch`) but requirement checks and costs still live in the widget.
7. Views of other players into `URTSPlayerViewsSubsystem`; the three local-view decisions (two soldier tests, crew
   escape) answered for all views.
8. Host visibility grid for targeting (multiplayer only at first).
9. The player controller Blueprint start-up chain
   (`RTS_BP_PlayerController_Blueprint_PreparationChanges_Multiplayer.md`).
10. The "scripted second human in slot 2" headless test that ends phase 1.
