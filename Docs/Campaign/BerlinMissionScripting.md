# Berlin mission: mission Blueprints (scripting design)

Status: design, 2026-11-22. It turns the flow in [BerlinMissionFlow.md](BerlinMissionFlow.md) into `UMissionBase`
Blueprint stages for the `BP_MissionManager` on `Ger_Berlin`.

**Owner decisions, 2026-11-22:**
- the array order and build order in section 6, as proposed;
- the Forge stage gets the reshape in section 5;
- the runner plate stays open with a count (4.5);
- G1-G4 in section 3 are approved.

## 1. Rules (owner, 2026-11-22)

1. **One Blueprint per stage**, each a child of `UMissionBase` (or of a C++ mission class), in
   `/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/`, named `Mission_Berlin_<Stage>`.
2. **A flat `Missions` array.** Every stage has its own index in the manager's `Missions` array and is started by its
   own `MissionTrigger`. Usually that trigger is "Mission Class Completed"
   (`UMissionClassCompletedMissionTrigger`), watching the stage before it. No `NextMission` nesting and no
   `TriggerableMissions`, as on `Ger_IntroMission` (see `GerIntroMission.md`).
3. **The event graph shows the flow.** Every event, and every wait, is in the event graph, so the mission reads from
   left to right.
4. **Steps that always run together are Blueprint functions** on that stage (for example `SetUpSabotageTargets`), called
   from the event graph. A function is a synchronous step: it never waits and never schedules anything.
5. **Waits use the mission scheduler.** Use `ScheduleSingleCallback(Callback, DelaySeconds)` with a Create Event node
   (`FMissionScheduledCallback`, no parameters) that points at a custom event in the same graph, not a Delay node. For a
   repeated check, use `ScheduleRepeatedCallback`. Delays are whole seconds (`int32`). Keep the returned task id in a
   variable when the wait may have to be cancelled (`CancelScheduledCallback`).

## 2. Framework facts the design is built on

Read from `MissionBase.h/.cpp`, `MissionManager.cpp` and `MissionTrigger/`:

- The manager starts every `Missions[]` entry at begin play. A stage with a trigger waits, and the manager ticks its
  trigger.
- `BP_OnMissionStart` fires only **once the trigger has fired**, together with the plate. Nothing in a Blueprint runs
  before that, because there is no Blueprint event at load time. Setup that must happen earlier (enemy forces) therefore
  belongs to an earlier stage. Here that is `Arrival`.
- **Every started mission shows a plate** (MAJOR or BONUS). There is no plate-less mission. A text-only mission
  (`bIsTextOnlyMission`) shows a plate that completes itself after `TextOnlyMissionDuration`, with no sound.
- `OnMissionComplete` frees the plate, removes the stage's trigger areas and plays the complete sound. It also records
  the class, which is what "Mission Class Completed" triggers check.
- `OnMissionFailed` frees the plate and plays the fail sound. It does **not** record the class, so a failed stage never
  starts a class-completed trigger.
- A class-completed trigger watches **one exact class**: point it at the Blueprint class, not at a C++ parent. It
  cannot express "A or B".
- A Blueprint **cannot ask** whether another stage has completed (`GetHasCompletedMissionClassExact` is C++ only), and
  is **not told** when another stage ends.
- Trigger areas (`CreateTriggerAreaSphere` / `Rectangle`) are invisible runtime actors owned by the stage that created
  them. They report to that stage's `BP_OnTriggerAreaCallback` with a `TriggerID`.

## 3. Small generic C++ additions (go-ahead)

These make the graph-only rule work for Berlin and are reusable on every map. Each is a few lines on `UMissionBase`, the
manager or the trigger.

| Id | Addition | Why Berlin needs it |
|---|---|---|
| G1 | `GetHasMissionClassCompleted(Class)` and `GetHasMissionClassFailed(Class)`, both BlueprintPure, on `UMissionBase` | `ResponseForce` asks whether the rail yard was sabotaged; lines pick a variant |
| G2 | Event `BP_OnOtherMissionEnded(MissionClass, bCompleted)` sent by the manager to every active stage | Bonuses react to the alarm in their own graph: the rail yard fails, the runner plate closes, Forge crews react |
| G3 | `bAlsoWhenFailed` on `UMissionClassCompletedMissionTrigger` (the manager also records failed classes) | `ResponseForce` starts when `StayUndetected` **fails** (the alarm) |
| G4 | Generic `UPlayerUnitsNearMissionTrigger` (an actor tag or a location, plus a radius), made from the Forge station's `UForgeStationSightedTrigger` | Bonus plates appear when discovered: rail yard, Reichstag, cellar, Demeter pod, reaching the Leitturm |

**Built 2026-11-22** (compiled in the DebugGame editor target; not yet run in a game; the Development DLL is not
rebuilt):
- **G1:** `UMissionBase::GetHasMissionClassCompleted` / `GetHasMissionClassFailed`, which use the new
  `AMissionManager::GetHasFailedMissionClassExact` and `M_FailedMissionClassPaths`.
- **G2:** `BP_OnOtherMissionEnded(EndedMissionClass, bCompleted)` and the native twin `OnOtherMissionEndedNative`.
  The manager sends them from `NotifyActiveMissionsOfEndedMission` over a snapshot of the active missions. A stage only
  receives them after its trigger has fired.
- **G3:** `UMissionClassCompletedMissionTrigger::bAlsoTriggerWhenFailed`.
- **G4:** `UPlayerUnitsNearMissionTrigger` (`Missions/MissionTrigger/PlayerUnitsNearTrigger/`), with `CentreActorTag` or
  `CentreLocation`, `Radius` and `CheckIntervalSeconds`. The centre actor is found once by tag.

- **G5** (added 2026-11-22 at the Forge session's request, same rules):
  - `bCompleteMissionWhenTrackingDone` (default true);
  - `BP_OnTrackingReachedMaxCount` and its native twin `OnTrackingReachedMaxCountNative`.

  `TrackingFunction` / `TrackActorsWithMiniMapProgress` used to complete the mission by themselves when the count was
  full, so a graph's "line, then wait, then complete" never ran. The RailYard and RaidReichstag stages set the flag to
  false and continue from the event.

Without G1-G3 the alarm cannot reach other stages without polling C++ state. Without G4 every bonus plate is up from
the start (7 plates at once).

Berlin-specific C++ that the flow already needs (BerlinMissionFlow.md section 7):
- **Fleeing system.** A unit enters or leaves the Fleeing state, with a BlueprintPure `GetIsFleeing(Actor)` and a
  trigger `UBerlinUnitFleeingTrigger` (the first unit starts to flee).
- **`BP_BerlinDetectionZone` marker actor.** A visible ring with a radius, placed and moved in the editor. Stages find
  these actors by class and put a trigger area on each.
- **A count query**, for example `CountUnitsInRadius(Location, Radius, Owner, Kind)`, for the relay hold, unless one
  already exists.

## 4. The stages

The **Plate** column gives the objective type (MAJOR or BONUS) and the plate text.

| Stage | Parent | Trigger (watched class) | Plate | Ends with |
|---|---|---|---|---|
| `Mission_Berlin_Arrival` | `UMissionBase` | none (starts at begin play) | MAJOR: Set up in the Friedrichshain ruins | Complete: HQ deployed |
| `Mission_Berlin_StayUndetected` | `UMissionBase` | Class completed: `Arrival` | BONUS: Stay undetected | **Fail** = the alarm |
| `Mission_Berlin_ReachLeitturm` | `UMissionBase` | Class completed: `Arrival` | MAJOR: Reach the Leitturm | Complete: player unit at the Zoo tower |
| `Mission_Berlin_KeepHQ` | `UDontLoseHQMission` | Class completed: `Arrival` | MAJOR: Keep the HQ alive (collapsed) | Defeat when the HQ dies |
| `Mission_Berlin_StopRunners` | `UMissionBase` | `UBerlinUnitFleeingTrigger` | BONUS: Stop the runners (count) | Fail on the alarm (G2) |
| `Mission_Berlin_CellarPeople` | `UMissionBase` | Player units near the brewery (G4) | BONUS: The cellar people | Complete: zones revealed |
| `Mission_Berlin_RaidReichstag` | `UMissionBase` | Player units near the Reichstag (G4) | BONUS: Raid the Reichstag | Complete: factory dead |
| `Mission_Berlin_ForgeStation` | `UMission_BerlinForgeStation` (C++, built) | `UForgeStationSightedTrigger` | BONUS: The Forge survey station | Complete: 3 targets dead |
| `Mission_Berlin_RailYard` | `UMissionBase` | Player units near the yard (G4) | BONUS: Sabotage the rail yard | Complete: both targets dead; fail on the alarm |
| `Mission_Berlin_DemeterPod` | `UMissionBase`, text-only | Player units near the pod (G4) | Text plate "Found: Project Demeter", auto-completes | Completes by itself |
| `Mission_Berlin_ResponseForce` | `UMissionBase` | Class **failed**: `StayUndetected` (G3) | MAJOR: The response force is coming | Never (the relay or the HQ ends the game) |
| `Mission_Berlin_HoldRelay` | `UMissionBase` | Class completed: `ReachLeitturm` | MAJOR: Hold the relay bunker | Complete: transfer done, then victory |

### 4.1 `Mission_Berlin_Arrival`

- **Event graph:** `BP_OnMissionStart` → `SetUpEnemyForces` → `StartLocationIntro` → `BP_OnLocationIntroFinished` →
  `PlayPortrait(Crater)` → `ScheduleSingleCallback(33 s)` → `OnCraterLineDone`: start the Leitturm camera sequence
  (cinematic take-over) with `PlayPortrait(Leitturm)` → sequence finished →
  `PlayPortrait(StayQuiet)` → `RegisterCallbackOnNomadicVehicle(PlayerHQ, bOnBuildingConversion)` →
  `BP_OnCallBackNomadicVehicle` → `OnMissionComplete`.
- **Functions:**
  - `SetUpEnemyForces`: load the Berlin forces data asset for the difficulty, start the Reichstag factory training,
    enable the strongpoints. (Not built. The patrols got their own stage instead, see section 8.)
  - `StartLocationIntro`: Berlin texts.
  - `GetPlayerHQ`.

### 4.2 `Mission_Berlin_StayUndetected` (owns the alarm)

All three alarm sources sit in this one graph, so no other stage has to raise the alarm.

- **Event graph:** `BP_OnMissionStart` → `CreateDetectionZoneTriggers` → `CreateForecourtTrigger` →
  `CreateRelayBunkerTrigger`.
- `BP_OnTriggerAreaCallback`, switching on `TriggerID`:
  - **Zone:** the actor is a player unit → `RaiseAlarm`.
  - **Forecourt:** the actor is an enemy and `GetIsFleeing` is true → `ScheduleSingleCallback(grace seconds)` →
    `OnGraceOver`: still alive and in the forecourt → `RaiseAlarm`.
  - **Bunker:** the actor is player infantry → `RaiseAlarm` (C2).
- **Functions:**
  - `CreateDetectionZoneTriggers`: one sphere per `BP_BerlinDetectionZone`, at the zone's radius, with player overlap
    logic.
  - `CreateForecourtTrigger`: by the ruin, about (8100, -15500), enemy overlap logic.
  - `CreateRelayBunkerTrigger`.
  - `RaiseAlarm`: a guard flag, then `OnMissionFailed`. The fail sound is the alarm sting.

### 4.3 `Mission_Berlin_ResponseForce`

- **Event graph:** `BP_OnMissionStart` → `PlayAlarmLine`, which plays `Berlin_RelayTransferStart` when
  `GetHasMissionClassCompleted(ReachLeitturm)` is true (G1) and `Berlin_AlarmRaised` otherwise.
  → `GetRailDelaySeconds` → `SpawnMissionTimerWidget("Rail arrival", RailSeconds + Delay)`
  → `ScheduleSingleCallback(RailSeconds + Delay)` → `OnRailArrives` → `SpawnRailWave`
  → `ScheduleSingleCallback(RoadSeconds)` → `OnRoadConvoy` → `StartRoadConvoy` → `PlayPortrait(RoadConvoy)`.
  Running in parallel: `StartShieldWaves`.
- **Functions:**
  - `GetRailDelaySeconds`: G1 on `RailYard`; the delay value comes from the mission node.
  - `SpawnRailWave`: wave spawner at the yard, with an attack-move on the HQ.
  - `StartRoadConvoy`: `AEnemyConvoyRoute`.
  - `StartShieldWaves`: Reichstag waves toward the player's western forces.
  - `ShowResponseOnMiniMap`.
- The response-force numbers (owner) are variables on this Blueprint, one set per difficulty.

### 4.4 `Mission_Berlin_ReachLeitturm` and `Mission_Berlin_HoldRelay`

- **ReachLeitturm event graph:** `BP_OnMissionStart` → `CreateZooApproachTrigger` → `BP_OnTriggerAreaCallback` →
  `PlayPortrait(LeitturmReached)` → `OnMissionComplete`.
- **HoldRelay event graph:** `BP_OnMissionStart` → `CreateBunkerTrigger` → the first player infantry inside →
  `StartTransfer` → `ScheduleRepeatedCallback(every 1 s, repeat forever)` → `OnTransferTick` → `UpdateTransfer`.
  When progress is full: `CancelScheduledCallback` → `PlayPortrait(DataSecured)` → `ScheduleSingleCallback(4 s)` →
  `OnMissionComplete` → `TriggerVictory`.
- **Functions:**
  - `StartTransfer`: show the bar.
  - `UpdateTransfer`: count player and enemy infantry in the bunker radius, then add progress, pause it or drain it
    (contested rule, flow 4.4).
  - `SetTransferProgressText`.

### 4.5 Bonus stages

- **StopRunners:**
  - On start: `PlayPortrait(RunnerFleeing)`, then `TrackFleeingGroup` (minimap markers, count text).
  - A repeated 1 s callback runs `RefreshRunnerCount`. The count rises with new runners and falls with kills. At 0
    the plate leaves the panel (`SetObjectivePlateShown(false)`); the next runner brings it back
    (`SetObjectivePlateShown(true)`, new-objective sound). Owner 2026-12-02.
  - `BP_OnOtherMissionEnded(StayUndetected, failed)` → `OnMissionFailed`.
  - This **replaces the "completes and re-opens" rule** in flow 4.3: one stage instance cannot complete twice. See
    question 3.
- **CellarPeople:** on start → `PlayPortrait(CellarPeople)` → `RevealDetectionZonesAndPatrols` (minimap icons on every
  zone marker and patrol route) → `ScheduleSingleCallback(3 s)` → `OnMissionComplete`.
- **RaidReichstag:** on start → `RegisterFactoryCallbacks` (`RegisterCallbackOnBXPDies` / building death) → factory
  dead → `StopFactoryTraining` → `PlayPortrait(ReichstagRaided)` → `OnMissionComplete`.
- **RailYard:**
  - On start → `SetUpSabotageTargets` (switch tower + ramp, tracked with `TrackActorsWithMiniMapProgress`;
    `bCompleteMissionWhenTrackingDone` = false).
  - `BP_OnTrackingReachedMaxCount` → `PlayPortrait(RailYardSabotaged)` → `ScheduleSingleCallback(3 s)` →
    `OnMissionComplete`.
  - `BP_OnOtherMissionEnded(StayUndetected, failed)` before that → `OnMissionFailed`.
- **ForgeStation:** see section 5.
- **DemeterPod:** a text-only plate. On start → `AddArchiveItem(Demeter)` → `PlayPortrait(DemeterPod)`. The plate
  completes itself. (The flow doc said "no plate"; a short "found" plate is the graph-only way. A truly silent stage
  would need a hidden objective type in C++.)

## 5. The Forge station stage (already built in C++)

`UMission_BerlinForgeStation` (Source `bee57956`) runs its own sequence in C++. It sets up the garrison in its native
`OnMissionStart` (before the trigger), counts the targets in `TickMission`, and runs the intel and reinforcement waits
on `FTimerHandle`s. That works, but the flow cannot be seen in a graph, as these rules require.

Proposal: keep the C++ for the parts that are not flow, and move the order of events into the Blueprint child
`Mission_Berlin_ForgeStation`:
- **C++ keeps** the pre-trigger garrison setup and target tracking. A Blueprint cannot run before the trigger (section
  2).
- **C++ exposes** BlueprintCallable steps (`GiveIntel`, `LaunchReinforcements`) and one event,
  `BP_OnAllStationTargetsDestroyed`.
- **The event graph:** `BP_OnAllStationTargetsDestroyed` → `ScheduleSingleCallback(1 s)` → `GiveIntel` →
  `ScheduleSingleCallback(8 s)` → `PlayPortrait(Reinforcements)` + `LaunchReinforcements` → `OnMissionComplete`.
  The two timers and the tick-driven completion go.

This changes another session's committed work, so it waits for the owner (question 2). If approved, it goes to the Forge
station session.

## 6. Order

There are two orders:
- **Array order:** the index of each stage in `Missions`. With class-completed triggers it only affects readability.
- **Build order:** which stages are made first, so the mission can grow a step at a time and stay playable.

Proposed array order (index: stage, what it waits on):

0. `Arrival`: nothing.
1. `ReachLeitturm`: Arrival.
2. `HoldRelay`: ReachLeitturm.
3. `KeepHQ`: Arrival.
4. `StayUndetected`: Arrival.
5. `ResponseForce`: StayUndetected failed.
6. `StopRunners`: the first fleeing unit.
7. `CellarPeople`: player near the brewery.
8. `RailYard`: player near the yard.
9. `ForgeStation`: player near the station.
10. `RaidReichstag`: player near the Reichstag.
11. `DemeterPod`: player near the pod.

Proposed build order:
1. `Arrival`.
2. `ReachLeitturm` and `HoldRelay`: the mission can be won.
3. `KeepHQ`.
4. G1-G4.
5. `StayUndetected`, `ResponseForce` and the detection-zone marker.
6. `ForgeStation` (reshape), `RaidReichstag`, `RailYard`, `CellarPeople` and `DemeterPod`.
7. `StopRunners`, once the fleeing system exists.

The owner accepted both orders as proposed on 2026-11-22.

## 7. Build status (2026-11-22, evening)

**Everything in sections 4 and 5 is built and wired into `Ger_Berlin`.** Done:
- all stage Blueprints compile in the editor and after a fresh load from disk (`Saved/BerlinStages/compile_stages.py`);
- the map was read back from disk (`Source/Tools/BerlinMap/mission/verify_wire_berlin_stages.py`).

Not done:
- **no stage has run in a game** (the owner tests);
- **nothing is committed**;
- the Development DLL was older than the C++ in 7.4 at first; it has been rebuilt since (7.6).

Built with the editor bridge (`synthesize_graph` for functions, `build_blueprint_graph` for event graphs) in throwaway
DebugGame editors. Assets are in `/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/`.

**Waits.** A custom event's red delegate pin (`OutputDelegate`) is wired straight into the `Callback` pin of
`ScheduleSingleCallback` / `ScheduleRepeatedCallback`. That works like a Create Event node and needs no extra node.

### 7.1 `Ger_Berlin` `BP_MissionManager.Missions` (65.83 MB; navmesh and the 16 `RY_*` actors kept)

| # | Stage | Trigger | Plate |
|---|---|---|---|
| 0 | Arrival | none | MAJOR: Set up in the Friedrichshain ruins |
| 1 | ReachLeitturm | after Arrival | MAJOR: Reach the Leitturm |
| 2 | HoldRelay | after ReachLeitturm | MAJOR: Hold the relay bunker (then victory) |
| 3 | KeepHQ | after Arrival | MAJOR: Keep the HQ alive (collapsed) |
| 4 | StayUndetected | after Arrival | BONUS: Stay undetected (fails = the alarm) |
| 5 | ResponseForce | after StayUndetected **or failed** | MAJOR: The alarm is raised |
| 6 | StopRunners | Enemy Fleeing (first unit flees) | BONUS: Stop the runners |
| 7 | CellarPeople | player units near the brewery, 30 m | BONUS: The cellar people |
| 8 | RailYard | player units near the yard, 90 m | BONUS: Sabotage the rail yard |
| 9 | ForgeStation | Forge sighted trigger (Forge session) | BONUS: The Forge survey station |
| 10 | RaidReichstag | player units near the Reichstag, 90 m | BONUS: Raid the Reichstag |
| 11 | DemeterPod | player units near the pod, 25 m | Text plate: Found: Project Demeter |
| 12 | Counterattack | after ResponseForce | MAJOR: Hold out against the response force |

Index 12 is new: the response force needed a second stage (7.3).

Wiring tool: `Source/Tools/BerlinMap/mission/wire_berlin_stages.py`. It can be re-run: it keeps existing instances and
only replaces triggers that differ. Run it in an editor with the map open, then save.

**Trap:** a stage instance put on the map **before** its class defaults are set keeps the old values as overrides.
DemeterPod showed "Mission Title" and was replaced. Set the defaults first, then wire.

Pre-edit backup of the map: `Saved/BerlinStages/backup/Ger_Berlin_2026-11-22_1837.umap`.

### 7.2 Map additions

`BP_BerlinDetectionZone` (`Blueprints/Missions/GerCampaign/Berlin`) is a placed marker with an instance-editable
`Radius` and `ZoneName`, and a red editor-only sphere (no collision, hidden in game). Four are placed (folder
`Berlin/DetectionZones`):

| Zone | Position | Radius |
|---|---|---|
| `DZ_Reichstag` | (8100, -15500), the built ruin | 60 m |
| `DZ_RailYard` | (542, 19444) | 40 m |
| `DZ_AlexPatrol` | (7583, 12222) | 35 m |
| `DZ_MoltkeBridge` | (19500, -15000) | 30 m |

The Forge station has no zone on purpose (BerlinForgeStation.md). Move or resize the zones freely; StayUndetected reads
them at start.

### 7.3 The stages

- **Arrival:**
  - Flow: location intro → crater line → wait `CraterLineSeconds` (37 s since 2026-12-01: the re-recorded 35.2 s line + 1.5 s, rounded up; a takeover stops a playing portrait, so the wait must cover the whole line; reset with `Source/Tools/BerlinMap/mission/set_crater_line.py`) → Zoo tower camera tour (two shots, 7 s + 11 s since 2026-12-01 so the 16.9 s Leitturm retake fits; the Leitturm line as its
    `StartSound`) → stay-quiet line.
  - The tour lifts the fog 45 m around both shots (`RevealRadius` 4500), so the tower and the radio bunker show. The
    announcer's words run in the subtitle strip at the top (2026-11-24). Skippable (hold Space; prompt visible since
    2026-11-25, see 11.1). Nothing is stationed at the Zoo yet.
  - Then it finds the profile-spawned HQ (retrying every second) and completes when the HQ is deployed.
  - Placeholders: "Berlin / Friedrichshain ruins / 1976" and the camera yaws.
  - `SetUpEnemyForces` is not built (no patrol data yet).
- **ReachLeitturm:** 45 m circle at (-13542, -40556); any player unit enters → line → complete.
- **HoldRelay:**
  - Trigger at the bunker (-10500, -43000), 15 m. The first player squad unit starts the transfer.
  - Progress: +1 s per uncontested second (player infantry inside and no enemy infantry); `TransferSeconds` = 150.
  - Then line → wait 4 s → complete → `TriggerVictory`.
- **KeepHQ:** `UDontLoseHQMission` child, no graph.
- **StayUndetected (owns the alarm):**
  - Its triggers:
    - every detection zone (ids 100+, any player unit);
    - the relay bunker (id 1, player infantry);
    - the Reichstag forecourt (id 2, 20 m round the rally point, a **fleeing** enemy).
  - It also starts the enemy fallback watch (7.4) with `FallbackSettings`: rally (2600, -15994), 20 s of combat,
    half the men lost, squads of 2+, squads within 40 m of the rally stay and fight.
  - Alarm → stop the fallback watch → `OnMissionFailed`.
- **ResponseForce:**
  - The alarm line: `RelayAlarmLine` if ReachLeitturm is done, otherwise `AlarmLine`.
  - Then it holds `BaseHoldSeconds` (8), plus `SabotageDelaySeconds` (90) when RailYard completed before the alarm,
    then completes.
- **Counterattack:**
  - A child of `USovietCounterattackMission` with `DA_Berlin_ResponseForce`, a copy of the Intro asset.
  - Train: runs along `RY_Rail_Main` (136 path points, 3 m apart) and stops at the ramp (-1842, 12950); its units come
    out at (-2800, 14200).
  - **Since 2026-11-25 every unit comes by train** (owner pick A): `Spawns.bAllUnitsByTrain`, so the road group at the
    map edge (-16000, 47500) no longer spawns. The station's groups take their own route (`bTrainUsesOwnRoute`, empty
    `TrainAttackRoute`): straight from the station to the player HQ (339 m on the tank navmesh).
  - Before: the train groups shared `AttackRoute` (-12000, 45500) → (2000, 44500) → HQ, laid out for the road group.
    They walked 335 m back north to the first point, next to where the train enters, and the groups stalled there (the
    owner's 2026-11-25 play test; a rifleman was still at that point 8 min after the alarm). The cause of the stall is
    not known; all legs are on the navmesh. `RTS_FORMATION_WAIT` warnings now name the units an attack-move group waits
    on after 60 s.
  - One train per wave; the next train leaves only after the previous one has driven out again, so later waves can
    come later than the wave timer.
  - No air drops, no dig-in intro, no arrival cinematic.
  - `BaseReinforcements` (owner, 2026-12-02) replaces the Intro's Panthers / Tigers:
    - The Advisor line `Berlin_Alarm_AirliftReinforcements` (14.1 s): "Oh well, I guess that triggering ze alarm was
      inevitable here. Now that they know we are here, we might as well use planes to fly in more reinforcements... HQ
      is providing us with a special heavy tank to defend, Kommandant!" It is ElevenLabs take a of 3, whisper-checked
      (`VoiceLines/VoiceChanger/berlin_airlift_line.py`).
    - Strike Division: one E-50 by Mammut glider (`GA_GerE50Drop`) and 2 plain Pz III AA (`Ger_Vehicle_PanzerIII_AA`)
      by Ju 390 cargo plane.
    - Any other faction: one King Tiger 105 by glider (`GA_GerKingTiger105Drop`) and 3 Flak Luchs
      (`Ger_Vehicle_PanzerII_Luchs_FlakLuchs`) by cargo plane.
    - The cargo planes land at HQ + (-1200, 0) as before.
    - The glider stops at HQ + (0, -2500) and comes in from the south (yaw -90). Its 70 m run was traced from the
      arrival HQ point (13542, 44444, `DA_Berlin_ArrivalForce.HQLocation`): flat ground (z -1..2), nothing on it. The
      other 7 runs tried clip ruins, cars, a flak bunker or the crater rim
      (`Source/Tools/BerlinMap/mission/berlin_airlift_reinforcements.py`, probe + apply). A moved HQ moves the run with it.
    - It fires 1.5 s after the first wave spawns (its train sets off; Berlin has no arrival cinematic). That is about
      35-70 s after the alarm: line + `BaseHoldSeconds` 8 + the 25-60 s countdown per difficulty (90 s more after the
      rail yard sabotage). Portraits queue, so the line waits for the alarm lines. A takeover stops a playing portrait.
  - Its own countdown ("Response force arrives") follows ResponseForce.
  - Wave sizes and timings are still the Intro's per-difficulty values. **They are the owner's to tune.**
- **StopRunners:**
  - On start: line, then a refresh every second. The refresh counts the living fleeing units, marks them on the
    minimap (`TrackUnitGroupOnMiniMap`) and updates the text: "Runners left: N". At zero the plate is taken off the
    panel and returns with the next runner (`UMissionBase::SetObjectivePlateShown`, 2026-12-02).
  - The stopped line plays when the count drops to zero. The stage fails on the alarm (`BP_OnOtherMissionEnded`).
- **CellarPeople:** line → every detection zone marked on the minimap (a `Warning` icon labelled "Detection zone") →
  one `Squad_Ger_Burrowers` (subtype 61) at (-7600, 36400) with a reinforcements ping → complete after 4 s.
  Patrol routes join the reveal once patrols exist.
- **RailYard:**
  - Registers `RY_Target_Ramp` and `RY_Target_SwitchTower` for the scavenge callback.
  - Each one scavenged counts down. With both done: line → wait 3 s → complete.
  - The alarm before that → fail.
- **RaidReichstag:**
  - Tracks every actor tagged `BerlinReichstagFactory` (`bCompleteMissionWhenTrackingDone` off; line → wait →
    complete).
  - **No such actor is on the map yet:** the Shield base buildings are not placed, so the plate says so.
- **DemeterPod:** text-only plate (10 s). Adds the Lore entry "Project Demeter" (`AddCustomArchiveItem`) and plays the
  line.
- **ForgeStation:** see BerlinForgeStation.md section 10.

Unrecorded lines are empty slots that play nothing:
- `LeitturmReachedLine`, `TransferStartLine`, `DataSecuredLine`;
- `AlarmLine`, `RelayAlarmLine`, `SabotagedDelayLine`;
- `RunnerFleeingLine`, `RunnersStoppedLine`;
- `CellarLine`, `SabotagedLine`, `RaidedLine`, `DemeterLine`.

### 7.4 C++ added for these stages

- **G1-G5:** section 3.
- **G6:** `UMissionBase::AddCustomArchiveItem(FArchiveCustomContent, SortingPriority, NotificationTime)`.
  - It is marked `BlueprintPure=false`: a `const` BlueprintCallable turns into a pure node, which never runs.
- **Enemy fallback:**
  - `UEnemyFallbackSubsystem` (`Enemy/Fallback/`):
    - control: `StartFallbackWatch(FEnemyFallbackSettings)`, `StopFallbackWatch`, `ForceUnitToFallBack`;
    - queries: `GetIsFleeing`, `GetFleeingCount`, `GetFleeingUnits`, `GetTotalFledCount`, `GetRallyLocation`.
  - Every second it checks the watched player's squads (`OwningPlayerToWatch`, 2):
    - it remembers each squad's full strength and the time of its first loss;
    - after `MinCombatSeconds` of fighting, with `LossFractionToFallBack` of the men lost, the squad gives up;
    - it then runs to the rally point through the new `AEnemyController::RetreatUnitToRallyPoint`. That function
      takes the squad out of its formation (`RemoveUnitsFromAnyFormation`) and starts a retreat-controller retreat
      with `RemoveUnits`, so the unit disappears on arrival.
  - `ForceUnitToFallBack` is for later patrol scripting: infantry whose vehicles died.
- **`UEnemyFleeingMissionTrigger`:** a new `EMissionTriggerType::EnemyFleeing`; fires once any unit has fled.

### 7.5 Still to do (not built)

- **The Reichstag Shield base:**
  - ~~the factory, barracks and pits (concept B2) placed in the ruin; the factory tagged `BerlinReichstagFactory`~~:
    placed 2026-11-24, see section 9;
  - training all mission long (flow 4.6);
  - the Shield waves after the alarm.
- ~~Patrols near the start~~: built 2026-11-24 as their own stage, see section 8 (not in Arrival's
  `SetUpEnemyForces`). Still open: patrol routes in the cellar reveal.
- **The player start force:** whether it includes a German HQ truck. Arrival waits for one.
- **Recording** the voice lines listed in 7.3.

### 7.6 Readable graphs and review fixes (2026-11-22, late)

Owner rule: graphs must be human-readable, compact, without large gaps between nodes.

- **Event graphs (the flow):** every stage's EventGraph is laid out with explicit coordinates by
  `Source/Tools/BerlinMap/mission/layout_eventgraphs.py` (`build_blueprint_graph`, `clear_before_build`).
  - One row per flow, read left to right.
  - A scheduled wait's custom event sits right after its `Schedule…` node on the same row, so the red delegate wire is
    short.
  - Getters sit just under the pin they feed, and branch arms on a short row below.
  - A comment box per flow.
  - Re-run it after changing a stage's event graph; never run the auto-arranger on an event graph.
- **Functions:**
  - Reroute knots are spliced out and the graph is auto-arranged tightly (`tidy_graphs.py`, spacing 30/20). The
    arranger puts knots back, so splice once more after it.
  - The two sprawling functions were restructured with locals and small helpers:
    - `HoldRelay`: `IsInfantryInBunker(bPlayerUnits)` + `UpdateTransfer` (37 → 25 nodes);
    - `StopRunners`: `GetRunnerInfo`, `ShowRunners`, `ShowNoRunners` + `RefreshRunners` (52 → 17 nodes).
- **Logic check:** the logic read-back (`get_graph_intent`) of every graph was compared before and after. The only
  differences are the intended changes listed here.
- **Arrival:** `HandleMissingHQ`. If no HQ is found after `MaxHQSearchAttempts` (15, one per second), HQ is flown in by
  Mammut glider at `HQGliderBuildLocation` (13900, 43300). This covers a map that does not load the profile units.
- **RailYard:** if its plate only appears after the alarm, it fails at once (`BP_OnOtherMissionEnded` only reaches
  stages that have already started).
- **`UDontLoseHQMission` (C++):** it bound to the HQ only in `OnMissionStart` when already triggered, so a DontLoseHQ
  stage with a trigger (KeepHQ) never tracked the HQ. It now binds in `OnMissionStartedNative`, which runs after the
  trigger and also on the no-trigger path.
- **`FEnemyFallbackSettings.OwningPlayerToWatch`** defaults to `RTSPlayers::FirstAIPlayer` (2).
- **`DA_Berlin_ResponseForce` `SecondsUntilSovietsArrive`:**

  | NewToRTS | Normal | Hard | Brutal | Ironman |
  |---|---|---|---|---|
  | 60 | 45 | 35 | 25 | 25 |

  The Intro's 120-180 s meant the 150 s transfer always finished before any Soviet arrived. These are starting values;
  the owner tunes them.
- **Known simplification:** `SabotageDelaySeconds` delays the whole response (train and road), not only the train.

**Editor DLLs:** both the Development (20:06) and DebugGame DLLs include all of this C++. A Development build at 20:4x
was up to date.

## 8. Early patrols (2026-11-24)

Owner ask: the first minutes felt empty. Patrols near the start, marked on the minimap, so the player can avoid them or
wipe them out; beaten squads run to the Reichstag.

### 8.1 What the player sees

- At mission start a **BONUS** plate, "Soviet patrols". Three patrols spawn near the start a few seconds in and loop
  their routes. Each one is a minimap marker that follows the group until its last unit is gone.
- Once the patrols are out, the plate counts the enemy units left. When none is left, the bonus completes.
- **Running:**
  - a patrol whose last tank dies sends its infantry to the Reichstag;
  - any enemy squad (patrol or garrison) that has fought for 20 s and lost half its men also runs (the fallback watch).
  - The first runner starts "Stop the runners". A runner that reaches the forecourt raises the alarm, but only once
    StayUndetected runs (after the HQ deploys).
- A runner that reaches the Reichstag disappears. That also counts as "gone" for the patrol plate, so the bonus
  completes even then; the alarm is the price. **(open)** whether escaped runners should fail the bonus instead.

### 8.2 Units per patrol (`DA_BerlinForces_*` → `Patrols`)

Every placed patrol spawns the same list. Tune it in the data asset; the placed spawners' own unit lists are a
preview only (the stage replaces them with `SetUnits`).

| Difficulty | PTRS squads (`Squad_Rus_Okhotnik`) | Mosin squads | BT-7 | T-34/76 | Units |
|---|---|---|---|---|---|
| NewToRTS | 1 | 1 | 2 | 0 | 4 |
| **Normal** (owner spec) | 2 | 0 | 2 | 1 | 5 |
| Hard | 2 | 1 | 2 | 1 | 6 |
| Brutal / Ironman | 2 | 1 | 1 | 2 | 6 |

- The owner asked for "BT-5"; there is no BT-5 in the game, so it is the **BT-7** (`Tank_BT7`).
- Every list keeps a tank, so the "tanks dead → infantry runs" rule always applies.
- `Patrols.Fallback` holds the fleeing thresholds and the rally point, the forecourt at (2600, -15994). Its values are
  the same as StayUndetected's `FallbackSettings`.

### 8.3 Placed spawners on `Ger_Berlin` (outliner folder `Mission/Patrols`)

| SpawnerId | Centre | Patrol loop (world) |
|---|---|---|
| `BerlinPatrol_Central` | (11000, 30000), ~150 m from the start | (13500, 30000), (9500, 32200), (9500, 27800) |
| `BerlinPatrol_North` | (18000, 30000) | (18000, 32500), (20208, 28890), (15800, 28500) |
| `BerlinPatrol_South` | (-3116, 33915) | (-616, 33915), (-4616, 36115), (-4616, 31715) |

- They are ordinary `AEnemyWaveSpawner` actors:
  - `PatrolWave`, 2 spawn points, `Timing.bStartOnBeginPlay` off, first wave after 2 s, `Repeat Once`;
  - `Minimap.bShowOnMinimap` and `PatrolSettings.bInfantryFleesWhenVehiclesLost` on.
- **Move them freely** in the editor (the actor, and the spawn-point and waypoint diamonds). The points are relative
  to the actor. Each patrol point was projected onto the default navmesh. Vehicle routing between the points is not
  checked: if a tank gets stuck, drag that point into a wider street.
- Placed by `Source/Tools/BerlinMap/mission/berlin_patrols.py` (`configure_forces()`, `place_spawners()`). Re-running
  `place_spawners()` moves the spawners back to the script's positions.

### 8.4 `Mission_Berlin_Patrols` (Missions[13], no trigger, BONUS)

- **Event graph:**
  - `BP_OnMissionStart` → `LoadPatrolForces` → (none set: `OnMissionFailed`) →
    `ScheduleSingleCallback(PatrolStartDelaySeconds = 3)` → `OnPatrolsDue` → `StartPatrols` →
    `ScheduleRepeatedCallback(PatrolCheckSeconds = 2)` (task id kept).
  - `OnPatrolCheck` → `RefreshPatrols` → all gone: `CancelScheduledCallback` → `OnMissionComplete`.
- **Functions:**
  - `LoadPatrolForces`: `UBerlinMissionForcesData::LoadForDifficulty(ForcesPerDifficulty, difficulty)` into
    `PatrolForces`.
  - `StartPatrols`:
    - `AddToWaveSupply`: units per patrol × number of spawners. Wave units cost enemy wave supply and refund it on
      death, so once the patrols are dead the enemy has that much more supply (on Normal 20 + 15 = 35).
    - `StartFallbackWatch(Patrols.Fallback)`. The fleeing watch now runs from mission start.
    - Per id: `FindEnemyWaveSpawner` → `SetUnits(BaseUnits = Patrols.PatrolUnits)` → `StartSpawner`.
  - `RefreshPatrols`:
    - sums `GetLivingSpawnedUnitCount` and `GetSpawnedWaveCount` over the spawners;
    - sets the plate text with the count;
    - all gone = at least one wave spawned and no living unit.
- **Instance values:**
  - `ForcesPerDifficulty` is set on the map instance, copied from the Forge station's instance by
    `wire_berlin_stages.py`. Python cannot build a map keyed by `ERTSGameDifficulty` (the struct `FRTSGameDifficulty`
    shadows its Python name), and a Blueprint map variable takes no literal default.
  - `PatrolSpawnerIds` is a class default.

### 8.5 Changes elsewhere

- **StayUndetected `StartEnemyFallback`:**
  - it starts the watch only when none runs (`GetIsWatching`), so the patrols' data asset settings are kept;
  - it puts the forecourt trigger at the subsystem's `GetRallyLocation`.
- **C++:**
  - `FEnemyWaveSpawnerPatrolSettings::bInfantryFleesWhenVehiclesLost`;
  - `AEnemyWaveSpawner`: `SetUnits`, `GetLivingSpawnedUnitCount`; it hands each spawned patrol to the fallback subsystem.
  - `UEnemyFallbackSubsystem`:
    - `WatchVehicleEscortedGroup`: once the group's last vehicle is dead, its living squads `ForceUnitToFallBack`.
      This is checked on the watch's timer, so it needs a running watch.
    - static `GetIsUnitActorAlive`: vehicles now count as dead once dying (`IsUnitAlive`), not only once destroyed.
  - `UBerlinMissionForcesData`: `Patrols` (`FBerlinPatrolForces`: `PatrolUnits`, `Fallback`), static
    `LoadForDifficulty`, `GetPatrolUnitCount`.
- **Builds:**
  - Development builds and links.
  - DebugGame compiles. Its link was blocked on 2026-11-24, first by another session's unfinished
    `UFuelDepotTestSubsystem`, then by a running DebugGame process holding the DLL, so that DLL is stale.
  - Do not open or save these stages or `DA_BerlinForces_*` in a DebugGame editor until it relinks, or the new fields
    are dropped.
- **Not play-tested:** the owner tests.

## 9. Reichstag base placed (2026-11-24)

The B2 "Kuppelwerk" layout is on `Ger_Berlin`. The buildings are the existing Soviet Blueprints, in the outliner folder
`Mission/ReichstagBase`, all tagged `BerlinReichstagBase`, owner player 2. Positions come from
`Source/Tools/ReichstagRuin/RT_Layout.json`, mapped through `BP_ReichstagRuin_B2`'s transform. The ruin is at
(8112, -15995), yaw 90, portico south.

| Actor | Blueprint | Where |
|---|---|---|
| `RT_Base_Rus_Building_Factory_1` | `Rus_Building_Factory` (tag `BerlinReichstagFactory`) | under the dome, (8231, -16268) |
| `RT_Base_Rus_Building_Barracks_1` / `_2` | `Rus_Building_Barracks` | north-west courtyard, (7209 / 9009, -18595) |
| `RT_Base_Rus_BXP_120MortarPit_1`, `RT_Base_Rus_BXP_DShKPit_1` | the pits | the other courtyard, (7112 / 9217, -13330) |
| `RT_Base_Rus_BXP_BS3Pit_1`, `RT_Base_Rus_BXP_53KPit_1` | the pits | forecourt in front of the portico, (1913, -18396 / -13599) |
| `RT_Base_Rus_Bxp_Megaphone_Propaganda1_1` | propaganda megaphone | forecourt, (3112, -17195) |

- **Ground:** the landscape under the whole base is a flat pad at z 0. Each actor stands on its pivot, as the game
  places it: mesh bottoms are 0 to -32 cm, the barracks foundation is the -32. No landscape sculpting was needed.
  - Checked by sampling the landscape every 1.5 m under each footprint.
  - Each building's lowest vertex was compared with the ground in 50 cm cells, and every ruin rubble heap was
    checked the same way: no gaps.
  - Low-angle editor shots of every building's base confirm it: sandbags and plinths rest on the cobbles.
- **Clipping:**
  - Every LOD0 vertex of the ruin's 130 piece instances was tested against each building's oriented boxes, and every
    building vertex against each piece's box, and the buildings against each other.
  - Two box hits remained, and the surface checks cleared both. No dome vertex is inside the factory; its top is at
    12.8 m, and the lowest dome geometry above it at 18.0 m. The DShK pit only overlaps a rubble heap's bounding box,
    not the heap's surface.
- **Factory exit (owner pick A):** the factory's gate faces a hall wall 2.3 m away, so its `AITrainingExit` sat 0.8 m
  outside the wall, off the navmesh for every tank size. On this instance the exit is moved to the open west end of
  the hall: (6412, -15995), 5.2 m from the factory, facing the portico. It is on all four navmeshes, with a 64 m path
  to the forecourt. Trained tanks appear there, not out of the gate.
- **Navigation** (rebuilt with the buildings): all exits reach the forecourt for infantry; both barracks exits and the
  factory exit for all tank sizes.
- **Director of Shield banners (placed 2026-12-01, owner picks: layout F "Grosses Ensemble", cloth 1 "Parade"):**
  10 `RT_Banner_*` static mesh actors with 20 `RT_BannerBracket_*` iron arms attached, in folder `Mission/ReichstagBase`.
  They are separate from `BP_ReichstagRuin_B2`. No collision, `can_ever_affect_navigation` off, decals off.
  - The layout: 1 Drape on the pediment over DEM DEUTSCHEN VOLKE (hem at 10.8 m) and 4 Portico banners in the outer bays
    (hems at 8.1 / 9.0 m; the 8 m gate stays clear).
  - 2 Block banners on each front corner tower: Tower_Mid at +/-3.4 m, Tower_Low on its outer window columns at
    +/-4.2 m and scale 0.78 under a broken top, with hems 1.7 m above the z 0 pad.
  - 1 Turret banner on Tower_Mid's back-right corner turret, turned 45 degrees to the camera. That is where the
    approved concept picture has it; the README's Tower_Tall turret is hidden behind Tower_Mid from the owner's camera.
  - Assets are in `Environment/Berlin/ReichstagRuin/Banners`: `SM_ShieldBanner_{Drape,Portico,Block,Turret,Bracket}`,
    and `M_ShieldBanner` (masked, two-sided, BC/N/ORM).
    `M_NotMovingBanner` was not reused: it is opaque, one-sided, and has a Diff texture only.
  - The variant MIs use `Tint` 2.3/2.1/2.0, because the facade is in shade and the plain albedo read near black.
    `MI_ShieldBanner_Iron` is a child of `M_BG_BronzePatina`.
  - Fit at vertex level in Blender against the kit Assembly (`Source/Tools/ReichstagRuin/banner_fit_blender.py`):
    no cloth/kit triangle intersections, cloth at least 6 cm from the masonry, and bracket plates flush with the wall.
  - Placed by `ue_reichstag_banners_place.py` from `Saved/BerlinReichstagBanners/fit/fit_v5.json`, through the ruin
    actor's transform. Saved and checked headless with `ue_reichstag_banners_commandlet.py` (`--verify`).
  - Portico paths through the gate are unchanged after the navmesh rebuild: 33 m and straight on Character, Light,
    Medium and Heavy.
  - Owner-angle camera: `banner_owner_camera_pnp.py`. Shots are in `Saved/BerlinReichstagBanners/shots`; the map
    backup is in `Saved/BerlinReichstagBanners/backup`.
- **Not built yet:** what the base trains and how fast (flow 4.6), the patrol refill from it, and the Shield waves.
  "Raid the Reichstag" now has its target.
- **Tools:** `Source/Tools/BerlinMap/mission/berlin_reichstag_base.py` (`place()`, `set_factory_exit()`,
  `clip_report()`, `ground_report()`, and `flatten()` / `seat()` for uneven ground), `shots_reichstag_base.py`,
  `verify_reichstag_base.py` (read-only, from disk). Map backup:
  `Saved/BerlinReichstagBase/backup/Ger_Berlin_before_base_2026-11-24.umap`.

## 10. Reichstag base training per difficulty (2026-11-24)

Owner picks (2026-11-24):
- the unit ladder, option A;
- a data asset of its own holding the ladder and the pace;
- pace option A and cap option A;
- "Some patrol around the Reichstag, some go to the player base after the player base is found". "Found" is read as
  the alarm. This replaces the flow doc's Shield waves toward the west (flow 4.1 / 4.6).

### 10.1 Data: `DA_Berlin_ReichstagTraining`

The asset is in `/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/` (`UBerlinReichstagTrainingData`). It has one
block per difficulty; Ironman uses Brutal.

| | NewToRTS | Normal | Hard | Brutal / Ironman |
|---|---|---|---|---|
| Squads | Mosin, PTRS (`Squad_Rus_Okhotnik`) | same | same | same |
| Tanks | none | BT-7 | BT-7, T-34/76 | BT-7, T-34/76, T-34/85 |
| Training points per minute (start 0) | 2 | 4 | 6 | 9 |
| Cap of living base-trained units | 6 | 8 | 10 | 12 |
| Patrol group / most patrols out | 2 / 1 | 2 / 1 | 3 / 2 | 3 / 2 |
| Attack group / share of groups after the alarm | 2 / 0.5 | 3 / 0.5 | 3 / 0.5 | 4 / 0.6 |

- Unit costs: Mosin 3, PTRS 4, BT-7 10, T-34/76 20, T-34/85 28. One unit per batch.
- The shared `PatrolSettings` (guarding at each point), `AttackSettings` and formation width are in the same asset.
- The routing numbers (groups, share) are starting values for the owner to tune.

### 10.2 How it runs

- **Mission_Berlin_Arrival**, first step of its event graph: `SetUpReichstagTraining` →
  `UBerlinReichstagTrainingSubsystem::StartReichstagTraining(ReichstagTraining, difficulty)`.
  - `AEnemyController::ApplyMissionTraining` writes the level into the running AI: units, points per minute, start
    points, batch, cap.
  - The listed units become trainable at the factory (tanks) and barracks (squads). The map files T-34s under tier 2,
    which only a research centre unlocks.
- **Every unit the base trains** first goes to its stand spot, as before (`OnBuildingTrainedUnitReady`).
  - Before the alarm: once `PatrolGroupSize` units wait and fewer than `MaxReichstagPatrols` patrols are out, they
    leave as a patrol on an `ABerlinReichstagPatrolRoute`. The routes are used in turn. The rest guard the base.
- **Mission_Berlin_ResponseForce** (the alarm), second step of its event graph: `StartReichstagAttacks` →
  `StartAttacksOnPlayerBase(player HQ)`.
  - From then on the groups alternate by `AttackShareAfterAlarm`: some keep the patrols full, the others attack-move
    to the HQ. Once the patrols are full, every group attacks.
  - Attack groups walk in legs of at most 250 m, each projected onto the navmesh. Ger_Berlin path queries over about
    600 m fail on the node limit.
- **Cap** (`FEnemyAIMissionSettings::MaxAliveBuildingTrainedUnits`, generic): while that many units trained at the
  AI's buildings are alive, both training and training-point income pause, so no bank builds up. A unit already
  queued still finishes, so the count can overshoot by one.
- **Claimed units** leave the AI's idle pool (`DeregisterDirectControlUnits`) before their patrol or attack order.

### 10.3 Map (`Ger_Berlin`)

- **Patrol routes** (outliner folder `Mission/ReichstagBase`), points projected onto the navmesh. Move them and drag
  their points freely.
  - `RT_PatrolRoute_Ring`: 6 points round the ruin.
  - `RT_PatrolRoute_Gate`: 4 points from the forecourt to the Brandenburg Gate.
- **The enemy controller:**
  - It got its own copy of the survival decision tree; without one the AI trains nothing.
  - It starts with training off until Arrival applies the difficulty.
  - Direct control stays off, so the tree sends no attacks of its own.

### 10.4 Checked (headless `-game` run, Normal, `smoke_reichstag_training.py`)

- **Trained units:** only the Normal units (BT-7, PTRS, Mosin), at about 4 points a minute (first BT-7 at 168 s).
  The factory's units come out at the moved exit in the hall's west end.
- **Patrol:** the first two units left as a patrol on `RT_PatrolRoute_Ring`, and the AI's stand-spot orders let go of
  them.
- **After the attack phase:** groups of three attack-moved toward the target via 2-3 waypoints.
- **Arrival's hook** ran by itself at mission start. It applied Brutal, because a bare `-game` launch loads no
  difficulty.
- **Not seen:** the cap actually pausing training. In the run the attack groups died on the way, so fewer than 8 units
  were alive at any time.
- **Not play-tested** with a real game start.

### 10.5 Also changed

- **Data folder:** all Berlin data assets now live in `/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/`.
  The owner moved them there on 2026-12-02; before that they sat next to the map in `Maps/GerMissions/Berlin/DataAssets/`.
  That is `DA_BerlinForces_*` (4), `DA_Berlin_ResponseForce` and `DA_Berlin_ReichstagTraining`. The old
  folder's redirectors are fixed up and deleted. Paths are updated in `ForgeStationTestSubsystem.cpp`,
  `forge_assets_build.py`, `forge_place.py`, `berlin_patrols.py`, `wire_berlin_stages.py` and the Ore session's
  `make_counterattack_settings.py`.
- **C++ files:**
  - `Missions/Berlin/Reichstag/` (`BerlinReichstagTrainingData`, `BerlinReichstagPatrolRoute`,
    `BerlinReichstagTrainingSubsystem`);
  - `EnemyAIBehaviour.h` (`FEnemyMissionTrainingOverride`, `MaxAliveBuildingTrainedUnits`);
  - `EnemyController::ApplyMissionTraining`;
  - `EnemyStrategicAIComponent` (cap, `OnBuildingTrainedUnitReady`, `GetAliveBuildingTrainedUnitCount`).
- **Builds:** Development links. The DebugGame DLL is stale, because another session's editor held it: do not save
  these assets from a DebugGame editor until it relinks.
- **Tools** in `Source/Tools/BerlinMap/mission/`:
  - `berlin_reichstag_training.py` (asset, folder move, routes, controller);
  - `build_reichstag_hooks.py`;
  - `smoke_reichstag_training.py`;
  - `probe_berlin_enemy_ai.py`.

## 11. Supply point bonus (2026-11-24)

Owner ask:
- a bonus objective for the supply point, triggered after 140 s;
- complete at once if the point is already held;
- reward: three armoured cars "of the 223 type", delivered inside the base;
- the introduction is a skippable takeover cinematic in which the announcer explains supply points.

### 11.1 The stage: `Mission_Berlin_SupplyPoint` (Missions[14], BONUS "Take the supply point")

- **Trigger:** the new generic `UTimeElapsedMissionTrigger` (`Seconds` = 140, game time since the map started;
  `EMissionTriggerType::TimeElapsed`).
- **Event graph:**
  - `BP_OnMissionStart` → `FindSupplyPoint` → `IsSupplyPointHeld`.
  - Already held: `GiveSupplyPointReward` → `OnMissionComplete`.
  - Not held: `PlaySupplyPointTour` → `ScheduleRepeatedCallback(CaptureCheckSeconds = 1)`.
  - `OnCaptureCheck` → `IsSupplyPointHeld` → held: `CancelScheduledCallback` → `GiveSupplyPointReward` →
    `OnMissionComplete`.
- **Functions:**
  - `FindSupplyPoint`: the map's first `ASupplyPoint`.
  - `IsSupplyPointHeld`: `GetOwningPlayer` = 1.
  - `PlaySupplyPointTour`: `PlayCameraTour` with `bAllowSkipping` and `StartSound` = `IntroLine`. Three shots of
    9.5 + 9 + 10 s, each with a 35 m fog reveal and a caption: "Supply point", "The supply truck", "Keep the road
    safe".
  - `GiveSupplyPointReward`: `UPlayerAirDropSubsystem::DeliverPlayerUnitsByAir` (cargo plane) at the HQ +
    `RewardLandingOffset` (18 m), plus `ShowReinforcementsOnMiniMap`.
- **Reward:** `RewardPayload` = three `Tank_Sdkfz_221`. **There is no Sd.Kfz. 223 in the game.** The 221 (20 mm) is
  the closest: the 223 is the radio version of the same four-wheel chassis. Swap the payload once a 223 exists.
- **Skip (fixed 2026-11-25):** hold Space for 1 s. The prompt was there but hidden: it is anchored at the bottom of
  the screen and was added under the tour widget (z-order 0 against 6), so the bottom cinema bar covered it. Camera
  tours now add it at z-order 8 (`MissionCameraTourSession.cpp`), which also fixes the Zoo tower tour.
- **Captured during the tour:** the check runs from the start, so the bonus completes then. Completing the mission
  cuts the tour short.
- **T-26 unit intel (owner, 2026-11-30):** `BP_OnCameraTourFinished` (played or skipped) → `ShowT26SovietIntel`:
  the first living (`RTSIsValid`) `Rus_Vehicle_T26_Soviet` on the map (two guard the crane) gets
  `ShowCustomVehicleInfoTakeover` with the instance-editable struct `T26SovietIntel` (owner's text). No T-26 left =
  no panel. Not shown when the point was already held (no tour) or is captured during the tour (completing cancels
  the tour without the finished event). The title is "Improved T-26" because the Soviet variant shares the plain
  T-26 subtype (`Tank_T26`): the default title and the archive key would be the plain T-26's. Year empty (`????`);
  picture = its own portrait `UnitIcons/Rus/T_Rus_LightTank_T26_Soviet` (2026-12-01: unit portrait tool, list
  `rus_t26_soviet.txt`, pick `FrontRight_shot3_t2` in `rus_t26_soviet_picks.txt`, UI settings copied from the plain
  T-26 portrait). Built by
  `build_supply_point_stage.py <port> --t26-intel-only`; the row is in `layout_eventgraphs.py`.

### 11.2 The Advisor's line: `Berlin_Cinematic_SupplyPoint` (28.3 s)

> Kommandant, zhis is a supply point. Move any of your units into ze area und hold it until our flag is raised. Zen
> our HQ sends a supply truck. Ze crane loads it, und vhen ze truck is back at ze HQ, ve receive Radixite, metal und
> vehicle parts. Ze trucks cannot be commanded, so keep ze road to ze HQ safe. As long as ve hold ze point, ze trucks
> keep coming. If ve take ze point, HQ promises us three armoured cars as a reward.

- **Made with:** `elevenlabs_lines.py` (announcer voice, eleven_v4, three takes), then `make_mission_lines.py`
  (settings.json + AnnouncerFilter, radio bookends).
- **Take:** take 2 (`Recordings/EL_Berlin_Cinematic_SupplyPoint_2.wav`). Takes 2 and 3 were whisper-exact; take 1
  said "the supply point". Take 3 is the spare.
- **Files:** `BlenderTanks/VoiceLines/Announcer/AAAGerMissions/Berlin/`, imported into
  `.../Anouncer/AAAGerMissions/Berlin/` (`RTS_SClass_CinematicAndTransmissions`, by `ue_import_berlin_lines.py`).
- **Subtitle:** in `DT_CinematicTranscripts` (`new_voice_lines.py`, English with the accent spellings).

### 11.3 Map

- The supply point is the 2026-11-17 recording's `BP_SupplyPoint_TowerCrane` at (-13555, 39306). It is now labelled
  `SupplyPoint_Crane`, in the outliner folder `Mission/SupplyPoint`.
- Its settings are unchanged:
  - enemy-held at the start; only the player captures (changed 2026-12-02: the Soviets can retake it, see 19.6);
  - 12 s to capture; supplies ready 45 s after capture;
  - 150 Radixite + 100 metal + 25 vehicle parts per truck, repeated while held.

### 11.4 Not tested

The stage and its tour have not run in a game. The time trigger, the tour framing (yaw and focus offsets are first
guesses), the cargo-plane drop of three vehicles at the HQ and the subtitle timing are for the owner's play test.

## 12. Alarm response: Soviet radio + patrols converge (2026-11-24)

Owner's picks (2026-11-24): one Soviet rifleman line per alarm cause; every patrol goes for the spot where the player was
found, fights 20 s, then returns to its route. Plus three Forge crew lines (BerlinForgeStation.md section 7).

- **C++ parent:** `Mission_Berlin_StayUndetected` is reparented to `UMission_BerlinStayUndetected`
  (`Missions/Berlin/Alarm/`). Its graph is unchanged. Natively:
  - `OnTriggerAreaCallback` records the last alarm candidate before the Blueprint sees it: zone ids 100+ =
    `Spotted` (the player unit's location), id 1 = `RelayBunker` (the infantry's location), id 2 = `RunnerArrived`
    (the player unit closest to the runner).
  - `OnMissionFailed` (the alarm) plays the cause's line on the `SovietMosin` portrait before the stage fails, so it
    queues ahead of ResponseForce's advisor line, then calls `AEnemyWaveSpawner::ConvergeAllPatrolsOnAlarm(location,
    PatrolCombatSecondsBeforeReturn = 20)`. Once only.
- **Lines** (Vlasov, Russian, "Broken transmitter", `mosin_lines.py`; `AlarmLines` on the class default):

  | Line | Cause | English subtitle |
  |---|---|---|
  | `Berlin_Alarm_Spotted` | detection zone | "Patrol to all posts! Germans in the ruins, here, in our sector! I see them. All patrols, converge on me!" |
  | `Berlin_Alarm_RunnerArrived` | runner at the forecourt | "Reichstag, open up! It's us, from the post, the Germans are in the city! Raise the alarm, everyone out!" |
  | `Berlin_Alarm_RelayBunker` | relay bunker | "Zoo tower, alarm! Germans in the relay bunker! They are at the equipment! All patrols, to the tower!" |

- **Patrols** (`UEnemyFormationController`, generic): every living, non-fleeing unit of every patrol-wave spawner
  attack-moves to the spot. A group's first combat starts its 20 s; then it breaks off and walks to its nearest patrol
  point and patrols on. No combat: back 30 s after all arrived, or after 60 s + distance / 2.5 m/s. Checked on the
  3.25 s formation tick, so "20 s" is 20-23 s.
- **Edge:** the forecourt raises the alarm after a grace wait; a zone entry in that window makes the line the zone's.
- **Changed 2026-11-25 (owner):** the patrols attack-move to the **player HQ** (`bPatrolsAttackPlayerHQ`; the
  controller's HQ, else the first German HQ nomadic, else the alarm spot), not to where the player was seen; in the
  play test they went for a unit by the start crater instead. The 20 s rule starts only **80 s after the alarm**
  (`PatrolCombatCheckDelaySeconds`, generic `CombatCheckDelaySeconds` on the converge chain): fights on the way do not
  turn a group back. After 80 s: 20 s after the next fight it returns; without a fight, 30 s after all arrived, or at
  80 + 60 s + distance / 2.5 m/s.
- **Not tested in a game run.** The Development DLL needs a rebuild before the user editor has the new class.

## 13. Field hospital bonus (2026-11-26)

Owner's ask: a bonus point of interest in the western ruin field, "that will just trigger an announcer line when found
and we are rewarded 2 medic squads."

Owner's picks (2026-11-26):

| Question | Pick |
|---|---|
| Look | A "Kellerabgang": an E5 one-storey shell, sandbags round a dark cellar door, Red Cross flag over it, cots and crates |
| Spot | B "between craters" in the south-central field of the owner's screenshot (between the two mud-crater chains): (-16500, -5800), 49 m from the flak position and 102 m from the Ju 52 crash. A first round offered spots north-west of the start base by mistake; the owner re-picked once the screenshot's area was known |
| Medics | A "Walk out": they appear at the cellar door and walk out to the yard, one squad after the other, with a reinforcements ping |
| Line | A "Flag" |

### 13.1 The stage: `Mission_Berlin_FieldHospital` (BONUS "The field hospital")

- **Parent:** `UMissionBase`, modelled on `Mission_Berlin_CellarPeople`. Plate description: "A Red Cross flag over a
  cellar in the ruins. Two medic squads join the raid."
- **Trigger:** `UPlayerUnitsNearMissionTrigger` at (-16500, -5800), 25 m (`wire_berlin_stages.py`:
  `('near', (-16500.0, -5800.0, 0.0), 2500.0)`).
- **Event graph (one row):**
  - `BP_OnMissionStart` → `PlayAdvisorLine(HospitalLine)` → `FindHospital` → `SpawnMedicSquad(RallyLocation1)` →
    `ShowReinforcementsOnMiniMap(DoorLocation, 8)` → `ScheduleSingleCallback(SecondSquadDelaySeconds = 4)`.
  - `OnSecondSquad` → `SpawnMedicSquad(RallyLocation2)` → `ScheduleSingleCallback(CompleteDelaySeconds = 6)`.
  - `OnHospitalDone` → `OnMissionComplete`. The plate completes about 10 s in, after the 9.9 s line.
- **Functions:**
  - `PlayAdvisorLine(Line)`: copied from CellarPeople (`PlayPortrait(GermanAnnouncer, Line)` when the line is set).
  - `FindHospital`: the first actor tagged `HospitalTag` (`BerlinFieldHospital`). `DoorLocation`, `RallyLocation1` and
    `RallyLocation2` are `DoorOffset` (640, 210), `RallyOffset1` (1150, 40) and `RallyOffset2` (1150, 380) moved into
    that actor's frame; `DoorRotation` is its rotation. Moving the placed POI moves the points with it. Without a
    tagged actor the instance-editable world values are used.
  - `SpawnMedicSquad(RallyPoint)`: `AsyncSpawnActorAtLocationWithQueue(MedicSquadOption, 0, DoorLocation,
    DoorRotation, NoBehaviours, [IdMove to RallyPoint])`. `MedicSquadOption` = `(UNType_Squad, 49)`
    (`Squad_Ger_Medic`). `NoBehaviours` is an empty array variable: the array pin must be wired.
- **Built by** `Source/Tools/BerlinMap/mission/build_field_hospital_stage.py <port>` (variables, functions, event
  graph laid out with `layout_eventgraphs.Graph`, plate, save), then `tidy_graphs.py <port> 30 20
  Mission_Berlin_FieldHospital` plus one more knot splice. It compiles with 0 errors (DebugGame editor).

### 13.2 The line: `Berlin_Cinematic_FieldHospital` (9.9 s)

> Kommandant, a Red Cross flag in ze ruins! Zat cellar is a field hospital, und two medic squads are still down zhere.
> Zey vill join you.

- **Made with:** `elevenlabs_lines.py` (announcer voice, eleven_v4, three takes), then `make_mission_lines.py`.
- **Take:** take 2 (`Recordings/EL_Berlin_Cinematic_FieldHospital_2.wav`), checked with whisper. Take 1 clipped
  "Kommandant" and take 3 said "here". Take 3 is the spare.
- **Files:** `BlenderTanks/VoiceLines/Announcer/AAAGerMissions/Berlin/`. Imported into `.../Anouncer/AAAGerMissions/Berlin/`
  (`RTS_SClass_CinematicAndTransmissions`) by `mission/run_import_fieldhospital_line.py`, a copy of the Berlin line
  importer.
- **Subtitle:** a row in `DT_CinematicTranscripts` (`new_voice_lines.py`). The accent spellings (und, zhere, vill) were
  hand-set in `_CinematicTranscripts.json`, in the text and in the word entries, with `"edited": true`.

### 13.3 The POI assets (`/Game/RTS_Survival/Blueprints/Environment/Berlin/FieldHospital/`)

Built by `Source/Tools/BerlinMap/poi/field_hospital/fh_assets.py`, which can be re-run (run it with `fh_py.py <port>
fh_assets.py`).

- `T_FactionFlag_RedCross`: from `UISkins/Flags/T_FactionFlag_RedCross.png` (`make_redcross_flag.py`). Grey-yellow
  cloth, faded red cross, soot on the edges. It is drawn at the banner's 1016 x 604 aspect and squeezed to 512 x 512, so
  the cross reads square on the flag.
- `MI_RedCrossBanner`: a child of `M_SovietBanner` (waving cloth), with the wind values of `MI_StrikeDivisionBanner`.
- `Dest_RedCrossFlag`: a copy of `Dest_SovietFlag` (destructible pole and banner) with the Red Cross banner.
- `M_FieldHospital_CellarVoid`: unlit near-black, the dark cellar doorway.
- `M_FieldHospital_Sheet`: lit cloth for the Red Cross sheet spread on the ground. It reads well from the RTS camera.
- `BP_BerlinFieldHospital`: the dressing round the front door of `SM_BerlinRuin_E5_Shell1St_A`.
  - Its pivot is the shell's pivot.
  - The door is centred at local (500, 210), is 1.3 m wide and 3 m high, and the wall hull closes it.
  - Contents:
    - a void plane in the doorway;
    - 10 loose sandbags forming the stair cheeks;
    - 3 iron beds used as cots;
    - a cellar shelf, crates, a lamp and a fallen door leaf;
    - the ground sheet;
    - arrows `CellarDoor`, `MedicRally1` and `MedicRally2` at the stage's offsets.
  - Actor tag `BerlinFieldHospital`.
  - Visual only: no collision and no effect on navigation, so nothing blocks the medics' walk out.
- **Preview pictures:** `Saved/BerlinFieldHospital/preview_1.png`, `preview_door.png` and `preview_rts.png`, taken on
  a test map.

**Known limits:**
- The cellar is a dark doorway, not real stairs. The landscape has no hole, so anything below ground would be buried.
- The shell is a normal destructible ruin, so if it is destroyed the doorway plane stays standing.

### 13.4 Map (placed 2026-11-26)

`fh_place.py` (`check()`, `place()`, `nav()`) puts three actors in the outliner folder `Berlin/FieldHospital` at
(-16500, -5800) with yaw 180, so the shop front and door face south, toward the RTS camera:
- `FH_Shell` (E5 A);
- `FH_Hospital`;
- `FH_Flag`, at local (700, -30).

They sit at the median landscape height of the footprint. Then the navmesh needs a rebuild round the shell, and the door
and rally points should be checked with `nav()`.

The spot was checked against the detail-pass dump (`Saved/Berlin/detail/dump`, 2026-11-26 00:20):
- the nearest ruin pivot is 4.9 m outside the footprint (`RUIN_B2_Facade2St_A_0400`, to the east);
- the BerlinMud weight is at most 61/255 inside the footprint, so it stays out of the crater;
- the ground relief is 16 cm.

**Placed and saved at 15:16 (70.93 MB, `save_current_level` only):**
- `check()` found only a puddle decal at the margin; the ground in the footprint is -16 to -2 cm, and the actors sit at
  -7 cm.
- `Missions[16]` = `Mission_Berlin_FieldHospital` [near (-16500, -5800) r 2500] "The field hospital", after `Ju52Crash`
  at index 15. It was wired with `wire_berlin_stages.py` in a DebugGame editor; the 15:05 DLL has the new team-weapon
  fields, so the flak guns on the map kept them.
- Navmesh rebuilt for all four agents. `nav()`: the door (-17140, -6010) and both rally points are on the navmesh;
  door to rally is a straight 5.4 m. The rally point reaches the Forge station (199 m), which the HQ reaches (449 m).
  HQ to rally comes back partial at about 500 m, as HQ to the Demeter pod does: the long-path search limit, not a gap.
- Checked after a reload from disk: three `FH_` actors, the tag on `FH_Hospital`, and `Missions[16]`.
- RTS-angle picture: `Saved/BerlinFieldHospital/berlin_rts.png`.

### 13.5 Not tested

The stage has not run in a game: the owner play-tests. Things to look at in that test:
- the walk-out (spawn at the door, move order to the yard);
- the ping;
- the subtitle timing;
- the camera view of the door.

## 14. Ju 52 crash bonus (2026-11-26)

Owner ask: a downed Ju 52 in a crater in the south-central ruin field, with scavengeable cargo and a surviving crew
squad; looting makes no noise (owner pick). The site is map content (BerlinMap.md, "South POIs"); next to it is the
flak position with two crewless Flak 88s and three tank wrecks, which needs no stage.

- **Stage:** `Mission_Berlin_Ju52Crash` (Missions[15], BONUS "The downed transport", text plate that completes).
  - **Trigger:** `UPlayerUnitsNearMissionTrigger` at (-16800, 3200), 28 m (`wire_berlin_stages.py`). It overlaps the
    Demeter pod's 25 m trigger a little; both lines queue in the portrait.
  - **Event graph:** `BP_OnMissionStart` → `PlayAdvisorLine(Ju52Line)` → `SpawnSurvivors` →
    `ShowReinforcementsOnMiniMap(SurvivorSpawnLocation, 8 s)` → `ScheduleSingleCallback(CompleteDelaySeconds = 10)` →
    `OnCrashSiteDone` → `OnMissionComplete`.
  - **SpawnSurvivors:** `AsyncSpawnActorAtLocationWithQueue(SurvivorSquadOption = Squad_Ger_JagerTruppKar98k,
    SurvivorSpawnLocation (-17350, 2750), yaw -60)` with one `IdMove` to `SurvivorRallyLocation` (-16900, 1700). The
    crew appears on the crater's west rim: the 8 m deep crater floor is a navmesh island.
  - Built by `Tools/BerlinMap/mission/build_ju52_crash_stage.py <port>` (reuses `PlayAdvisorLine` from
    `build_field_hospital_stage.py`).
- **Line** `Berlin_Cinematic_Ju52Crash` (13.1 s; announcer, eleven_v4, `elevenlabs_lines.py` + `make_mission_lines.py`):

  > Kommandant, a downed Ju 52 in ze crater! Some of ze crew survived, und zey vill join you. Ze cargo vas thrown
  > over ze rim: salvage ze crates for metal und spare parts.

  Imported to the Berlin announcer folder (`RTS_SClass_CinematicAndTransmissions`); its subtitle row is in
  `_CinematicTranscripts.json` and the saved `DT_CinematicTranscripts` (298 rows, 15:25).
- **No Ju 52 or aircrew exists:** the hull is the DC-3 crash mesh and the crew a Jaeger Kar98k squad (owner picks).
- **Not play-tested.**

## 15. Play-test fixes (2026-11-26, evening)

- **Objective list order:** major objectives always above bonus objectives, in the order they were added within each
  group (`UW_MissionWidgetManager::SortMissionWidgetsByObjectiveType`, generic). Re-sorted when a plate is added or
  its type changes.
- **Skipping a camera tour stops its lines** (generic, `MissionCameraTour.md`): the `StartSound` with its subtitle strip
  and the shot lines the tour queued on the portrait. Checked in PIE on the Zoo tour: the strip closed within 2 s of
  the skip.
- **Supply point line** re-recorded: it now ends "If ve take ze point, HQ promises us three armoured cars as a reward."
  (29.6 s, take 5). The tour's last shot is 11.2 s instead of 10 so the line fits.
- **Flak 88 capture bunker** (`BP_CaptureGerBunker_Flak88`, (7918, 40074)): the bunker it turns into gets
  `BP_Beh_Weapon_HQDoubleRange` (permanent, "Boosted Range +100%"), through the new per-instance
  `ACaptureActor::BehavioursForSpawnedOnCapture`. The two Flakvierling bunkers are unchanged.
- **Opening force** (`DA_Berlin_ArrivalForce`, `UMissionArrivalForceData`, see `Docs/Missions/MissionArrivalForce.md`):
  - `RTS_PLayerStart.DoNotLoadProfileUnits` is on: no profile start units and no profile HQ.
  - Arrival's first step is `StartArrivalForce(ArrivalForce)`. The HQ truck spawns on the old start spot (13542,
    44444), yaw -90, and starts deploying at once, so the opening shows it unfolding.
  - Three columns drive in, one unit every 2.5 s each: north-east (24800, 45000) to (19800, 42200), east
    (13000, 49200) to (13300, 47900), south-east (7000, 49200) to (8600, 44200). They line up in rows of three, 9 m
    apart.
  - Strike Division: 2 Pz III J, Pz III J Commander and the Wespe from the north-east; 2 Pz I harvesters and 2 scavenger
    squads from the east; 2 PaK 38 and 3 Sd.Kfz. 251 mortars from the south-east.
  - Breakthrough and others: 2 Pz IV F1 and the Pz IV F1 Commander; harvesters and scavengers; 2 PaK 38 and 2
    Jagdpanzer IV/70 **Siege** (exact Blueprint `Ger_Vehicle_JagdPanzerIV70_Siege`).
  - Harvesters get a harvest order on the nearest Radixite when the HQ has finished deploying.
  - Checked in PIE (Breakthrough, the PIE default): HQ deployed after about 20 s, every unit arrived 40-70 m from the
    HQ, Arrival completed at 43 s and started StayUndetected, KeepHQ and ReachLeitturm. The Strike Division list is
    the same code path but did not run.
- **"Stay undetected" and "Reach the Leitturm" missing after skipping the Zoo tour** (owner's play test):
  - Not reproduced. In PIE the skip ends the tour normally, Arrival goes on to find the HQ, and the stages start once
    the HQ deploys (also with the HQ deployed by script after the skip).
  - Fixed on the way: `RegisterCallbackOnNomadicVehicle(bCallBackOnBuildingConversion)` listened for the START of a
    conversion, so an HQ that had already started deploying when Arrival looked never called back and Arrival waited
    forever. It now calls back at once for a conversion in progress.
  - New log lines `RTS_MISSION started/completed/failed <stage> at <s>` (MissionManager): the next play log shows
    where a chain stops.
- **Start-up error boxes fixed (2026-11-26, later):**
  - "M_DecalMaterial not set": every team weapon now has an abandoned marker, `MI_TeamWeapon_AbandonedRing` (a white
    copy of the pit-capture border ring), sized to its gun (`Tools/BerlinMap/mission/setup_abandoned_gun_decal.py`),
    and the decal now points down (`FTeamWeaponDecalManager::CreateDecal`).
  - "SpatialVoiceLinePlayer is either null or invalid": the gun-squad parent `BP_TeamWeaponController` lacked the
    component; added with the regular squads' attenuations.
  - "The M_PlayerHQ is not set...": a map without profile units expects its HQ later.
- **PaK crews speak PaK lines:**
  - The crews are `Ger_Inf_Kar` soldiers (Light Jaegers voice). A squad's own voice type now overrides its soldiers'
    (`UPlayerAudioController::GetValidVoiceLineTypeForUnit`).
  - `Ger_SquadTW_Pak38` and `_Pak40_75MM` are set to PAK; `_Flak88` keeps FLAK.
  - `RTS_BP_PlayerController.SetupPakVoiceLines` registered its set as FLAK (copied from the Flak setup), so PAK never
    existed; now PAK.
- **Waves fight on the way (owner: "they go by laser straight for the HQ"):**
  - Campaign attack-move formations gave plain moves between waypoints and only fought at the waypoints. New
    `FEnemyAIMissionSettings::bUnitsAttackMoveBetweenWaypoints` (per map, on the enemy controller) gives real unit
    attack-moves; on for Ger_Berlin (survival already did this). This covers the response force, the Reichstag attack
    groups and every other attack-move wave on the map.
  - Staging in front of the HQ: the response force's routes get a point 70 m short of the HQ
    (`USovietCounterattackSettings::HQStagingDistance` = 7000 on `DA_Berlin_ResponseForce`, plus a midpoint
    (5400, 29300) as `TrainAttackRoute`); the Reichstag attack groups stop 70 m short too
    (`BerlinReichstagTrainingSubsystem::BuildAttackWaypoints`). A formation waits at each point until all its units are
    there and its fights there are over (`MaxAttackTimeBeforeAdvancingToNextWayPoint`).
  - Checked in PIE (alarm raised by script): the train groups ran midpoint -> staging -> HQ, and at the staging point a
    rifle squad was fighting (IdAttack) while the group waited for it.
- **Still open (pre-existing, seen in the PIE runs):** "Training option type not found in the map!" when the base
  reinforcements (Breakthrough) fly in, the DShK pit's missing recoil socket, an experience component without levels,
  and a missing spatial-audio probability for GeneralDamage.

## 16. Leitturm relay: Forge flag and roof guns (2026-11-29)

**The flag:** `BP_Berlin_RelayFlag`, in `/Game/RTS_Survival/Blueprints/Environment/Berlin/LeitturmRelay/`.
- It is a capture-only `ASupplyPoint` child: no supplies (`bRunsSupplies` off), a capture radius of 1 m on the roof so
  no unit ever captures it, `EnemyDirector` = Director of Forge, flag materials copied from the supply point crane, and
  tag `BerlinRelayFlag`.
- The minimap shows the Forge supply-flag icon at the relay.

**`Mission_Berlin_HoldRelay`:**
- New function `SetRelayFlagOwner(NewOwner)`: `GetActorOfClass(BP_Berlin_RelayFlag)`, then `ForceCaptureByPlayer`.
- The event graph calls it with **0** right after `bTransferStarted` is set: the Forge flag comes down over about 6 s.
- It calls it with **1** after the transfer timer is cancelled and before the DataSecured line: the German flag goes up.
- `IsInfantryInBunker`: `FindActorInRange` now has `ActorClasses` = `SquadUnit`.
  - Before, it had no class, so any actor on the player or enemy channel inside 15 m counted. Player tanks counted as
    "player inside", and the enemy roof gun would have stalled the transfer until it was destroyed.
  - It now matches the design (4.4 / 7.3): infantry only.

**`Mission_Berlin_ReachLeitturm`:**
- New variable **`RoofGunsPerDifficulty`** (map from difficulty to int, instance editable, category "Relay defences").
  The owner sets the numbers.
  - Defaults: NewToRTS 0; Normal, Hard, Brutal and Ironman 1.
  - Only one gun is placed today, because a second 4.4 m ring does not fit on the roof.
- New function `SetUpRelayDefences`, called first from `BP_OnMissionStart`, before `CreateZooApproachTrigger`. It
  destroys the actors tagged `BerlinRelayRoofGun` beyond the count for the game's difficulty. A missing map entry
  keeps all guns.

**`Mission_Berlin_SupplyPoint.FindSupplyPoint`:** `GetAllActorsOfClass` now uses `BP_SupplyPoint_TowerCrane`, so the
relay flag is never taken as "the supply point".

**Status:**
- All three Blueprints compile with 0 errors. They were edited headless by `leitturm_relay_mission_bps.py`.
- Not run in a game: the flag lowering and raising and the gun removal per difficulty are for the owner's play test.

## 17. Prevent alarm, alarm cinematic, air patrols, Reichstag waves, path fixes (2026-11-30)

Owner ask (2026-11-30): rename the stealth bonus to "Prevent alarm"; the alarm only from retreating units; a short
skippable cinematic and the siren at the Reichstag when it goes; after the alarm every patrol attacks the base; an air
pad base on the south ("far left" in the start view) flying in patrols; Reichstag attack waves every 2 min from a new
data asset; test and fix the pathfinding (waves got stuck: a map problem, not a unit problem).

### 17.1 "Prevent alarm" (`Mission_Berlin_StayUndetected`, Missions[4])

- **Plate:** BONUS "Prevent alarm" — "Prevent any Soviet unit from reaching the alarm at the Reichstag base." (class
  default and the map instance).
- **Only runners raise it.** The four `DZ_*` detection-zone markers are deleted from the map and the event graph no
  longer calls `CreateDetectionZoneTriggers` (function kept). The C++ parent also drops zone overlaps
  (`bDetectionZonesRaiseAlarm`, off) and relay-bunker overlaps (`bRelayBunkerRaisesAlarm`, off).
  - **Changes the finale:** holding the Zoo relay bunker no longer raises the alarm. Turn `bRelayBunkerRaisesAlarm` on
    (class default or the map instance) to get the 2026-11-22 race back.
  - The Forge station's own sighting trigger (`UForgeStationSightedTrigger`, the crater lore) is untouched.
- **Stuck runners (owner, 2026-12-02):** runners sometimes get stuck on the way. A runner still alive
  `StuckRunnerAlarmSeconds` (150 s) after it started to flee raises the alarm anyway, as if it had reached the forecourt
  (cause `RunnerArrived`, same line and response). `bStuckRunnersRaiseAlarm` (on) switches it off.
  - C++: `UEnemyFallbackSubsystem` keeps each runner's first flee time (`GetFleeStartSeconds`); the stage checks every
    second from `OnMissionStartedNative`. A runner that fled before this stage started counts from the stage start.
  - It calls the graph's `RaiseAlarm` (its guard flag); without it, or if that did not fail the stage, it stops the
    fallback watch and calls `OnMissionFailed` itself.
  - Log: `BERLIN_ALARM stuck runner <name> still alive 150 s after it fled, at <location>: alarm`.
- **The alarm itself** is `RT_Alarm_Megaphone`: a `Rus_Bxp_Megaphone` (owner 2, tag `BerlinReichstagAlarm`, folder
  `Mission/ReichstagBase`) at (3300, -15400), 7 m from the forecourt rally point (2600, -15994) where runners go and
  the forecourt trigger (20 m) raises the alarm. It is the same siren megaphone as the First mission's fuel depot.
- **At the alarm** (C++ `UMission_BerlinStayUndetected::RespondToAlarm`):
  - `PlaySiren` on every actor tagged `AlarmSirenActorTag` (the siren loops until the megaphone is destroyed; a
    destroyed megaphone stays silent);
  - `bPatrolsStayOnAttack` (on): every patrol attacks the player HQ for good — the placed patrol wave spawners
    (`AEnemyWaveSpawner::SendAllPatrolsToAttack`), the air patrols (`AEnemyAirPatrolBase::SendAllAirPatrolsToAttack`)
    and the Reichstag's route patrols (`UBerlinReichstagTrainingSubsystem::StartAttacksOnPlayerBase`). Off brings back
    the 2026-11-25 converge-and-return.
  - The Mosin line is no longer played on the HUD portrait (`bPlayAlarmLineOnPortrait` off): the cinematic plays it.

### 17.2 Alarm cinematic (`Mission_Berlin_ResponseForce`, Missions[5])

- **Event graph:** `BP_OnMissionStart` → `StartReichstagAttacks` → `PlayAlarmCinematic`;
  `BP_OnCameraTourFinished` (played or skipped) → `PlayAlarmLine` → `ApplyRailYardSabotage` → hold → complete.
  The hold now starts after the cinematic, because completing the stage would cut the tour.
- **`PlayAlarmCinematic`:** a two-shot `PlayCameraTour`, skippable (hold Space), ID 2.
  1. "Alarm at the Reichstag" — pushes in on the actor tagged `AlarmTag` (fallback `AlarmFallbackLocation`), 6.5 s
     (stretched to fit the line), `AlarmCinematicLine` = `Berlin_Alarm_RunnerArrived` on the SovietMosin portrait.
  2. "The Shield base is on alert" — over `ReichstagFocus` (7600, -16000), 5 s.
  Both keep the start camera's westward heading; reveal radius 45 / 65 m. Camera numbers are first guesses.

### 17.3 Reichstag attack waves after the alarm (`DA_Berlin_ReichstagWaves`, `UBerlinReichstagWaveData`)

- Placed spawner `RT_AttackWaves` (attack wave, folder `Mission/ReichstagBase`) on the open ground east of the ruin, owning building
  `RT_Base_Rus_Building_Factory_1`: the waves stop for good when the factory dies. One minimap marker per wave.
- **Only after the alarm** (owner 2026-11-30, second pass): `Mission_Berlin_ResponseForce` (the alarm stage) →
  `StartReichstagAttacks` → `StartReichstagWaves` → `UBerlinReichstagWaveData::StartReichstagAttackWaves`: the
  difficulty's full list as `BaseUnits`, the first wave `FirstWaveDelaySeconds` (120) after the alarm, then every
  `WaveIntervalSeconds` (120) ±`IntervalVarianceFraction` (10 %), and the spawner tops up its own wave supply before
  each wave (`bAddsOwnWaveSupply`). Before the alarm no Reichstag wave leaves. (A first pass started them from
  `Mission_Berlin_Arrival` at mission start; that call, its function and variable are removed from Arrival.)
- The waves leave via the exit waypoint (6000, -5000) (see 17.5 for why the spawner stands east of the ruin) and then
  go on to the player HQ (`bEndAtPlayerHQ`: legs of at most
  250 m, a regroup point 70 m short of the HQ). Their infantry runs to the alarm once the wave's tanks are dead
  (`bInfantryFleesWhenVehiclesLost`), so a beaten wave can raise the alarm.
- Starting lists (owner, in the asset's C++ defaults):

  | Difficulty | Units |
  |---|---|
  | NewToRTS | 3 PTRS squads, 2 hazmat bazooka, 3 T-26, 3 BT-7 (no BT-5 in the game) |
  | Normal | 3 PTRS squads, 2 hazmat bazooka, 3 T-34/76, 2 SU-76 |
  | Hard | 3 PTRS squads, 2 hazmat bazooka, 3 T-34/76, 2 T-34/85 |
  | Brutal / Ironman | 3 PTRS squads, 4 hazmat bazooka, 3 T-34/85, 2 KV-1 (L-11), 2 KV-2 |

  PTRS squad = `Squad_Rus_Okhotnik`, as in the patrols.

### 17.4 Air patrol base (`AirPatrol_South`, `AEnemyAirPatrolBase`, `DA_Berlin_AirPatrols`)

- New generic placed actor `AEnemyAirPatrolBase` (`Enemy/AirPatrol/`), teal in the editor: `LandingPoints` (pads) and
  `PatrolPoints` are diamonds to drag. Every `PatrolIntervalSeconds` (240 ± 10 %) cargo planes (`GA_SovietT34Drop`
  copies, one per used pad, 4 s apart) land the difficulty's units spread over the pads; once all are down they
  patrol the points (random order, guarding like the placed patrols). A flight is **skipped while any unit of the
  previous patrol lives**. After the alarm the living patrol and every later flight attack the HQ. One minimap marker
  follows the patrol; its infantry runs to the alarm when its tanks die. Optional `FlightsOnlyWhileAlive` (for the
  defences the owner adds later).
- Map: four `AIRPAD_Pad_1..4` (`SM_LandingPad_Soviet` + `MI_LandingPad_Soviet_1..4`, folder `Mission/AirPatrolBase`,
  visual only: no collision)
  on the south edge at (-23400, 18400), (-21200, 19200), (-18600, 16000), (-17000, 14400) — the four clear 24 m
  squares in the owner's screenshot area. The landscape under each pad is levelled to its median height (cosine blend
  over 6 m; `berlin_alarm_map.py flatten`); nothing nearby floats (worst +6 cm, a prop on its old slope).
- `DA_Berlin_AirPatrols` starting values (mine, for the owner to tune): first flight 90 s, every 240 s;
  NewToRTS 2 PTRS + 2 BT-7; Normal 2 PTRS + 1 hazmat bazooka + 2 BT-7 + 1 T-34/76; Hard 2 PTRS + 2 hazmat + 1 BT-7 +
  2 T-34/76; Brutal 3 PTRS + 2 hazmat + 2 T-34/76 + 1 T-34/85. No announcer warning (`bWarnPlayer` off).
- **Flight route (2026-12-01, owner: "the planes must not go over the German start base").** Enemy aircraft normally
  spawn and leave on a random point of the enemy's aircraft edge: the map edge beyond the enemy controller, +/- half the
  map along it. Ger_Berlin's `RTS_BP_EnemyController` stands at (16042, 44144), next to the player start, so that edge
  lies behind the German HQ (13542, 44444) and the old flights could pass within 1 m of it.
  `DA_Berlin_AirPatrols` now has `bUseFixedApproach` on with `ApproachFromYaw` 180: each plane comes in from the west
  map edge on a straight line to its own pad and leaves back along it.
  - Legs: about 310-355 m long, at y 13059-22278. The least distance from the HQ to any leg is 410 m
    (`Source/Tools/BerlinMap/mission/set_air_patrol_approach.py`, run through `berlin_editor_server`; it prints the
    check and saves only the asset).
  - The turn after take-off swung at most 23 m past the landing point in `-EnemyAirDropValidate`.
  - To change the bearing, edit `ApproachFromYaw` in the asset. Selecting `AirPatrol_South` draws the approach lines.
  - Generic code: `FEnemyAirDropDeliverySettings::bUseFixedApproach`/`ApproachFromYaw` (cargo planes only) and
    `UGA_AircraftDrop::SetFixedApproachFromYaw` (edge point from `GetStraightFlightSpawnLocation`, the plane spawns
    facing its pad, and the retreat point equals the entry point).
  - Not changed: the Berlin enemy controller's position still sets the edge for any other enemy aircraft ability.

### 17.5 Path fixes

Found with a static route probe (`alarm_route_probe.py`: every route, per nav agent with its RTS nav filter) and two
PIE runs (`pie_alarm_paths_check.py`: real waves, air patrol, a forced runner, the alarm; every Soviet unit sampled
every 5 s, `analyze_pie_history.py` lists units that stood still far from the HQ).

- **Why waves got stuck:** an attack-move formation waits at every waypoint until all its units are there. When a
  waypoint (or its formation slots) lies in a cramped spot, a few tanks never "arrive" and the whole group stands still
  — in run 1 the first Reichstag waves waited 4-5 minutes at their first waypoint.
- **Map/data fixes:**
  - `DA_Berlin_ResponseForce` `TrainAttackRoute` midpoint was **inside a ruined building** (5400, 29300): the train
    groups walked into the ruin and the formation waited there. Moved 12 m to open ground (6600, 29300)
    (`find_open_points.py`: every navmesh within 1 m, nothing solid within 5 m, full paths in and out for every agent).
  - Reichstag waves: spawned in the hall and on the forecourt, the first waves (exit waypoint (2800, -9500)) squeezed
    between the Brandenburg Gate ruin's columns and rubble piles and waited there 4-5 minutes. A second try with the
    exit at (9000, -12800) was worse: that spot is the ruin's inner courtyard (mortar and DShK pits), so tanks drove
    through the ruin. `RT_AttackWaves` now stands on the open ground just east of the ruin's east facade: spawn points
    (5000, -8500), (6500, -8500), (5500, -7000), (6500, -7000), exit waypoint (6000, -5000) — 110 points there are 15 m
    clear for every unit size with full legs on to the HQ (`find_wave_exit.py`, `east_spawns`). The waves still
    "come from the base" (its east side) and never cross the ruin or the Gate.
  - The Reichstag's own attack groups (trained in the hall) first walk `DA_Berlin_ReichstagTraining`
    `AttackLeadInPoints` (default (6000, -5000), the same open ground), then the legs to the HQ. Patrols already out on
    their routes go straight (`AEnemyController::SendUnitsToAttackLocation` lead-in).
  - Air patrol points 0 and 1 moved off a rubble island / a ruin edge (12 m and 4 m).
- **Route builder (`FEnemyAttackRoute`, C++):** every leg point and the regroup point needs room for the whole
  formation (three wide, rows up to 30 m behind it: 12 sample points, every navmesh within 3 m of each) and a full
  path from the previous point **on every navmesh** (infantry to heavy tank); the regroup point must also lead on to the
  HQ. It tries shifts of up to 60 m sideways and 25 m along the route; failing that an open spot, then the plain
  projection. Run 5 showed why: in open ground a wave waited minutes at its first leg point because one tank's slot
  lay on a ruin 10 m to the side and it circled there.
- **Stranded soldiers:** tanks push soldiers on top of cover heaps, cover pieces and low ruin stubs, and squads take
  cover inside ruin shells; those spots are off the navmesh, so the soldiers can never path off ("Move to self path
  finding failed", "Cannot project start location") and their whole formation waited for them (run 6: two squads held a
  wave for 12 minutes). An unwalkable-slope override on the 19 Berlin cover meshes was tried and reverted: a soldier was
  still stranded on one in the next run, and it would have changed player infantry at cover on every Berlin map.
- **Straggler timeout (opt-in, C++):** soldiers also end up in ruin shells and in the small nav holes beside cover
  heaps through their own cover and tank-evasion moves, which no map edit fully prevents. New
  `FAttackMoveWaveSettings::MaxStragglerWaitSeconds` (0 = the old "wait for every unit", still the default everywhere
  else): once at least half of an attack-move formation is at a waypoint, and has stood there that long, the missing units
  that are not fighting leave the formation (log `RTS_FORMATION_DROP`) and the rest go on. The dropped units become
  their own attack-move group on the rest of the route (without a timeout of their own), so slow ones catch up and a
  truly stuck one only holds itself. Run 8 (drop to idle) had the HQ fall at 566 s instead of 832 s in run 7. Berlin uses 90 s on
  `RT_AttackWaves` and the three `BerlinPatrol_*` spawners (their attack after the alarm), `DA_Berlin_ResponseForce`,
  and the C++ defaults of `UBerlinReichstagTrainingData` and `UEnemyAirPatrolData`.
- **Landing pads:** an air-landed T-34 on pad 2 never moved again (runs 5 and 6) and held its patrol after the alarm.
  The pads are now visual slabs only (no collision, no nav effect) seated with their top 2 cm above the levelled
  ground, so a tank set down at ground height cannot catch on the 19 cm slab.
- **Runners (C++):** a retreat over more than ~450 m needs a path past the navmesh search limit (2048 nodes). Run 2's
  forced runner (470 m) got "Failed" on every try and never moved, so the alarm never came; the old retreat check also
  counted an idle unit as arrived and removed it, so a runner stopped short on a partial path vanished silently.
  - `AEnemyController::RetreatUnitToRallyPoint` now gives the retreat `RouteLegs` (FEnemyAttackRoute, <= 250 m, no
    regroup point); `UEnemyRetreatController` walks them (next leg within 9 m, or after 4 idle re-sends without
    progress) and only the rally point itself counts as arrival.
  - An idle unit more than 15 m short of the rally point is sent again while that still brings it closer.
  - Checked in run 4: a squad sent from 168 m off the HQ (465 m from the alarm) ran there in about 50 s and raised the
    alarm.
- **Checked and left alone:** 156 solid props (cars, wrecks, logs, fences, the power station yard next to the HQ) looked
  nav-less to an editor scan, but all carry a runtime `URTSNavCollision` modifier by design (wrecks and fences block
  infantry and light tanks, medium/heavy tanks crush them); a first pass of blockers over them was removed again. Light
  tanks reach the HQ only through a 250 m detour round the start area's fences (design, not changed). Static probes
  without a querier misjudge the rail yard's walls and gates (`URTSWallGateNavQueryFilter` is per querier): in PIE the
  train's T-70s left the yard through the gates.

- **Test trap:** opening Ger_Berlin in an editor starts a full navmesh rebuild of all four navmeshes (logged as
  "RebuildAll building NavData"), which runs for several minutes. A PIE session started before it finishes copies an
  almost empty navmesh (4 of 325 probe points) and keeps it: units cannot path, trainers find "no navigable exit",
  runners stand still. Wait until `is_navigation_being_built` is false before pressing Play (two of my runs were void
  because of this).

### 17.6 Tests run (PIE in my own editor, Normal difficulty, `pie_alarm_paths_check.py`)

Ten runs; runs 2 and 3 were void (empty PIE navmesh, see the trap above). What the last runs showed:
- **Alarm chain:** a squad forced to flee from 170 m off the HQ (445-465 m from the alarm) ran there in legs; its lead
  soldiers raised the alarm (`BERLIN_ALARM raised: cause RunnerArrived`), the siren started, 14 wave-patrol units,
  6 air-patrol units and the Reichstag's route patrol were sent at the HQ, StayUndetected failed, ResponseForce started,
  the alarm cinematic played (skipped by the test after 4 s), ResponseForce completed and Counterattack started.
- **Air patrol:** flight 1 landed 6 units on 4 pads and patrolled; while they lived, flights were skipped ("previous
  patrol still has 6 units"); after the test killed them, flight 2 came after the alarm and "landed and attack the
  player base".
- **Reichstag waves (final run, normal speed):** wave 1 reached the HQ area about 230 s after spawning (9 of 10; the
  10th was the test's runner); waves 2 and 3 were moving leg to leg when the HQ fell at 406 s (`wave_arrival_report.py`).
  Before the fixes the first waves stood at their first waypoint for 4-5 minutes.
- **Not run:** NewToRTS, Hard, Brutal/Ironman (all their units exist in the Soviet spawn tables, checked in PIE: T-26,
  BT-7, SU-76, T-34/76, T-34/85, KV-1 L-11, KV-2, PTRS and hazmat bazooka squads); heavy-tank routes only by the static
  probe. The on-disk navmesh is judged by the map size (70.94 MB) and by PIE after the editor rebuild.

- **Waves wait for the alarm** (after the owner's correction): in PIE the `RT_AttackWaves` spawner stayed off until
  the alarm at 251 s, started at that moment (`RT_WAVES started`) and sent waves at 2-minute intervals after it.

### 17.7 For the owner

Decisions I took that you may want to change:
- Holding the relay bunker no longer raises the alarm (`bRelayBunkerRaisesAlarm` on StayUndetected) — the finale race
  only happens if the alarm went earlier.
- The waves appear east of the ruin, not at the factory door.
- One stranded survivor of an air patrol blocks every later flight (the "previous patrol still alive" rule).
- CellarPeople's "detection zone" reveal now shows nothing (the zones are gone).
- The pad site is my best match for your screenshot (south edge, start camera looks west so "left" = south); the
  landscape under the pads was levelled (`Saved/BerlinAlarm/flatten/*_before.r16` hold the old heights).
- `DA_Berlin_AirPatrols` units and the 240 s interval are mine; BT-7 stands in for BT-5 in the NewToRTS waves.
- The minimap shows each wave as one marker (the wave chevron with its badge).
- Two engine-wide C++ changes are not opt-in: the retreat controller re-sends idle units that stopped short (and walks
  route legs for rally retreats), and an attack wave whose owning building died now logs instead of showing an error.

To test: the alarm cinematic framing and the Mosin line over it; the siren loudness at the Reichstag; air-landed tanks
leaving the pads; wave pressure per difficulty (10-13 units every 2 min is a lot); runners from your base reaching the
alarm; patrol points of `AirPatrol_South` (drag the diamonds). Press Play only after the editor's navmesh build has
finished. The Development DLL (built 16:33) has all of this; rebuild DebugGame before using it.

## 18. Boulevard Sturmovik sorties after the alarm (2026-12-01)

Owner request: after the Reichstag alarm the Soviets now and then send Il-2 Sturmoviks from the boulevard airstrip at
the player's units or HQ (coin flip). They take off on the runway (no VTOL), climb over the Brandenburg Gate, strafe
once, hunt player units they see, and leave over the map edge when the sortie time is up. No other mission logic.

- **Runway take-off (generic):** `AAircraftMaster::StartRunwayTakeOff(FAircraftRunwayTakeOffRoute)`
  (`Units/Aircraft/AircraftRunway/`). Kinematic: ground roll with constant acceleration to the lift-off speed
  (`LiftOffSpeedFraction` of cruise speed) exactly at the lift-off point, then a Hermite climb curve through the
  climb-out points that leaves the runway level and arrives level at the last point. Weapons stay off (Landed state)
  until the end; then the aircraft is Airborne at that height, runs any order queued meanwhile and fires
  `OnRunwayTakeOffCompleted`. Unit test `RTS.Aircraft.RunwayTakeOff`.
- **Placed airstrip:** `AEnemyRunwaySortieBase` (`Enemy/AirSortie/`), an enemy placement actor. The actor stands on the
  roll start; `LiftOffPoint`, `ClimbOutPoints` and optional `ExitPoints` are diamonds. `bStartOnBeginPlay` off:
  `UMission_BerlinStayUndetected` calls `StartAllRunwaySorties` at the alarm (`bStartRunwaySortiesOnAlarm`).
- **Balance:** `UEnemyRunwaySortieData` asset `DA_Berlin_SturmovikSorties` (Blueprints/Missions/GerCampaign/Berlin/DataAssets):
  `FirstSortieDelaySeconds` (after the alarm, all difficulties), per difficulty `AircraftCount`,
  `SecondsBetweenSorties` (from the end of a sortie: last aircraft shot down or off the map) and
  `SortieDurationSeconds` (per aircraft, from its climb-out to the break-off: transit, strafe and hunting; the Berlin
  targets are up to 800 m away, ~30 s for an Il-2 at 25 m/s), `TakeOffSpacingSeconds`, `TargetPlayerHQChance`
  (0.5). The aircraft class and strafe tuning are copied from `StrafeTemplateAbility` (GA_2xIl2Strafing), with
  `bRepeatRunsOverTarget` forced off (one run, then free hunting).
- **Voice:** one random `TakeOffPilotLines` line (portrait `SovietSturmovikPilot`) per sortie. The advisor does not
  answer it (removed 2026-12-23).
- Berlin points (placed by `Source/Tools/BerlinMap/mission/place_sturmovik_sorties.py`, actor `BLV_SturmovikSorties`):
  roll start (-2210, -30170, -10), lift-off (-2360, -14740, -60), over the Gate at (-2423, -8263, 2145) = highest
  obstacle in the 15 m flight band (945, the Gate's west wing) + 12 m, level-off at (-2510, 737, 2745): about the
  strafe cruise height (26 m), as at 45 m the aircraft circled over the units after their first run. Il-2 pivot sits
  88.9 cm above its wheels (`TakeOffTuning.GroundPivotHeight`); lift-off at 0.8 of cruise speed = ~15 s roll.
- PIE check: `Source/Tools/BerlinMap/mission/pie_sturmovik_sortie_check.py` (throwaway -nullrhi editor, never saves;
  `STURMPROBE_MODE=airspawn` = control Il-2 spawned in the air). 2026-12-01: roll 15 s, over the Gate at ~18 m,
  level at ~27 m after ~21 s, strafe dive to 12-15 m over the target with gun impacts, break-off after 75 s, exit and
  next sortie scheduled. Open: no free-hunting dives after the first run were seen headless (the air-spawned control
  did not attack at all either), so the hunt needs a check in a real play test.

## 19. Owner's improvement list (2026-12-02)

Built across two sessions on 2026-12-02. Nothing here was play-tested; the owner tests. Tools are in
`Source/Tools/BerlinMap/mission/` unless noted.

### 19.1 Scavengable wrecks and old cars (item 1)

Berlin-only classes, swapped in place on `Ger_Berlin` (label, folder, transform and car paint kept); the shared
`BP_Env_Destroyed*`, `BP_Civilian_Dest_Bus` and `BP_Cover_OldCar*` assets are untouched (the cars stand on 7 maps).
Instanced background tank wrecks stay decoration (owner's pick "Actors, Berlin-only"); the instanced cars and trucks no
longer do, see "Burnt cars and trucks" below.

- Tank wrecks + bus: `/Game/RTS_Survival/Blueprints/Environment/Berlin/ScavengeWrecks/ScavObj_Berlin_*_Wreck`, children
  of `ScavObj_Berlin_WreckBase` (on `Bp_ScavengableObject_Tank`); builder `Tools/BerlinMap/scavenge/make_wreck_children.py`.
- Old cars: `/Game/RTS_Survival/Blueprints/Environment/Berlin/ScavengeCars/BP_Berlin_ScavCar_*` (copies of the cover
  cars on native `AScavengeableObject`, still crushable cover with the per-instance paint).
  Same mesh, bounds, `Paint`/`RandomPaint`/`Wear`/`Palette` and crush setup as the originals; scavenging gives 100
  vehicle parts in 5 s (as `ScavObj_PostApo_Car_*`) and the car sinks with smoke and a metal sound (no fire); any other
  death keeps the burnt-wreck swap. No health bar (the `HealthComp` of `BP_NaturalCover` is gone). Builder
  `Tools/BerlinMap/scavenge/berlin_scavcar_build.py` (the older `oldcar_master_*.py` target the SHARED master: do not run).
- Cover: the car master is no longer a `BP_NaturalCover`, so `Config/DefaultGame.ini`
  `[/Script/RTS_Survival.RTSCoverFinderDeveloperSettings]` lists it in `M_SocketCoverActorClasses` next to the two C++
  defaults (an ini list replaces the C++ default list, hence all three).
- Wrecks: hull and turret fixed, decals randomised per construction as on the originals. The KV-1E and IS-3 copies use
  their own subtype for health and rewards (the KV-1E original used Pz III J values).
- Map swap: `berlin_improvements_map.py` (`swap_actors`, 16 wrecks + 40 cars, Ger_Berlin saved 2026-12-02 12:22, again 12:30 with the rebuilt navmesh);
  check `berlin_improvements_map_check.py` against `Saved/BerlinImprovements/before_snapshot.json`: 56/56 same label,
  folder, transform and paint, 0 old classes left, 77 scavengeable objects on the map. Map backup from before:
  `Saved/BerlinImprovements/backup/Ger_Berlin_2026-12-02_pre.umap`.
- Re-run trap: `berlin_dress_gen.py` (street wrecks, Alexanderplatz bus) and the detail-pass car placement still name the
  old decorative classes; re-running them would bring non-scavengeable wrecks/cars back. Re-run the swap afterwards.
- **Burnt cars and trucks (owner, 2026-12-24).** The 45 burnt cars and 2 burnt convoy trucks that were instanced
  decoration (`BER_ISM_SM_PostApo_Car_*`, `DET_I_SM_OldCar_*_Wreck_C`, `DET_I_SM_FL_ConvoyC_Truck1_C`) are now
  `BP_Berlin_ScavCarWreck_<Type>` actors, labelled `ScavWreck_<Type>_NN`, at the same transforms with the same soot look.
  Each gives 100-200 radixite (random), in 5 s for a car and 10 s for a truck, and sinks with smoke when stripped or
  destroyed. Medium and heavy tanks crush them, like the intact cars; before, they blocked every vehicle. Two spots held
  two cars inside each other and got only the larger one back, so 45 actors in all. Builder
  `Tools/BerlinMap/scavenge/berlin_scavcar_wreck_build.py`; map swap `Tools/BerlinMap/mission/berlin_car_wrecks_map.py`
  (backup in `Saved/BerlinCarWrecks/backup/`). Re-running `berlin_dress_gen.py` or the detail pass brings the instanced
  cars back: run the swap again afterwards. The 40 intact cars still give 100 vehicle parts.
- Navmesh: Ger_Berlin bakes its base navmesh (`DynamicModifiersOnly`); after the swap it was rebuilt (RebuildNavigation)
  and the map saved again 12:30. `arrival_spread_spawn_probe.py` passes; `alarm_route_probe.py` shows no new problem
  near a swapped actor (its remaining partial legs: air patrol start (-13673, 16596) for light/medium tanks, the
  response train's light tanks at (-988, 16378), the runner route 53 m short; the nearest swapped actor is 9-36 m
  away and the train/runner ones were there before).

### 19.2 Opening force from behind the crater (item 2)

`DA_Berlin_ArrivalForce` (builder `build_arrival_force.py`): every starting unit except the HQ spawns behind the start
Radixite crater (east band, Y ~49 500) in three columns 2100 apart and lines up square, facing west like the HQ
(new `FMissionArrivalEntryPoint::bUseLineYaw` / `LineYaw` = -90):

| Entry | Spawn | Front row centre | Strike Division | Other factions |
|---|---|---|---|---|
| 0 centre | (17300, 49600) | (13542, 41494) | 2 Pz III J, Pz III J Cmd, Wespe | 2 Pz IV F1, Pz IV F1 Cmd |
| 1 north | (19400, 49500) | (16242, 41494) | 2 harvesters, 2 Scavenger squads | same |
| 2 south | (15200, 49500) | (10842, 41494) | 2 PaK 38, 3 Sd.Kfz. 251 mortars | 2 PaK 38, 2 Jagdpanzer IV/70 Siege |

The row nearest the HQ is Y 42394 = 12 m past the HQ collision's front face (850 cm from its centre); the second row
is 9 m further west, so units stand 20-30 m from the HQ centre. Nav checks: `arrival_behind_crater_probe.py` and
`arrival_spread_spawn_probe.py` (every spawn spot incl. the +-350 side offsets projects for all four agents, every
slot has a full path for Character / Light / Medium / Heavy tank).

### 19.3 Capturable bunker intel (item 3)

`Mission_Berlin_Arrival`: after `TryWatchPlayerHQ` on `BP_OnCameraTourFinished` (played or skipped),
`ScheduleSingleCallback(BunkerIntelDelaySeconds = 30)` -> `ShowCapturableBunkersTakeover`. The stay-quiet line is 16 s,
so the takeover never cuts it. Graph: `berlin_improvements_graphs.py pre`.

**Fix 2026-12-02 (owner did not see the takeover):** with the HQ already deployed when the tour ends, `TryWatchPlayerHQ`
completes the stage *before* the callback is scheduled. `Missions[]` is emptied once the stages start, and the
scheduler only holds its owners weakly, so the completed stage could be garbage-collected and its callback dropped
silently (most likely cause; GC is not logged, and no control run on the old DLL was possible). `AMissionManager` now
keeps a stage that is no longer active in `M_EndedMissionsWithPendingCallbacks` while it has a one-off callback due (one
execution left, `UMissionScheduler::GetHasPendingOneOffTaskForObject`), also when it is scheduled after completion;
`Tick` prunes the list. Check: `Tools/BerlinMap/mission/pie_bunker_intel_music_check.py` (forces GC 2/12/22 s after
scheduling; 2026-12-02 DebugGame run: takeover opened at +29.7 s, only the ambience bed played).

### 19.3b Music: ambience only outside combat (2026-12-02)

Ger_Berlin's mission manager runs the dynamic battle music with an empty No Combat list. That used to fall back to the
project default (`PostApoNotDesert`), the post-apocalyptic music the owner heard. Now an empty state on a map's profile
is silence (the playing track fades out, only the RuinedCity ambience bed stays); only a profile with every state
empty uses the project defaults. Long No Combat (Main Theme, after `LongNoCombatAfterSeconds` = 180 s of no combat)
plays one track, then returns to the silent No Combat state and the wait starts again. Combat / Intense Combat keep the
map's lists. Code: `URTSMusicManager::FadeOutDynamicMusic`, `PlayDynamicMusic(..., bPlayOnce)`,
`OnDynamicMusicPlayedOnce`; `URTSDynamicMusicSubsystem::ResolveMusicTypesForState`.

### 19.4 One "Prevent alarm" plate with the patrols (item 4)

- `Mission_Berlin_StayUndetected` calls `RefreshPatrolObjectiveText` (C++ on `UMission_BerlinStayUndetected`) at once
  and every `PatrolTextSeconds` (2). The plate reads "Prevent alarm" / the alarm rule, then "Soviet patrols roam the
  city: x units remain. Take them out or avoid them; don't let them retreat to the Reichstag after contact!" (texts
  `AlarmObjectiveTitle`, `AlarmObjectiveDescription`, `PatrolsRemainFormat`, `PatrolsClearedText`). Before the first
  patrol spawns only the alarm rule shows.
- `Mission_Berlin_Patrols` keeps spawning and counting the patrols, with the new generic `UMissionBase::bHideObjectivePlate`
  on, so it has no plate of its own.
- Graphs: `berlin_improvements_graphs.py post`.

### 19.5 Burrowers join (item 5)

`Mission_Berlin_CellarPeople`: after `GiveBurrowerSquad`, `PlayBurrowerLine(BurrowerJoinLine)` plays
`Berlin_Burrowers_Join` on the `GermanScavengers` portrait (subtitle speaker "Burrower" through the transcript row's
speaker override): "We know these tunnels better than ze rats. The Ivans took our city... we vill help you take it back!" (about one in
four th-words spelled z, per the accent rule)
The reinforcements ping at `BurrowerSpawnLocation` (-7600, 36400) now lasts 10 s (was 6 s; the ping code has no other
gate, so the old one most likely went unnoticed).

### 19.6 Supply point check-out and retake (item 6)

- `SupplyPoint_Crane`: `SupplyPointSettings.bEnemyCanCapture` on (the only thing that stopped a Soviet retake; enemy
  capture by presence takes 12 s to lower the German flag plus 12 s to raise theirs).
- `SPR_Crane` (`AEnemySupplyPointResponse`, doc `Docs/EnemyAI/EnemySupplyPointResponse.md`), no mission involved: on
  the first player capture the nearest patrol of `BerlinPatrol_South/Central/North` that still has units leaves its
  route for good, attack-moves to spread spots inside 0.6 x the capture radius, retakes the point and holds it until
  dead. 4 s after the order the Mosin portrait plays `Berlin_SupplyPoint_CheckOut` (Russian, English subtitles:
  "Hmm... one of our supply depots has stopped responding... 150th Rifle Division, move in and check it out!").
- The released units still count on the "Prevent alarm" plate, and the alarm no longer pulls them off the point.
- Map: `berlin_improvements_map.py` (`supply_point`); `SPR_Crane` stands 18 m west of the crane (-13555, 37506).

## 20. Last rail wave heavy tank and first Sturmovik take-off shot (2026-12-02)

### 20.1 Extra IS on the last train

- `DA_Berlin_ResponseForce.LastWaveTank` (generic `FSovietCounterattackLastWaveTankSettings`, off by default): the last
  wave's train brings one extra tank on its own flatcar (`SM_CargoTank_IS2`), spawned as the exact class:
  - Hard: `Rus_Vehicle_IS-1_Soviet` (HEAT shells, HEAT spaced skirts);
  - Brutal and Ironman: `Rus_Vehicle_IS-2_Soviet` (Soviet add-on armour);
  - New To RTS and Normal: none.
- It leads its train group (front grid slot) and attack-moves with it. It has its own minimap marker (`EnemyBoss`)
  until it dies, also in the kill-the-remaining phase (no second "remaining" icon). It counts as undelivered while on
  the train.
- Without a usable train it spawns at the station with the last wave (same fallback as the train's units).
- Code: `SovietCounterattackLastWaveTank.cpp`; data set by `Tools/BerlinMap/mission/berlin_last_train_and_sturmovik_shot.py`.

### 20.2 First Sturmovik take-off shot

- `DA_Berlin_SturmovikSorties.FirstTakeOffCinematic` (generic `FEnemyRunwayTakeOffCinematicSettings` on
  `UEnemyRunwaySortieData`, off by default; runtime `UEnemyRunwayTakeOffCinematic`).
- Only the first aircraft of the first sortie. The shot opens when it has 60 m of runway left and lasts 9 s
  (hold Space to skip). Clock sequence: `LS_Berlin_SturmovikTakeOff`, an empty copy of `LS_Intro_HeavyWave`.
- Camera: 50 m west of the runway (the side away from the Reichstag), 30 m back from the lift-off point, 15 m up,
  drifting 15 m north. It follows the Il-2 with the aim pulled 30 % towards the Reichstag ruin (8100, -15500, 12 m),
  so the aircraft lifts off between the camera and the Reichstag. When a trace from the camera to the lift-off point
  is blocked, the camera rises in 5 m steps (up to 30 m). Fog is lifted 90 m around the lift-off point and the ruin.
- No map change: the camera is computed from the placed runway points and the data asset.
- The takeover is hosted by an active mission stage. When the screen is busy at the moment the shot should open
  (alarm cinematic, another takeover, an info takeover, a camera tour, a menu), the shot is dropped; the take-off never
  waits. The first sortie's pilot and advisor lines wait until the shot is over, because a takeover stops the playing
  portrait.
- Tests: `RTS.Enemy.RunwaySortie.TakeOffCinematic` (Berlin framing flown through a simulated take-off at 25 and
  40 m/s) and `RTS.Missions.SovietCounterattack.LastWaveTank`.

## 21. Patrols check the base, aircraft alarm, heavy tank battalion (2026-12-09)

Owner request (2026-12-09), three additions to the alarm. Nothing here was play-tested; the owner tests.

### 21.1 Patrols check the player base (`Mission_Berlin_StayUndetected`)

- After `PatrolBaseCheckAtPlaySeconds` (720 s = 12 min of play, set on the Blueprint 2026-12-20, C++ default 480; world time, so it does not depend on when the stage
  started) with no alarm yet, up to `MaxPatrolsSentToBase` (2) placed patrols leave their loops and attack-move to the
  player HQ (`SendPatrolsToCheckPlayerBase`, BlueprintCallable, `bPatrolsCheckPlayerBase` on).
- Candidates: the spawners in `PatrolSpawnerIds` that still have living, not fleeing units and were not already sent
  (`AEnemyWaveSpawner::GetUnitsAvailableForRelease` / `GetArePatrolsSentToAttack`); the ones closest to the HQ go
  first. One living patrol: one is sent; none: nothing happens.
- How it can still raise the alarm: their infantry runs to the Reichstag forecourt once its vehicles are lost (the
  patrols' `bInfantryFleesWhenVehiclesLost` and the squad loss watch both work whatever the order), and a runner that
  is stuck for 150 s raises it too (17.1).
- Log: `BERLIN_ALARM patrol base check: <SpawnerId> sends <n> unit(s) at the HQ (<m> m away)`.
- The air-landed patrols and the Reichstag route patrols are not used for this check.

### 21.2 Recon flights and air strikes over the Shield base

- A player recon flight or air strike aimed into the aircraft alarm area raises the alarm at once (cause
  `AircraftSighted`, `bAircraftOverShieldBaseRaisesAlarm` on). Only before the alarm.
- Which abilities: `AirAlarmAbilityClasses` (default `UGA_ReconFlight`, `UGA_AircraftStrafing`,
  `UGA_AircraftBombing`, `UGA_IncendiaryAirStrike`, and their subclasses). Drops, barrages and the like do not count.
- Only the **aimed target** counts: the clicked point, or for a strip (recon) any point along the strip, sampled every
  10 m. The aircraft's way in from the map edge and out again does not count, so a strike on the patrols, the supply
  point or anything else south of the crater never raises it.
- The area (all editable on the stage): within `AirAlarmCraterRadius` (90 m) of `AirAlarmCraterCentre` (the Forge
  crater, (-2167, -3000)), or anything with world Y at or below `AirAlarmNorthOfY` (-3000, the crater's centre line;
  the Reichstag is at Y -16000, the player start at Y +45000, the supply point at Y +39300, the patrols at
  Y +28000..+36000). `GetIsInAircraftAlarmArea(Location)` is BlueprintPure for checks.
- Hook (generic): `UGlobalAbilitiesManager::OnPlayerAbilityAimed` (ability, line start, line end), broadcast from
  `UGlobalAbility::OnClickedAbilityLocation` / `OnClickedAbilityLine` after the ability is paid for. Only player
  clicks broadcast: mission-scripted, enemy and composite-child executions never do.
- Raised like a stuck runner: the graph's `RaiseAlarm` (guard flag), else natively. The Soviet radio line for the
  cause is `AlarmLines.AircraftSightedLine`, empty = `SpottedLine`.
- Log: `BERLIN_ALARM <ability> aimed at <point> (strip <a> - <b>): alarm`.

### 21.3 Heavy tank battalion after the alarm (`AEnemyBattalionMuster`, `DA_Berlin_HeavyTankBattalion`)

- New generic placed actor `AEnemyBattalionMuster` (`Enemy/BattalionMuster/`, red in the editor) and its data asset
  `UEnemyBattalionMusterData`. Started at the alarm by `UMission_BerlinStayUndetected::RespondToAlarm`
  (`bStartBattalionMustersOnAlarm`, `AEnemyBattalionMuster::StartAllBattalionMusters`), like the Sturmovik sorties.
  Never before the alarm.
- How it runs:
  - `FirstUnitDelaySeconds` (20 s) after the alarm, then every `SecondsPerAddedUnit`, one tank of the difficulty's
    list (random pick) spawns at the actor's `SpawnPoints` (the harbour quay) and drives along the
    `ApproachWaypoints` (legs split for the navmesh search limit) to its slot in a formation round `MusterPoint`
    (`Formation`: 4 per row, 13 m apart, facing `FacingYaw`), by the boulevard airstrip on the side away from the
    Reichstag.
  - Living tanks count toward `MaxUnits`: a tank killed on the way or at the muster is replaced first.
  - When `MaxUnits` living tanks are gathered and all stand in their slots (within 9 m), or
    `MaxWaitForArrivalsSeconds` (120 s) after the battalion was full, the battalion attack-moves to the player HQ
    (`AEnemyController::SendUnitsToAttackLocation`: `AttackLeadInPoints` first, then legs to the HQ;
    `MaxStragglerWaitSeconds` 45 s). Late tanks keep their slot and join the next battalion.
  - The next battalion starts to gather once every tank of the one before is destroyed, or after
    `MaxSecondsUntilNextBattalion` (20 min), and gathers 25% slower (section 22). This repeats until the Reichstag factory
    (`MusterOnlyWhileAlive` = `RT_Base_Rus_Building_Factory_1`, the same building that ends the Reichstag waves and
    completes "Raid the Reichstag") is destroyed. Then no new tank comes; tanks already at the muster stay there
    (they fight what comes near), battalions already sent keep attacking.
- Minimap: each launched battalion gets one upright marker that follows its living tanks, only from the moment it
  leaves the muster. Badge `EMinimapIconType::HeavyTankBattalion` (a KV-1 side view in a red command-card hexagon,
  `T_MinimapIcon_HeavyTankBattalion`, 32 px row in `DA_MinimapIcon`, made by `Source/Tools/HeavyBattalionMiniMap/`).
  No heading chevron (`Minimap.HeadingIcon = None`): the hexagon would cover it.
- Owner's lists (C++ defaults of `UEnemyBattalionMusterData`, so the asset starts with them):

  | Difficulty | One tank every | Tank types | Battalion size |
  |---|---|---|---|
  | New To RTS | 110 s | KV-1 (L-11), T-28 | 6 |
  | Normal | 90 s | KV-1 (L-11), T-28, KV-2 | 8 |
  | Hard | 70 s | KV-1 (L-11), IS-1, KV-2 | 10 |
  | Brutal / Ironman | 60 s | KV-1 (L-11), IS-1, KV-2, KV-3 | 13 |

  "KV L11" = `Tank_KV_1` (as in the Reichstag waves), T-28 = `Tank_T28`, IS-1 = `Tank_IS_1`, KV-3 = `Tank_KV3`.
- Map: `RT_HeavyTankBattalion` (folder `Mission/ReichstagBase`), placed by
  `Source/Tools/BerlinMap/mission/place_heavy_tank_battalion.py` (one-shot -nullrhi editor; `BATTALION_DRY_RUN=1`
  only probes the muster slots and the heavy tank routes; backs the map up in `Saved/BerlinBattalion/backup`).
  Drag the spawn point, approach waypoints, muster point and lead-in points freely.
  Placed 2026-12-09: spawn on the harbour B quay (9300, -44000); muster centre (-11349, -18888), 91 m to the -X
  (south) side of the strip axis X -2200, level with the Reichstag; 4 x 4 grid, 13 m apart, facing +Y; every slot
  below X -4600 (paved strip to -4400). Slot 4 (-9399, -18238) stands on a tree (`BER_Tree_*`); the 9 m arrival
  radius should cover it (untested). Lead-in:
  strip east end (-2200, -10700), Gate (0, -5600). Heavy tank navmesh full paths on every leg (spawn → muster
  342 m, muster → Gate 179 m, Gate → HQ 564 m).
- Log: `BATTALION_MUSTER <id>: added <tank> (slot n), x/y gathering` and `... battalion n attacks the HQ ...`.

## 22. Reinforcements and relay defence, solo and co-op (2026-12-25)

Owner list of 2026-12-25. Assets are written by `Source/Tools/BerlinMap/mission/run_reinforcement_updates.py`.

### 22.1 Forge station

- Minimap: one green area round the three parts with the text "Destroy station" (`UMiniMapObjectiveAreaSubsystem`)
  instead of "0/3" at each part. The mission title keeps "Station parts destroyed: x/3". Solo sets it in
  `UMission_BerlinForgeStation::StartTargetTracking`, co-op in `Game/Coop/Berlin/Hud/CoopHudSites.cpp`.
- When the first part falls (the crew's call for help) Soviet drop ships set T-34s down around the station:
  `ABerlinForgeStation::CallRescueDrop` -> `FBerlinForgeRescueDrops`. The station actor stands on both maps, so solo
  and co-op share this. Every tank gets its own `AEnemyAirDrop`, then attack-moves to a post 13 m from the middle.
- Data: `Environment/Berlin/ForgeStation/DA_Berlin_ForgeStationRescueDrop` (`UBerlinForgeRescueDropData`), also
  landing offsets and timing. It lies beside the station's meshes because `FCoopBerlinGate` refuses to start co-op
  when the map refers to a `GerCampaign` asset.

  | Difficulty | Tanks |
  |---|---|
  | New To RTS | 3 T-34/76 |
  | Normal | 4 T-34/76 |
  | Hard | 6 T-34/76 |
  | Brutal / Ironman | 3 T-34/76 and 3 T-34/100 |

### 22.2 Heavy tank battalions

- `NextBattalionPeriodMultiplier` (1.25): every battalion after the first adds its tanks 25% slower.
- Harbour: a tank whose spawn point lies on ground without a way out (the drained basin) is moved to the nearest spot
  with a full path (`FCoopVehicleRescue::FindMusterSpawn`; solo did not do this before).
- Water: the bed of the Spree and the harbour is drivable ground without a way out, so a tank that got in drove on under
  water. `UEnemyWaterRescueSubsystem` (`Enemy/WaterRescue/`, solo and co-op host, every map) checks every 4 s for
  enemy tanks below a flat water plane (material name contains "Water") and puts them on the nearest bank with a way to
  the player HQ, with their old order. Log: `ENEMY_WATER_RESCUE`.
- Craters: `UEnemyFormationController::TryRescueStuckVehicle` does the same for a stuck vehicle of an attack group after
  the short nudge failed. Before, such a tank stood idle until its group left it behind. Log: `RTS_FORMATION_RESCUE`.
- Waiting: a tank that keeps turning within 8 m of its waypoint spot counts as arrived after 20 s, so its group moves on.
  Log: `RTS_FORMATION_AT_SPOT`.
- Co-op picked each tank with a counter that never restarted, so every battalion after the first got "no tank" and
  never formed. `RollTank` (`CoopEncounterBridge.cpp`) now wraps the counter round the battalion's list.
- Co-op: trains, battalions and trained attackers share one limit on living attackers. A battalion can leave in parts,
  and a train waits (a repeat is skipped) while that limit is full.
- Check, solo: `Source/Tools/BerlinMap/poi/run_battalion_test.ps1` (`-BattalionValidate` on Ger_Berlin, Hard, lines
  `RTS_BATTALION_TEST`): both battalions from the harbour to their attack, with every tank arriving, their drive to
  the player base, two tanks put on the river bed on purpose, the 25%, and the health of the Me 410 and Horten 229.
  About 30 minutes.
- Check, co-op (also for the trains of 22.3): `play_coop_berlin.ps1 -Case Trains -Check -DebugGame -Difficulty Normal
  -GameArguments '-nullrhi -BerlinRepeat -BerlinHoldWarMinutes=35 -BerlinRailRepeatSeconds=120'` (`BerlinRepeat.cpp`).
  It also destroys the Forge station and counts the T-34s that land. Takes about 45 minutes.

### 22.3 Railway

- After the last planned wave a wave equal to the difficulty's last one comes every 12 minutes
  (`DA_Berlin_ResponseForce`: `RepeatLastWaveSeconds`; co-op `FBerlinRules::RailRepeat`) until both rail yard targets
  (`RailwayTargetClasses`: ramp and switch tower) are destroyed. The counterattack stage stays completed. This also
  works when the rail yard plate already failed at the alarm: the targets can still be shot.

### 22.4 Relay bunker

- `UBerlinRelayDefenceSubsystem` (`Missions/Berlin/Relay/`). While the transfer runs, every member of an enemy patrol
  or attack formation and every enemy combat unit within 90 m of a player HQ goes to the bunker. New waves are caught
  too. Not taken: garrisons, strongpoints, a battalion that still gathers, fleeing runners; in co-op also
  `FixedPost` units.
- Vehicles and near infantry attack-move. Infantry farther than 80 m retreats (`IdRetreat`) along the way and attacks
  from the last point on. Infantry goes inside, vehicles stand 22 m round it.
- When the transfer is done, the units go back to the enemy AI (co-op: `FCoopEnemyPolicy::ReleaseDefenders`).
- The seconds stand in blue above the bunker ("37 / 150 s", with "(paused)" while the transfer waits).
- Solo wiring in `Mission_Berlin_HoldRelay`: `StartRelayDefence`, `ShowRelayProgress`, `StopRelayDefence`. Co-op:
  the host's `NeutralFlag` / `RaiseFlag` effects; the seconds come from each player's HUD.
- Check: `Source/Tools/BerlinMap/poi/run_relay_defence_test.ps1` (`-RelayDefenceValidate` on Ger_Berlin, lines
  `RTS_RELAY_TEST`). It also checks that the heavy tanks leave the harbour, and
  that trains keep coming after the counterattack until both rail yard targets are gone.

### 22.5 Tanks lost with their drop plane

- The physics engine drops the wreck: it starts with the plane's speed and a tumble, hits the ground and buildings, and
  rolls until it lies still (`UWreckAirFallComponent` simulates a box as large as the hull; the wreck follows it).
  When it ends up on a roof it drops on to the ground, so it never hangs in the air once the house is gone. Applies to all maps. No crew climbs out.
