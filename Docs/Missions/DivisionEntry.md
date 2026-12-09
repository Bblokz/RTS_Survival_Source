# Division entry: world divisions that enter a mission map

Built 2026-12-08. Enemy world divisions near an operation on the world map enter the mission while it is fought,
one by one, at entry points placed in the level. Works on any mission map.

## Data path

1. **World map** (`AWorldPlayerController::PopulateWorldMissionContextFor*`): every enemy division whose influence
   area covers the operation (the strength report's rule: enemy owned, strength above 0, the operation inside the
   division's influence radius) goes into `FWorldMissionContext::EnteringDivisions`, closest first
   (`UWorldDivisionManager::GetEnemyDivisionsEnteringOperationAt`). The attacked division of a division operation is
   left out (it is already on the field map), and so are supply convoys (they only fortify).
   Each entry is a `FWorldMissionEnteringDivision`: division key, optional display name, roster
   (`FWorldMissionEnemyArmy`, losses already removed).
2. **Mission manager**: `DivisionEntrySettings` (category Mission|Division Entry):
   - `bEnableDivisionEntries`
   - `ClockStart`: On Mission Start (the paused start screen does not count) or From Blueprint
     (call `Start Division Entry Clock` on the manager, e.g. on an alarm)
   - `FirstDivisionDelaySeconds`: clock start to the first division
   - `SecondsBetweenDivisions`: gap between two divisions; they never come all at once
   - `EditorTestDivisions`: editor builds only, when the map was not launched from the world map (PIE)
3. **`UMissionDivisionEntryDirector`** (component on the manager) builds the schedule at BeginPlay: division i uses
   entry point `(seed + i) % N`, entry points sorted by `EntryOrder` (seed = the operation seed in a campaign, 0 in
   PIE). Timers are world timers, so pauses do not count; the countdown and the spawn use the same clock.
4. **`AMissionDivisionEntryPoint`** (placed, orange label "DIVISION ENTRY"): the division's exact roster spawns in rings
   around it (one `UEnemyDivisionArmySpawner` per division, no wave supply limit), then follows `Orders`:
   - Attack Move Along Waypoints (default): formation attack-move through `Waypoints`; at the last waypoint the units
     join the enemy AI's direct control. Wave supply is NOT paid (paying could starve the map's own waves); each dead division unit refunds one supply the enemy never paid.
   - Enemy AI Control: join direct control at once.
   - Hold At Entry.
5. **UI**: the division timer panel beside the minimap reads the director (`GetArrivals`, `GetSecondsUntilArrival`,
   `OnArrivalsChanged`); it never runs its own countdown.

6. **Back to the world map**: the entry point hands its `UEnemyDivisionArmySpawner` to the director with the arrival
   callback; the spawner keeps tracking the division's units (alive and hostile to the player). When a campaign
   operation reports its result (`URTSGameInstance::ReportWorldMissionResult`, on victory or on withdrawing after a
   defeat), the game instance fires `OnWorldMissionResultReporting`; the director, bound to it while the mission runs,
   writes `FWorldMissionResult::EnteringDivisionOutcomes`: one `FWorldMissionDivisionOutcome` per scheduled division,
   counted at that moment (so the kill that wins the mission counts):
   - `NotEntered`: never arrived (still waiting, still spawning, or failed).
   - `Survived`: arrived, at least one unit left.
   - `Destroyed`: arrived, every spawned unit dead or captured.
   Each outcome also lists the exact units lost (`LostVehicles`, `LostSquads`): the spawner remembers which roster
   entry every unit came from (`UEnemyDivisionArmySpawner::GetLostUnits`). The fate rule is
   `MissionDivisionOutcomeRules::GetDivisionFate`; a division whose spawner is gone counts as Survived, never Destroyed.
   Back on the world map `AWorldPlayerController::WorldSetupComplete_ResolveReturningOperation` calls
   `UWorldEnemyTurnDirector::ApplyEnteringDivisionOutcomes`, win or lose, and the campaign saves right after:
   - Destroyed: removed like a division the player beat (its location counts as struck for the enemy's next reaction).
   - Survived with losses: `AWorldDivisionBase::ApplyMissionLosses` removes one matching subtype entry per lost unit
     (`WorldDivisionMissionLosses::RemoveLostEntries`; tank divisions drop tanks, squad divisions squads, convoys
     nothing) and its strength drops to match. A roster that runs empty takes the division off the map.
   `UMissionDivisionEntryDirector::BuildDivisionOutcomes` (Blueprint pure) gives the same list at any time.
7. **Minimap**: when a division arrives, an orange "Enemy Division" circle shows at its entry point on the minimap and
   tactical map (`URTSCombatPingSubsystem::AddEnemyDivisionPing`; colour and duration in Project Settings > Combat
   Pings > Enemy Division).

Log lines: `RTS_DIVISION_ENTRY scheduled|clock started|entering|arrived|outcome`, and on the world map
`RTS_DIVISION_ENTRY world map applied outcomes=N removed=M`.

## Testing

- Unit tests `RTS.DivisionEntry.*` (fate rule, loss removal): `Source/Tools/DivisionEntry/run_division_entry_tests.ps1
  -Configuration DebugGame`.
- Mission side on Berlin, headless: `Source/Tools/BerlinMap/mission/pie_division_outcome_check.py` through
  `run_berlin_py.ps1` (kills the Reichstag division, reads the outcomes).
- World map load path: `-RTSWorldCampaignSimulateDivisionFate=Destroyed|Losses` together with
  `-RTSWorldCampaignSimulateResult=...` stands in for the director: every division that would enter the pending
  operation is reported destroyed, or as having lost its first vehicle and first squad.

## Not done

- A mission left without reporting a result (game closed, main menu) reports nothing; the operation is discarded.
