# M2 event stream integration

Paths use unique file stems under RTS_Survival unless specified. The first 23 rows count hand-back requests by top-level bullet (the smoke stamp is one request). The final eight rows track integration findings separately.

|From|To|File and function|Disposition|
|---|---|---|---|
|A|B|InfantryWeaponMaster SetAutoEngageTargets, SetEngageSpecificTarget, SetEngageGroundLocation, InitiateAutoEngageTimers, InitiateSpecificEngageTimers, AutoEngage, SpecificEngage, GetClosestTarget, OnTargetsFound|Block and count. Keep setup and animation live.|
|A|B/core|RTSNetWeaponPlayers Burst, RTSNetEventNotes CollectTraceBurst, RTSNetEventWire Body, RTSNetSoldierLife ApplyWeapon|Match revision and retry for 300 ms.|
|A|D|ScavengerComponent, RTSNetSoldierCombat NetCopy_ApplyActivity|Allow equipment access and replay.|
|A|B|ParachuteDescentComponent and RTSNetSoldierCombat NetCopy_ApplyActivity|Carry actual montage to copy, stop on exit.|
|A|core|RTSNetHostSquads ReadMember, RTSNetClientSquads DrawPuppet|Keep existing acknowledged initial anchor, skip seated draws.|
|B|A|InfantryWeaponMaster SetOwningPlayer|Pass world to InitTargetStruct.|
|C|core|RTSNetRuntimeActorKinds ReadWreck, ApplyWreck|Append and bind crash source on initial and moving records.|
|C|core|RTSNetComponentLooks ReadComponent, ShowComponent|Skip flying parts, blend settled transforms.|
|C|core|RTSNetSmokeEvDeathsStatesDrive TickEvDeathsStatesDrive|Connect vehicle scenarios. Additional fixtures and assertions tracked below.|
|C|A/core|RTSNetSoldierLife NetCopy_NoteDeath, NetCopy_PlayDeath|Conditional only. Keep design's local corpse limits.|
|C|gameplay|SovietCounterattackMission Positions_Poll and Arrival_FindAircraft, MissionBaseBuilding GetPlayerNomadicsOfType, LumberMillMission StartDefence, SkirmishWallComponent FindDeployedHQ, SkirmishDifficultyBonusComponent PromoteNewUnits, RTSVehicleNavFootprintSubsystem RepathVehiclesCrossing, RTSAmbientUnitDuckComponent GetIsAnyUnitNear, RTSWorldDock FindHarvester, RTSWorldTimers FindTruck|Skip dead vehicles.|
|C|gameplay|SecureBaseMission PollAssaultTrigger, SurvivalPointsOfInterestSubsystem FindThreatNearHerd|Skip dead HP pawns only.|
|C|gameplay|CPPController SetupPlayerHQReference, RTSBlueprintFunctionLibrary DestroyAllTankMastersInRange|Exclude dead cast results.|
|D|core|RTSNetMatchBootstrap OnGameModePostLogin, logout|Register and release guest slot.|
|D|B/C|WeaponAbilities OneShot, RTSNetUnitPlayers PlayImpact|Forward runtime and pawn cues to world handler.|
|D|core|RTSNetClientRuntimeActors Remove|Hold pickup before death hold.|
|D|core|RTSNetClientDeaths Waiting|Exclude persistent playing map poses.|
|D|A|SquadReinforcementComponent Reinforce|Send owner notice before local filter.|
|Core 2|C|HealthComponent BeginPlay, TakeDamage|Register and observe client debits.|
|Core 2|B|WeaponData InitWeaponState, OnActorKilled, InitRandomBurst, FluxDamageHitActor_DidActorDie|Register kills and gameplay rolls, probe combat decisions.|
|Core 2|B|WeaponFlights NetCopy_Flights, Launch, PlayHit, NetCopy_AdvanceFlights|Count live shots by actual membership.|
|Core 2|D|PlayerAudioController BeginPlay, PlayVoiceLine|Count guest radio on host.|
|Smoke|core/tools|RTSNetClientSoldierTable ApplyPrediction, RTSNetClientSquads SetSoldierHidden and Tick, RTSNetSmokeSquadLines LogClientSquadTracks, compare_net_smoke_soldier_position.py|Log latest applied entry at render time and replay loss.|
|Integration|combat|Weapon, order, acquisition, callback and ability gates|Consolidate ownership check and count once on rejection.|
|Integration|tests|RTSNetVehicleScenarios|Require development automation as well as map tests.|

|Integration|unity|EnemyAirDrop and PlayerAirDropSubsystem GetAbilitySet|Isolate the enemy helper. Qualify affected file-local namespaces and disambiguate ground recovery helpers.|
|Integration|A|RTSNetInfantryPlayers NetCopy_ReadSquadMode|Read the const command data accessor instead of a mutable interface method.|
|Integration|A/core|RTSNetObjectStates Note, Feed and apply|Version weapon and parachute independently per actual soldier object. Do not reuse a predecessor's version for a new occupant.|
|Integration|core|RTSNetClientEvents Apply, Retry and RTSNetEventDeliveryTests|Keep unresolved deaths even before a roster is known. Add a regression for delayed resolution.|
|Integration|smoke|RTSNetSmokeSubsystem RunClientGateChecks and RTSNetSmokeEventLines NoteOwnFire|Separate the deliberate gate 2 request from unsolicited client gameplay.|
|Integration|C/tools|RTSNetSmokeFight ScenarioEvent, RTSNetStateSender Commit, compare_net_smoke_deaths_states.py compare|Correlate the scenario by actor key and field across processes. Reject missing fixtures, missing transitions and duplicate deaths.|

22 active requests implemented and one conditional decision retained. Eight integration findings counted separately by problem, not by file or call site. The fixture request provides native selection, orders, recording and assertions. It needs a suitably populated map. No map assets were authored. The original package reports are historical. See [A](EventStream_PackageA_M2_Multiplayer.md), [B](EventStream_PackageB_M2_Multiplayer.md) and [C](EventStream_PackageC_M2_Multiplayer.md). The D and smoke originals remain under Saved/Multiplayer.

## Interface audit

- The weapon revision was absent across source, writer, reader and player. The first weapon byte now reserves bit 7 and an optional little-endian uint16 follows. No extra bytes for revision zero. The known swapped sample is `01FE8903890201051478563412`. Soldier class paths and the actual parachute montage use different reliable facets. The montage facet is 12. The revision is a state identifier, never a client weapon choice.
- Core event functions and package handlers were compared across call sites, declarations and definitions. No further conflicting package definitions, missing required event play bodies or unresolved Game/Net/Events overloads were identified by inspection. Optional interface defaults remain. Death goes through the native death interface. The empty package-specific smoke drivers are listed below. No dynamic call coverage was measured.
- Native fire guards across combat orders, soldiers, team guns, turrets, hulls, vehicles, aircraft, projectiles, mines, abilities, timers and target callbacks. A rejected path records once and returns before nested entry points. Setup, client trace presentation and animation remain available. A gate is not proof that no caller tries it. The fight must record no unsolicited attempts. The shutdown probe receives an empty result and logs EVT_TARGET_PROBE. Gameplay roll probes measure reaching a roll after authority checks.
- Protocol 12 carries the host roster generation in Look batches. Squad roster 3 and world format 6 are unchanged. Pool, object and death records use world tags 4, 5 and 6. This integrates the unreleased M2 wire layout. Run matching binaries on both sides. Protocol 9 added burst cancellation. Protocol 11 adds the drop trajectory and changes the channel handshake. Protocol 10 added the hidden infantry origin, duplicate-safe burst batches and pawn playback acknowledgement.
- Static review covered 406 changed or new C++ headers, sources and included implementations. Checks covered project include resolution, include cycles in the scanned project graph, generated header placement, test guards, candidate unity collisions, format arguments, caller signatures, const access, exports and file growth. The smoke subsystem's second RunClientGateChecks definition is the mutually exclusive non-map branch. Moved implementations stay in their original translation unit via rooted includes. New reflected fields reviewed were network map agreement data and weak object references under project ownership rules. No added Blueprint-callable API or new module export.
- Scans are heuristic. The whole-module scan could not decode ExplosionTypeSystems.h and EnemyWorldPersonality.h as UTF-8. Neither is in the changed set. Static checks do not establish UHT acceptance, overload resolution, unity order, engine lifetimes or presentation.

## Integration decisions

|Decision|Why|Rejected|
|---|---|---|
|Use one connected-client rejection per gameplay entry|An external callback can bypass its normal caller. The host still needs the original path.|Blocking cosmetic calls or relying on a single outer order gate|
|Keep the seat creation anchor and suppress drawing while seated|A late join needs a puppet before attachment. A movement sample can pull it off a carrier.|Dropping the initial anchor|
|Wait at most 300 ms for the right weapon and include the wait in lateness|A stale child can play a different gun and sound. Retry uses a weak owner and copied values.|Firing whatever is currently attached|
|Replay the configured montage and scavenging equipment|Only the cast and the equipment defaults identify the correct assets.|Choosing a generic asset or executing the ability on the guest|
|Play late deaths in full, including reset and pre-roster waits|Owner ruling. Expiry must not turn a death into disappearance.|400 ms end-only rule or expiring an unresolved death by age|
|Keep local corpse limits|The design allows local presentation budgets. Host corpse choice was conditional.|Consuming the pitch bit or synchronizing corpse selection|
|Bind crash source before presentation and blend only settled parts|Avoid showing intact and broken aircraft together or interrupting a throw.|Sampling physics transforms throughout flight|
|Exclude dead HP actors during linger|Hidden replicated bodies must not affect threats, missions, rewards or cleanup.|Filtering every noncombat actor using an HP assumption|
|Use registered guest number 2 for the two-player default|The notice recipient must resolve before local audio filtering. Preserve existing client registration.|Broadcasting personal cues or inventing lobby assignment data|
|Hold removed pickups and ignore persistent map poses in drain counts|A pickup is a transient cue source. A fallen prop may legitimately persist.|Destroying the source first or waiting for scenery to disappear|
|Grow radixite locally and deterministically|Owner ruling. Replicate the shared starting state and test the explicitly driven exception separately.|Streaming growth or exempting all locally spawned pools|
|Measure actual runtime branches and flight membership|An absent probe or duplicate launch must not fabricate a pass.|Comparator defaults for missing counters|
|Use real addressed fixtures and log missing ones|Class assets and a suitable map cannot be inferred. Synthetic events would bypass the requested hooks.|Inferring successful playback from host orders alone|
|Judge each loss row at its own applied stamp|A future prediction endpoint and the speed of a correction blend both overstate the available travel.|Widening the cap for a prior reversal or inventing stamps for old logs|

## Soldier loss replay

The client smoke timeline tracks accepted prediction entry times separately from interpolation endpoints. At render t, entry_t is the last applicable stamp at or before t, or -1. Discard history on discontinuity. No protocol change. Only unseen, known-course rows beyond 200 cm can use the loss allowance. Group repairs by soldier and stamp, and require every row to fit 200 cm plus host speed times min(t - entry_t, 0.30 s). The number of groups cannot exceed the smaller of moving resends and lost batches. Missing, invalid and future stamps leave the row in the ordinary maximum. Check the absolute travel cap independently.

Replaying the supplied results with write_squad_checks gives **PASS** for m2c_all (seen max 12.5 cm, unseen max 12.7 cm) and **FAIL** for m2c_all_loss. There are 25 moving resends and 217 lost batches. No old stamp exists for Q:7:1 and Q:7:4 at 69.2383 or Q:7:2 at 63.0115. A new run is necessary to classify their actual entry ages.

Evidence under Saved/Multiplayer/m2c_all_loss for Q:7:4, outside both views, with a 0.50 s host tick follows.

|Log line|Host-clock time|Observed motion in cm|
|---|---|---|
|host.log 16496|step 68.5630|x 5608.6, vx -500|
|host.log 16549|step 69.0600|x 5857.3, vx +500. The previous projection was 5360.1, already 497.2 cm behind.|
|host.log 16677|step 69.5600|x 6106.9, vx +500|
|client.log 19214, 19244, 19275|68.6368, 68.8374, 69.0381|x 5571.1, 5470.8, 5370.5. Still facing 180 degrees.|
|client.log 19306|69.2383|x 5477.9, y 104, z 240, yaw -130.06, apparent speed 6980.8 during correction|
|client.log 19385|69.4394|x 6046.7, yaw 0, speed 500|

The host had reversed on the **previous** step. The bracket containing 69.2383 is straight. Interpolation gives x = 5857.3 + (6106.9 - 5857.3) * 0.1783 / 0.5 = 5946.3, y = 103.4, z = 241.9. The 3D error is 468.4 cm. The client followed the old course and was still correcting. The logs do not establish which packet was lost. Even the full 200 + 500 * 0.30 = 350 cm allowance fails by 118.4 cm. This is a real observed position failure, not a basis for relaxing the comparator.

## Design coverage and outstanding work

This lists omissions and approximations by design section. No live measurements or asset verification are implied.

|Section|Remaining gap and reason|
|---|---|
|0.1-0.3, 1.1-1.3|The inventory is a target. Static review cannot validate fairness, all callback paths, rendered quality or the modeled fight load. The system-specific gaps follow below.|
|2.1-2.5, 2.12|Stage 1 batch layouts and model examples remain the contract with the revision extension above. No compatibility conversion for older peers or live guarantee against sustained assured backlog. The sender and receiver have finite windows and queues.|
|2.6-2.7|No universal timestamp for reliable world snapshots or historical transient playback on join. Soldier Look and MountAim infer generation on receive and can cross slot reuse under reordering. No additional generation byte was inserted into those batch headers. State cadence and correction under loss remain unmeasured.|
|2.8-2.11|Relevancy uses a common sound range and margin, without per-asset audibility or verified competitive fog. Seeds reproduce selected choices, not physics. Unresolved ordinary events have a bounded retry. Deaths have a separate queue and follow identity and departure evidence. Explicitly gone actors cannot replay. Real budget, shedding, latency and standalone costs require measurements.|
|3.1|Sticky motion, cancellation, rifle grenade flight and knockdown recovery are approximate. Unknown throws can lack explosion settings after retry. Loop aim uses yaw and range. Class and montage loads can hitch. Dedicated suppression, repair and capture feedback needs graph and HUD review.|
|3.2|Lost launch context gives a generic orphan effect. No full rail charge, shrapnel fan or individual rocket reload presentation. Missing managers, assets or launchers can suppress effects. Strafe uses flat ground, continuous cadence is local, ground fire merging and airburst probing stay authoritative. Homing changes and late bomb or missile timing need live comparison.|
|3.3|For a replicated pawn with an outstanding death the host waits for playback confirmation before starting the 0.7 s retirement tail. Disconnect or the bounded host deadline releases the wait. Staged aircraft finish skid, blasts and debris first to preserve effects through 2 s. Unmatched callbacks may persist until teardown. Late join is limited to surviving snapshots. Wreck trailers exceeding 640 bytes fall back to ordinary component looks. No settled bone equality test.|
|3.4|Unsplit facets above 800 bytes cannot fit. Large fields page above 150 holes and delta addressing covers 16 slot components. Procedural connections assume one spawner per source, stable order and byte indices. Proxy identity assumes stable unique XY, no heading input and successful discovery. Local apartment transforms, cell edges, rubble, navigation and Chaos can differ. Silent graph swaps need asset review.|
|3.5|No exact socket, embedded pitch or recoil proof. An unresolved aim actor can leave a mount idle until the next update. Live turret yaw can differ during a seeded death.|
|3.6|Personal cues require an assigned player. No nondefault lobby assignment transport, complete mission or ability announcer mapping or measurement of audible output. The native fixture uses guest 2.|
|3.7|No full XP, threshold UI or module popup parity proof. Crane selection uses a matching vehicle within 5 m, docking encodes four bays and four fill levels, and additive scavenging supports 255 parts with a live source. Pool growth stays local by ruling.|
|4.1-4.5|Native interfaces are integrated. Dedicated infantry, weapons and world/audio smoke ticks remain placeholders. No authored fixture map or asset changes. The C drive selects suitable existing actors and reports gaps.|
|4.6|Generic safe sites do not supply a guaranteed wall, trees, apartment, air strike or barrage. Missing facet and wreck coverage fails the comparison. Dispatch and sound calls are proxies. No exact allocation trace, separate full-duration combat window or rendered comparison.|
|5.1-5.4|Outstanding dependencies include asset setup, matching builds, a representative map, external lobby integration and live stress tests. Owner rulings supersede the dated death expiry and pool alternatives. No measured performance or acceptance claim.|

## [BP] editor audit

No graphs were opened. Verify these together on host and guest.

1. Soldier first weapon creation and swaps, SetupOwner, ownership, auto-engage calls, animation slots, montages and notifies. Confirm callbacks cannot initiate targeting, gameplay rolls, damage or spawning on copies.
2. Grenade defaults and throw notifies, parachute montage and landing, weld equipment and cleanup, garrison sockets, seats, cargo, team gun crew, deployment and reload.
3. Weapon sockets, pools, muzzle, recoil and embedded turret pitch, standalone turret death cleanup, ability assets, air strikes, bombs and missile effects.
4. BP_OnUnitDies, collapse and spawn routing, delayed cleanup and direct DestroyActor bypasses. Check wreck choice and capture, explosion graphs, aircraft breakup, expansion pit overrides, silent prop collapse and swapped remnants.
5. Health and shield bar callbacks including BP_OnHealthChanged, thresholds, fire, module damage, XP and BP_OnUnitLevelUp. Confirm visual callbacks never apply rewards or gameplay twice.
6. Truck conversion, harvester, docking, crane, capture and supply animations, scavenge, reinforcement and mission reward recipients. Check Blueprint actor searches ignore lingering dead bodies.
7. Procedural wire and spline generation, fracture, rubble and collision, field slots, and BP_RadixitePool_Siedetopf local deterministic growth without extra independent spawns.
8. Personal radio and announcer routing, mission and ability recipients, audio attenuation and one-shot or loop starts and stops. Compare sound actually heard and muzzle timing to host footage.

## Fight acceptance

From Source in PowerShell, with matching map-test-enabled builds and the smoke harness configured, run separately from DriveScale and DriveEvents.

```powershell
.\Tools\Multiplayer\run_net_smoke.ps1 -DriveFight -Label ev_fight -Seconds 120
.\Tools\Multiplayer\run_net_smoke.ps1 -DriveFight -Label ev_fight_loss -Seconds 120 -BadLine loss5
```

The runner enables RTSNetEventsOn, NetSmokeDriveFight and RTSNetTeamWeaponGuns on both processes, restores sound and invokes compare_net_smoke_fight.py. Use -ClientRendered for visual inspection. Inspect both raw logs in the labeled Saved/Multiplayer directory. Keep failures even when coverage was missing.

|Check|Interpretation|
|---|---|
|Formation and duration|Both sides hostile with actual orders and default scale 300 soldiers and 60 vehicles. Both logs reach at least 118 s including formation.|
|Wire and CPU|Peak wire at most 90000 B/s, movement at most 60000 B/s, mean M2 at most 12000 B/s with positive bytes and counts for kinds 1?4 and 17?19. Host event and total averages must stay within 0.08 and 0.40 ms. Client soldier presentation must average at most 0.05 ms over the run and separately in combat.|
|Assured delivery|Require deaths and impacts. Match each sent identity (type, sequence, address and checksum) to one admission and one terminal outcome. See round eleven for never-built soldiers. Lateness p95 at most 20 ms clean or 150 ms under loss.|
|Camera and bursts|Phases 0, 1, 2, away at about 60 s and back at 90 s, gap 30 s within 0.5 s. Require relevant fire and matching burst payloads and actual playback. Clean runs require at least 97 percent. Loss runs require at least max(85%, 1 - 2.5 * measured batch loss). No burst while away or over 250 ms late.|
|Recovery|Report return combat bits. Require exact settled and final combat bits, map changes through 90 s and nonempty final facets. Final live keys match with HP within one point and exact level and module values. Require matching visible wreck records including variants, seeds and yaw.|
|Drain and authority|Final pending and held counts zero. No native EVT_OWN_FIRE, fire_through, client damage_applied, kills, gameplay_rolls or shells_alive. Host client_radio zero. Missing required counter registration fails.|
|Sound|Match each assured launch by shot ID with exact sound and effect counts. Aggregate launch audio is informational. Impact hook counts remain nonzero on the host and within 5 percent on the guest. Listen separately for clipping, mix, recipient mistakes and duplicate cues.|

For standalone, use -NetSmokeStandaloneFight -RTSSpBaseline with the same map and workload. Run `python Tools/Multiplayer/compare_net_smoke_fight.py --standalone LOG BASELINE_CSV RUN_CSV`. It checks actual combat, absence of collection, storage or a live channel, and frame windows against measured baseline variation.

For C, use a Development editor with WITH_DEV_AUTOMATION_TESTS and map tests. Provide four tracked tanks with armor, health and experience, an airborne aircraft, expansion, field mine, detached infantry, capture actor, garrisonable building, two available squads, a team gun and a deployable nomadic truck. Use accessible terrain and separate selected fixture positions by at least 3000 cm. The host selects addressed actors once after 12 s. Use a disposable smoke map because the drive destroys its test actors.

```powershell
.\Tools\Multiplayer\run_net_smoke.ps1 -Label ev_deaths_states -Seconds 120 -ExtraHostFlags 'RTSNetEventsOn,NetSmokeDriveEvDeathsStates,RTSNetTeamWeaponGuns' -ExtraClientFlags 'RTSNetEventsOn,NetSmokeDriveEvDeathsStates,RTSNetTeamWeaponGuns'
python Tools/Multiplayer/compare_net_smoke_deaths_states.py ..\Saved\Multiplayer\ev_deaths_states
```

Check EV_FIXTURE and EV_MISSING first. The comparator requires seven single deaths, tank health near 30 percent, module, level and mode changes, capture progress, the specified building carrier, team move and deployment and truck conversion. It compares sent payloads with dispatch. It cannot certify the effect or pose after dispatch.

## Verification performed

All seven Python models passed --check. Event, fight and pool comparator self-tests and test_m2_integration.py passed. The latter uses synthetic rows to exercise valid and rejected fixture delivery, per-entry limits, bad stamps and clean and visible rows. Historical smoke replay is reported above. The existing pool smoke exemption requires exactly the explicitly driven pool and still needs a fresh gate 5 run. No build, Unreal process, C++ automation, live network run or Blueprint review was performed.

## Round 2 fight diagnostics

The drive requests two spawns per pass during formation and keeps the original force requirement. At 100 s it issues stop orders and blocks new host weapon triggers in the fixture. The remaining time allows projectiles, deaths and retries to finish. Both combat and whole-run timers retain the same caps. The poll timer is part of the event timer.

* A direct Blueprint native call requires a compiled script frame whose current native function matches the exact entry. FIGHT_BP_FIRE identifies the caller class, graph, target and blocked entry. A native call below an unrelated script frame still fails. The post-guard probes cover auto-engage, fire and single-shot and burst execution. [BP] Inspect the squad unit and medic parents, T26, Panzer II Luchs, Panzer IV H, ML20 and Ampulomet pits, GerPit Flak37 and Ger_TW_Flak37MM. Asset references alone cannot prove which graph executed.
* FIGHT_HOLD means an actor was retained. Match its address and instance to FIGHT_DEATH_BEGIN. A visible hold cannot become hidden before playback. The old raw render offset includes frame rounding. FIGHT_DEATH_TIMING counts a missed draw when the previous render time had already reached the stamp. The original assured p95 still uses the raw offset.
* Infantry normally uses mount zero. For soldier TraceBurst only, mount seven inserts a seven-byte packed position before the optional weapon revision. A hidden shooter has no movement stream. Build the matching roster generation at its supplied position, keeping it hidden until the first normal draw. FIGHT_BURST_DROP distinguishes range, expiry and unresolved addresses.
* At measured loss of at least two percent over at least twenty settled batches, send one spare burst packet on the next available frame only. Discard it on congestion. It uses the original batch number and timestamp, gets no new delivery slot and consumes the event budget. The client records the identity only after successful admission. No replay of missed fire on camera return.
* The wire peak breakdown reports batch payload including movement, roster and world payload separately. Object bytes are part of world traffic. The residual includes engine replication, RPC framing, packet headers and retransmissions. It cannot be interpreted as pawn bytes alone.
* [BP] The round-one client reported AmmoFire reads in Env_Dest_T26 and Env_Dest_PZII and M_DeformSystem reads in BP_DeformationManager.InitNiagaraDeformSystem. Verify their component creation paths with and without rendering. The C++ dressing records cannot establish a Blueprint variable's validity.

## Review round

These decisions supersede earlier implementation notes. Protocol 12 requires matching executables. Roster 3 and world format 6 are unchanged. The Drop variant of OneShot carries an ability byte and two packed positions. KnownBytes and events_model.py use the same fixture.

### Channel, state and lifetime

|Finding|Decision and implementation|Why|Rejected|
|---|---|---|---|
|B H1|RTSNetMapIds records the spawning proxy, uses an actor key for missing keys and breaks ties lexically. CheckMapIds isolates map rejection. Delay map mutations until verification or M1 fallback. A missing proxy reserves an empty id after 30 seconds.|Moving a seeded child must preserve identity. Host and guest may have different streamed cells. Movement and roster are independent.|Matching exact XY, trusting mismatched indices or shutting down the whole channel|
|B H2, M6|ObjectStates queues a reliable current version even when the delta batch was admitted. Dirty actor and facet pairs drive Offer. Initial join and reset request a baseline. Retry unresolved pairs and prune retired snapshots incrementally, retaining map tombstones. RecordApplied removes superseded gaps.|Admission cannot prove the visual target existed. A baseline can repair any missed delta, including after a class load.|Advancing Known on event ACK, rescanning every snapshot, adding a second ACK protocol|
|B H3, M5|ClientEvents holds Death and Break separately. ResolveSoldier checks retained expected bodies using the low byte within the original stay before expanding around the current generation. A reset removes slots and can rebuild them. Preserve the old expected puppet separately. Remember expected slots removed without a puppet.|Half-wrap can turn an old death into an apparent future one. A reused slot is a different life.|A one-second death timeout or charging protected entries against MaxHeld|
|B H3, A M5|ResolveEvent checks weak GUID bindings, closed GUIDs, failed maps and the runtime feed. A runtime death requires a spawn already offered. CollectEvent queues DeathExpected synchronously before the host destruction path. RunMovePass feeds subsequent map and runtime removals into the same reliable world FIFO. SendRosterIfDue refuses a roster removal or reset until pending soldier markers have gone out on that channel.|The unreliable death can arrive on either side of the marker. Only marked removals retain the old body. Runtime ids beyond the highest observed spawn can use the ordered marker as evidence.|Holding every pickup, relying on relative delivery order between unreliable and reliable RPCs|
|A H1, H2, B L3|StopNetworkPawnParticipation and Hide stop vision, sound and collision, hide owned attachments and prevent fog from showing a retired body. HoldDyingPawn matches the actor even for map addresses. AnswerDeath replies for played and unknown deaths. CheckPawnWaits allows five seconds plus four mean round trips capped at one second each, then tears off the retained host actor and starts its 0.7 second tail. Report PAWN_WAIT_TIMEOUT.|The host can recover from a silent client. A surviving detached copy can still play a delayed death. A destroyed engine object cannot be animated retrospectively.|Unlimited hidden host lifetime or a client playback deadline|
|B M1, L1|At 4096 outstanding assured entries StageCollected requests a reliable reset. PrepareEventReset retains unacknowledged deaths with their serials, refreshes latest state and preserves the reliable object feed. Extra deaths wait while a death-only queue drains. Preserve client duplicate windows.|Serial identity must survive a lost ACK. A death-only reset must make progress.|An unlimited general backlog, resetting the same death-only store every frame, clearing the replay window|
|B M2|Network matches enable events by default per design merge step 6. Use -RTSNetEventsOff on both ends to opt out. Replicate the host choice. An incompatible guest reports EventMode and the host stops event collection and releases holds.|Only a reading connection should own a queue.|Independent unnegotiated switches|
|B M3, M4|RunEventPasses uses the total budget after movement. Draw merges due entries by stamp within 64 plays per frame. Only queued overflow can lose a look to the cap. Deaths and impacts keep their looks. Deferred breaks share the remaining allowance.|Movement has its own cap. Backlog playback must leave time for rendering.|Starving the 30 KB/s reserve or draining every effect on one frame|
|B L2, L4|Queue snapshot grace on the render clock. Mark saturated ages and exclude them from measured latency while retaining delivery checks.|Wall time can cross a paused render clock. The 65535 ms escape is only a lower bound.|Treating saturated ages as exact or discarding old deaths|

### Gameplay and presentation

|Finding|Decision and implementation|Why|Rejected|
|---|---|---|---|
|A M1|TeamWeapon, DigInWall, ColdMortarBattery and CPPMonstersMaster emit NoteDeath. RTSNetFamilyDeaths handles their visual steps. Base HP actors retire health bars and bodies. DestructableEnvActor has no base fixtures to detach in NetCopy_PrepareDeath. CrewNet uses the squad as the source for escapes without a wreck.|Base native deaths broadcast gameplay delegates and destroy. A wreckless crew has no hatch animation.|Rebroadcasting gameplay or inventing a wreck|
|A M3, iterators|Use GetIsLingeringDeadPawn in mission, HUD, skirmish, ambience, vehicle footprint, HQ and range scans.|Only tagged network bodies need exclusion.|Changing standalone selection by filtering every dying actor|
|A M4, L19|Block client AOE sweep and callback, aura producers, squad stress damage and mission collapse listeners. Keep presentation behaviours available.|Replicated fire and cook-off use OnAdded. Ground fire replay uses the fire visual pool. Damage requests travel separately. RTSWorldBreaches stops after visual lane work before nav and weapon collision.|Blocking all behaviour application or simulating client damage|
|A M6|Tracked and nomadic overrides clear dig-in and anchoring, previews and building attachments, then invoke the common tank look.|Subclass visuals survive the generic wreck path.|Calling authoritative UnitDies on puppets|
|A L1?5|Keep raw standalone kill direction and blast values, native wreck hooks and RNG fallback, character broadcast order, team transition storage and parked-aircraft seed. Use a separate wheel stream derived from the advanced match stream.|Wire precision and extra random draws affect offline outcomes. Camera-dependent effects must not alter wheels.|Global seed draws before the match test, repeating the first dressing rolls|
|A L6?8, L10|Cache client role at startup on animation, propulsion, turret, hull and supply paths. Short-circuit local player and health hooks. Compile audio and weapon counters only for map tests. Observe damage at the health write using engine client mode independently of the gate.|Ordinary animation and fire must avoid repeated network work. A failed gate must be observable.|Sampling damage attempts before application or relying on the gate predicate for the audit|
|A L9, L16|Detach and fade aircraft trails while hiding the impacted mesh. Send the host's random prop yaw in the death body.|The trail outlives impact. Both sides need the same collapse direction.|Hiding the entire aircraft immediately or deriving prop direction from map identity|
|A L11?15, L17?18|Restore instance removal flow. NetCopy_Landed sticks or settles grenades and starts the warning and charge clock. Stop falling copies at landing. Cancel client global ability activation. Suppress replay contact warnings and ICBM trace setup. Use the local supply viewer.|Authoritative outcomes arrive separately. Presentation must finish without new commands.|Running damage timers, leaving an active button, or invoking a fire gate during replay|
|Missing paths|FPendingBurst waits up to 300 ms for the weapon revision without charging that load delay twice. Laser and flame triggers invoke timed visual pulses. Drop replays the fall and seeks to elapsed time. PlayOneShot routes mine triggers for map and runtime addresses. Removed unused package interface declarations.|The native visual functions already own the beam and flame stop timers. A release point alone cannot reconstruct a fall.|Running weapon iteration traces, predicting landing gameplay or retaining unused contracts|

### Evidence and verification

* The clean and loss round-three fight outputs report combat event costs of 0.085438 and 0.085291 ms per frame. Polling consumed 0.058917 and 0.058333 ms. RTSNetStatePoll avoids repacking unchanged short aim values, samples actor targets at 100 ms while copies track them continuously, and keeps 50 ms samples for active point and loop goals. Unwatched idle mounts and slow fields use 250 ms with change and health overrides. Keep the 0.08 ms test and the existing timer boundaries. A new measurement is required.
* At the return sample keys 2957 and 777 matched. At the final clean sample the client still showed StandingCoverLeft (8002) while the host showed Regular (00). Round three used the movement animation update to repair the last host pose. Round seven replaces that repair with the post-tick pass below. The old logs cannot distinguish a failed exit from a later montage write. Round eleven moves the first judged comparison to the settled sample.
* All 316 and 305 deaths and all 1808 and 1417 assured events matched. The old unresolved counters of 26 and 22 had no per-entry log. Every increment was within 1.5 s of a death, which is circumstantial. FIGHT_UNRESOLVED now gives type, key, terminal verdict and stamp. Inspect these against death and removal lines. A live target losing durable state is a defect. MAP_IDS_FAILED, EVENT_MODE_FAILED and PAWN_WAIT_TIMEOUT fail the comparator.
* Run RTS.Net.Events including ReviewWorld, ReservedBudget, ObjectFeed, ProtectedHold, BurstRetryAfterFull, BatchFaults, KnownBytes, Playout and LatestWins. ReviewWorld exercises the collector and both sides of reset preparation using an editor preview world. Real channel delivery, engine tear-off, stalled async loads and independently streamed cells require two processes. Repeat both fight runs above and exercise opposite event flags, a delayed roster reset and a forced map mismatch.
* [BP] Audit TeamWeapon and DigInWall BP_OnUnitDies and CPPMonstersMaster UnitDiesBP for authority-only branches, destruction timing and collapse assets. Also audit destructible BP_OnUnitDies, grenade warning assets, aircraft trail components and cover montage notifies. Native dispatch cannot establish graph contents.

### Remaining standalone differences

Seeded cosmetic dressing is the only permitted presentation variation. Outside an active dressing scope the wreck helpers now use the original FMath calls. The owner also approved the destroyed-instance fix below. Network role guards, cached flags and the optional random stream branch remain in shared code. Exact CPU parity, Blueprint behaviour and visual equivalence have not been measured.

## Round 5 re-review

| Decision | Why | Rejected |
|---|---|---|
| Keep early identity capture separate from negotiated event playback. Reserve one sorted slot per startup proxy, even if its asset fails. | The channel can arrive after actors spawn. An empty slot keeps all later ids stable. | Enabling playback by local command line alone or rejecting the table because a proxy failed. |
| Flush buffered owner, removal and squad records by M1 name when ids are rejected or event mode is off. | M1 keys remain valid independently of M2 verification. | Discarding records or holding for an unavailable death. |
| Merge due queues by stamp and admission order, prioritizing tied deaths under pressure. Mark only due queued overflow for reduced playback. Admit protected entries even on a mixed batch refusal. | Earlier impacts must play first. Waiting for an address does not consume presentation budget. | Permanent backlog watermark or skipping late deaths. |
| Keep dirty and reliably queued facets through reset. Retire a stalled runtime Break after 30 seconds and count it as unresolved. | Reliable state survives reset and supersedes a lost delta. | Requeueing the entire map or polling failed loads indefinitely. |
| Capture weak pawn identities at channel open and check movement bindings at release. Stop vision and audio on the body and its children. | Tear-off can remove the GUID before the death is drawn. | Discarding the look on host timeout. |
| Keep watched and active sampling rates. Reuse the per-squad shown mask and tank harvester classification. Extend idle offscreen safety sampling to 500 ms. | The clean run measured 0.051148 ms in polling out of 0.081912 ms in the event pass. | Changing the 0.08 ms budget or moving work out of the pass. |

**Standalone owner ruling.** OnFoundClosestInstance returns immediately for an already destroyed instance in every mode, including standalone. The owner accepted this bug fix because repeated hits could subtract health and run OnInstanceDestroyed again.

Additional automation coverage includes ReviewWorld, FrameOrder, MixedFull and RuntimeBreakDeadline under RTS.Net.Events. Verify actual tear-off, opposite flags, proxy load failure and CPU cost with two running processes.

## Round seven soldier presentation

**Decision.** Store SoldierState on receipt and compare the live puppet with it once in the connected client's world post-actor tick. FRTSNetSoldierPresentation uses a 32-bit comparison for flags, pose, activity, assignment and yaw. Reload duration becomes a client world deadline using the measured sample lateness. A correction can restart an interrupted reload only for its remaining time. Weapon class is a separate facet. Squad mode belongs to the squad controller.

**Why.** In m2r7_fight/client.log, lines 78603 and 78632 show 6661 and 6669 in right cover with Regular received. Lines 93224 and 93241 show 2817 and 6669 in left and right cover with Regular received. The logs have no callback history. The right and left exit assets take 1.30 and 1.33 seconds (2150 and 2162). Progress toward the requested pose renews a 450 ms watchdog. A stalled or conflicting montage can finish naturally until that deadline. Only active roster bodies participate. Hidden slots resume on reveal, and a roster reset carries orders only for surviving slots of the same class.

**Rejected.** Movement-driven repairs leave stationary soldiers behind. Replaying all montages on every state sample restarts transitions. Replacing live combat bytes with the received bytes in the comparator would conceal presentation failures.

Run RTS.Net.Events.SoldierPresentation and IdleStance. The former uses three existing infantry montages as slot fixtures in a preview world. Repeat the clean and loss fights and compare the live combat bytes at both samples. The applied field identifies the latest accepted order. The smoke check still judges the live pose.

### Round eight cover exit at camera return (historical, replaced in round eleven)

**Decision.** Require the host order on receipt and a matching visible state. At return only, accept standing cover on the way to Regular if the same active exit instance has advanced between observations, has time left and agrees on every other field. Keep the raw combat bytes and log the instance, source, destination, positions and duration. End-state equality remains exact.

**Why.** The loss run sampled 0.4 seconds after return, inside a 1.30?1.33 second exit. All 17 mismatches already had Regular applied. The old logs omitted montage time. Keep client cover montages ticking offscreen and protect their slot while advancing. The preview initializes the animation instance and explicitly advances a real clip before freezing it to exercise the watchdog.

**Rejected.** A longer timeout or unconditional acceptance of a matching order would hide stalled animations.

### Round nine ? matching published orders and verifying convergence

See [Round nine diagnosis and source audit](EventStream_Round9_Multiplayer.md) for all ten recorded runs and the repeated-run command. The new comparison supersedes the round-eight exit exception. A return mismatch requires time-matched publication evidence and later live convergence to the original target on the same body. Protocol 12 adds the host roster generation to Look batches. A lossy link can copy every batch of a volley once within budget.

## Round eleven fight samples and assured delivery

**Decision.** At the 90 s camera return, sample 1 reports counts and writers only. At the first host frame crossing 100 s the drive issues stand once and closes attack, top-up and spawn passes. The weapon gate blocks new triggers. Existing flights can still impact. Both sides sample on the first frame crossing 105 s (sample 3) and 119 s (sample 2) on the host timeline. The client uses its render clock. The comparator requires a dated stand, no subsequent attack orders or new fire, and publication coverage through 129 s including the follow-ups below.

**Why five seconds.** Measured exit lengths were 1.30 and 1.33 s standing and 2.10 s prone (m2r9_fight_loss/client.log 79163). The longest exit plus the adaptive render delay ceiling (0.30 s), soldier send interval (0.10 s) and one maximum retry interval (0.40 s) total 2.90 s. Five seconds leaves 2.10 s for frame boundaries, additional loss and chained animation work. There is no extension for a slow or interrupted transition.

**Rule.** At each judged sample require identical, nonempty soldier rosters with no duplicate keys. Compare the entire live client word and its applied word to the latest committed FIGHT_SENT word at or before that client sample's render stamp. Also verify the bytes at the exact applied stamp. This covers idle AI changes and countdowns uniformly. The raw host animation snapshot must also equal its latest publication at the host sample stamp. This detects a missed publication even if the client reproduced it exactly. FIGHT_HISTORY marks the end of coverage. Missing evidence fails.

**Rejected.** Return-time exemptions for cover, stance, replacement orders and reload clocks made a transitional observation decide persistent correctness. No montage evidence, later convergence or byte tolerance can excuse a settled or final difference.

**Assured delivery.** FIGHT_ADMITTED is recorded after duplicate filtering, including protected entries retained from a refused batch. Match every identity separately to dispatch or FIGHT_NEVER_BUILT. The latter requires an absent soldier death in the roster ledger and no successful puppet build for that slot in this world. Match its key and stamp to the terminal gone record. A previously built body must still play its death. Missing, duplicate and conflicting outcomes fail. In m2r11_fight_loss the host sent death sequence 0 at 1.056 s (host.log 2597). The client reported it gone at 1.057 s (client.log 2101). The old logs lack build history and receipt identities. They cannot certify the new checks.

## Final review after round 12

|Finding|Decision|Why|Rejected|
|---|---|---|---|
|D1, D6|Knockdown and grenade starts protect the current pose until an equal or newer SoldierState arrives, for at most 600 ms. Refused falls play no clip.|Give reordered state a delivery window and keep the last genuine order available for recovery.|Inventing an applied state from a look or waiting forever.|
|D2|Compare march intent even at jog speed. Keep weld and shovel playback checks, medic stance and crew assignment semantics.|Above 1.4 times natural speed locomotion takes over until the march resumes.|Restarting the march every retry.|
|D3|Enable spare burst packets at 2% settled loss and disable at 1%. Limit copies including RPC overhead to 3000 B/s in a rolling second. Yield to outstanding assured events and pause one second on a send refusal.|Limit extra traffic to a tenth of the event reserve and avoid oscillation near the threshold.|Unbounded duplication under congestion.|
|D4, D5|Animation, weapon and state writes wake the puppet. Stagger safety reads across half a second and keep transition and deadline checks active. Read live suppression through the puppet's suppression sources. Measure the entire client roster draw including early exits.|A missed writer must self-repair. A missing host publication must fail even if the guest agrees with the stale order.|Reading every animation field on every frame or copying the applied suppression bit into the observation.|
|D6|Release promoted ticking on hide or death, preserve a cover transition through crew teardown, and use M1 animation when events are disabled. Request the parachute montage asynchronously once per path and wake on completion.|An absent facet or failed asset must leave the draw idle. Missing visuals remain visible to strict pose checks.|Synchronous asset loads and repeated starts on an unavailable montage.|
|D7|Require positive combat traffic, impact identity, death and hold evidence, budget counters and explicit zeroes for prohibited actions. Require at least 100 watched soldier observations across 10 soldiers and 50 vehicle observations across 5 vehicles.|Both classes need multiple independent tracks. Round 12 supplied at least 535 and 155 observations respectively.|Passing on allocated counter slots, missing fields or one position.|
|D8 and fog|Use negotiated readers for pawn retention and gun replication, retain the pre-join object baseline, remember released bodies until tear-off and reserve proxy keys before loading. Retire fog via a component flag.|A disabled peer needs M1. Spawn and tear-off ordering must not change identity or leave hidden copies.|Process-only enablement, local proxy child names and tag searches on each fog update.|

The client timer uses the fight-only map-test instrumentation. The combat check subtracts cumulative frame-weighted totals at the combat boundaries. Round 12 lacks these counters and cannot establish the new budget.

## Round 13 launch and send-pass checks

Round 15 supersedes the rendered default. GPU contention distorted both peers' timing. `-DriveFight` uses NullRHI on both peers, with the CPU visibility grid and slot 2 enabled on the host for targeting without Niagara readback. Other drives retain their renderer selection. Only opt in with `-DriveFight -RenderFight` when GPU use is appropriate. For manual comparator replay use `--render-fight` on rendered runs.

Compare launch and preparation requests by shot, sound count, request count and full Niagara asset paths including multiplicities. Capture requests before spawning or reusing a component. Report created counts separately. Rendered runs require every request to create or activate its effect on each peer. Headless runs cannot validate GPU output. Impact playback already records dispatch by shot and sequence independently of component creation.

At 105 and 119 seconds, a publication change in the preceding 3.0 seconds schedules that soldier alone for the first frame at change time plus 3.0 seconds (2.1 seconds for prone exit and 0.9 seconds for delivery). Repeated sends of the same word do not restart the clock. The host logs FIGHT_FOLLOW and sends only the key, deadline and sample number by reliable RPC so losing the first publication cannot change the client's deadline. Samples 31?33 follow settled and 21?23 follow end. The comparator reconstructs deadlines from FIGHT_SENT and requires one row per peer within 100 ms of each deadline. Another recent change schedules the next check. Missing rows, continued changes at the third check or any final inequality fail. History runs through 129 seconds and the process window is at least 131 seconds. Combat budgets and the stand order are unchanged.

Use the last connected host STATE record. Measured batch loss L is (settled_sent - settled_acked) / settled_sent, the same settled batch population used by the sender. An absent or invalid denominator fails a loss run. With H relevant host triggers excluding cancellations, the minimum number of FIGHT_BURST_PLAY calls is ceil(H * 0.97) clean or ceil(H * max(0.85, 1 - 2.5 * L)) with loss. The comparator uses exact fractions. It checks dispatched triggers, playback stamps and actual plays. Away and stale checks remain independent. Per-round sounds can follow droppable bursts, so combining every sound into one five-percent test confounded those losses with assured launch failures.

For every initial ShellLaunch and GrenadeThrow, require exactly one FIGHT_LAUNCH on each side with the same shot ID, launch sound calls and visual effect calls. The host can fire before the connection exists, so select its shots from the channel's assured history. A course correction reuses the initial shot and must never spawn a second launch. Muzzle, barrage and attached-rocket probes join host calls to their projectile by source within the firing frame. Client evidence requires a valid flight copy. Rifle grenade releases and missile stages report their own calls, including a separate FIGHT_PREP check. These probes measure calls, not audibility or GPU visibility. Round 13 logs lack per-shot cue evidence.

Packed soldier addresses repeat their low seven bits across squads. Mix the squad bits into hash buckets for poll sources, state rows and publication history. On the 328 distinct B-loss history keys a 256-bucket table uses 202 buckets instead of 12. The sender now remembers the first due row per priority, sleeps until retry or expiry when possible and wakes on additions, acknowledgements and retry policy changes. State batches advance their cursors only on commit. Reuse mount target resolution within one poll. Neither poll cadence nor the 0.08 ms host budget changed. The host reports combat averages for polling, staging and assured work, copy handling and remaining state and burst work inside the original timer.
