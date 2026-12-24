# Co-op Berlin — mission system, cinematics, supply point and map

**Investigation date:** 18 December 2026  
**Scope:** Read-only inspection of C++, project documentation, memory notes, asset filenames and binary strings. No edits, Unreal, builds or Git writes.  
**Notation:** C++ paths are relative to `Source/RTS_Survival/`. `[BP]` means Blueprint graph or instance settings require editor verification. Binary strings establish references and parent classes, not graph execution.

## 1. Executive conclusion

**Recommend A + D:** host-only mission execution, a small replicated mission state, and dedicated co-op mission Blueprints inheriting reusable C++ classes. Keep all existing single-player assets unchanged.

The existing system provides most of the mission authoring and presentation functionality. Its main obstacles are the coupling of gameplay to local UI, hardcoded player 1 assumptions, and direct patrol orders that conflict with the proposed AI handover.

There is also a significant map-management issue. The entire `Maps/COOP/` directory is Git-ignored, including any data assets subsequently placed inside it.

## 2. Existing mission system

| Component | Implementation and implications |
|---|---|
| `AMissionManager` | `Missions/MissionManager/MissionManager.h:227,388–392`. A placed actor with an editable, instanced `TArray<UMissionBase*> Missions` and mission starting resources. `BP_MissionManager` exists at `Blueprints/Missions/BP_MissionManager.uasset`. |
| Mission startup | `MissionManager.cpp:1196–1219,1852–1872`. Initializes controller, scheduler, triggers, difficulty, fog, safety nets, ambience and division entries. Activates configured missions and empties `Missions[]`. **Requires a valid mission widget manager before activation.** |
| `UMissionBase` | `Missions/MissionClasses/MissionBase/MissionBase.h:262`, `.cpp:85–159,3784–3787`. Instanced UObject representing a stage. Supports activation, completion, failure, triggers, follow-up stages and Blueprint events. No built-in mission replication. |
| Triggers | `MissionManager.cpp:739–810,1408–1417`; `Missions/MissionTrigger/MissionTrigger.cpp:15`. Manager checks eligible triggers and provides sphere/rectangle trigger areas. `MissionBase.cpp:488–490` forwards overlaps to Blueprint. Both humans must qualify for relevant triggers. |
| Callbacks | `MissionBase.cpp:576–598`; `MissionManager.cpp:582–622`; `MissionManager/MissionScheduler/MissionScheduler.cpp:19–24,124`. `ScheduleSingleCallback` delegates timed work to a world-timer scheduler. Ended missions with pending callbacks are retained. Run these once on the host. |
| Objective plates | `MissionManager.cpp:408–422`; `MissionBase/MissionBaseBuilding.cpp:62–83`. Stages request pooled `UW_Mission` widgets, maintain title/description state and can release/reacquire plates. These are local UMG operations. |
| Portraits and subtitles | `MissionBase.cpp:990–999,1129–1131`; `Player/PortraitManager/PortraitManager.cpp:31,159,282–287`. Local portrait queue, voice playback and subtitle widgets. Cinematic takeover can stop current playback. Briefing order, lines and delays are `[BP]`. |
| Starting resources | `MissionManager.h:59–86,392`; `Player/CPPController.cpp:10092–10134`; `Player/StartGameProfileManager/PlayerProfileLoader.cpp:127`. Mission bonuses cover Radixite, metal, vehicle parts and optional HQ storage fill, overriding profile resource cards. Apply separately to each human. |
| Arrival force | `Missions/ArrivalForce/MissionArrivalForceSubsystem.cpp:29,74–112,251–254`. Uses an existing HQ or spawns one, then deploys faction-specific columns. **Hardcodes human owner 1.** Berlin's Arrival Blueprint references `DA_Berlin_ArrivalForce`. |
| Division entry | `Missions/DivisionEntry/MissionDivisionEntryDirector.cpp:56–58,157–169,235–254,332`. Schedules enemy division arrivals using world time, enemy army spawners and combat pings. Separate from the player's opening force. Co-op must explicitly configure or disable campaign-dependent entries. |
| HQ survival | `Missions/MissionClasses/DontLoseHQMission/DontLoseHQMission.cpp:65–81`. Finds and monitors one player HQ. Cannot directly express two-player defeat rules. |

### Berlin mission Blueprint inventory

Verified **17** `Mission_Berlin_*` assets under `Content/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/`. All 17 names also occur in `Ger_Berlin.umap`.

| Native parent verified from asset metadata | Blueprint suffixes after `Mission_Berlin_` |
|---|---|
| `UMissionBase` | Arrival, CellarPeople, DemeterPod, FieldHospital, HoldRelay, Ju52Crash, Patrols, RaidReichstag, RailYard, ReachLeitturm, ResponseForce, StopRunners, SupplyPoint |
| `UMission_BerlinStayUndetected` | StayUndetected |
| `UMission_BerlinForgeStation` | ForgeStation |
| `USovietCounterattackMission` | Counterattack |
| `UDontLoseHQMission` | KeepHQ |

`Missions/Berlin/Alarm/Mission_BerlinStayUndetected.cpp`, `Missions/Berlin/ForgeStation/Mission_BerlinForgeStation.cpp` and `Missions/MissionClasses/SovietCounterattackMission/` contain substantial reusable native gameplay. Stage wiring, objectives, references and sequencing remain `[BP]`.

### Single-player assumptions and direct conflicts

- `Utils/RTS_Statics/RTS_Statics.cpp:71–77,480–484` resolves the first controller or controller index 0. `Game/Players/RTSPlayerStates.h:25–40` already offers owner-specific controller and resource-manager lookup.
- `MissionBase/MissionCameraTour.cpp:14,70` reveals fog for player 1. `Mission_BerlinStayUndetected.cpp:31,397–401,523–537` queries player 1 units and a single controller's ability manager.
- `MissionManager.cpp:2488` already suppresses one enemy-destruction callback on network clients. This is a useful precedent, but the main mission startup path lacks equivalent comprehensive authority separation.
- **Pre-alarm conflict:** `Mission_BerlinStayUndetected.h:208–215` defaults `bPatrolsCheckPlayerBase=true` at **480 seconds**. `.cpp:430–500` sends patrols toward the HQ even without detection. Disable this in co-op.
- **Post-alarm conflict:** `.cpp:271–286,315–327` starts sorties/musters and either redirects patrols to attack or converges them. Replace the patrol-order branch with an explicit AI handover. Simply turning off `bPatrolsStayOnAttack` still issues orders.
- The alarm's detection-zone and relay-bunker switches are checked at `.cpp:99–109`. Berlin documentation §17 describes runner-based detection. Confirm current trigger settings `[BP]` and accept sightings of either human.

## 3. Co-op mission architecture

| Option | Existing support, obstacles and single-player impact | Size |
|---|---|---|
| **A. Host missions + replicated presentation state** | Reuse manager, scheduler, triggers and native stages. Separate mission activation from local widget availability. Publish objectives, timers, outcomes, briefing and cinematic state. Existing single-player BPs can remain untouched. | Medium–large |
| **B. Independent co-op mission system** | New manager, stage classes, triggers and presentation bridge. Strong isolation, but duplicates existing progression, scheduling and authoring functionality. Single-player remains untouched. | Very large |
| **C. Replicate `UMissionBase` instances** | The stages are instanced UObjects with controller, widget, delegate, timer and actor references. Requires networking support, identity, lifecycle and selective state serialization. Replication alone cannot safely reproduce Blueprint side effects. | Very large |
| **D. Dedicated co-op Blueprint copies/subclasses** | Duplicate selected stages into a COOP folder or inherit shared native parents. Replace references, player assumptions and outcomes. Preserves single-player assets. Requires A or another synchronization mechanism. | Medium content work, plus networking |

**Recommended implementation**

1. Place a dedicated `BP_CoopMissionManager` in the copied map. Run mission gameplay exclusively on the listen host after synchronized readiness.
2. Use dedicated co-op stages with stable IDs. Do not execute single-player mission graphs on the guest. Check exact-class dependencies because `MissionBase.cpp:183–199` queries exact mission classes.
3. Maintain authoritative objective ID, status, ordering, title/description, progress, deadline, markers, alarm state, cinematic ID/time, vote mask and final result.
4. Build each machine's plates, portraits, subtitles, camera and audio locally from that state. Send authored cue IDs and parameters where possible.
5. `Game/Net/State/RTSNetStateChannel.h:115–119,375–378,433` provides reliable world messages. `RTSNetWorldRecords.h:7–23` currently has no mission record kind. Add versioned mission snapshots/deltas and reconnect restoration.
6. `RTSNetStateChannel.h:203–208,285–289` and `Game/Net/Events/RTSNetEventTypes.h:31` provide the event stream for transient presentation. Use reliable state for anything whose loss would block progression.
7. Follow `Source/Docs/Multiplayer/SyncStart_Reconnect_M3_Multiplayer.md:10–22` for the designed readiness barrier and reconnect snapshot. Include mission state and current cinematic position in that protocol.

## 4. Cinematics

| Cinematic | Existing implementation |
|---|---|
| **Berlin intro** | `Mission_Berlin_Arrival` `[BP]` references `ShowLocationIntro`, `PlayCameraTour`, arrival force and completion callbacks. `Source/Docs/Campaign/BerlinMissionScripting.md:313–318,994–995` describes location intro, crater briefing, 37-second wait, Zoo/Leitturm tour of 7 + 11 seconds, then stay-quiet briefing. HQ deployment occurs during the opening. |
| **Reichstag alarm** | `Mission_Berlin_ResponseForce` `[BP]` references `PlayCameraTour` and `DA_Berlin_ReichstagWaves`. BerlinMissionScripting.md:1116–1124 documents attack activation followed by a skippable two-shot tour, 6.5 + 5 seconds, Soviet portrait, siren and subsequent stage callbacks. |
| **Sturmovik** | `Enemy/AirSortie/EnemyRunwayTakeOffCinematic.cpp:207–264,268–326`. `UEnemyRunwayTakeOffCinematic` creates a Level Sequence player and procedural camera following the real aircraft. `DA_Berlin_SturmovikSorties` references `LS_Berlin_SturmovikTakeOff`. Documentation:1452–1465 specifies first sortie, 60 m runway remaining, nine seconds. A busy screen can currently drop the shot. |

The intro and Reichstag use native camera sessions with Blueprint-authored shots. The Sturmovik sequence supplies the playback clock while C++ computes camera movement. Documented durations require `[BP]`/asset verification.

### Hold Space and simulation behaviour

- `GameUI/HoldToConfirm/W_HoldToSkip.h:29–32,88–97`, `.cpp:60,141–164,287–289`. `UW_HoldToSkip` uses a Slate input preprocessor, a **1.0-second default hold**, progress display and completion event.
- `MissionBase/MissionCameraTourSession.cpp:36,301–320,497–510,527–538`. Optional skip widget at **Z-order 8**, above the cinema bars and voice strip. Completion stops tour audio and advances to the return phase. Matches `camera-tour-skip-zorder.md`.
- `MissionBase/MissionCinematicTakeOverSession.cpp:17,124–154,215–222`. Sequence takeover has a separate skip handler, Z-order **0**, and UI-only input mode. Both skip paths need co-op support.
- `MissionBase/MissionLocationIntroSession.cpp:143–161,274` uses real time and takeover. No equivalent hold widget was found in that session. The entire opening is not automatically one skippable operation.
- `Player/CPPController.cpp:1288–1315,8445–8454`. Takeover hides HUD, locks camera movement, suppresses ordinary voices/shake, disables unit optimization and blocks normal pause requests. A camera tour retains its existing input mode.
- **Simulation continues during these takeover paths.** Tours use real time; the aircraft camera uses world time. The separate Soviet counterattack cinematic can change global dilation (`SovietCounterattackMission.cpp:2158–2162,2373–2375`). Verify additional `[BP]` pause/dilation nodes.

### Required co-op changes

Host announces a cinematic instance ID, synchronized start time, shot settings, target references and expected end. Both machines independently perform takeover, fog reveal, sound, subtitles and camera restoration. Suppress gameplay commands on both machines during takeover.

Each successful one-second hold sends one reliable vote to the host. Host validates the player and current instance, records the vote and publishes **1/2** or **2/2**. Neither machine exits early. On unanimity, host announces the shared finish and executes progression once. Natural completion clears votes.

For Sturmovik, coordinate screen availability and aircraft identity before the shot. A guest without an executing mission needs a presentation-only takeover path because the current implementation explicitly requires an active `UMissionBase`.

## 5. Supply point

| Component | Existing behaviour |
|---|---|
| `ASupplyPoint` | `SupplyPoints/SupplyPoint.cpp:61–69,101–120,229–246,324–381`. Registers independently, checks capture every 0.25 seconds on the host and detects squads/eligible vehicles. Different owner IDs contest the point, including two allies. Player 1 is specially classified. |
| Ownership | `SupplyPoint.cpp:423–441`. `ForceCaptureByPlayer` changes ownership and records it for network clients through `NoteMapActorOwner`. Existing networking is reusable. |
| `USupplyPointSubsystem` | `SupplyPointSubsystem.cpp:134–172,205–239,242–275`. Maintains one truck per point, recalls it on ownership change and dispatches a replacement from the owner's base. Player 1 receives faction-specific trucks; other owners use enemy settings. |
| Delivery | `SupplyPointSubsystem.cpp:328–379`; `SupplyPoint.cpp:614–627,715`; `SupplyTruckComponent.cpp:341`. Single parking bay, exact-owner checks, player-one HQ fallback and player-one cargo credit. Owner-specific resource-manager lookup already exists. |
| Supply mission | `Mission_Berlin_SupplyPoint` `[BP]`; BerlinMissionScripting.md:734–753. Optional objective, tutorial tour, capture polling and three Sd.Kfz. 221 reward vehicles by air. **This mission is separate from the truck economy.** |
| Enemy retake | `Enemy/SupplyPointResponse/EnemySupplyPointResponse.cpp:121–141,280`; BerlinMissionScripting.md:1425–1435. `SPR_Crane` independently redirects a patrol on first player capture. It currently recognizes player 1 and can interfere with patrol handover. |

**Required:** remove the SupplyPoint stage from the co-op manager and all activation/completion dependencies `[BP]`. Keep `SupplyPoint_Crane`, `BP_SupplyPoint_TowerCrane`, its flag, crane, capture settings and supply subsystem.

Implement team-aware capture, one run per `(point, human owner)`, separate HQ/faction/resource lookup, allied truck permission and a fair single-bay queue. Recall both trucks on loss and replicate their normal movement/loading states. Review minimap icons, announcements and the independent retake actor.

## 6. Map duplication and second start

- **Source:** `Content/RTS_Survival/Maps/GerMissions/Ger_Berlin.umap`, **82,016,290 bytes**. `git ls-files -v` returned `S`, confirming skip-worktree.
- **Target:** `Content/RTS_Survival/Maps/COOP/Coop_Berlin.umap`. No existing copy found. `.gitignore:61–62` excludes the entire COOP folder.
- **World structure:** no Berlin entries under `Content/__ExternalActors__/` or `Content/__ExternalObjects__/`. No World Partition, streaming-level, level-instance or HLOD names found in the map search. Evidence indicates a conventional self-contained level. Confirm World Settings and Levels in editor.
- **Duplicate through Unreal Editor** when implementation is authorized. Verify world/package references, Level Blueprint `[BP]`, GameMode, manager, actor bindings, navigation bounds, all agent meshes, lighting/build data and any actual HLODs. Preserve the source map.
- The map contains `BP_MissionManager_C_1`, all 17 stage names, difficulty force assets, AirPatrols, HeavyTankBattalion and SturmovikSorties. Other assets are referenced through stage Blueprints. Replacing only the placed manager is insufficient.
- Current Berlin tuning folder is `Blueprints/Missions/GerCampaign/Berlin/DataAssets/`, an explicit exception in `map-data-assets-folder.md`. Duplicate `DA_BerlinForces_{NewToRTS,Normal,Hard,Brutal}`, AirPatrols, HeavyTankBattalion, ReichstagTraining, ReichstagWaves, ResponseForce, SturmovikSorties and ArrivalForce as applicable.
- **Do not increase ArrivalForce by 40%.** Apply enemy tuning independently at every difficulty. Audit nested wave references and avoid compounded scaling.

### Physical layout

| Feature | Location and evidence |
|---|---|
| Player/HQ | `(13542, 44444)`, yaw −90°. `BerlinMissionScripting.md:994–995`; `Source/Tools/BerlinMap/berlin_map_build.py:230–237`. Map contains `RTS_PLayerStart_C_1` and `PlayerStart_0`. `(13900,43300)` is a historical navigation-test approximation. |
| Radixite | Crater `(17300,47300)`, `RES_Start_Radixite_*`, `RES_Start_CraterDecal_*`, `CRATER_Rim`. `BerlinMap.md:225–240,253–268`. Recorded initial field approximately 4,635 Radixite; construction can reroll individual crystals. |
| Metal | Depot X 10700–14800, Y 47000–49100. Recorded approximately 8,975 metal. Stock resource Blueprints, `RES_Start_*`. |
| Ruins/bunkers | `RUIN_B*`, `RUIN_E*`, `BP_BerlinRuin_*`, `BP_CaptureGerBunker_Flak88` and `BP_CaptureGerBunker_Flakvierling*`. Documented Flak 88 at `(7918,40074)` (`BerlinMissionScripting.md:989–991`). Exact left-side selection requires editor inspection. |
| Arrival lanes | Latest documented entries `(17300,49600)`, `(19400,49500)`, `(15200,49500)` behind the crater. Formation front Y 41494. `BerlinMissionScripting.md:1363–1378`. These supersede older three-direction arrival notes. |

Expand the left side in the duplicate only. Remove selected ruin actors and associated footprint/blocking debris, relocate bunkers, add the second crater and validate both HQ deployment footprints, truck routes, harvest slots and six potential arrival columns.

`Game/Players/RTSPlayers.h:15–28,48–79,213–222` supports four owners and teams, but identifies only owner 1 as human and treats 2+ as AI in several helpers. Use explicit human roles, allied team assignment, a separate enemy owner and audit collision sides. Add owner-specific start transforms, camera starts, HQs and opening forces. A second ordinary `PlayerStart` alone cannot provide this.

## 7. Lobby map registration

`Skirmish/SkirmishLauncher.cpp:21,74–90` loads `/Game/RTS_Survival/Skirmish/DA_SkirmishMaps` and lists valid definitions with at least two starts. `SkirmishMapDefinition.h:35–60,77` stores preview, bounds and positions.

The catalog currently references Domruine and Wrack. Greenhouse is deliberately hidden according to `sk-greenhouse.md:54`. Preserve explicit catalog membership and hidden-map decisions.

`Skirmish/SkirmishSetupTypes.cpp:59–81` requires exactly one human and at least one AI. Add a dedicated `DA_CoopMaps` catalog, co-op setup validation and a Berlin definition with two human starts and authored enemy configuration. Reuse preview rendering and map selection where practical.

## 8. Open questions for the owner

The **bold option** in each row is my recommendation. Existing requirements, including unanimous skipping and untouched single-player missions, remain fixed.

| Decision | Concrete options |
|---|---|
| 1. Mission architecture | **A + D, host stages and dedicated co-op BPs** / B, independent system / C, replicated mission objects / A with completely native co-op stages. |
| 2. Which missions survive? | **Core objectives plus compatible optional missions** / core objectives only / all except SupplyPoint / sandbox with alarm and cinematics only. |
| 3. Victory condition | **Preserve Berlin's main objective chain** / destroy Reichstag and production / eliminate all enemy forces / survive a timed final assault. |
| 4. HQ defeat | Both HQs must survive / **lose when both HQs are destroyed** (replaced 2026-12-22: lose when either HQ is destroyed) / rebuild destroyed HQs within a grace period / surviving player can revive partner. |
| 5. Starting armies | **Full faction-specific arrival force per human** / split existing force / 75% force each / predefined complementary armies. |
| 6. Starting economy | **Full independent starting resources and one crater each** / split existing starting resources / common resource pool / asymmetric specialist economies. |
| 7. Pre-alarm behaviour | **Patrol routes only, disable timed HQ check** / allow defensive responses away from bases / passive AI preparation behind a strict aggression gate. |
| 8. Patrol handover | **Transfer surviving ground patrols to skirmish AI, retain specialized aircraft logic** / transfer all patrols including aircraft / transfer only idle patrols / transfer after the alarm cinematic. |
| 9. Meaning of +40% | **Increase enemy combat-value budget 40% per difficulty** / increase unit counts 40% / increase spawn frequency 40% / distribute increase across quantity and frequency. |
| 10. Cinematic simulation | **Continue simulation with synchronized takeover** / pause intro only / suspend combat orders during all tours / synchronized slow motion. Live aircraft movement constrains pausing. |
| 11. Intro skip scope | **One unanimous vote for the complete opening presentation** / separately vote for each section / only skip Zoo tour. Preserve mandatory gameplay initialization in every case. |
| 12. Vote semantics | **Two independent completed one-second holds, remembered until sequence end** / simultaneous holds / second vote required within five seconds. |
| 13. Disconnect during cinematic | **Freeze votes and presentation pending reconnect** / restart cinematic after reconnect / resume at host position / allow remaining player to skip after timeout. |
| 14. Supply throughput | **One full truck per player, alternating at the existing bay** / two independent loading bays / two trucks splitting original cargo / two trucks with doubled loading speed. |
| 15. Supply retake | **Allow local retake before alarm, hand control to AI afterward** / disable retake until alarm / retain scripted response permanently / disable scripted retake entirely. |
| 16. Co-op asset storage | **Tracked `Blueprints/Missions/COOP/Coop_Berlin/DataAssets/`, following Berlin's exception** / ignore map file only and track adjacent assets / keep entire folder ignored and distribute separately. |
| 17. Map distribution | **Versioned external map package with checksum verification** / Git LFS / manual identical copies / packaged LAN build distributed to both players. |

**Highest-priority decisions before implementation:** architecture, retained objectives, HQ defeat rules, pre-alarm restrictions, definition of +40%, and supply throughput. These determine the mission data model and prevent costly Blueprint rewiring later.