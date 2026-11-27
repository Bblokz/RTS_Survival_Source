# Test start at a mission stage (`AMissionTestStartAtStage`)

A test tool for playing a mission map from a later stage. Place a Blueprint child in the map and press Play. When the
mission manager starts the map's missions (`StartConfiguredMissionsIfNeeded`, after the start-game screen), it looks
for the first enabled actor of this class (`AMissionManager::ApplyTestStartAtStage`, `MissionManagerTestStart.cpp`).
When it finds one:

1. **Skips the earlier stages.** Every mission in `Missions` whose class is in `MissionClassesToSkip` is never started;
   a skipped stage takes its `NextMission` chain with it, up to the start mission. Every skipped class is added to the
   manager's completed classes, so `GetHasMissionClassCompleted`, class-completed triggers and the squad safety net
   (which stops once its stop mission is completed) see the stages as done.
2. **Sets the world up** (`PrepareWorldForStartMission`, before the start mission activates):
   - **Base targets:** the targets of skipped `USecureBaseMission` stages (`FindTargetsInWorld`) and every `KillSpots`
     actor are killed through the damage path, so they leave their normal wrecks.
   - **Enemy units:** every tank (nomadics too), soldier and aircraft of the AI players is deregistered from the unit
     manager and destroyed, with no death effects. Walls, gates, trains, landing-field props and placement actors stay.
   - **HQ:** the player HQ spawns already deployed (`bStartAsConvertedToBuilding`) at `HQLocation`/`HQRotation`. It is
     registered as the player HQ and gets `HQResourceBonus` (`ACPPController::MissionOnHqSpawned`, which also finishes
     loading the player profile). The camera moves to it.
   - **Vehicles:** `StrikeDivisionVehicles` (Strike Division) or `OtherFactionVehicles` spawn as exact classes around
     `VehicleSpawnCentre`. Each one stands on a navmesh spot clear of buildings (`FBuildingFreeDropSpots`) and at least
     `VehicleSpacing` from the others.
3. **Starts the start mission at once**, ignoring its trigger (`UMissionBase::SetIgnoreTriggerOnNextStart`). Missions
   that were not skipped start as usual.
4. With `bSkipCounterattackPreparation` set, a `USovietCounterattackMission` start skips the dig-in intro and the
   prepare countdown, so the waves come at once.

An orange on-screen message and a log warning say that a test start ran. In a packaged game it does nothing (`WITH_EDITOR`
only), but remove it from the map anyway. The getters (`GetKilledActorCount`, `GetRemovedEnemyUnitCount`,
`GetSpawnedPlayerHQ`, `GetSpawnedVehicles`) report what it did.

## Ger_IntroMission: `BP_IntroTest_StartAtCounterattack`

`/Game/RTS_Survival/Maps/GerMissions/Ger_IntroMission/BP_IntroTest_StartAtCounterattack`, made by
`Source/Tools/IntroMission/create_test_start_counterattack.py` (re-runnable; values copied from the mission
Blueprints 2026-11-26):

- **Start:** `Mission_Intro_SovietCounterattack`. **Skipped:** MoveTo, SovietPatrols, HangarT26s, RidgeArmor,
  ClearSovietRig, BaseBuilding.
- **Kill spots:** the south `BP_RusWallGateA` toward the radixite (630, -4252), which the base-building stage destroys.
- **HQ:** (1450, 300, 540), yaw 0, +1000 radixite / +400 metal (the base-building stage's values).
- **Vehicles:** the hangar panzers and the ridge reinforcements.
  - Strike Division: 4x PzII F SpacedArmor, 3x PzIII J, 2x PzIII AA Flak41, a Wespe and 2x Panther D.
  - Other factions: 4x Luchs SpacedArmor, 3x PzIV F1, 2x Sd.Kfz. 7 Flak, a Brummbar and 2x Tiger H1.
  - The counterattack's own base reinforcements still fly in during the mission.
- **Difficulty:** the counterattack reads the game difficulty. In PIE that comes from the RTS game instance PIE
  developer settings, or from the difficulty picker if the map shows one. Change it there to test the difficulty
  blocks of `DA_Intro_SovietCounterattack`.

Test: `Source/Tools/IntroMission/test_start_counterattack_headless_test.py`. It spawns the actor in the editor world
before PIE and never saves the map.
