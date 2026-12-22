# Co-op match layer | Coop_Berlin

This is the implementation plan after M3. The listen host simulates Berlin once.
Two local presenters read the same mission facts. Only the host can end play.

Use [owner decisions and answers](Coop_Design_Decisions_Multiplayer.md) over the investigations.
Use [the numbers proposal](Coop_Numbers_Proposal_Multiplayer.md) sections 1–4 as first-test tuning.
Use [M3](M3_Design_Multiplayer.md) S4–S8 as contracts until integration passes.
Paths below start in Source/RTS_Survival unless marked Source or Content.
Line numbers refer to the inspected sources. Asset values and graphs need editor verification.
Names prefixed Coop below are proposed unless identified as existing.

| Package | Deliverable | Person-days including tests |
|---|---|---:|
| P1 | Mission host, 16 stages, copies and presentation records | 24–34 |
| P2 | Soviet controller, discovery, transfer and attack limits | 30–42 |
| P3 | Combat value, generator and generated encounter data | 13–19 |
| P4 | Starts, supply and synchronized cameras | 24–34 |
| P5 | Map contract, level, validation and distribution | 9–14 |
| Integration | Shared hooks, compatibility, drives and regressions | 10–15 |

## Common boundary

| Decision | Why | Rejected |
|---|---|---|
| Activate only for a marked match with an admitted Berlin setup and matching world generation. | A lobby, test world or solo map can also have a driver. | Name or net mode alone |
| Keep persistent facts in the match context. | A connection and its channel disappear during takeover. | Keeping progress on the guest controller |
| Reuse S1–S7 services and S8 interfaces. | There must be one clock, wallet per owner, authority and restore cut. | A second GameMode, replicated mission actors or a new transport |
| Give the host the same presentation reader as the guest. | A headless host must progress without widgets or audio. | Local callbacks that decide gameplay |

### Start and ownership

- Game/Net/Lobby/RTSCoopMatchSetup.cpp:20–38,58–153 validates and serializes the choices. Use URTSLobbyService::Frozen after S2 admission. Validate the seat before Row, which defaults to Guest otherwise.
  Bind the setup hash, nonce, seed, balance, event mode and catalogue revision once. Keep the landscape seed separate. No save-game overrides. Missing Berlin disables Start. No substitute production map.
- Game/Players/RTSSlotSession.cpp:13–60 installs S3 roles. Host 1 and guest 2 are team A. Soviet 3 is team B. Neutral 0 is separate. Human mask 03 and active mask 07 persist.
  P2 and P3 share physical side B. Query both collision channels and filter by role and team. Keep viewer, controller rights and economic owner distinct. Apply S3 paint at spawn and owner changes.
- Game/Net/Start/RTSStartupAssets.cpp:38 and RTSMatchStart.cpp:376–429 provide discovery and release. Before Ready, validate the P5 definition, all IDs, package dependencies and local data digest on both peers.
  Include nested soft references, cooked classes, cue assets, map keys, proxy and spline ordinals. Preload asynchronously with retained handles. Fail before T on a missing dependency or mismatched digest.
  No spawning, mission initialization, AI, gameplay timers or input during this pass.
- The integrator installs a world-scoped FCoopMatchContext before deferred BeginPlay. Placed encounter sources are inert until explicitly armed. Suppress solo startup and automatic profile grants.
  At S1 release, start stream capture first. Finish actor binding and S4/S5 seat initialization.
  The host creates the slot 3 controller, registers buildings and enables missions and arrivals in the same released step.
  Guest creates only local readers and normal M1 replicas. Hold commands until S5 baseline and mission full apply. Use a separate opt-in fixture provider for headless cases. Keep ordinary M3 fixtures unchanged.
- The integrator owns Game/Coop/Contracts/ and adapters to S8. Freeze these interfaces before splitting work.
  Calls below are in-process, on the host game thread unless marked wire. Return copied values or stable keys. A key includes match, source, occurrence and incarnation. Resolve weak actors immediately before use.

| Producer | Consumer and contract | Completion or failure |
|---|---|---|
| P5 definition | All read Start(id), Home, Source(id), Route(id), stage and cue catalogues | Missing or duplicate required key blocks Ready |
| P4 seats | P1 and P2 read HQ(owner), AliveMask, OpeningReady and HQChanged | Explicit pending, deployed, mobile or destroyed state |
| P1 stage host | P2 receives ArmWatch, StartSource, StartRail and StopSource with occurrence and due stamp | P2 returns Alarm, Phase, RunnerSet, RailProgress and SourceEnded once per transition |
| P3 resolver | P2 requests Resolve(source, difficulty, seed, occurrence, wave) and Value(type) | Immutable ordered units, CV and shares or a named content error |
| P1 or P2 | P4 receives RequestFilm(cue, cause key, earliest stamp, optional subject) | P4 returns FilmChanged and Finished(instance, reason) to P1 |
| P1 publisher | Integrator carries W mission records, R repair and P4 votes, plus S7 capture and apply | Host local uses the same validated rows without a network hop |

Use stable definitions and fake providers for every interface. Register implementations explicitly at startup.
Never retain references into containers across spawns, destruction or callbacks. Stage changes before publication.
Use reflected strong ownership, weak external references, reporting validators and generation-checked callbacks.
Cancel timers and bindings on teardown. Keep each implementation file below 700 lines. Split large existing entry points into small adapters.
Preserve existing Blueprint signatures, properties, defaults and enum values. Add no RTS_SURVIVAL_API exports.

### Delivery and recovery

The inspected Game/Net/State/RTSNetMoveEntry.h:42 and RTSNetWorldRecords.h:83–89 say 15/6.
The M3 target is 19/7. Some integration helpers are visible locally. Their presence does not prove acceptance.
Reserve the next reviewed protocol after S7 (20 if unchanged). Retain format 7 if the outer record is unchanged.
Bump the content revision, compatibility filters, engine check and golden bytes together. Reject old peers at admission.

| Kind | Delivery | Use |
|---|---|---|
| MissionState 7, Full or Delta | W reliable ordered world records | P1 rows including phase, result and film state |
| MissionState 7, Cue | W reliable ordered, live only | Ordered team announcements, portrait, subtitle and siren edges |
| Vote, NeedMissionFull | R reliable owning match link to host | One completed hold or a revision gap |
| ClockAnchor | Existing U replaceable, 2 Hz and rate changes | Estimate host simulation stamp, never advance rules |
| Owner baseline, delta, Notice | S5 R private | Wallet, rewards, cargo receipts and owner feedback |
| VisionChange, MineView | S6 R | Timed allied reveals and private knowledge |
| Map owner, runtime bodies, poses, effects | Existing W, M1 and M2 paths | Capture, actors, motion and cosmetic events |
| PauseState, Rights, snapshot sections | S7 R with W bodies | Frozen state, control and applied digests |

Reuse the M3 envelope, sequence and generation checks. No cross-actor ordering assumption.
Keep link chunks at most 768 payload bytes. W messages fit 900 bytes and each body fits 800.
Respect the shared 90,000 B/s total and 60,000 B/s movement cap. Preserve control service and roster priority.
Never send UI text, paths, raw UObject pointers or mission graphs. Send catalogue keys and bounded parameters.
No per-frame camera, timer, AI planner or objective stream. Continue working with M2 events off.

### Proof common to every package

Source/Tools/Multiplayer/run_net_smoke.ps1:82–89,148,266–285,505–507 selects cases and comparators.
Game/Net/Smoke/RTSNetSmokeSubsystem.cpp:354–418,445 gates release and sampling.
Case names below are additions. Example after integration, from Source

`Tools/Multiplayer/run_net_smoke.ps1 -Label berlin_stage -M3Case CoopStages -Seconds 180 -JoinerGameController`

- Run both processes with NullRHI, fixed seed and 60 Hz target. Repeat with a fresh label and `-BadLine loss5`. Use real seat controllers. Extend fixture allowlists only for tagged development runs.
  Use the small M3 map and real providers with synthetic content until P5. Keep Berlin for final parity.
- Each owner supplies a drive under `Game/Net/Smoke/Coop/<package>/` and a comparator under `Source/Tools/Multiplayer/coop/<package>/`. Add automation under the owned package's Tests/.
  Log run, case, side, round, generation, tick, simulation ms, sequence, check and actual facts. Compare independently observed host state and applied replica state at matched stamps.
  Require both summaries, all samples once, zero guest gameplay calls, zero pre-T work and zero unexpected errors.
  Reject empty drives, missing samples, stale runs, crashes, ensures and timeouts. Test comparator failures too.
- Use fake clocks for exact boundaries. In live drives allow one host step for due work unless polling is specified.
  Require S1 release skew at most 50 ms clean or 100 ms under loss. Measure with synchronized stamps.
  NullRHI checks camera transforms, input events, UI models and sound requests. Reserve pixels and sound for editor review.
- Outside co-op require zero new scans, timers, tickers, delegates, serialization, loads and allocations.
  Shared hooks cost at most a cached negative test before any lookup. Compare matched idle runs in alternating builds.
  Require unchanged Berlin, Marder/Stug and standalone skirmish outcomes, zero co-op counters and no repeatable slowdown.
  Retain M1/M2 scale, fight, event, runtime and pool gates. Require the existing S1–S7 suites after merging.

Implement the cases as a registry behind the existing M3Case selector. The integrator extends ValidateSet,
lobby routing, admission, smoke subsystem dispatch and compare_net_smoke_m3.py together.
Use separate labels for subcases. Give long runs enough released time for real arrivals and unloading.
Test shorter fixtures by overriding data in memory on the small map only. Keep the 480 s and 180 s gates real.

## P1 | Mission host and shared presentation

**Goal** — Run all 16 retained Berlin stages once. Both viewers see the same story and outcome.

| Existing source under Missions/ | Constraint |
|---|---|
| MissionManager/MissionManager.h:388–392 and .cpp:850–866,1832–1862 | Instanced stages. The startup gate still requires a widget and empties the array. |
| MissionClasses/MissionBase/MissionBase.h:262–283,1621–1624 and .cpp:69–159,168–199 | LoadMission takes AMissionManager. Completion calls widgets, exact class dependencies and follow-ups. |
| MissionManager/MissionScheduler/MissionScheduler.cpp:19–24,124 and MissionManager.cpp:582–622 | Callbacks can outlive a plate or completed stage. |
| MissionClasses/DontLoseHQMission/DontLoseHQMission.cpp:65–81 | Watches one HQ. |
| Berlin/ForgeStation/Mission_BerlinForgeStation.cpp:55–146,172–193,270–276 | Sight, garrison, tracking and a human relief drop are coupled. |
| Berlin/Alarm/Mission_BerlinStayUndetected.cpp:254–286,427–500,523–537 | Both alarm branches order patrols. One ability listener and one HQ are assumed. |
| MissionClasses/SovietCounterattackMission/SovietCounterattackMission.cpp:163–205,454–528,613–616,1721,1795 | Optional victory, train waves, single HQ and player-specific recovery. |

| Decision | Why | Rejected |
|---|---|---|
| ACoopMissionManager derives from AActor. UCoopMissionStage derives from UMissionBase for passive authoring only. | Keep the common parent and authored defaults without entering its manager lifecycle. | Calling LoadMission with a dummy manager or overriding a few UI calls |
| Give four specialized parents co-op siblings under UCoopMissionStage. | Their native entry points assume solo services or issue incompatible commands. | Calling Super and trying to undo effects |
| Preserve stage IDs separately from asset names and array offsets. | Removing SupplyPoint shifts indices. Several stages run together. | One linear stage counter |
| Use a host scheduler and a local UCoopMissionView per viewer. | Neither voice completion nor UMG availability should decide a trigger. | Waiting on a guest animation or portrait |

Never edit Missions/**. Share reflected value types, text defaults and pure helpers read-only.
Use new co-op events and functions on the new classes only. Override world resolution from the owning actor if needed.
Never call inherited LoadMission, mission start, completion, failure, tracking, camera or widget helpers.
Keep inherited runtime fields empty. Test teardown including base cleanup. Reject legacy graph calls in content validation.
Do not place BP_MissionManager. Port any required ambience and music as local cue configuration.
Exclude campaign division entries, profile rewards, safety nets and campaign travel unless a retained stage explicitly needs an effect.

### Stage catalogue and graph migration

Source names are `Mission_Berlin_<suffix>`. IDs below are new. Each retained row becomes a `Mission_CoopBerlin_<suffix>` copy.
Base means the original UMissionBase and the new UCoopMissionStage. The other rows name original → sibling.
Record actual trigger settings, instance overrides, waits, references and terminal edges in a reviewed graph manifest.
Use Source/Docs/Campaign/BerlinMissionScripting.md:313–392,935–966,1052–1068,1114–1138 as a cross-check.
Earlier entries can be stale. Match the current authored map except for the explicit changes here.

| ID | Suffix | Parent | Host work |
|---:|---|---|---|
| 1 | Arrival | Base | Start both deployments and one opening. Join film end with required deployment outcomes. |
| 2 | KeepHQ | UDontLoseHQMission → UCoopKeepHQ | Show the authored rule. Subscribe to the match loss rule: either HQ lost is a defeat. |
| 3 | Patrols | Base | Arm three sources once at their authored time. Read counts from P2. |
| 4 | StayUndetected | UMission_BerlinStayUndetected → UCoopStayUndetected | Arm the enemy watch. Alarm fails stealth once and activates the response. |
| 5 | StopRunners | Base | First flee activates. Show living runner markers and count. Hide at zero. End on alarm. |
| 6 | ReachLeitturm | Base | Apply roof gun count once. Either human can enter the approach and unlock HoldRelay. |
| 7 | HoldRelay | Base | Count allied infantry only. Enemy infantry stalls transfer. Neutralize then raise relay flag. Request authored victory. |
| 8 | ResponseForce | Base | On alarm request Reichstag film. After finish play line, apply prior rail sabotage delay once, then start Counterattack. |
| 9 | Counterattack | USovietCounterattackMission → UCoopCounterattack | Preparation, train occurrence IDs, warning timer, relief and final clearance. P2 drives departures. |
| 10 | RailYard | Base | Track both salvage targets once. Alarm closes the bonus unless already secured. |
| 11 | RaidReichstag | Base | Track tagged factory targets even if destroyed before activation. Exclude the new HQ. |
| 12 | ForgeStation | UMission_BerlinForgeStation → UCoopForgeStation | Either human sights the station. Track its targets and crew events. Keep relief separate from hostile posts. |
| 13 | CellarPeople | Base | Keep discovery, authored information and one rescue reward. |
| 14 | DemeterPod | Base | Publish the timed lore plate and line. Keep discovery in match state. |
| 15 | Ju52Crash | Base | Spawn survivors once on the navigable rim. Preserve rally, ping and delay. |
| 16 | FieldHospital | Base | Retain proximity, rescue sequence and authored team weapon handling. |
| — | SupplyPoint | UMissionBase, omitted | No activation, reward vehicles, tutorial, plate, camera or dependency. Keep the physical point. |

- Keep the original root and trigger graph. Arrival unlocks KeepHQ, ReachLeitturm and StayUndetected as authored.
  Do not serialize optional stages behind the main chain. Watch HQ deaths from registration even during the opening.
  Evaluate both humans for proximity, salvage, occupation and kill credit. Use team predicates on host actors. Count each squad or target once. Preserve prior destruction and completion facts for late triggers.
- Use Dormant → Armed → Active → Completed or Failed. Hidden is a display flag. Queue activation and completion by stage ID and generation. Drain in stable order after the current event.
  Give scheduled work a due simulation stamp, ID and cancellation policy. Retain explicit post-completion continuations. Cancel all other callbacks, markers and listeners on exit. Ignore duplicate notifications.
- Preserve authored reward amounts once per event. Give indivisible rescue units to the triggering owner.
  Break simultaneous ties by lower seat. For unowned relief use the living HQ with fewer prior relief grants.
  Resolve faction-specific drops through that seat, including the first train relief. Record recipient and grant ID. This is proposed distribution for shared rewards. Never duplicate a grant on restore.
- For the relay fixture require 150 uncontested infantry seconds plus the authored finish delay. Check both flag transitions.
  Keep the relay victory path including its authored delay. Preserve a counterattack victory edge only if enabled
  by Berlin's actual settings and graph. Never import an Intro default. Require all due, pending, delivering and
  live required train groups cleared before that edge. Alarm, optional failure and Soviet HQ loss cannot end play.
  At the host step boundary resolve either registered HQ destroyed before any simultaneous victory request.
  Never count an absent binding, loading, movement or disconnect as destruction. One survivor keeps playing.
  Latch one result with reason, tick and final revision. Stop orders, scripts and films. Show both debriefs. Do not invoke solo campaign progression. Allow final state delivery before session teardown.

### Mission records

FCoopMissionJournal owns the canonical state. FCoopMissionCodec encodes only dirty values at step end.
Use provider schema 2 for Berlin if S7 retains schema 1 for its smoke fixture. Reserve revision zero for empty.
Use little-endian schema u16, revision u32 and payload length u16 as in Game/Net/Resume/RTSResumeProviders.h:31–85.
Within payload include subtype, base revision, transaction, part index/count, effective simulation ms and row count.
Use at most 720 bytes per payload, 64 parts and 32 KiB assembled. Split at row boundaries.
Implement multi-record support in the S7 adapter. Its single-body example cannot hold a full active Berlin mission.

| Row | Contents and limits |
|---|---|
| Match | Active stage bits, HQ states, alarm cause and stamp, AI phase, result and reason |
| Stage and objective | 16 stages, up to 64 plates. ID, parent, order, state, visibility, localized title and description keys, progress and target |
| Timer | Up to 32. ID, start, duration, elapsed at change, rate, hold and deadline. Interpolate display only. |
| Marker | Up to 157: 1-128 runners and cellar points, 129-132 patrols and air patrol, 133 the runners' shared arrow, 134-157 attack columns. ID, icon, key, map position or roster/runtime address and incarnation, reveal policy and expiry |
| Film | One active instance, cue, phase, subject, start, end, skip stamp, mask and current segment. Include active subtitle interval. |
| Cue | Unique sequence, kind, localized asset key, speaker, anchor, start and expiry. Persistent loops have separate active state. |
| Remove | Typed ID tombstone. Full replaces all rows including absent IDs. |

Use sorted IDs, checked lengths and bounded scalar parameters. Reject invalid enums, duplicate keys, overflow and trailing data.
Buffer parts until complete. Commit only a complete validated transaction. Ignore identical repeats.
On a gap request one full replacement. Fence dependent UI until repaired. Fail a second inconsistent replacement.
Queue live cues behind their required revision. Deduplicate per instance. Expired cues cannot block rules.
Keep a bounded live cue queue with backpressure. Never coalesce away a terminal edge, alarm or vote.
Coalesce superseded progress. Rebind actor markers after roster arrival. Hide unresolved or S6-ineligible subjects.
Use authored location markers only when public. Avoid exposing a live hidden actor through an icon.
Group rows (129-157) show what the solo minimap shows through the fog: a group's rounded centre, its heading and an icon
kind, never an actor address. `FCoopAttackMarkers` gives each attack column of a rail assault (train icon), Reichstag
wave (chevron) or heavy tank battalion a row from its release until its last unit dies. The last train's heavy tank has
an extra boss row. A source that attacks both seats marches as two columns and has two rows. More than 24 columns: the
newest wait for a free row.
Snapshot only persistent rows, current loops and cue watermark. Seek current presentation without replaying old edges.
Hash canonical applied rows in S7 section 5. Rebind addresses for the new connection. Seed camera poses after section 6.

**Files** — Game/Coop/Missions/{Host,Stages,Journal,View}/ and the COOP stage and manager assets.
P1 owns payloads. The integrator owns channel, link and snapshot glue.
**Dependencies** — S4 gates outcome and credits accepted actions. S5 supplies seat effects and local HUD.
S6 filters markers. S7 freezes callbacks and applies the journal.
**Safety and risk** — Solo has no new manager or asset references. Hidden inherited nodes are the highest risk.
Audit graph dependencies and run without a widget, viewport or audio device.

| Proof | Drive and pass criteria |
|---|---|
| Unit | Validate 17 source names, 16 unique copies, zero solo stage dependencies. Exercise 16 stage exits, duplicate callbacks, missing parts, stale generations and maximum rows. |
| CoopStages, 180 s | Drive both owners through parallel bonus triggers, alarm and a shortened rail fixture. Compare 16 stage histories, 20 settled UI digests within 1 s, 30 timer samples within 100 ms and one playback per live cue. Force one gap and one repair. |
| CoopEnd, separate runs | Kill each HQ first, issue an order from that player's surviving unit, then kill the other. Require one accepted order and one loss. Test relay win with Soviet HQ standing, same-step loss priority and zero wins from optional completion. |
| CoopRestore | Freeze with progress, one pending reward and one removed marker. Require identical applied digest, one total reward, zero resurrected markers and zero replayed lines. |

## P2 | One Soviet command and the alarm

**Goal** — Build and defend beside the Reichstag from release. Preserve Berlin discovery and scripted threats.

| Existing source | Relevant behavior |
|---|---|
| Enemy/EnemyController/EnemyController.cpp:196–220,454–460,1046–1064,1132–1153 | Training overrides, wave entry, AI initialization and controller registration |
| Enemy/Skirmish/SkirmishEnemyController.cpp:42–95,201–254,426–451,496–546 | Profile and options initialize early. Normal starting force requires a running skirmish. |
| Enemy/Skirmish/SkirmishDecisionTree.cpp:106–155 and Difficulty/SkirmishDifficultyBonusComponent.cpp:79–158 | Personality weights, attack tempo, difficulty lookup and promotions |
| Enemy/Skirmish/SkirmishScoutingComponent.cpp:376–429,985–1002 and SkirmishSupplyCaptureComponent.cpp:88–97 | Independent timers and match-dependent start search |
| Enemy/Skirmish/SkirmishUnitOrders.cpp:362–406 | Free pool and whole-owner enumeration are separate paths. |
| Enemy/MissionPlacement/EnemyPlacementActor.cpp:242–279 and Enemy/EnemyWaves/EnemyWaveController.cpp:399–460,761–837,907–1010,1085–1190 | Readiness, delayed work, supply, asynchronous results and formations |
| Enemy/Fallback/EnemyFallbackSubsystem.cpp:36–94,165–310 | Watch, escort losses, first flee time and retreat |
| Missions/Berlin/Alarm/Mission_BerlinStayUndetected.cpp:31–48,86–145,190–252,427–500,554–612 | Discovery sources, elapsed time, check and strip sampling |
| Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.cpp:491–512,555–618 | Attack is sticky. Release excludes fleeing units and detaches formation and direct control. |
| Enemy/AirPatrol/EnemyAirPatrolBase.cpp:96–191,212–377,445–450 | Pads, delivery callbacks, patrol assembly and survivor suppression |
| Missions/Berlin/Reichstag/BerlinReichstagTrainingSubsystem.cpp:35–96,158–227,296–311 | Separate training, claims and redirection would conflict. |

| Decision | Why | Rejected |
|---|---|---|
| Deferred spawn one ASkirmishEnemyController on the host. Attach FCoopEnemyPolicy before initialization. | Registration and component timers precede the first strategic decision. | Swapping controllers at discovery |
| One source ledger governs who can issue orders. | The same owner has both scripted and AI units. | Treating every Soviet actor as available |
| Check policy at planning, reservation and execution. | Independent components, queued actions and late spawns bypass a decision-tree switch. | Setting a passive personality |
| Preserve mission clocks and apply one shared commitment limit. | Known threats must keep their identity and counterplay. | Unlimited independent attacks or deleting delayed waves |

### Controller and phases

1. ConfigureSkirmishPlayer(3, false, frozen personality, Normal focus, DirectorOfShield) before FinishSpawning.
   Keep Forge class overrides on their authored encounters. Use a seeded weighted option from the selected personality. Bypass the global random roll in SkirmishPersonalitySettings.cpp:41–61.
   Cache its index once. Bind frozen difficulty before any placement or difficulty timer can read a fallback. S3 provides EnemyPalette, including Camo. Preserve the frozen vehicle balance.
2. Use a co-op start adapter for the AI anchor, bounds, known starts and resource fields. Keep USkirmishMatchSubsystem inactive. Avoid skirmish victory, lobby, player start relocation and automatic armies.
   Spawn exactly one Soviet HQ at Home. Register existing trainers, factories, power and defences once.
   Reuse the Soviet start list at SkirmishEnemyController.cpp:496–515 as ordinary AI purchases against the initial cap. Keep harvesters. Defer excess combat units to normal production. No free second army.
   Do not run StartReichstagTraining, ApplyMissionTraining or the old attack redirect.
3. Tag each spawn request with source, control mode and ticket before async creation. FCoopUnitClaims maps each squad controller, team weapon group or vehicle to exactly one command source.
   Keep ScriptPatrol, ScriptAttack, FixedPost, Transferring and Army distinct. Filter direct control, free pool, whole-owner scans, base defence, escorts, promotion and formation joins.
   Reject unclassified sources until bound. Never let a soldier and its squad register twice.

| Phase | Allowed | Transition |
|---|---|---|
| Undetected | Home harvest, building, training, repair, research and bounded defence. Separate scripted routes still run. | First valid discovery latches cause, location, tick and alarm simulation ms. |
| AlarmRaised | Stop the watch, fence old orders, transfer survivors, reserve existing pressure and start script clocks once. | Commit claims and publish this phase before the next strategy update. |
| ActiveWar | Normal personality tactics against both owners under pressure limits. Scripted attackers keep their own orders. | Hold until match result. Preserve the original alarm clock. |

- Define home by the P5 volume including local fields. Check destination, path and pursuit leash. Permit local fire against intruders. Recall defenders at the boundary. Keep harvesters and escorts local.
  Block start search, scouts, raids, outward pursuit, expansion, supply capture, retake, drops, strikes and distant artillery.
  Gate scouting, perception targets, construction, walls, trenches, cold mortar, global abilities and supply timers. No pre-alarm evidence may queue an offensive order for later. Disable SPR_Crane in the copy.
  After alarm use only AI supply capture. Perception reads both human managers and hostile masks.
- Keep one local refinery, crane, power, research and production network. Count existing buildings toward limits.
  Additional armed positions including pits and mounts are 2/3/4/5/5 by difficulty, plus one for Defensive. Cap unspent training points at 40. Stop excess income. Reserve paid batches before accepting them.
  Count living mobile fighters, guards, escorts, garrisons and paid jobs. Move a reservation to its spawned unit once.
  Release on cancellation, failure or death. Exclude independent scripts. Keep absorbed excess alive and block additions.
- Use the proposal's CV limits below. Each cell is minute-eight army / initial attack pressure. Home cap = floor(cell army × (4 + min(4, floor(play seconds / 120))) / 8).
  At alarm drop that cap. Add the final row to pressure at +240, +480 and +720 seconds only. Difficulty economy and attack bonuses apply once to ordinary AI. Exclude scripts from automatic AI promotions
  and retain authored veterancy. No multiplier on limits.

| Difficulty | Balanced | Aggressive | Defensive | Steamroller |
|---|---:|---:|---:|---:|
| NewToRTS | 72 / 144 | 60 / 168 | 96 / 120 | 84 / 132 |
| Normal | 96 / 192 | 84 / 216 | 120 / 168 | 108 / 180 |
| Hard | 120 / 252 | 108 / 276 | 144 / 228 | 132 / 240 |
| Brutal | 144 / 408 | 132 / 432 | 168 / 384 | 156 / 396 |
| Ironman | 156 / 432 | 144 / 456 | 180 / 408 | 168 / 420 |
| Pressure per step | 36 | 24 | 24 | 60 |

### Discovery and transfer

- FCoopBerlinAlarm arms with StayUndetected. Use the actual difficulty fallback settings with watched owner 3.
  Preserve first loss, casualty fraction, minimum survivors, rally exclusion and last escort vehicle checks.
  The documented defaults are 20 s, 50%, two soldiers and 40 m. Exclude AI home units from the scripted watch.
  Trigger 2 requires a living fleeing Soviet entering the forecourt. Check stuck runners each simulation second.
  Raise once at elapsed ≥150 s since max(first flee, watch start). Use the nearest unit of either human for the cue.
- Listen to both authoritative OnPlayerAbilityAimed streams at accepted execution. Deduplicate S4 retries.
  Match recon flight, aircraft strafing, bombing and incendiary air strike subclasses. Preserve configured overrides.
  Sample endpoints and intermediate strip points using max(1, ceil(2D length / 1000 cm)) intervals. Match XY distance ≤9000 cm from (-2167, -3000) or Y ≤ -3000 cm.
  See Mission_BerlinStayUndetected.h:149–172,199–245. Preview, refused orders, ordinary contact, station sight,
  detection zones and relay occupation cannot raise the alarm. Keep the two optional alarm switches off.
- At 480 simulation seconds from play start, if still quiet, send one intact available ground patrol to each live HQ. Use the three configured spawner IDs. Exclude dead, fleeing and already committed units.
  Pick the closest CV pair, then shortest total route and stable IDs. Split a single surviving group if possible.
  Send a lone survivor to the less threatened HQ. With one HQ send one group. With none available spawn nothing. Keep these orders scripted. This exception neither raises the alarm nor unlocks AI aggression.
  Process discovery first on the same tick. Cancel an unissued check on alarm.
- FCoopPatrolHandoff snapshots keys and prior engagement before stopping the fallback watch. Invalidate patrol command generations, delayed dispatch, return timers, escort watches and queued movement.
  Call ReleaseLivingUnitsForExternalControl once per ground source. It still counts released units. Reconcile against the claim ledger. StopFallbackWatch only clears polling. Explicitly reclaim living fleeing
  members missed by release, cancel retreat and detach their formations and direct control too.
- Add equivalent release adapters for assembled and partly delivered air patrols and any trained route groups. The normal map has no second trainer. An AI-trained home unit already belongs to Army.
  For each valid survivor clear the old queue, revalidate life and owner, register via RegisterDirectControlUnit
  (Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h:41) and commit Army once.
  Retry a failed claim under quarantine. Never release both issuers. Dead and captured units leave the ledger.
  Route late callbacks and future patrol deliveries straight through the same gate. Keep weak survivor tracking
  for the air replacement rule. Do not recruit fixed posts, rail groups, muster tanks, sorties or attack waves.
- Start siren, response, runway and muster once using the alarm stamp. P1 owns the announcement and film request. Never call the solo RespondToAlarm or convergence branch. Record phase in W and the S7 cut.
  Keep all internal jobs, claims, RNG positions and transfer progress on the surviving host.

### Script jobs and pressure

| Source | Schedule and adapter |
|---|---|
| Central, North, South | Authored delay (documented 3 s), route and loss behavior. One scaled composition per patrol. |
| AirPatrol_South | Verify Berlin 90 s against native 60 s. Then 240 s ±10%. Four pad loads, authored spacing, skip replacement while the preceding patrol lives. Overflow belongs to that patrol. |
| RT_AttackWaves | Alarm +120 s, repeat 120 s ±10%. Keep factory dependency and exit route. Cancel unspawned repeats on factory loss. |
| Runway | Alarm +120 s. Split by HQ sector. Keep 6 s take-off gaps and 360/300/240/180 s from flight end. Request P4 first take-off. |
| Heavy battalion | First tank at +20 s. Gather 6/8/10/13 living tanks at 110/90/70/60 s intervals. Scale once at muster. Factory loss stops production. Launched groups continue. |
| Counterattack | P1 starts preparation after ResponseForce. Preserve actual Berlin train settings, last tank, unloading and clearance. Wait for the prior train to exit. |

Four values follow NewToRTS through Brutal. Resolve Ironman from the actual source.
Enemy/AirSortie/EnemyRunwaySortieBase.cpp:473–531 and Enemy/BattalionMuster/EnemyBattalionMuster.cpp:541
need explicit owner targets. Replace automatic HQ extension in Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.cpp:212–233
with route legs to that share's current HQ. Preserve waypoints and regroup. Recheck on dispatch, movement and HQ loss.
Use one-shot ground wave requests through StartWaveFromRequest. Disable autonomous repeats that could bypass admission.

1. FCoopPressureLedger charges commitments before spawn or order. Include advancing and engaged handoffs, scripted groups, reserved spawns, scouts, raids, supply assaults, drops, bombardments and sorties.
   Use P3 unit CV. For non-unit strikes declare a CV equivalent in the data and hold until effect end. Charge each unit once. Order idle transfers back to home duty. If already over cap, admit nothing new.
2. Reserve scripts due within 30 s before AI attacks. Serve oldest due first. Tie order is rail, sortie, muster, repeat. Use both shares together. Aim for half each and cap each sector at floor(0.6 × team limit).
   Attribute an AI raid to its threatened sector. Retarget both shares to the sole living HQ under the team limit.
3. If blocked, admit smaller paired subsets. Never strand an unpaired tail when both HQs live. Reserve both before either launch. Retry failed spawns without rerolling or double spending.
   Keep one pending repeat per source. Resume its interval from actual release. Do not drop mission waves.
   For an impossible indivisible pairing, reject the recipe in validation. Report a stalled route for recovery.
4. Release only on death, cancelled reservation, aircraft exit or confirmed return to home duty. Wounds, order changes and lost path progress release nothing. Keep supply accounting separate from CV.
   Track pending, in transit, unloaded, alive and defeated counts per rail occurrence. Return facts to P1.

Bind mission triggers and hostile jobs before they can auto-start. Split new Enemy adapters by responsibility.
Use a co-op-only claim filter at the existing free-pool and whole-owner entry points.
Put air release in Enemy/AirPatrol/, wave fencing in Enemy/EnemyWaves/ and source callbacks in
Enemy/AirSortie/ and Enemy/BattalionMuster/. Keep phase checks separate from generic skirmish personality data.

**Files** — Game/Coop/Enemy/{Policy,Alarm,Claims,Pressure,Scripts}/ and exclusive Enemy/** adapters.
P2 owns rail dispatch. P1 owns the counterattack objective. P4 owns the camera.
**Dependencies** — S4 accepted ability evidence, S5 HQ and seat contexts, S6 target visibility, S7 frozen callbacks.
**Safety and risk** — Bind policy only on the Berlin controller and sources. Keep standalone defaults and timers.
Audit alternate issuer paths and immediate spawn callbacks. No shared mission source edits.

| Proof | Drive and pass criteria |
|---|---|
| Unit | All 20 difficulty/personality pairs at each breakpoint. Normal Balanced gives 48/60/72/84/96 and 192/228/264/300. Check reservation rollback, ties, dead HQs and over-cap transfer. |
| CoopQuiet, 510 s | Count one host controller, zero guest controllers for AI, positive training and home construction, zero outbound AI actions. With three healthy patrols require exactly two checks at 480 s, one per HQ and no alarm. |
| CoopAlarm | Separate runner arrival, death at 149 s, survivor at 150–151 s and accepted air strips by each seat. Check boundary and outside points, four ability classes, denied orders and normal sightings. Exactly one transition per valid case. |
| CoopTransfer | Inject 3 ground groups, 1 pad group mid-flight, 1 trained group, a runner and duplicate alarm. Require every living key claimed once, zero later script orders on transfers and zero claimed attack units. Freeze between phases. |
| CoopPressure | Normal Balanced at +120 s admits 60 aircraft CV and 132 wave CV, sectors 88/104, 16 pending. Require no new overrun, one paired remainder after room opens, zero leaked reservations and no new factory wave after destruction. |

## P3 | Reproducible encounter data

**Goal** — Produce independent map assets. Raise every hostile scripted composition to at least 1.4 times its original combat value (CV) once.

| Read-only source | Interpretation |
|---|---|
| Enemy/TrainingAndUnitCreation/EnemyTrainingHelpers/EnemyTrainingHelpers.cpp:6,69 | Squad and tank point switches. The error fallback is not a price. |
| Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawnerTypes.h:31–69 | Unit options, count, spawn index and cumulative extras |
| Missions/Berlin/BerlinMissionForcesData.h:15–77 | Forge posts, human reward, one patrol list and fallback settings |
| Missions/Berlin/Reichstag/BerlinReichstagWaveData.cpp:36–103 | Complete difficulty arrays and repeat settings |
| Enemy/AirPatrol/EnemyAirPatrolData.cpp:5–38 and Enemy/AirSortie/EnemyRunwaySortieData.cpp:5–33 | Pad payload and separate sortie counts |
| Enemy/BattalionMuster/EnemyBattalionMusterData.cpp:28–51 | Muster size, random pool and cadence |
| Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackSettings.cpp:121–149,171–209 | Per-wave ranges, growth, difficulty and final tank class |

| Decision | Why | Rejected |
|---|---|---|
| Bake fixed groups. Generate immutable recipes for random groups. | Actual options, wave number and boss determine CV. | Rounding each row, scaling average budgets or changing frequency |
| One integer resolver for the commandlet, tests and host. | Regeneration and play must agree exactly. | Independent editor and gameplay formulas |
| Generate only from an allowlisted solo input manifest. | A second pass over co-op outputs compounds difficulty. | Duplicating whole folders and editing counts by hand |

### Tool and assets

Use Content/RTS_Survival/Blueprints/Missions/ as the root. Read GerCampaign/Berlin/DataAssets/.
Write tracked COOP/Coop_Berlin/DataAssets/. Keep the folder named exactly like the map.
Use separate Generated/ and Overrides/ children. P4 owns sibling Arrival/ under DataAssets/.
No runtime dependency on solo mission packages. Share common unit classes, audio and immutable art.
The ignored Maps/COOP/ folder contains level packages only.

| Source under DataAssets/ | Generated UCoopEncounterData keys or companion asset |
|---|---|
| DA_BerlinForces_{NewToRTS,Normal,Hard,Brutal} | `DA_CoopBerlin_Forces_<difficulty>`, including explicit Ironman resolution. Watch owner 3. |
| DA_Berlin_AirPatrols, DA_Berlin_ReichstagWaves | DA_CoopBerlin_AirPatrols and DA_CoopBerlin_ReichstagWaves |
| DA_Berlin_HeavyTankBattalion, DA_Berlin_SturmovikSorties | DA_CoopBerlin_Muster and DA_CoopBerlin_Sorties |
| DA_Berlin_ResponseForce | DA_CoopBerlin_Rail with route, delivery and last tank settings |
| Placed hostile lists, posts, timed drops, BP literals and nested spawns | DA_CoopBerlin_Spawns keyed by stable source and composition |
| DA_Berlin_ReichstagTraining | Record exclusion. The AI owns this production. |
| DA_Berlin_ArrivalForce and ForgeStation.Reinforcements | Exclude from hostile scaling. Supply unchanged reward values to the co-op copy. |

1. Add editor-only UCoopBerlinDataCommandlet. Proposed invocation in an editor build `UnrealEditor-Cmd.exe <project> -run=CoopBerlinData -Map=Coop_Berlin -Check -unattended -nullrhi -nop4`.
   Use `-Generate` instead of `-Check` for explicit writes. No source save, redirector fixup or map mutation.
2. Enumerate source assets, defaults and serialized placed overrides read-only without starting play. Record graph-only literals in a reviewed input table with graph path, node ID and source revision.
   Fail on new unclassified sources, unresolved options, unknown CV, duplicate IDs, missing spawn points or stale overrides.
   Report exclusions too. Preserve linked building, timing, spacing, patrol, routes, rank and pad restrictions by key.
3. Build DA_CoopBerlin_Values from the complete proposal section 1 table. Use integer point cost × rational role factor,
   nearest integer with halves up. Keep estimated costs explicit. Verify known costs against the switches. Count a whole squad, crewed gun, vehicle or plane once. Map Forge and Shield variants to base prices.
   Examples are Mosin 3, Okhotnik 4, T-34/76 20, KV-2 40, Il-2 20, support truck 2 and carrier 0. Distinguish bombing from cargo aircraft. Keep prices for AI units separate from unlock eligibility.
4. Sort sources by stable package and key. Preserve authored array order, option weights and repeated pool entries.
   Resolve Base plus applicable cumulative extras or exactly one complete list. Resolve Ironman per source. Keep the actual authored Berlin values over native defaults. Save original and resolved rows separately.
   Random jobs use a versioned stream seeded by frozen seed, source ID, difficulty, occurrence and wave.
   Consume in defined slot order. Persist resolved jobs across retries, pause and overflow. Never depend on async order.
5. Produce a canonical manifest of input digests, revision, overrides, prices, outputs, exclusions, counts, original CV, target, added units, overshoot, shares and capacities. Include golden seeds for recipes.
   Validate all outputs in memory before saving changed generated packages only. Publish manifest last. Refuse foreign paths or edited generated rows. Report obsolete outputs. Never delete automatically.
   Check mode compares canonical fields and hashes, independent of package save metadata. A partial write or stale input blocks cook validation. Include the manifest digest in S1 compatibility.

### Exact composition rule

- Resolve the entire original list first. Include any unique final tank. Let V be the sum. Target = floor((7 × V + 4) / 5) with checked wide arithmetic. Keep every original. Zero needs no addition.
- Add one per distinct eligible combat vehicle type in descending CV if it fits. Tie by first source occurrence.
  Repeat while the remaining gap exceeds 12 and a vehicle fits. Then cycle distinct squads in source order. Stop immediately on reaching target. Infantry alone starts with that cycle.
  For vehicles or aircraft alone repeat fitting passes and close with the cheapest eligible type. If closing with squads would overflow the departure, first try the smallest eligible vehicle covering the gap.
- Exclude leaders, bosses, noncombat carriers and support-only units from additions. For a unique-only combat list use ordinary escorts from that difficulty's pool. Validate a legal filler exists.
  Preserve post roles, class overrides, spawn index and train flatcar constraints. Use adjacent approved overflow slots for defenders. Never add stationary scenery, fixed placed actors or a second named boss.
- Scale each ground patrol separately and the whole pad flight once. Scale hostile Forge garrison and timed
  reinforcement lists only. Resolve the original muster survivors and train wave growth before adding units.
  Keep a boss on its own car. Keep friendly rewards, AI production, HQ starts and player arrivals outside the rule.
- Split HQ attacks after scaling. Minimize absolute CV difference, then headcount difference, then sum of absolute type-count differences. Keep a vehicle and squad on each side when two of each exist.
  Break remaining ties by authored ordinal. Alternate the heavy share starting at seat 1 on committed launches.
  Use bounded type-count dynamic programming with backtracking. Precompute fixed splits and cache rolled jobs. Local guards and patrols stay on route. Rail units take their assigned routes after unloading.
- Cap departures at 20 ground units and 10 per HQ, 12 per patrol or 5 strike aircraft. Smaller supply, formation, train or pad limits win. Send paired attack overflow at least 30 s apart as room opens.
  Keep one composition ID. Never rescale a split or follow-up. Report infeasible constraints before release.

**Files** — Game/Coop/Data/{Values,Resolve,Manifest}/, Game/Coop/Editor/Data/ and the generated and override folders.
The integrator handles module dependencies. P3 supplies source schema and test fixtures to P2 before any asset work.
**Dependencies** — No S4–S6 runtime dependency. S7 preserves resolved host jobs through P2. S1 checks content.
**Safety and risk** — Tool writes only under Generated/. No solo content loads during regular play.
Main risks are nested BP lists, mismatched estimates, source drift and double application.

| Proof | Drive and pass criteria |
|---|---|
| Unit goldens | Native Reichstag V → target → actual is 80→112→112, 104→146→148, 136→191→192, 248→348→348. Ironman repeats Brutal here. Normal split 76/72. Ground 48→68, air payload 52→76. Sorties 2/3/3/5/5. |
| Property tests | 100 seeds per difficulty per random source. Check all originals, eligible additions, target, exact split conservation, caps, stable ties and one last boss where configured. Compare small splits to exhaustive enumeration. |
| Commandlet | Generate twice then Check. Zero changed outputs on second pass, identical logical hashes, zero source writes. Unknown unit, missing reference and edited output each fail by name. |
| CoopData | Host spawns five fixture lists through P2. Compare applied roster counts and type keys on both peers. Require zero guest rolls and one scaling pass per job. Repeat with mismatched manifest and require zero release. |

## P4 | Two openings, one supply bay and shared films

**Goal** — Give each seat its own playable base, cargo and camera. Keep simulation on the host.

| Existing source | Constraint or reuse |
|---|---|
| Missions/ArrivalForce/MissionArrivalForceData.cpp:7–9 and MissionArrivalForceSubsystem.cpp:29,83–157,227–255,339–382 | Strike or fallback list, one HQ, literal owner 1, exact classes and nearest resource |
| SupplyPoints/SupplyPoint.cpp:102–121,230–269,325–365,425–441,615–696 | Quarter-second search, allied filtering in this checkout, owner note, one parking slot and loading timer |
| SupplyPoints/SupplyPointSubsystem.cpp:144–189,220–281,358–425,462–477 | One tracked truck, NextHuman, LoadedMask, owner-specific HQ, class, wallet and notices |
| SupplyPoints/SupplyTruckComponent.cpp:318–345,399,502 and Game/Net/Players/RTSTeamSupply.inl:1–26 | Stuck removal, allied access, delivery and partner preparation |
| Missions/MissionClasses/MissionBase/MissionCameraTour.cpp:14,70 and MissionCameraTourSession.cpp:497–538 | Player 1 reveal and immediate local skip |
| Same folder, MissionLocationIntroSession.cpp:101–161 and MissionCinematicTakeOverSession.cpp:124–158 | Local screen availability, separate skip path |
| Enemy/AirSortie/EnemyRunwayTakeOffCinematic.cpp:138,190–264,327–329 | Requires a running mission and aims at the live aircraft |
| GameUI/HoldToConfirm/W_HoldToSkip.h:29–65 and .cpp:141–164,228–246,272–289 | Slate Space capture, duration and OnHoldCompleted |

| Decision | Why | Rejected |
|---|---|---|
| One host arrival job per frozen seat. | Two independent deployments can finish in either order. | Running the single-owner subsystem twice |
| Retain S3/S5 allied checks and wallet routing where present. Add a keyed run per owner with one bay lease. | A returning truck must not erase the next player's job. | Two independent loading timers or a shared wallet |
| One host film clock and one persistent vote per human. | A local finish cannot release the other player. | Immediate local skip or simultaneous key holds |
| Continue simulation. Only S7 freezes the match. | Aircraft and arrivals move during shots. | Global dilation changes or pausing for a tour |

### Arrival

FCoopArrivalDirector uses the two P5 transforms, three lanes each and explicit crater bindings.
Resolve faction independently, including duplicate picks. Round 60% of the whole non-HQ force, halves up.
Reserve two harvester slots first. Store these reviewed lists in DA_CoopBerlin_Arrival.

| Faction | Centre | North | South | Total excluding HQ |
|---|---|---|---|---:|
| Strike Division | Pz III J, III J Commander, Wespe | 2 Pz I Harvesters, Scavengers | PaK 38, Sd.Kfz. 251 mortar | 8 of 13 |
| Breakthrough Doctrine | Pz IV F1, IV F1 Commander | 2 Pz I Harvesters, Scavengers | PaK 38, Jagdpanzer IV/70 Siege | 7 of 11 |
| Italian | Same as Breakthrough | Same | Same exact Siege class | 7 of 11 |

- Pending → Registered → Deploying → Ready. Track later Mobile and Destroyed separately. Suppress profile army, profile resource cards and duplicate S5 grants. Apply chosen commander, cards and variants once.
  Spawn one HQ and each lane by owner with stable request keys. Preserve exact class and projected formation slots.
  Register with the correct S4 seat before delivery callbacks. Validate async results and discard duplicate completions.
- On first deployment grant each owner exactly 600 Radixite, 200 metal and 100 vehicle parts at every difficulty.
  Match storage capacity before credit. Publish one S5 transaction. Redeployment, film skip and reconnect grant zero.
  Assign both harvesters to that seat's field. Bind the local camera to its own start and restore that view after intro.
- Report OpeningReady once both jobs settle, including recorded destruction. Never wait for a destroyed HQ to deploy.
  A missing spawn is a setup failure. Retry a transient blocked spawn on a validated alternate slot with the same ID.
  Fail explicitly if no slot works. Never silently drop a unit or convert setup failure to defeat.

### Capture and dispatch

- FCoopSupplyCoordinator binds the actual crane point only. Keep bRunsSupplies off on the relay flag.
  Reconcile the merged S5 implementation before adding hooks. Never start a second capture poll or dispatch loop.
  Use the existing eligible squad and vehicle predicate. Collapse both humans into one side at each 0.25 s sample.
  Retain the current allied progress representative. Otherwise use first eligible capturer, lower seat on a tie.
  Allied substitution preserves progress. Both teams stall. Empty relaxes. Keep bEnemyCanCapture and authored durations.
  Use the representative for the W map owner and flag tint. Both allies see the same friendly bar and icon.
- For each (point, capture generation, owner) run Idle → Dispatched → Approach → Loading → Leaving →
  Returning → Credited or Lost. Allow at most one outstanding truck per owner and one approach or bay lease total. Start with the capturer. Use each owner's available HQ, faction truck and full SuppliesPerTrip.
  Keep authored preparation, dispatch and loading delays. Give the next load to the partner after success. Dispatch the partner once the exit clears even if the first truck is still returning.
  For one-shot points finish after one successful load per eligible owner. Repeat this pair for repeating points.
- Keep a due bit through spawn failure or death before load. Retry using the existing delay. Let the partner proceed if an HQ is unavailable. Restore its turn on redeploy. Retire a destroyed HQ's unissued runs.
  Loss after loading consumes that trip. No cargo transfer to the other wallet. On actual team change cancel unfilled jobs, release the lease and recall survivors. Preserve already loaded cargo
  for delivery to its original owner if that HQ survives. Validate trip ID and delivered bit before credit. Re-resolve keys after loading broadcasts, spawn and recall. Ignore stale generations for the new bay.
- Publish owner changes and persistent loading state through world facets. Use normal M1 movement and M2 looks. Send team capture once through P1. Use S5 Notice for private dispatch and amount actually stored.
  Snapshot current bay occupant, phase, timer and cargo presentation. Preserve the authoritative queue on the host.

### Host film timeline

FCoopFilmDirector owns Idle → Scheduled → Playing → Ending → Finished.
UCoopFilmPresenter handles a single local camera, bars, prompt, subtitles, sounds and HUD restore.
Use the S1/S7 undelayed host clock mapped to simulation time. Never use raw local world start or free-running Slate time for shots.
Schedule ordinary starts and unanimous skips 500 simulation ms ahead at normal rate, adjusted for clock rate.
Clamp to the natural end. Late receivers seek or finish immediately. Record skew. Never wait on local media callbacks.
Use one local screen owner. Close incompatible menus before takeover and queue lower-priority cues.
Do not let a local busy screen drop a shared shot. Keep host input fences active at execution for both seats.

| Cue | Authoring and host continuation |
|---|---|
| Opening | One instance spans location intro, crater line and wait, Zoo/Leitturm tour and closing line. Verify 37 s and 7 + 11 s shots. Skip cancels all remaining presentation segments. Deployment and grants continue. |
| Reichstag | Start attack clocks at alarm. Use the tagged siren and Shield focus, documented 6.5 + 5 s. On end or skip run ResponseForce continuation once. |
| Sturmovik | P2 preannounces first real aircraft, runway route and predicted 60 m remaining crossing. Schedule against its host trajectory. Verify 9 s and LS_Berlin_SturmovikTakeOff. Keep sorties independent of the shot. |

- Keep the Sturmovik window clear by scheduling the first roll after any outstanding longer film.
  Use the sequence for local presentation. Compute framing from the authored runway and aircraft pose at the shot stamp.
  Use the trajectory until a replica resolves. If destroyed, end on a host stamp for both players.
  Never create a guest aircraft simulation. Use S6 temporary reveal intervals for both viewers, with explicit expiry.
  Keep camera-only visibility out of target authorization. Restore previous camera, fog, input, audio and HUD exactly once.
- Use one UW_HoldToSkip above bars and subtitles, Z-order 8. SetHoldDuration(1.0). OnHoldCompleted sends R Vote(instance, completed hold) once. A local host uses the same handler.
  Validate endpoint seat, generation, round, active interval and unpaused state. Do not accept a claimed seat or mask.
  Reject votes before one second of possible unpaused viewing. The widget measures continuous physical hold. Store the bit until end. Show 1/2 on both screens. Release does not revoke a vote.
  At 2/2 publish one W skip stamp. Finish once at min(skip, natural end). Require a new press for the next film. Ignore repeats, old instances and late votes. Natural end clears the mask even without votes.
- S7 Freezing finishes the current step. Stop timers, camera seeks, audio, reveal expiry, runner age, AI,
  loading and all progression. Reset unfinished holds. Keep accepted bits. Pause overlay takes input priority. Preserve start, end, skip and frozen simulation stamps. No timeout advances simulation.
  Apply S7 section 5 before posing at section 6. Seek only the active segment. Restore committed votes and remaining time. Resume at S1 T without replaying the opening, past lines, grants, spawns or dispatch.
- At End Wait or 180 real seconds, S7 delegates both armies to the host. A control grant cannot invent a guest vote. If a vote is missing let the film end naturally. A retained guest vote still counts.
  Rejoin only through a host-opened paused window. Revoke delegated rights before accepting fresh guest orders. No new host BeginPlay. No migration. Match result cancels takeover presentation before debrief.

S7 wall-clock control must reach the pause overlay even during cinematic input mode.
While frozen, remove the hold input processor and prevent votes. Require a release before rearming.
Use an applied vote bit as acknowledgement. Discard local pending votes from an old generation.

**Files** — Game/Coop/Players/{Arrival,Supply,Films}/, SupplyPoints/** adapters and COOP arrival and film assets.
The integrator owns S5 inline files, controller input, vision and S7 glue. Keep the original widget and solo sessions read-only.
**Dependencies** — S4 order fence and seat authority, S5 HQ and wallets, S6 reveal lifetime, S7 freeze and rights.
**Safety and risk** — Only the co-op provider instantiates these jobs. Preserve the existing solo supply path.
Test input surviving a hidden HUD, re-entrant bay callbacks and time drift across resume.

| Proof | Drive and pass criteria |
|---|---|
| Unit | All 9 faction pairs × 5 difficulties. Check lists, exact Siege, 2 HQs, 4 harvesters and 1,200/400/200 total across two wallets. Repeat deploy and duplicate callbacks with zero extra grants. |
| CoopPlayers | Deploy in reverse order during a skipped opening. Require correct owner for every unit, 4 correct harvest targets and two equal starting grants before any spending or harvest. |
| CoopSupply | P2 starts, P1 joins then replaces. Zero allied stalls. Add P3 for 8 polls with no progress. Require four full loads in order 2,1,2,1, maximum one lease and two credits each. Repeat with death, team change, missing HQ and a one-shot point. |
| CoopFilms | Drive all 3 cues using input callbacks. A 0.99 s release gives zero votes. Two separate 1.01 s holds give 1/2 then 2/2. Duplicate first vote gives no skip. Require one end per peer and skew ≤50 ms clean or ≤100 ms loss5. Verify simulation advances. |
| CoopFilmResume | Disconnect at 1/2, in a bay load and after a skip commit. Hold 10 real seconds with zero simulation delta. Rejoin within the window, compare shot time within 100 ms and count one continuation and credit. Exercise End Wait and full 180 s timeout separately. |

## P5 | Map and content gate

**Goal** — Ship one validated level with two independent human starts and one Soviet home.
Use Content/RTS_Survival/Maps/GerMissions/Ger_Berlin.umap as a read-only source.
The only destination is Content/RTS_Survival/Maps/COOP/Coop_Berlin.umap. Keep Maps/COOP/ ignored.

| Evidence | Implication |
|---|---|
| Game/Net/Lobby/RTSCoopMatchSetup.cpp:77–94,108–123 | Berlin package already has a key. Human StartIds are 1 and 2. |
| Game/Net/Start/RTSMatchGameMode.cpp:17–50 | Travel mode copies the authored mode's class defaults. It does not run its BP startup graph. |
| Source/Tools/BerlinMap/berlin_map_build.py:230–237 | Existing RTS start, engine start, manager and enemy controller need separate review. |
| Source/Tools/BerlinMap/mission/wire_berlin_stages.py:24–54 | Two root missions, per-instance triggers and asset overrides. Never run this solo writer against the copy. |
| Missions/Berlin/Alarm/Mission_BerlinStayUndetected.h:132–135,172 and Missions/Berlin/ForgeStation/BerlinForgeStation.cpp:33–37 | Patrol IDs and alarm and station tags |
| Missions/Berlin/Reichstag/BerlinReichstagWaveData.h:61 and Enemy/AirPatrol/EnemyAirPatrolBase.h:86–94 | Placement IDs are distinct from editor labels. |

| Decision | Why | Rejected |
|---|---|---|
| One ACoopBerlinBindings actor plus DA_CoopBerlin_Map under COOP/Coop_Berlin/. | Validate level references locally and keep tuning tracked. | Looking up editor labels during gameplay |
| Give the copied level one writer. Distribute that exact package. | Independent duplication changes actor keys and checksums. | Recreating the map on each PC |
| Preserve the S2 catalogue and S1 travel mode. | The owner already picked the map. | Starting solo Berlin or registering a standalone skirmish |

### Binding checklist

`Coop.*` tags below are new actor tags. Other names are existing IDs, documented tags or labels to verify.
Bind labels through explicit actor references and stable keys. Do not query labels in cooked builds.
Validate singleton counts, types, owner, required components and finite in-bounds transforms before Ready.

| Key or tag | Required binding |
|---|---|
| Coop.Bindings, Coop.Manager | One binding actor and one BP_CoopMissionManager. No solo manager or placed live enemy controller. |
| Coop.Start.1 and Coop.Start.2 | One anchor each. Children for camera, HQ footprint, alternate slot, Centre, North and South entries and formation lines. |
| Coop.Field.1 and Coop.Field.2 | Separate crater roots with resource members and two accessible harvest slots each. |
| Coop.SovietHome | One anchor with yaw, home volume, HQ footprint, building registry, fields, trainer exits and defence sites. Soviet S3 StartId stays 0. |
| BerlinPatrol_Central, BerlinPatrol_North, BerlinPatrol_South | Three unique ground spawner IDs. Retain waypoints and routed access to both HQs. |
| AirPatrol_South | One air base, four operational landing points, approach and patrol points. AIRPAD_Pad_1..4 are visual. |
| RT_AttackWaves and RT_Base_Rus_Building_Factory_1 | Wave ID and linked factory reference. Verify BerlinReichstagFactory targets and factory death binding. |
| RT_HeavyTankBattalion and BLV_SturmovikSorties | Bind muster and runway actors by reference. Preserve factory link, approach, muster slots, roll, lift-off, climb and exit points. |
| BerlinReichstagAlarm and Coop.Forecourt | Siren actors with PlaySiren and one runner volume at the fallback rally. Verify trigger 2, 20 m around (2600, -15994). |
| ForgeStation and BerlinFieldHospital | Station, posts, targets, sight centre, relief landing zone, hospital door and rallies. |
| BerlinRelayRoofGun and BP_Berlin_RelayFlag | Difficulty gun group, Zoo approach and infantry bunker volume. Flag is capture-only. |
| RY_Rail_Main, RY_Target_Ramp, RY_Target_SwitchTower | Train path, unload and exit slots, two salvage targets and route legs to both bases. |
| SupplyPoint_Crane | One BP_SupplyPoint_TowerCrane, flag, crane, approach, bay and exit. Remove the SPR_Crane redirect. |
| Coop.POI.* | Bind CellarPeople, DemeterPod, Ju52Crash and other proximity or reward sites from the copied instance manifest. |

Use the documented (13542, 44444), yaw -90° as the first HQ starting reference.
Keep its crater near (17300, 47300). Open the left flank in camera view for the second start.
Remove only blocking ruins, debris and collision there. Move the Flak 88 and Flakvierling bunkers to the widened edge.
Keep the metal depot reachable. Assume the second crater is present in the finished copy. Bind it explicitly.
Prepare a top-down layout picture once the copy exists. Mark six lanes, build areas, glider runs and both truck routes.
Clear ground beside the Reichstag away from the runway, rally, muster and exit routes. Supply separate metal and Radixite.
Validate all four navigation agents, formations, building sockets, concrete, wall bounds, fog extent and minimap projection.
Use legged paths for long distances. Test both 70 m relief approaches for clipping.

**Files** — Game/Coop/Map/, Game/Coop/Editor/Map/, tracked map definition and preview, ignored level and its build data.
**Dependencies** — S4 reachable placement and interaction, S5 starts, S6 bounds and visibility, S7 stable map identity.
**Safety and risk** — Solo level and skirmish catalogue remain untouched. Validate Level Blueprint and external packages.
Stale local map copies and editor-only references are release blockers.

| Proof | Drive and pass criteria |
|---|---|
| Unit and commandlet | FCoopMapValidator on fixture bindings and saved copy. Remove one tag, duplicate a spawner and set a Soviet placement to 2 in separate fixtures. Require three named failures before T. |
| CoopMap | Load through the lobby on two processes. Match manifest, map checksum and inventory. Count 2 human starts, 1 AI home, 3 HQs after deployment, 6 traversable lanes, 4 pads and zero unauthorized starts. |
| CoopBerlin | Run real content through quiet check, alarm, paired wave, supply, film, reconnect and relay win. Require all package invariants, one result and identical final revisions. Repeat a loss and a mismatched map refusal. |
| Balance follow-up | Ten fixed-seed Normal pairs with swapped starts. Repeat worst overlap on Brutal and Ironman. Log contact CV, loss CV, script wait and trip times. Review waits over 120 s in half the games. |

## Parallel plan

Use four implementation worktrees and one integration owner. With three implementers combine C and D,
starting C's resolver and D's opening fixtures first. If the integrator takes P5, transfer the whole P5 row from C before opening the level.
Ownership below is exclusive. Each package includes its own tests, smoke subfolder and comparator module.

| Writer | Files and assets | Can start with |
|---|---|---|
| A | P1 Game/Coop/Missions/, COOP/Coop_Berlin/Stages/, manager BP and cue catalogue | Fake HQ, alarm, rail and film events |
| B | P2 Enemy/ under Game/Coop plus existing Enemy/** hooks | Stub values, two target transforms and fake clock |
| C | P3 Game/Coop/Data/, Editor/Data/, Generated/ and Overrides/. Then P5 Map/, Editor/Map/, definition, preview and sole level save | Source manifest, synthetic bindings and split goldens |
| D | P4 Game/Coop/Players/, existing SupplyPoints/** hooks, DataAssets/Arrival/ and Films/ | Seat doubles, bay fixture and synthetic aircraft trajectory |
| Integrator | Game/Coop/Contracts/ and context, all Game/Net/** outside owned smoke folders, Game/Players/**, controller, UI, fog, module, cook, harness and version files | S8 adapters, fake providers, registry and compatibility tests |

1. Integrator publishes contracts, fixture map bindings, no-op registrations and one wire allocation.
   Other writers consume the same baseline. No parallel changes to shared headers, scripts, modules or binary levels.
2. Build A–D independently against doubles. Merge C's values first. Connect B's jobs to A and D through contracts.
   C validates the map while A finishes copies and D validates arrival lanes. Only the designated map writer assigns level references.
3. Integrator reconciles S4–S7 hooks once. Replace doubles, test negative content cases and run each drive.
   Add a combined LAN case on the real map and a clean versus loss5 pair. Keep production Berlin distinct from fixture selection.
   Gate release on headless, editor, packaged LAN and solo regression evidence. Estimates exclude balance iteration.

## Editor steps

1. Work from a neutral editor level. In Content Browser open /Game/RTS_Survival/Maps/GerMissions. Drag Ger_Berlin to Maps/COOP/ and choose **Copy Here**. Rename the copy Coop_Berlin in that folder.
   Verify the destination package before opening it. Never save Ger_Berlin. Never use Save All.
2. Inspect World Settings, Levels, external actor storage, lighting data and Level Blueprint in the copy.
   Record the placed manager's 17 instances, triggers, defaults, overrides, graph references and order before replacing it.
   Disable inherited profile starts, mission creation, enemy training and single-player win or travel events in the copy.
3. In /Game/RTS_Survival/Blueprints/Missions create COOP/Coop_Berlin/Stages, DataAssets and Films. In GerCampaign/Berlin filter Mission_Berlin_ and verify all 17 names against P1.
   Account for SupplyPoint as excluded. Select the other 16, drag to Stages and choose **Copy Here**.
   Do not move originals or create children of the solo Blueprints. Rename only copies to `Mission_CoopBerlin_<suffix>`.
4. Open each copy in the full Blueprint editor. Record specialized defaults before File → Reparent Blueprint.
   Choose UCoopMissionStage for the 12 retained base copies and the four named siblings in P1 for the others. Search by reflected name without the U prefix. Recreate lost inherited settings from the manifest.
   Replace solo start, complete, fail, scheduler, trigger, widget, portrait, camera, spawn and victory nodes with co-op events.
   Remove old parent calls. Compile each copy and fix every broken pin before saving it.
5. In Class Defaults, graphs, variables, arrays, maps, casts, trigger objects, class comparisons and soft references,
   replace every source stage link with its co-op ID or copy. Remove SupplyPoint and its 140 s trigger. Remove Arrival's ReichstagTraining assignment. Replace both patrol attack branches with the P2 alarm event.
   Inspect Reference Viewer and run the dependency validator including soft paths and instance overrides.
6. Generate P3 data and run Check. Assign generated sources, all difficulty maps, rail settings and factory links.
   Copy the arrival values into the P4 asset. Duplicate the Sturmovik sequence into Films and retarget its bindings.
   Register film cues, sounds, subtitles, markers and the hold widget. Verify timings in the actual assets.
7. Create BP_CoopMissionManager from ACoopMissionManager. Place exactly one in the copy and remove the old manager.
   Create 16 fresh entries with stable IDs. Set Arrival and Patrols as roots. Rebuild completed, failed, fleeing,
   sight and proximity triggers from the recorded instances. Set the response to accept the stealth failure edge.
   Check the source against Source/Tools/BerlinMap/mission/wire_berlin_stages.py:24–54. Do not reuse its array indices.
8. Add the P5 bindings and complete every checklist row. Remove competing controller and retake actors.
   Change Soviet placements, spawns, fallback, buildings and aircraft to 3. Preserve explicit human and neutral overrides.
   Set up the start areas, home fields and exits. Disable autonomous hostile starts. Keep map-authored class defaults for S1.
9. Rebuild navigation and required level data for the copy only. Save selected co-op packages, close and reopen.
   Verify triggers, exact class references, collision, train path, AI building sites, camera framing and both truck routes
   through the single crane parking spot. Check painted and Camo Soviet hulls, turrets, infantry, weapons, buildings, aircraft and icons on both screens. Use co-op material variants where masks are missing.
10. Validate the reloaded map, dependency manifest and cooked package list. Include Coop_Berlin and all soft assets.
    Hand-copy the same ignored map and any companion packages to the second development PC. Compare checksums.
    Ship the map in both full installs. Run the real LAN cases and verify no source package was dirtied or saved.

## Questions for the owner

None block implementation. The editor checks above resolve content facts. The proposed tuning remains measurable in playtests.
