# UHealthComponent::TakeDamage, UTrainerComponent, UPlayerTechManager: client gates 3 and 4 (multiplayer, phase 2 step 2)

Status: written 2026-12-17. Builds; run once: net smoke label `step2_first` on `RTS_ToCopySmall` PASS (8 checks
PASS, the four gate 4 checks VACUOUS, see section 4). The edits made after that run (sections 2.1 rows 16 and 17,
3.1 row 5, the heal test and the trainer choice of section 4) are not built or run. Paths relative to `Source/RTS_Survival/` unless they start
with `Tools/` or `Docs/`. Design context: `HostModel_Design_Multiplayer.md` sections 4, 5, 5.1, 6 and 12. Step 1
(harness, gates 1 and 2): `NetSmokeHarness_ClientGates_Phase2Step1_Multiplayer.md`.

## 1. What this step adds

1. **Gate 3:** damage and healing do nothing on a connected client, and a client decides no death.
2. **Gate 4:** the timers that advance game state do not start on a connected client.
3. Seven client checks in the net smoke test, and a `VACUOUS` outcome for a check that had nothing to look at.

Every gate is the one test `FRTSNetRole::GetIsConnectedClient` (`Game/Net/RTSNetRole.h`). It is false in a
standalone game (one pointer test: the world has no net driver) and on the listen-server host (that pointer test
plus `GetNetMode`). No gate sits on a path that runs per frame on the host or in a standalone game (one runs per
frame on a client for a unit that fell out of the world, row 16). No signature changed. 45 gates in 36 files; before-copies of every edited
file are in the scratchpad folder `p2s2_before/` of the session that wrote this.

Line numbers: the "File:line" of a gated row is the gate itself, after this step's edits. Lines of callers and of
everything in the "not gated" and "other sessions" tables come from the read-only inventory made before the edits
and were not all re-read; in a file this step edited they are off by the lines added above them (6 to 14).

## 2. Gate 3: damage and death

### 2.1 Gated

| # | File:line | Function | What a client does instead | Why nothing downstream misses it |
| --- | --- | --- | --- | --- |
| 1 | `RTSComponents/HealthComponent.cpp:165` | `UHealthComponent::TakeDamage`, first statement | Sets the damage to 0 and returns false | Exactly what the existing `bIsInvulnerable` branch answers; all six callers (the `TakeDamage` overrides of `AHpPawnMaster`, `ACharacterObjectsMaster`, `AHPActorObjectsMaster`, `ATeamWeapon`, `AGarrisonableBuilding`, `ADestructableActorHealth`) treat false as "survived". `USquadUnitHealthComponent::TakeDamage` calls Super and forwards only when the dealt damage is above 0, so the squad total is untouched. Fire tolerance (`CanTolerateFireDamage`, which starts the recovery timer) is not reached |
| 2 | `RTSComponents/ShieldComponent/ShieldComponent.cpp:97` | `UShieldComponent::ApplyShieldDamage`, after the existing "shield is not up" test | Returns `NotHandled` | The answer of a shield that is down; all four callers (`WeaponData.cpp:2535`, `Projectile.cpp:2561`, `UWeaponStateFlameThrower.cpp:687`, `FRTS_AOE.cpp:140`) then pass the hit on to the unit, where row 1 stops it |
| 3 | `RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleDamageEvent.cpp:87` | `FVehicleModuleDamageEvent::ResolveModuleDamage`, after the existing armour test | Returns | Void; the three resolvers (`CalculateMineModuleDamage`, `CalculateSplashModuleDamage`, `CalculateModuleDamage`) are only called from here. Covers the bounce path `ApplyModuleDamageWithoutHullDamage` (`Projectile.cpp:2634,3307`). The penetrating path already ends at "applied hull damage 0" through row 1 |
| 4 | `RTSComponents/ArmorCalculationComponent/ArmorCalculationModuleDamage.cpp:131` | `UArmorCalculation::DamageModule`, after the existing tests | Returns | Void; the direct module damage of the Molotov (`GrenadeComponent.cpp:573`) and the shrapnel turret (`SovietShrapnelTurret.cpp:215`). `SetModuleHealth` is not gated: repair and save import use it |
| 5 | `Units/Squads/SquadUnit/SquadUnitVehicleCrush.cpp:71` | `ASquadUnit::OnRunOverByVehicle`, after the existing alive test | Returns: no scream, no blood, no health set to 0, no `UnitDies` | Void. The scream and blood are skipped too: they are the look of a death the host has not announced |
| 6-8 | `MasterObjects/HealthBase/HpPawnMaster.cpp:38`, `HpCharacterObjectsMaster.cpp:28`, `HPActorObjectsMaster.cpp:36` | `TriggerDestroyActor` | Returns before `UnitDies` | Void, Blueprint-callable, signature unchanged. Callers that end a unit without damage: `DestructibleBridge.cpp` (see row 10), `AAircraftMaster.cpp:323` (carried tank), `SkirmishWallPlatforms.cpp:130` (wall gun platform), `SurrenderingCargoTruck.cpp:531` (scuttle fallback). `ADestructableEnvActor::TriggerDestroyActor` (`DestructableEnvActor.cpp:63`) is a different function for props and is not gated |
| 9 | `Units/Tanks/TankMasterModules.cpp:477` | `ATankMaster::DieSunkThroughIce`, after the alive test | Returns | Void; caller `FrozenLakeIceSubsystem.cpp:549`. A second lock: with row 15 a client's copy never starts sinking, so this is not reached there |
| 10 | `Environment/DestructableEnvActor/DestructibleBridge/DestructibleBridge.cpp:110` | `ADestructibleBridge::TriggerKillOnActor`, after the null test | Returns: no kill order and no raw `Destroy()` of the vehicles and soldiers that stood on the bridge | Void; called per actor from the sweep result of `KillActorsOnBridge`. The bridge itself still breaks on a client (environment, gate 6) |
| 11 | `Weapons/Turret/StandaloneTurret/StandaloneTurret.cpp:131` | `AStandaloneTurret::RemoveWallTurret` | Returns before `UnitDies` | Void; caller `SkirmishWallTurrets.cpp:255` (skirmish wall AI, which still runs on a client). The caller has already let go of its mount reference, so the client's turret stays standing, unmanaged, until the host's death event |
| 13 | `RTSComponents/HealthComponentModules.cpp:31` | `UHealthComponent::ApplyHealingInternal`, first statement (the one body behind `Heal`) | Returns `GetIsFullyRepairedLivingOwner()`: nothing healed, no module repair work, no "healed" broadcast | The answer the function already gives for a heal it does not accept. Callers: heal behaviours (`SingleHealBehaviour.cpp:26`, `TickingHealBehaviour.cpp:33`), medic (`MedicComponent.cpp:657`) and airfield (`AirFieldRepairManager.cpp:217`) ignore the answer; `RepairComponent.cpp:405` reads it but does not run on a client (3.1 row 16). `USquadUnitHealthComponent::Heal` adds only a health gain above 0 to its squad |
| 14 | `TechTree/Technologies/FieldKits/RadixRepairCellKit/RadixRepairCellComponent.cpp:311` | `URadixRepairCellComponent::TryRepair`, first statement (it heals with `SetCurrentHealth`, not `Heal`) | Returns. The cell's timer **does** run on a client: it places the cell on the hull, hides it with the hull and stops it on death | Void, const; last call of `CellTick` |
| 15 | `Environment/FrozenLake/FrozenLakeIceSubsystem.cpp:438` | `UFrozenLakeIceSubsystem::UpdateVehicle`, inside the "warning time is over" branch, before `BreakIce` | Returns: no hole, no sinking, no disabled physics. The copy stays in the warning state (the glow stays) until the host's state arrives | On a client the branch is entered again on every check (every `CheckIntervalSeconds`, not per frame) for as long as the vehicle stays on weak ice in the warning state; on the host once per vehicle, as before. Row 9 stays as a second lock on the public `DieSunkThroughIce` |
| 16 | `Units/Squads/SquadUnit/SquadUnit.cpp:5542` | `ASquadUnit::FellOutOfWorld`, after the recoveries, before the log line and `TakeFatalDamage` | Sets the recovery count to its maximum and returns without a log line. Recoveries that succeed still run (up to the maximum); the first one that fails is the last attempt, because a failed attempt logs and searches the map border and would repeat on every frame | Void. The engine keeps calling `FellOutOfWorld` every frame for a unit below the kill height, so on a client this gate is evaluated per frame for such a unit; after the first call that is two integer tests and the client test. A soldier below the kill height **freezes** there (its movement component stops updating); a tank **keeps falling** |
| 17 | `Units/Tanks/TankMaster.cpp:2780` | `ATankMaster::FellOutOfWorld`, same place | Same | Same |
| 18 | `Units/SquadController.cpp:2797` | `ASquadController::OnSquadUnitArrivedAtCaptureActor`, after the "capture already started" test, before the squad is marked and soldiers are removed | `DoneExecutingCommand(IdCapture)` and returns | The two statements the function already runs for a squad that is too small. Later arrivals do the same, as they do there |
| 19 | `Units/SquadController.cpp:2336` | `ASquadController::RemoveCaptureUnitsFromSquad`, first statement | Returns before `UnitInSquadDied` / `UnitDies` | Void; only caller is row 18. Second lock |
| 20 | `Units/SquadController.cpp:2757` | `ASquadController::ConsumeSquadOnScavengingComplete`, first statement | Returns before `UnitDies` | Void; only caller `ScavengableObject.cpp` `HandleScavengeCompletionForSquad`, which then only marks the object as not scavengeable |
| 12 | `Units/Tanks/VehicleCrush/RTSVehicleCrushSubsystem.cpp:232` | `URTSVehicleCrushSubsystem::CrushSoldier`, first statement | Returns: no scream budget used, no crush pair recorded, no count | Void. Without it row 5 alone would leave the soldier alive under the hull and this function would run and record again on every scan. Row 5 stays for direct callers (`PlayerSquadSafetyNetSubsystem.cpp:214`, the smoke test) |

`UnitDies`, `SetCurrentHealth`, `SetMaxHealth`, `AddHealth` are **not** gated: spawn set-up uses them, and the
later steps need them as the way to apply the host's health and death on a client. `Heal` is gated (row 13).

### 2.2 Found, not gated, and why

| Where | What | Why not |
| --- | --- | --- |
| `TakeFatalDamage` (`HpPawnMaster.cpp:23`, `HpCharacterObjectsMaster.cpp:31`, `HPActorObjectsMaster.cpp:21`) | Deals health x 100 through `TakeDamage` | Covered by row 1. Callers: `ASquadUnit::FellOutOfWorld` (`SquadUnit.cpp:5542`), `ATankMaster::FellOutOfWorld` (`TankMaster.cpp:2779`), `RepairPostComponent.cpp:79`. A client copy that falls below the kill height is not removed; rows 16 and 17 make that quiet. A soldier freezes where it is, a tank keeps falling, until positions replicate |
| `UCargo` (`Cargo.cpp:191,1317,1364`), `NomadicVehicle.cpp` `KillBuildingExpansionsOnDeath`, cook-off and engine fire behaviours (`AmmoCookOffBehaviour.cpp:83`, `TankEngineFireBehaviour.cpp:100`), `RadixiteDamageBehaviour.cpp:107`, ground fire (`RTSFireManager.cpp:557`), mines, `VehicleDeathBlast.cpp:154`, `FRTS_AOE.cpp:59`, `FreezeStrikeSubsystem.cpp:707,798`, `SonnengewehrBeam.cpp:557`, `RTSBlueprintFunctionLibrary.cpp:51` | Damage dealers | All end in `AActor::TakeDamage` of a unit, so row 1 stops them. Their effects (explosion, fire) still play: cosmetic |
| `ASquadUnit::TakeDamage` (`SquadUnitStress.cpp:25`), `ATankMaster::TakeDamage` (`TankMasterModules.cpp:412`) | Write the death-hit direction, the incoming projectile direction, and call `OnSquadUnitInCombat` | Looks and the "in combat" flag; health lost is 0, so no stress starts. `OnSquadUnitInCombat` is in `SquadController.cpp` (other session) |
| `GotHit` Blueprint event in the three base `TakeDamage` overrides | Blueprint | Still fires on a client; the Blueprints are unread |
| `StandaloneTurret.cpp` `HandleMutualDestructionActorDied`, `USquadHealthComponent::UnregisterUnit`, `FuelDeliveryDepotComponent.cpp:369` (crane falls with its depot) | Deaths and bookkeeping that follow another actor's death | Never the first cause: they run when the host's death event has ended the other actor, and must then run on the client too |
| `DigInWall.cpp:39,58` (`StartBuildingWall` with bad references, `DestroyWall`) | The dig-in wall dies when its order is ended (`DigInComponent.cpp:92`) or its owner dies (`:110`) | Order-driven or a follow-on of the owner's death. Left for the command step; **a client that ends a dig-in order would still remove its wall** |
| `URTSVehicleCrushSubsystem` scan and dodge (`RTSVehicleCrushSubsystem.cpp`) | Still scans on a client and makes soldiers dodge | Gate 6 (scan handlers); the kill is rows 5 and 12 |
| `TankMasterModules.cpp` `StartEngineFireChance` (`:177`), `StartAmmoCookOffChance` (`:212`), `StartFuelFireChance` (`:800`), `StartAmmoDetonation` (`:555`), `StartFuelDetonation` (`:573`) | Random rolls that add the fire and cook-off behaviours (which then deal damage per tick) | The first three follow a module state change (rows 3 and 4 stop it); the last two are called from `Projectile.cpp:2803,2828,2831`, and a client fires no projectile (gate 2). Their damage ticks end at row 1 |
| `TankMasterModules.cpp` `Debug_DieRegularDeath`, `Debug_DieDuringAmmoCookOff`, `Debug_DieDuringEngineFire` | Direct `UnitDies` | Test-only callers |
| `SkirmishOutcomeSubsystem.cpp:493` (`DestroyForSelfDestruct`, kill damage) and `:351` (raw `Destroy` of controllers) | End of a skirmish | The kill damage ends at row 1; match end is host state (design section 5, match state). The raw `Destroy` is **open** |
| `RepairPostComponent.cpp:72` (`Squad->Destroy()` of a crew that is not loaded yet), BXP removal `BuildingExpansion.cpp:371,605`, `BuildingExpansionOwner.cpp:227,275,313,348,716,743` | Raw `Destroy()` of a squad or an expansion | Other session's files; see 2.3 |
| Raw `Destroy()` / `SetLifeSpan` sites that were **not classified**: `SurvivalSovietBaseComponent` (7), `SkirmishConstructionComponent` (6), `SovietCounterattackMission` (6), `MissionBase` (5), `GA_Paratroopers` and `GA_AircraftDrop` (5 each), `SurvivalWaveDirectorAirlift` (5), `VTOLDropship` (3), `GliderTankDelivery` (3), `RecoveryCrewComponent` (3), `EnemyWaveController` (2), `SovietAirSupplyPad` (2), `EnemyWorkCircuitRunner` (2), `GameUnitManager` (2), `EnemyAirDrop.cpp:532`, `EnemyAirPatrolBase.cpp:319` | Mostly despawn and transport clean-up | Unread. Some may remove live units; they belong to gate 5 (spawning and despawning is the host's) |
| Buff and init health writes: `ExperienceLevelBehaviour.cpp:118,162`, `TeamWeaponDigInComponent.cpp:304,323`, `RTSTechHelpers.cpp:51`, `NomadicVehicle.cpp` `ApplyBuildingHealthMultiplier`, `DigInWall.cpp:47,273,278`, `ColdMortarBattery.cpp:80` | `SetMaxHealth` / `SetCurrentHealth` | Not damage; they follow tech, veterancy, dig-in and repair, which are host state. Max health must replicate with health |
| Sell and pack-up `Destroy()` (`NomadicVehicle.cpp` `SellBuilding`, `RTSSellRules.cpp:511`, `RTSFieldTrench.cpp:570`), convoy despawn (`ConvoyCargo.cpp:520,526,543`) | Remove units on an order or a script | Order and spawn paths: gate 5 and the command step |
| Environment and props, own health values: `DestructableEnvActor.cpp:392` (`Health`), `:119-130` crush breach, `:560-605` crush overlaps; `WallActor.cpp:56`; `InstancedDestrucablesEnvActor.cpp:256`; `ApartmentDestructibleActor.cpp:786`; `DestructibleSplineActor.cpp:380,254`; `CrushableCropFieldActor.cpp:926,676`; `BellTower.cpp:384`; `OreHeapStation.cpp:209`; `Wanderer.cpp:467`; `CrowRoost.cpp:147`; wall holes and chunks (`WallHoleDamageComponent.cpp:231`, `WallChunkDamageComponent.cpp:155`, `WallTankBreachComponent.cpp:453,705`) | Prop, wall and fence damage | Not unit health. Design section 6: these wait for the host's reliable events (prop crushed, wall breached). `AGarrisonableBuilding` and `ADestructableActorHealth` use a health component and are covered by row 1; the hole and chunk components get a damage of 0 and return at their first test |
| Resource depletion: `ResourceComponent.cpp:143` `HarvestResource` (caller `Harvester.cpp` `HarvestAIAction_HarvestTargetResource`), `ResourceDepletionComponent.cpp:175,247`, `Resource.cpp:26,75` | Field amount, chunks, the field's removal | Starved by the gate 4 harvester gate (section 3.1 row 15) |

### 2.3 In other sessions' files (not edited)

| File | What | Proposed edit |
| --- | --- | --- |
| `Units/SquadController.cpp` | Soldiers consumed by a capture or by scavenging | The file may be edited now: gated, rows 18 to 20 |
| `Units/SquadController.cpp:360`, `:402` | Start damage of a squad (`KillSquadUnits` through `TakeFatalDamage`, `DamageUnitsToPercentage` through `SetCurrentHealth`) | **Left as they are.** The kill is blocked on a client by row 1, the percentage damage is not, so a client's copy of a pre-damaged squad keeps all its soldiers at reduced health: **soldiers per squad in `compare.txt` can differ from step 1.** The number of soldiers and their health come from the host in the squad step (soldiers are not spawned on a client, gate 5); nothing is patched here before that |
| `Units/Aircraft/AircraftMaster/AAircraftMaster.cpp:323` | Carried tank destroyed with its carrier | Covered by row 6 |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp:673` | `AddAdditionalHealth` | Buff, no edit needed |
| `Buildings/BuildingExpansion/RepairPostComponent.cpp:72`, `BuildingExpansion.cpp:371,605`, `Interface/BuildingExpansionOwner.cpp:227,275,313,348,716,743` | Raw `Destroy()` of a repair crew squad and of expansions (pack-up, refund, failed placement) | All follow construction, pack-up or service timers that section 3.3 proposes to gate; no separate edit |
| `Game/GameState/CPPGameState.cpp:943` | `ApplyTankDataHealthToLiveVehicles` | Data reload, no edit needed |

## 3. Gate 4: timers that advance game state

### 3.1 Gated

"Display later" = the client still has to show this; it will come from the replicated start and expected end time
of the step (design 5.1), not from the client running the timer.

| # | File:line | Function (timer; callback; what it changes) | What a client does instead | Why nothing downstream misses it | Display later |
| --- | --- | --- | --- | --- | --- |
| 1 | `GameUI/TrainingUI/TrainerComponent/TrainerComponent.cpp:1367` | `UTrainerComponent::StartQueueTimer`, first statement (1 s loop `UpdateQueue`: pays per second, counts the item down, spawns the unit, drives field defense construction). The only place the queue timer starts; 8 callers | Returns: no timer, no bar, no `OnTrainingProgressStartedOrResumed` | The handle stays unset; `StopQueueTimer` clears an unset handle. Items a client queued would stay in the queue untouched | Yes: owner bar (`M_OwnerProgressBar`), `GetActiveTrainingProgress` read by `W_FactoryQuickAccessPanel.cpp:245` and `TrainingMenuManager.cpp:272,3704`, clock `GetActiveItemClockSecondsLeft` |
| 2 | same file `:1187` | `InitTrainerComp_StartRequirementCheckTimer` (1 s loop `CheckRequirementsAndRefreshUI`: removes queue items whose requirement is lost, with refund) | Returns | Unset handle only | The menu refresh part of the callback must come back with the replicated queue |
| 3 | `Player/PlayerTechManager/PlayerTechManager.cpp:118` | `UPlayerTechManager::TryPayAndStartResearch`, after the "already researched or running" test and **before the payment** (`StartResearchTimer`: loop `OnResearchTimerStep`, which completes the research and applies its effect) | Returns false, nothing paid | False is the answer of an unaffordable research; the router returns it to the issuer | Yes: `OnResearchProgress` / `OnResearchCompleted` listeners in `TechItem.cpp:137-138`, `GetResearchProgress`, `GetRemainingResearchTime` |
| 4 | `Interfaces/Commands.cpp:336` | `UCommandData::StartAbilityCooldownTimer`, after `UpdateActionUI` (1 s loop `AbilityCoolDownTick`: counts every cooldown of the unit down). Single start for unit ability cooldowns | Returns after the UI refresh | The remaining cooldown the caller just set stays as set, shown and not counted down | Yes: `W_ItemActionUI::UpdateCooldownFill` |
| 5 | `RTSComponents/ResourceConverter/ResourceConverterComponent.cpp:412` | `UResourceConverterComponent::StartResourceTimer`, after the three tests that answer "cannot start" (not enabled, no world, tick rate 0), so a converter that cannot run is off on both sides (loop `OnResourceTick`: converts and adds resources) | Returns **true** without a timer | The only caller stores it: `bM_Enabled = StartResourceTimer()`. So the client's copy keeps exactly what the host's has: `bM_Enabled` true, the "stop conversion" ability, the owner notified of a running converter, `BP_OnResourceConversionStarted`. What it lacks: the tick, so nothing is paid or added. The bar's refresh timer runs and shows 0: `GetConversionProgress` reads `GetTimerElapsed` of the unset handle (-1) and returns 0. `StopResourceTimer` clears an unset handle | Yes: the conversion bar on the health widget |
| 6 | `SupplyPoints/SupplyPoint.cpp:118` | `ASupplyPoint::BeginPlay_StartCaptureSearch` (0.25 s loop `UpdateCapture`: capture progress and owner) | Returns | Unset handle. The flag of the initial owner is still raised by `ForceCaptureByPlayer` | Yes: capture bar and flag height |
| 7 | same file `:589` | `ASupplyPoint::StartPreparingSupplies` (one-shot `OnSuppliesReady`, then truck loading) | Returns before the state change | The point stays in its state; reached from `SetOwningPlayer`, which a client will run when the owner replicates | Yes: the "Supplies" bar |
| 8 | `SupplyPoints/SupplyPointSubsystem.cpp:184` | `USupplyPointSubsystem::ScheduleTruckDispatch` (timer or direct `DispatchSupplyTruck`: spawns the truck) | Returns | Void | No |
| 9 | `SupplyPoints/SupplyTruckComponent.cpp:113` | `USupplyTruckComponent::BeginPlay_StartSupplyRunUpdates` (loop `UpdateSupplyRun`: drives the run, delivers the cargo = resources) | Returns | Unset handle | No (the truck's movement replicates) |
| 10-12 | `CaptureMechanic/CaptureActor/CaptureActor.cpp:143`, `Environment/OreHeapStation/OreHeapStation.cpp:120`, `Environment/LookoutTower/LookoutTowerCaptureActor.cpp:118` | `OnCaptureByPlayer` of the base and the two overrides that keep a timer of their own (one-shot: ownership changes) | Return before any flag is set | The "capture in progress" flags of the overrides are not set, so nothing is left locked | Yes: capture bar |
| 13 | `Scavenging/ScavengeObject/ScavengableObject.cpp:36` and `:63` | The two public starts, first statement, **before anything is claimed**: `AScavengeableObject::StartScavengeTimer` (squad) and `StartHarvesterScavengeTimer` (harvester). They lead to the one-shot `OnScavengingComplete`: rewards, object removed, squad consumed | Squad: returns. Harvester: returns false | Nothing of the object is written: no scavenging squad or harvester, no player, no "scavenge disabled" by the harvester claim. False is what the harvester gets for an object it cannot scavenge now (`HarvesterScavengeComponent.cpp:334` handles it). A squad never gets this far on a client: row 13b ends its order first, so the object is not disabled and `PauseScavenging` (which reports an error for a squad that is not the active scavenger of a disabled object) finds it enabled and returns | Yes: scavenge bar |
| 13b | `Units/SquadController.cpp:3788` | `ASquadController::StartScavengeObject`, after the "cannot be scavenged" test, before the squad is marked busy and the object is disabled for others | `DoneExecutingCommand(IdScavenge)` and returns | The two statements of the test just above it. Nothing of the squad's scavenge state or of the object is written | |
| 14 | `Resources/Harvester/Harvester.cpp:810` | `UHarvester::BeginPlay`, the idle check timer only (loop `CheckHarvesterIdle`: the harvester orders itself to harvest or return cargo) | Does not start it; the blacklist timer below still starts | Unset handle | No |
| 14b | same file `:2335` | `UHarvester::StartAutonomousHarvest`, after the world test, before its state is set (loop `TickAutonomousHarvest`: orders a harvest by itself) | Returns | Neither the timer nor the two autonomous fields are set; `StopAutonomousHarvest` resets fields that are already at rest | No |
| 15 | same file `:930` | `UHarvester::HarvestAIExecuteAction`, after the "end the command for the held order" branch: every action **except `FinishHarvestCommand`** (harvest = field depleted and cargo filled, drop-off = resources credited, the moves and the dock) | Returns; `M_HarvestStatus` is not changed. The two ends of a harvest command still run: `EndCommandForHeldOrder` (the branch above the gate) and `FinishHarvestCommand` | Void. Not per frame: called once per step of the work. `ExecuteReturnCargoCommand` ends through `FinishReturnCargoCommand` directly, which is not gated; its work step (`AsyncFindDropOff`) is | Cargo fill bar must replicate |
| 16 | `RTSComponents/RepairComponent/RepairComponent.cpp:349` | `URepairComponent::StartRepairTarget` (loop `RepairTick`: heals the target) | Returns | Void; the repair state stays as it was | No |
| 17 | `Units/Tanks/TankMasterCrewRepair.cpp:201` | `ATankMaster::StartCrewRepairTimer` (loop `CrewRepairTick`: repairs modules) | Returns false | The caller already handles false: `FinishCrewRepair(StartFailed)` rolls locks and abilities back | Yes: crew repair bar |
| 18 | `RTSComponents/MedicComponent/MedicComponent.cpp:146` | `UMedicComponent::StartUpdateTimer` (loop `UpdateMedic`: patient search and healing; started from BeginPlay) | Returns | Unset handle | No |
| 19 | (moved) | The Radix repair cell's timer starts on a client again; its repair is gated in 2.1 row 14 | | | |
| 20 | `Units/Aircraft/AirBase/AirFieldRepairManager/AirFieldRepairManager.cpp:93` | `FAirfieldRepairManager::StartRepairTick` (loop: repairs landed aircraft) | Returns; `bM_IsTicking` stays false | The stop function tests the flag | No |
| 21 | `Units/Squads/Reinforcement/SquadReinforcementComponent.cpp:98` | `USquadReinforcementComponent::Reinforce`, first statement, **before the payment** (`ScheduleReinforcement`: one-shot `SpawnMissingUnits`) | Returns false | False is the answer of a squad that cannot be reinforced | Yes: reinforcement bar |
| 22 | `Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.cpp:724` | `ANomadicVehicle::ExecuteCreateBuildingCommand`, first statement (start of move, rotate, truck montage, deploy animation, `OnFinishedConvertingToBuilding`) | Returns | Status stays `Truck`; `OnTruckMontageFinished` ignores a report in any other status than the one this chain sets | Yes: conversion bar and the deploy animation, from the replicated state and step times |
| 23 | same file `:1116` | `ANomadicVehicle::ExecuteConvertToVehicleCommand`, first statement (pack-up of the building and, through `StartPackUpAllExpansions`, of its expansions) | Returns | Status stays `Building` | Yes, as row 22 |

Rows 22 and 23 are order entry points, not timer starts, because the deploy chain has no single timer: it runs on a
rotation tick, a Blueprint montage and `UNomadicDeployAnimationComponent`. That component is **not** gated: it is
the animation a client must play from the replicated start time, and building expansions share it. On a client the
gated order stays the active command of the unit's queue (section 3.4).

### 3.2 Found, not gated, and why

| Where | What | Why not |
| --- | --- | --- |
| `UNomadicDeployAnimationComponent::StartPlaying` (`:139`) | Tick that plays deploy and pack-up and calls the finish callback | See above: it is the display. A later step gives it a "play from host time, no finish callback" entry for clients |
| `NomadicVehicle.cpp` `ScheduleAttachmentRemovalForPackUp` | Timer that removes building attachments during pack-up | Only reached from row 23 |
| `UTimeProgressBarWidget` (`RTSComponents/TimeProgressBarWidget.cpp:36,57,205`) | Its own timers | Display only, reads no game state |
| `ReinforcementPoint.cpp:119` | Squad search timer | Decides who may reinforce, changes nothing; the paying step is row 21 |
| `SquadReinforcementComponent.cpp` `ScheduleReinforcement`, second caller `MissionSpawnCommandQueueState.cpp:337` | Mission spawn queue | `Missions/` is not edited; missions run on the host only |
| `SupplyPoint.cpp` `StartLoadingTruck` | Loading timer | Only reached from rows 7 and 9 |
| `PlayerResourceManager.cpp:829,856,67` | Low-power state change, "storage full" announcer | Follow resource state the host owns; they move with the per-player state |
| `GameResourceManager.cpp:191-203` | Caches of resources and drop-offs | No game state |
| `Harvester.cpp` blacklist timer, watchdog (`:1205`), dock timers (`:2821,3160,3166,3249`) | Harvester helpers | All act through `HarvestAIExecuteAction` (row 15) or need a controller (gate 1). `StartAutonomousHarvest` is gated (row 14b); `StrikeDivisionSkirmishComponent.cpp:458,463` calls it again on every economy pass on a client, which returns at the gate each time (cheap, silent) |
| `ResourceUnloadStation.cpp` `Tick` | Crane and trolley; credits a chunk through `UHarvester::Crane_DeliverChunk` | Only delivers when a harvester is docked, which row 15 prevents; the rig is display |
| `HarvesterScavengeComponent.cpp:363`, `ScavengerComponent.cpp:88` | Saw loop, teleport to the socket | Look and position; completion is row 13 |
| `RadixiteGrowthComponent.cpp:111,125`, `RadixitePoolCrystalsComponent.cpp:207,260,275` | Grow and regrow resource nodes (spawns) | Gate 5 (spawning) |
| Ability component timers: `GrenadeComponent.cpp:1870`, `StealthTechComponent.cpp:189,214`, `AttachedRockets.cpp:67,983`, `ModeAbilityComponent.cpp:59`, `TurretSwapComp.cpp:208`, `AimAbilityComponent.cpp:283`, `TankAimAbilityComponent.cpp:146`, rifle-grenade volley `:128,168`, `AttachedWeaponAbilityComponent.cpp:666,683`, `GrappleComponent.cpp:156,245`, grenade actor `:241,398,548,756`, `BreachChargeComponent.cpp:113,170`, `RemoveRestoreAbilitiesComponent.cpp:34` | Durations, reloads and delays of single abilities | Each starts from an executed order. A client executes none; their damage ends at gate 3. To be gated with the command step |
| `FieldConstructionAbilityComponent.cpp:484` (`StartConstructionTimer`), `DigInWall.cpp:245` (`StartBuildTimer`) | Field construction and dig-in wall build timers | Order-driven as above |
| `BehaviourComp.cpp:367` (tick), suppression (`BehSquadSuppressed.cpp:138,211`), `AOEBehaviourComponent.cpp:178`, `RTSFireManager.cpp:40` (tick) | Buff and debuff durations, auras, ground fire | Their damage ends at gate 3; active behaviours are replicated state later (design section 5). The aura timer starts in BeginPlay and still applies behaviours on a client: **open** |
| `HealthComponent.cpp:880` fire recovery, `ShieldComponent.cpp:410,432` shield life and recharge | Started from damage | Not reached: gate 3 |
| Healing timers and ticks: heal behaviours (`BehaviourComp` tick), `MedicComponent`, `RepairComponent`, airfield repair | Heal a unit | Their healing ends at 2.1 row 13 whether or not their timer runs; rows 16, 18 and 20 keep the timers from starting where there is one start |
| `AircraftReloadManager.cpp:167` | Ammo reload of landed aircraft | Weapons are puppets later; aircraft file is in another session |
| `Commands.cpp:1337` `StartAttackMoveScan` | Attack-move target scan | Gate 2 answers it with no target |
| `Cargo.cpp:1012,1461` | Seat shuffle | Cosmetic |
| Survival mode (`SurvivalModeDirector.cpp:170,635,653,905,1054`, `SurvivalWaveDirectorComponent.cpp:102` and the other `SurvivalMode/` timers) | Waves, phases, defeat | Single-player mode, not part of the two-player match yet |
| Veterancy | No timer: experience arrives through `URTSExperienceComp::ReceiveExperience` from a kill (`WeaponData.cpp:1725`) | A client makes no kill (gate 3) |
| Research without a timer: `Commands.cpp:3603` `ExecuteResearchTechnologyCommand` (a unit ability that completes a research at once), `PlayerProfileLoader.cpp:448` (technologies applied at game start) | Call `OnTechResearched` directly | The first is an executed order (command step). The second is start-up state that both sides must apply, or that replicates with the per-player state |

### 3.4 Known until the command step

**A client's command queues do still execute.** Nothing in this step or in step 1 stops
`UCommandData::ExecuteCommand`. A unit on a client gets orders from code that runs there: enemy and skirmish AI
controllers, map-placed controllers and scripted spawns, the wall AI, harvesters' own orders before this step.
There is no gate on command execution on purpose: that is the command step (orders go to the host, a client's
queues are filled from the host). Until then these are known:

| What | Where | Effect on a client |
| --- | --- | --- |
| Orders that stay the active command | Deploy and pack-up (3.1 rows 22, 23); a harvest order whose next step is work, and a return-cargo order with cargo (row 15); a repair order (row 16); a reinforce order (row 21); **a capture order and a squad's scavenge order whose squad is not at the target yet**: a client's soldiers have no controller (gate 1) and cannot walk there, so the arrival gates (2.1 row 18, 3.1 row 13b) are not reached | The order never reports done, so the queue behind it does not run. The unit stands. Nothing reads the stuck order as game state |
| Orders that end at once | A harvester's scavenge order (row 13 answers false, `HarvesterScavengeComponent.cpp:334-337` ends the order); a capture (2.1 row 18) or a squad's scavenge (row 13b) only when the squad is already at the target; a harvest order that has nothing to do, crew repair (row 17, rolled back by the existing `StartFailed` path) | The next order of the queue runs |
| Cooldowns that never count down | `UCommandData::StartAbilityCooldownTimer` (row 4) | An ability used on a client keeps its full cooldown and stays locked on that copy until the host's value arrives |
| The player's global ability cooldown | `GlobalAbilitiesManager.cpp` (other session's file, 3.3) | Still counted down on a client |

**Side effects that happen before a gate is reached** (the caller changed something, then the gated function did
nothing). Left as they are; each is local to the client's copy and overwritten when that state replicates:

| Caller | What it already did |
| --- | --- |
| `UTrainerComponent::AddToQueue` | The item is in the client's queue; it is never paid, trained or removed (rows 1, 2). The smoke test leaves up to 3 such items behind |
| `UHarvester::ExecuteHarvestResourceCommand`, `ExecuteReturnCargoCommand` | Reset the harvester's targets and stop its running harvest logic before the gated work step |
| `ICommands` code before `StartAbilityCooldownTimer` | The cooldown value is set and shown |
| `ATankMaster` crew repair start | Locks and abilities are taken, then given back by `FinishCrewRepair(StartFailed)` |
| `USkirmishWallComponent` before `RemoveWallTurret` (2.1 row 11) | The wall mount no longer points at the turret |
| `UFrozenLakeIceSubsystem` (2.1 row 15) | The vehicle is in the warning state with its glow |
| `ASquadUnit::TakeDamage`, `ATankMaster::TakeDamage` before the health component | Hit direction and "in combat" are written |

### 3.3 In other sessions' files (not edited)

| File | What | Proposed edit |
| --- | --- | --- |
| `Buildings/BuildingExpansion/BuildingExpansion.cpp` | Construction: `StartExpansionConstructionAtLocation` (`:168`, material timers `:2149,2353`), paid construction `StartPaidExpansionConstructionAtLocation` (`:192`, 1 s loop `PaidConstruction_Tick` at `:236`, **pays resources per second**), deploy-animation construction (`:2661`), pack-up `StartPackUpBuildingExpansion` (`:492`), `CancelPackUpBuildingExpansion` (`:535`), attachment removal (`:2792`) | First statement of `StartExpansionConstructionAtLocation`, `StartPaidExpansionConstructionAtLocation` and `StartPackUpBuildingExpansion`: return when `GetIsConnectedClient(*this)`. Display later from replicated start and end (bar `M_ProgressBarWidget`). Note: pack-up computes game state from the bar's elapsed time (`:509`) |
| `Buildings/BuildingExpansion/RepairPostComponent.cpp:38` | `StartService`: 1 s loop that spawns and sends the repair crew | Return when client |
| `Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.cpp:627,642,656` | Pack-up of all expansions of an owner | Reached only from the gated nomadic pack-up (row 23); no edit needed |
| `GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.cpp:726` | `StartPlayerRequirementTimer`: 1 s loop `CheckRequirements`, which also **counts the player's global cooldown down** (`:819`) | Return when client. Side finding: `CheckRequirements` is also called from `:656`, `:701`, `:1039`; each call counts the cooldown down once more (looks like an existing bug, not touched) |
| same file `:761` | `StartCooldownTimer` (enemy manager cooldowns) | Return when client |
| `GlobalAbilitySystem/GlobalAbilities/*` | Strike and run timers (barrage, bombing, drops, nuke, beam, strip flight, field workshop) | All start from `ExecuteGlobalAbility` in the command router; with the command step |
| `RTSComponents/ExperienceComponent/ExperienceComponent.cpp:23` | `ReceiveExperience` (veterancy) | Return when client; level comes from the host |
| `Enemy/*` | `EnemyBuildingTrainerComponent.cpp:56,186`, `EnemyStrategicAIComponent.cpp:1478,2081,2108`, `EnemyWaveController.cpp:692`, `SkirmishEnemyController.cpp:225`, `SovietRefineryComponent.cpp:140` | The enemy controllers must not run on a client at all (step 1 note, section 5): do not start their timers when client |
| `Units/SquadController.cpp` | `OnSquadUnitArrivedAtCaptureActor` consumed soldiers before the gated capture start | Gated now (2.1 row 18) |

## 4. The seven new checks

All client side, logged as `RTS_NET_SMOKE CHECK PASS|FAIL|VACUOUS <name> <details>`. Code:
`Game/Net/Smoke/RTSNetSmokeGateProbes.h/.cpp` (inside `#if RTS_WITH_MAP_TESTS`).

**Why the client tries things itself.** Nothing replicates yet, so what the host does never reaches the client's
copies, and the client's copies get no orders and fire no shots. A check that only watched would pass with and
without the gate. So, as the gate 2 target probe does, the client calls the gated functions on its own copies.

**Timeline.** After the third digest (3 s into the run) the host queues one free training item on the trainer of
player 1 that comes first by owner name (`NOTE host_timer_activity trainers= training_started= trainer=
research=skipped`), through the function the command router calls (`UTrainerComponent::AddToQueue`). That is a
control and gives later steps something to replicate; it cannot make a client check meaningful today. **The host
starts no research:** which technology has an effect for the host's faction is Blueprint data
(`M_TechnologyEffectsMap`, private) that code cannot ask, and a technology without one reports an error when it
completes. At the same moment the client begins its watch (health of every living unit, a listener on damage and
one on removed actors) and queues its own test items, also on trainers in name order. At the end of the run the
client compares, then tries a heal, damage and kills.

| Check | What the client does and reads | Fails on the committed code | Vacuous when |
| --- | --- | --- | --- |
| `gate3_no_health_changed_on_client_by_itself` | By itself: losses of health the health component applied during the watch (`FDamageMapTestHooks`), and watched units whose health is lower than at the start of the watch (this also sees `SetCurrentHealth`; a unit whose maximum health changed was rescaled and is not judged, `NOTE client_units_with_changed_max_health=<n>`). Then the test: hits up to 2 living units of each kind (pawn, character, health actor, health prop, other; no squad controllers, no invulnerable units) with half their health through `AActor::TakeDamage`; hits the shield of the first unit whose shield is up (`ApplyShieldDamage`), if any; hits one module of the first living tank that has one (`UArmorCalculation::DamageModule`) | **Yes**: the hit takes health off (and the module hit takes module health off) | No living unit could be hit |
| `gate3_no_health_gained_on_client_by_itself` (new, not folded into the one above) | By itself: watched units whose health is higher than at the start of the watch. Then the test, on the same units and before they are hit: takes 0.4 % of the maximum health off with `SetCurrentHealth` (the setter stays open; small enough to cross no health level), calls `Heal` for 0.2 %, reads, and puts the health back. A unit whose health the setter did not lower is not counted as tried | **Yes**: the heal raises the lowered health | No unit could be lowered and tried |
| `gate3_no_unit_died_on_client_by_itself` | Counts only units whose **death path ran**: watched units that are still in the world but no longer alive, watched units that were removed after their death (a listener on removed actors asks `IsUnitAlive` at that moment), and kills reported by the damage hook. Then the test on the same units as above: a hit of 100 x max health, `TriggerDestroyActor`, and for soldiers `OnRunOverByVehicle`. A watched unit that was removed **while alive** is no failure: `NOTE client_units_removed_without_death=<n>` | **Yes**: the fatal hit kills | No living unit could be hit |
| `gate4_no_training_progress_on_client` | Queues one free 30 s item on up to 3 trainers of the human player (path-name order) that can train; at the end no trainer may show progress and no test item may have left its queue. Whether a trainer could pay is asked as the trainer itself asks: `FRTSPlayerStates::GetResourceManagerOfPlayer` for the trainer's owner | **Only when a trainer that took the item can pay**: a queue pays before it trains. Whether a client has that per-player state today was not run; if not, VACUOUS | No trainer took the item, or none of them can pay |
| `gate4_no_construction_progress_on_client` | Status of every nomadic vehicle at the start and the end of the watch | **No**: watched only. A client's truck cannot reach its site without a controller (gate 1), and the order functions are protected | Always, unless it fails. Reported VACUOUS on purpose |
| `gate4_no_research_progress_on_client` | Asks its tech manager for a research without cost; the answer must be "refused" and the research neither running nor done at the end | **Yes when the client has a tech manager.** Today it has none (no `ACPPController` on a spectator client) | The client has no tech manager or no technology left |
| `gate4_no_resource_income_on_client` | Amount of five resources at the start and the end of the watch | Watched only; would fail if a converter, a supply truck or a harvester credited something | The client has no resource manager (today) |

So on today's spectator client the three gate 3 checks are real, and the four gate 4 checks are expected to be
VACUOUS. They become real when the client owns its game controller and per-player state. A run with
`-JoinerGameController` may already give the client a controller; that was not tried.

**Which actors count as units in these checks.** Watched (by itself): every actor with a living health
component that is no squad controller and no `ADestructableEnvActor`. Hit by the test: the same, plus
`AGarrisonableBuilding` and `ADestructableActorHealth`. Those two take damage through their health component
exactly as a unit does (2.1 row 1), so the hit must do nothing on them either. They are not watched, because a
vehicle that settles on one can crush it on a client, which is prop damage (gate 6) and would fail this check on
a correct build. Other props, walls and capture actors keep a health value of their own that gate 3 leaves open.

**What the test leaves on the client, on a correct build:**
- The queued test items (`NOTE client_test_items_left_in_queues=<n>`), on the human player's trainers only; they
  are never paid or trained and go with the client process.
- The heal test writes each tried unit's health twice with `SetCurrentHealth` (down by 0.4 % of its maximum and
  back). That refreshes the health bar; it stays inside one health level on purpose, so no health-level handler
  (Blueprint mesh swaps, effects) runs. A soldier's two writes also pass through its squad's sum. A unit that could
  not be lowered is not counted as tried.
- The damage and kill attempts run the code that sits **before** the health gate in the `TakeDamage` overrides:
  the `GotHit` Blueprint event (twice per tried unit), `OnSquadUnitInCombat` for a soldier's squad, the hit
  direction, and the dug-in contact warning of a dug-in tank. These are the same pre-gate side effects section 3.4
  lists; they are cosmetic or local flags, and they happen at the very end of the run, after the last digest.
- `OnRunOverByVehicle`, `TriggerDestroyActor`, the shield and the module hit leave nothing: they return at their
  gate.

**Why the gate 4 checks are VACUOUS on `RTS_ToCopySmall`, and what would make them real.** The run showed
`host_timer_activity trainers=0`: the map has no trainer at all, and the spectator client has no tech manager and
no resource manager (its player controller is no `ACPPController`). To make them real:
- Training: a map with at least one building of player 1 that can train, placed in the map (so the client loads
  its own copy), and a client that has per-player state for player 1 (`FRTSPlayerStates::HasPlayerState`), so its
  trainer can pay. On an ungated build with progress the check fails even without that, because a failure is
  reported before "vacuous".
- Research and resource income: a client with its own game controller (tech manager and resource manager), which
  is the "client owns its controller" step; `-JoinerGameController` may already do it and was not tried. For
  income to have a source, the map also needs a converter, a supply point or a harvester with a field for player 1.
- Construction: stays watched-only until a client can be given a deploy order (command step). A nomadic truck of
  player 1 in the map gives it something to watch.
- Host side: the host's training item needs the same trainer; with none, the note line says `training_started=0`.

`RESULT` carries `checks_vacuous=<n> vacuous=<names or none>`. The runner prints
`RTS_NET_SMOKE RUNNER WARNING vacuous_checks=<names>`; a vacuous check does not fail the run.

The watch begins after 3 digests; a run shorter than that reports all seven checks VACUOUS.

The seven checks are skipped when the run ended on a network failure: the world is then on its way out.

**The host's run differs from step 1:** it now trains one unit (30 s, so only runs longer than about 33 s see it
spawn), so its unit counts and `compare.txt` are not comparable one to one with a step 1 run.

**What the kill probe leaves behind on a failing build:** dead units on the client just before it quits. The probe
runs after the last digest, so the digests and `compare.txt` are not affected.

## 5. Single-player: where the new code is switched off

| Code | Condition that is false in a standalone game and on the host |
| --- | --- |
| 45 gates of sections 2.1 and 3.1 | `FRTSNetRole::GetIsConnectedClient(...)`. Standalone: one pointer test (`GetNetDriver()` is null). Listen-server host: that pointer test and `GetNetMode() == NM_Client`, which is false. Each is the only added test on its path. 43 return early when true; one (`Harvester.cpp:810`) wraps a `SetTimer` call in `if (not ...)`; one (`Harvester.cpp:930`) is combined with an enum comparison that comes first, and moved below the existing "held order" branch, which is the order those statements had before this step |
| Hot paths | `UHealthComponent::TakeDamage` (per hit), `UShieldComponent::ApplyShieldDamage` (per hit on a raised shield), `ResolveModuleDamage` (per vehicle hit), `CrushSoldier` (per soldier run over), `ApplyHealingInternal` (per heal call: heal behaviours call it per tick of a healing unit), `URadixRepairCellComponent::TryRepair` (per cell tick), `HarvestAIExecuteAction` (per work step): one test each. None is per frame |
| Smoke subsystem additions | Only exist with `-NetSmokeHost` / `-NetSmokeClient`; compiled out when `RTS_WITH_MAP_TESTS` is 0 (one empty stub added for `RunClientDamageAndTimerChecks`) |

## 6. Not verified

Built and run once (see the status line); the edits after that run are not. Open points:
- Whether the host's test item trains to its end cleanly: it is built without resource costs and with a fixed 30 s,
  not as the training menu builds it. If the host reports errors from it, build the item as
  `UFieldDefenseTestSubsystem::MakeQueueItem` does.
- The listener on removed actors asks `IsUnitAlive` of an actor that is being destroyed; whether every unit class
  has cleared its alive flag by then when it died first was not run.
- Whether a client has per-player state (`FRTSPlayerStates::HasPlayerState`) for player 1 today.
- `UTrainerComponent::AddToQueue` on a client's trainer whose owner interface is not set reports an error; the
  probe only tests `GetIsAbleToTrain` first.
- `ASquadUnit::OnRunOverByVehicle` is called with no vehicle; the function does not read it today.
- Whether `RTSFunctionLibrary::RTSIsValid` turns false for every kind of killed unit at once (the reader of step 1
  uses the same test).
- The CHECK VACUOUS lines are logged as warnings and so add to the client's warning count.
