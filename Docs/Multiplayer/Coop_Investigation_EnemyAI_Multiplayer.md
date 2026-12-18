# Co-op Berlin — Enemy content and skirmish AI investigation

**Recommendation — Option C.** Start one Soviet skirmish controller when the map loads, restrict its offensive decisions until the alarm, then release the surviving Berlin patrols into its army. Keep scripted reinforcements as a separate source of units.

The existing architecture supports most of this. The main work is coordinating control, adapting player ownership and preventing the skirmish AI from prematurely breaking Berlin's stealth phase.

**Scope:** Read-only source investigation. No edits, Unreal, builds or Git writes. References are relative to `Source/RTS_Survival`, unless indicated otherwise. **[BP]** identifies Blueprint logic or authored values requiring editor verification. Binary asset names were checked through strings searches.

## 1. Berlin enemy content today

### Placed enemy actors and waves

| System | Existing implementation |
|---|---|
| `AEnemyPlacementActor` | `Enemy/MissionPlacement/EnemyPlacementActor.h:26–45`, `.cpp:232–274`. Common parent for placed enemy encounters. Resolves an enemy controller and game difficulty, retries initialization, then calls `OnEnemyAIReady`. Defaults to player 2. |
| `AEnemyWaveSpawner` | `Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.cpp:189–310,432–459`. Converts placed spawn locations, composition, timing, ownership and attack/patrol settings into a wave request. Supports replenishing its own wave supply and modifying intervals through linked generators. |
| `FAttackWaveRequest` | `Enemy/EnemyWaves/AttackWave.h:116–177`. Runtime description of an attack or patrol, including unit elements, movement settings, timing and repetition. This is the reusable interface for co-op scripted waves. |
| `AEnemyController::StartWaveFromRequest` | `Enemy/EnemyController/EnemyController.cpp:454–460`. Delegates to `UEnemyWaveController`, which creates the wave, schedules iterations, reserves supply and asynchronously spawns units. |
| `UEnemyWaveController` | `Enemy/EnemyWaves/EnemyWaveController.cpp:399–460,640–761,819–882,1085–1190`. Handles timing, creator destruction, supply reservation, spawn completion and formation dispatch. Spawning passes the controller's owner override. |
| Attack routes | `Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.cpp:212–233`, `EnemyWaveSpawner.cpp:459`. Supports extending authored routes toward the player HQ. Berlin uses intermediate movement and regroup points to navigate the ruins. |

### Berlin-specific forces

The assets are under `Content/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/`.

| Content | How it works |
|---|---|
| `UBerlinMissionForcesData` | `Missions/Berlin/BerlinMissionForcesData.h:15–77`. Four assets, `DA_BerlinForces_NewToRTS`, `_Normal`, `_Hard`, `_Brutal`. Contain Forge garrison, reinforcements, patrol composition and fallback settings. Ironman falls back to Brutal. |
| Initial ground patrols | **[BP]** `Mission_Berlin_Patrols`. Loads forces, adds wave supply, starts fallback monitoring and configures the three placed spawners `BerlinPatrol_Central`, `_North`, `_South`. Documented initial delay is 3 seconds. `Source/Docs/Campaign/BerlinMissionScripting.md:521–540`. |
| Reichstag training | `Missions/Berlin/Reichstag/BerlinReichstagTrainingSubsystem.cpp:35–91,158–227`. `DA_Berlin_ReichstagTraining` supplies difficulty-specific training settings. The subsystem applies them to the enemy controller, listens for completed units, accumulates a garrison and dispatches patrols or attacks. |
| Reichstag patrol routes | `BerlinReichstagTrainingSubsystem.cpp:227–311,365`, `BerlinReichstagPatrolRoute.h`. Placed patrol routes supply destinations for trained groups. Alarm changes the subsystem to attack mode and redirects existing patrols. |
| `RT_AttackWaves` | `Missions/Berlin/Reichstag/BerlinReichstagWaveData.cpp:68–106`. `DA_Berlin_ReichstagWaves` supplies a complete list per difficulty. Infinite repetition, own supply replenishment, default first delay 120 s, interval 120 s ±10%. Factory destruction stops the waves. |
| Alarm-stage activation | **[BP]** `Mission_Berlin_ResponseForce` references `StartReichstagAttacks`, `StartReichstagWaves` and `DA_Berlin_ReichstagWaves`. These waves start **after the alarm**, according to `BerlinMissionScripting.md:1114–1138`. |
| Soviet counterattack | **[BP]** `Mission_Berlin_Counterattack` uses `USovietCounterattackMission` and `DA_Berlin_ResponseForce`. `Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackMission.cpp:434–528,1160–1295`. Timed waves split between ground, aircraft delivery and cargo train. The first train coordinates with a cinematic. |
| Heavy tank battalion | `Enemy/BattalionMuster/EnemyBattalionMuster.cpp:108–182,233–265`, `EnemyBattalionMusterData.h:19–63`. `DA_Berlin_HeavyTankBattalion` defines vehicle choices, reinforcement cadence and muster size. Activated by alarm, accumulating tanks before attacking. |
| Forge station | `Missions/Berlin/ForgeStation/Mission_BerlinForgeStation.cpp:55–146`, `BerlinForgeStation.cpp:67–120`. Separate mission, station behavior and sighting logic. Its sighting trigger is distinct from the main Reichstag alarm. |

### Aircraft, strongpoints and convoys

| System | Existing implementation |
|---|---|
| Berlin air patrol field | `Enemy/AirPatrol/EnemyAirPatrolBase.cpp:96–191,212–364`. `AirPatrol_South` distributes troops across four landing pads through runtime air drops. Waits for deliveries, forms a patrol and skips subsequent flights while the previous patrol survives. |
| Air patrol data | `Enemy/AirPatrol/EnemyAirPatrolData.h:38–59,98`. `DA_Berlin_AirPatrols` contains difficulty-specific payloads. C++ defaults are 60 s initial delay and 240 s ±10% interval. Berlin documentation records 90 s initial delay **[BP]**. Alarm redirects current and future flights to attack. |
| Sturmovik sorties | `Enemy/AirSortie/EnemyRunwaySortieBase.cpp:113–152,511–531`, `EnemyRunwaySortieData.h:26–70`. `DA_Berlin_SturmovikSorties` configures aircraft counts and timing. Alarm starts runway sorties. `EnemyRunwayTakeOffCinematic.cpp:162–210` handles presentation. |
| `AEnemyStrongpoint` | `Enemy/Strongpoint/EnemyStrongpoint.cpp:133–315,367–485,525–597`. Spawns post defenders, supports trenches, work circuits, engagement/loss monitoring, reinforcements and release into direct AI control. Multiple strongpoint instances are present in Berlin. |
| `AEnemyConvoyRoute` | `Enemy/Convoy/ConvoyRouteActor/EnemyConvoyRoute.cpp:90–218,273–381,418–488`. Supports authored drive routes, difficulty-based guards, repetition, owning buildings and cargo outcomes. Generic reusable system. No placed convoy-route instance confirmed in Berlin's map strings. |
| `AEnemyAirDrop` | `Enemy/AirDrop/EnemyAirDrop.cpp:128–240,297–460,498–564`. Supports scheduled or runtime cargo/parachute drops, difficulty payloads, landing points, linked actors and delivery callbacks. Berlin's air patrol uses runtime instances. |

**Important distinction:** Berlin's air patrol pads, Sturmovik runway, counterattack landing field and skirmish AI's air drop building are four separate systems.

## 2. Detection and alarm

### How discovery actually works

| Mechanism | Evidence and behavior |
|---|---|
| Runner creation | `Enemy/Fallback/EnemyFallbackSubsystem.cpp:165–268`. Periodically checks squads of the watched owner. Defaults require at least two soldiers, 20 s after first loss, 50% casualties and distance greater than 40 m from the rally point. Settings are configurable. |
| Vehicle escorts | `EnemyFallbackSubsystem.cpp:74–94,187–219`. Watches vehicle-escorted groups. Surviving infantry can flee when their vehicles are destroyed. Patrol and air patrol systems can register these groups. |
| Runner movement | `EnemyFallbackSubsystem.cpp:268–310`. Calls the owning controller's `RetreatUnitToRallyPoint`, tracks fleeing actors and records their first flee time. |
| Runner reaches alarm | **[BP]** `Mission_Berlin_StayUndetected` handles the forecourt overlap and `RaiseAlarm`. `Missions/Berlin/Alarm/Mission_BerlinStayUndetected.cpp:86–145` records the cause before forwarding the overlap to Blueprint. |
| Stuck runner | `Mission_BerlinStayUndetected.cpp:190–252`, `.h:145–149`. A surviving fleeing unit raises the alarm after 150 s even if pathfinding prevented arrival. Calls Blueprint `RaiseAlarm`, with a native fallback. |
| Detection zones and relay | `Mission_BerlinStayUndetected.cpp:99–110`, `.h:162–167`. Both alarm sources are disabled by default. The former detection-zone actors were removed according to `BerlinMissionScripting.md:1084–1094`. |
| Aircraft detection | `Mission_BerlinStayUndetected.cpp:515–598`, `.h:225–245`. Recon and configured strike abilities aimed over the Forge crater or northern Shield base can immediately raise the alarm. This was added after the runners-only rework. |
| Pre-alarm base check | `Mission_BerlinStayUndetected.cpp:427–513`, `.h:210–219`. After 480 s of play, up to two eligible placed patrols attack-move toward the player HQ even without an alarm. |

**Finding:** Ordinary visual contact with a patrol does not inherently sound the Berlin alarm. Combat can create runners, and aircraft orders provide an independent alarm path. Skirmish perception is currently separate.

### What happens when the alarm fires

`UMission_BerlinStayUndetected::RespondToAlarm` — `Mission_BerlinStayUndetected.cpp:254–329`.

1. Guards against duplicate responses, optionally plays the cause-specific radio line and activates sirens tagged `BerlinReichstagAlarm`.
2. Starts runway sorties and heavy tank musters.
3. Sends placed patrols, air patrols and Reichstag-trained patrols toward the player HQ, or uses temporary convergence when configured.
4. **[BP]** The failed stealth stage advances the mission sequence, including the alarm cinematic and Reichstag attack-wave activation.
5. The counterattack mission separately controls its response timer, train, air and ground reinforcements.

**Co-op conflict:** Step 3 explicitly issues attack orders. Replace that behavior in the co-op implementation with the skirmish handoff. Preserve the desired alarm effects and scripted reinforcement triggers independently.

## 3. Who controls the units?

| Layer | Responsibility |
|---|---|
| Ownership | `Game/Players/RTSPlayers.h:13–28,45–71`. Neutral is 0, human is 1, AI slots are 2–4. `AEnemyController::ControlledPlayer` defaults to 2 (`EnemyController.h:556`). Mission enemies and skirmish enemies use the same ownership system. |
| Controller registry | `Utils/RTS_Statics/SubSystems/EnemyControllerSubsystem/EnemyControllerSubsystem.cpp:24–47,63–92`. One controller per AI slot. A duplicate is rejected and the original stays registered. Generic lookup prefers slot 2. |
| Formation control | `Enemy/EnemyController/EnemyFormationController/EnemyFormationController.cpp:2566–2643`. Maintains grouped movement. When a formation reaches its final destination, eligible survivors are registered as idle direct-control units. |
| Direct control | `Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.cpp:515–550`. Registration checks command support, ownership and exclusions such as harvesters, then uses the strategic AI blackboard. |
| Release to direct control | `EnemyDirectControlComponent_DamagedVehicleRetreat.cpp:608–616`. `ReleaseUnitToDirectControl` calls `RegisterDirectControlUnit`. This returns a unit to the same controller's available army. It does not change player ownership. |
| External release | `Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.cpp:555–617,665–680`. `ReleaseLivingUnitsForExternalControl()` removes living non-fleeing units from formations and direct control, returning them to the caller. Released survivors remain counted by the spawner. |
| Skirmish adoption | `Enemy/Skirmish/SkirmishUnitOrders.cpp:248–310,367–388`. Skirmish selects registered, available, attack-capable units belonging to its player, taking them out of the pool when issuing orders. |
| Unit readiness | `Enemy/StrategicAI/Component/EnemyStrategicAIComponent.cpp:201–223,1634–1653`. `RegisterDroppedUnitWithBlackboardWhenReady` provides a registration path for units whose initialization is incomplete. |

**Can skirmish adopt patrols? Yes, through existing registration primitives.** A complete Berlin handoff coordinator is missing.

Recommended handoff order:

1. Stop further Berlin patrol orders and prevent duplicate dispatch.
2. Collect surviving ground patrols using the existing external-release function.
3. Add equivalent release functions for landed air patrols and Reichstag-trained groups.
4. Exclude dead, fleeing and otherwise reserved units. Remove old formations and obsolete orders.
5. Register eligible actors once with the skirmish controller, retaining their original Soviet ownership.
6. Apply the same policy to future air deliveries and other reinforcements selected for adoption.

**Two independent controllers for the same Soviet slot are incompatible.** Even bypassing registration would leave competing blackboards, training settings, orders and resource accounting. Use one controller with multiple coordinated sources of units.

## 4. What the skirmish AI provides

All references in this section are under `Enemy/Skirmish/` unless specified.

| Component | Existing behavior |
|---|---|
| `ASkirmishEnemyController` | `SkirmishEnemyController.cpp:42–74,201–230`. Extends the mission enemy controller, creates the skirmish components and disables the mission stochastic direct-control tree. Retains the strategic training machinery. |
| Construction and economy | `SkirmishConstructionComponent.cpp:363–380,1770–1847,1963–2106,2392–2460`. Surveys resources and existing buildings, builds and expands using building points, chooses sites, reserves placement space and handles failed construction. |
| Training | `SkirmishEnemyController.cpp:97–165,338–400`. Applies roster, personality and training preferences. Strategic training and building trainers remain central. Berlin's `ApplyMissionTraining` would overwrite part of this configuration. |
| Scouting and attack | `SkirmishScoutingComponent.cpp:376–467,573–664,985–1048`. Updates every four seconds, observes structures, dispatches scouts, search patrols, attacks, split attacks and raids. |
| Reaction and defense | `SkirmishBaseDefenseComponent.cpp:147–261,327`. Responds to nearby hostile forces and periodically holds units home. `SkirmishDefenseLineComponent.cpp:277,1194` plans defenses. Walls, trenches, mortar and harvester escorts have additional components. |
| Perception | `Perception/SkirmishPerceptionComponent.cpp:146,392–447,556`. Tracks hostile activity, including aircraft and barrage evidence. Influences construction and training decisions. Some observations support multiple hostile owners already. |
| Supply capture | `SkirmishSupplyCaptureComponent.h:77`, `SkirmishEnemyController.cpp:51–54`. Can assign an available unit to capture supply points. This requires an explicit pre-alarm policy for Berlin. |
| Personalities | `SkirmishPersonality.h:10–26`, `SkirmishPersonalitySettings.h:20–71,141–170`. Balanced, Aggressive, Defensive, Steamroller. Separate build focuses include InfantryAndArmoredCars, TankLover, HeavyTankRoller and Turtle. Weighted personality variants have additional attack settings. |
| Difficulty | `Difficulty/SkirmishDifficultyBonusSettings.h:30–50`, `SkirmishDifficultyBonusComponent.cpp:147–222`. Controls economic advantages, training, attack tempo and starting veterancy. Promotion scans eligible AI units, so scripted reinforcements may also benefit. |
| Global abilities | `Abilities/SkirmishAbilityLoadoutComponent.cpp:81,447`, `SkirmishEnemyController.cpp:76–95`. Soviet loadouts filter available abilities and evaluate targets. Offensive abilities need a separate pre-alarm restriction. |
| Air drop field | `AirDropField/AirDropFieldComponent.cpp:101–170,244–334,357`. Runs on a standing AI-owned building expansion, selects difficulty packages and schedules deliveries. Independent of Berlin's air patrol base. |

### Startup and map requirements

- `Skirmish/SkirmishLauncher.cpp:21–70` loads `DA_SkirmishMaps`, validates the lobby setup, stores it in the game instance and opens faction selection.
- `Skirmish/SkirmishMatchSubsystem.cpp:99–122,193–220,224–300` resolves teams and authored start positions, moves the human start and replaces placed skirmish controllers with configured instances.
- `SkirmishEnemyController.cpp:426–451` configures player and director before BeginPlay. `:517–546,628` spawns the Soviet HQ and starting force **only when a skirmish match is registered**.
- `SkirmishScoutingComponent.cpp:985–1002` also requires a registered match for lobby start-location search. Dropping a controller into Berlin alone is insufficient.
- Provide a co-op map definition with three starts, valid AI anchor/yaw, HQ deployment space, accessible metal and Radixite fields, clear construction footprints and navigable vehicle exits.
- `SkirmishConstructionComponent.cpp:143–180,2460–2514`, `SkirmishSiteChecks.h:11–77` cover building footprints, concrete plateau variants, clearance and routes. Validate Berlin's dense ruins against these checks.
- `Walls/SkirmishWallComponent.cpp:2051–2075,2162–2174` derives playable bounds from the fog-of-war map. Validate those bounds and avoid placing the base against unusable terrain.

### Can it be passive?

**No complete passive mode was found.** Defensive personality and Turtle build focus still allow offensive behavior.

`SkirmishScoutingComponent.cpp:429–467` continues staged attacks and existing wave maintenance before its temporary defense hold. The hold alone cannot guarantee stealth. Add an explicit co-op phase checked by scouting, raids, search patrols, offensive abilities, supply capture, expansion and any independent long-range attacks. Keep construction, training, perception and local defense running.

## 5. Assessment of the three options

| Option | Existing support | Required additions and risks |
|---|---|---|
| **A. Start skirmish on detection** | Controller configuration, starting force and unit registration already exist. | Requires late startup, controller replacement or prior mission-controller release, rebuilding registrations and reconciling existing trainers. Risk of an abrupt HQ/army appearance, lost controller references and a weak initial response. |
| **B. Full skirmish alongside Berlin encounters** | A skirmish controller inherits wave spawning, formations and training. Scripted actors can use it from map start. | Simplest mechanically with a shared controller. Scouts, raids, supply capture and abilities can discover or attack players immediately. Berlin stealth loses purpose. Separate controllers cannot share the same slot. |
| **C. Build and defend until alarm** | Uses existing construction, economy, perception, defense, placement actors and available-unit registration. | Requires an explicit phase switch, exclusion of scripted patrols from autonomous orders and a handoff for each patrol source. Long stealth periods can produce excessive stockpiles. **Best fit.** |

For C, use a host-owned co-op coordinator with `Undetected → AlarmRaised → ActiveWar`. Make the transition idempotent and include the phase in reconnect state. Avoid running the original Reichstag training subsystem alongside autonomous skirmish training.

## 6. Highest-priority two-human assumptions

| File and line | Problem |
|---|---|
| `Game/Players/RTSPlayers.h:15–26,59–71` | Human identity is still hard-coded to player 1. Player 2 is classified as AI by these helpers. Preserve collision-side semantics separately from human identity. |
| `Skirmish/SkirmishSetupTypes.cpp:61–78,117–135` | Explicitly rejects anything other than one human and assigns AI slots beginning at 2. Requires a co-op resolver. |
| `Skirmish/SkirmishMatchSubsystem.cpp:193–220` | Moves one human start. Co-op needs two individually assigned starts and cameras. |
| `Utils/RTS_Statics/RTS_Statics.cpp:71–87` | `GetRTSController` returns the world's first player controller. On the host, calls using this cannot represent both humans. |
| `Missions/Berlin/Alarm/Mission_BerlinStayUndetected.cpp:31,331–365,397–401,522–537` | Player 1 unit searches, one HQ and one ability manager. Guest actions and nearby guest units can be missed. |
| `Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.cpp:29,212–233` | HQ lookup uses first controller and a literal human owner of 1. Affects scripted attack destinations. |
| `Enemy/AirSortie/EnemyRunwaySortieBase.cpp:511–531` | Targets one HQ and player 1's squads and tanks. |
| `Missions/Berlin/Reichstag/BerlinReichstagTrainingSubsystem.cpp:44` | Explicitly selects AI player 2. Dangerous if the guest occupies slot 2. |
| `Enemy/Fallback/EnemyFallbackSubsystem.h:26` and `Enemy/MissionPlacement/EnemyPlacementActor.h:45` | Defaults to slot 2. Reassign copied placements and fallback settings to the actual Soviet slot. |
| `Enemy/Skirmish/Perception/SkirmishPerceptionComponent.cpp:392–447` | Ability evidence listens to one human and attributes strikes to player 1. |
| `Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackMission.cpp:613–616,1721,1795` | One HQ, explicit owner 1 tank check and one resource manager. |
| `Missions/MissionManager/MissionManager.cpp:1715`, `Missions/MissionMarker/MissionMarker.cpp:58,110` | Literal `GetPlayerTanks(1)` and `GetPlayerController(...,0)` assumptions. |
| `Enemy/Skirmish/SkirmishScoutingComponent.cpp:376–390` | Starts a local timer without the explicit connected-client guard seen in construction and perception. Ensure only the host creates and runs authoritative AI. |

**Good news:** `SkirmishScoutingComponent.cpp:1167`, `SkirmishBaseDefenseComponent.cpp:192` and `SkirmishUnitOrders.cpp:248–263` already support owner-aware selection. Extend these patterns using hostile masks and a resolved human roster.

Recommended ownership is **host 1 + guest 2 allied, Soviet AI 3**. Explicitly configure controller, buildings, existing units, placement actors, fallback and ability ownership before gameplay begins.

## 7. Separate co-op waves and +40% difficulty

| Data | Scaling considerations |
|---|---|
| `EnemyWaveSpawnerTypes.h:31–69,91–104` | Entries contain `UnitOptions`, integer `Count` and `SpawnPointIndex`. Generic lists accumulate Base + Normal + Hard + Brutal extras. Timing is independently configurable. |
| `BerlinReichstagWaveData.h:19–57`, `.cpp:89–103` | Complete per-difficulty arrays become `BaseUnits`. Scale each resolved list independently. |
| `EnemyAirDrop.h:59–70`, `EnemyAirPatrolData.h:38–59` | Payload entries have counts and options. Preserve pad capacity, flight spacing and the previous-patrol survival rule. |
| `SovietCounterattackSettings.h:28–54` | Random first-wave minimum/maximum plus units added per subsequent wave. Scale the resulting wave budget, preserving its progression. |
| `EnemyBattalionMusterData.h:19–28` | Separate maximum muster size and reinforcement interval. Requires an explicit decision about inclusion. |
| Veterancy | `SkirmishDifficultyBonusSettings.h:48–50`. Separate from wave entry counts. Avoid accidentally combining +40% units with another unplanned veterancy increase. |

**Recommended generation:** Duplicate enemy force assets into a dedicated `Blueprints/Missions/COOP/Berlin/DataAssets/` folder using an editor-only generation utility. Read originals, write new packages, redirect only co-op references, and retain a reproducible manifest.

Calculate `round(original total × 1.4)` for each composition, distributing extra units proportionally using largest remainders. Preserve unit options, original minimum representation, routes and timing. Validate deployment capacity and supply.

Example using documented Reichstag defaults (`BerlinMissionScripting.md:1138–1148`):

| Difficulty | Original | Co-op target |
|---|---:|---:|
| NewToRTS | 11 | 15 |
| Normal | 10 | 14 |
| Hard | 10 | 14 |
| Brutal / Ironman | 14 | 20 |

These are documented starting compositions. Actual binary asset values require editor validation.

## 8. Open questions for the owner

| Decision | Concrete options | Recommendation |
|---|---|---|
| AI activation | A. Late start · B. Full parallel AI · C. Restricted buildup | **C** |
| Discovery | Runners only · Current Berlin runners + aircraft · Any sighting · Sustained sighting | **Current Berlin**, including stuck-runner timeout. |
| Eight-minute HQ check | Keep · Remove · Delay · Trigger only after combat | **Remove** for a genuinely passive pre-alarm phase. |
| Pre-alarm freedom | Build only · Build/train/local defense · Allow expansion · Allow scouts too | **Build, train and defend locally.** Keep authored patrols. |
| Soviet base | Existing Reichstag buildings · New independent HQ · Integrated HQ beside Reichstag · Separate allied AI faction | **Integrated HQ** with adequate construction space and one economy. |
| Patrol takeover | Ground only · Ground + air · All patrols and trained groups · All scripted forces | **All patrols and trained groups.** Keep dedicated attack waves scripted initially. |
| Reinforcements after alarm | Scripts only · AI production only · Both unrestricted · Both with shared pressure limits | **Both with limits** to prevent uncontrolled stacking. |
| Long stealth periods | Unlimited buildup · Army cap · Resource cap · Delayed training | **Pre-alarm army cap**, released gradually after alarm. |
| +40% meaning | Unit counts · Frequency · Health/damage · Veterancy · Weighted combat value | **Unit counts**, unchanged timing and stats. |
| Scaling coverage | Reichstag only · All attack waves · Waves + patrols + air drops · Every enemy including garrisons | **Waves + patrols + air drops.** Tune garrisons and aircraft separately. |
| Target selection | Host HQ · Nearest human · Alternate players · Threat-weighted with split attacks | **Threat-weighted**, considering both humans and discovered targets. |
| Lobby AI settings | Host decides · Both vote · Random from selections · Separate AI per human | **One shared AI configuration**, host decides with both players seeing it. |
| Supply point competition | AI never captures · After alarm only · Always available · Scripted counterattacks | **After alarm only.** Keep shared human truck rewards independent of mission objectives. |
| Victory condition | Destroy Reichstag · Eliminate AI HQ · Destroy both · Survive timed assault | **Destroy Reichstag and AI HQ**, with explicit handling of pre-alarm destruction. |

## 9. Implementation boundary

Create `Maps/COOP/Coop_Berlin` and a dedicated co-op scenario coordinator. Reuse the generic C++ systems and independently duplicated assets. Do not edit the single-player mission Blueprints.

**[BP] Final verification required:** copied map controller and building ownership, patrol initialization, alarm overlap filtering, mission-stage dependencies, cinematic callbacks, actual wave values, linked factories and existing trainer configuration.

The highest-risk integration is **one army receiving orders from multiple systems**. Establish one authoritative Soviet controller, one training economy and explicit rules for when scripted units become available to autonomous AI.