# Co-op integration hand-back

## Integration on ca6085aa

Protocol **19**, world format **7**, catalogue **CoopBerlin-v3** (lobby schema 3: one variant per changed unit instead of the Pz 38(t) alone). The baseline already used protocols 17 and 18 for pawn ownership and return admission. Controls 44 and 45 follow SnapshotApplied. The world stream uses 7 for mission bodies and 8 for supply presentation. S7 private mission key 0 retains the original elapsed-time objective. Key 1 adds the co-op cut. Its proof reconstructs the full ordered journal from committed reader rows, revision and stamp. Berlin also reads the applied bay anchor, point ownership, phase, flag and truck states. The small-map return uses a synthetic preparing bay.

The host and guest retain frozen balance, S3 seats, S4 order checks, S5 dirty capture and S6 changed-cell budgets. Film reveals use a weak presenter bound on Berlin release and only affect drawing. S7 still checks applied pawn ownership and both process clock epochs. The co-op comparator runs alongside the usual scenario checks and bounded error signatures. No error allowance was added.

The supplied LF list has 20 existing scenarios and 14 co-op scenarios. The combined and two fight runs bring the total to 37. The runner uses Lobby for the six one-guest cases and ResumeProcess for the replacement case. Both receive the original co-op case name. No production Berlin content is required for these fixtures.

## Ownership and wire decisions

| Decision | Why | Rejected |
|---|---|---|
| Bind a context to FRTSMatchStart after frozen setup and require URL, legal setup, nonce and exact package at release | Keeps timers, channels and seats in one lifetime and lets S7 replace just the reader | Selecting by map name alone or creating an independent world tick |
| Use existing S2 faction, commander, variant, palette, start, difficulty and personality fields | Both sides already freeze and hash these values | A second set of lobby choices |
| Use the P1 journal and cut for both viewers | One host orders changes and commits the terminal revision. P4 film state maps to those fields. P2 supplies phase and discovery. P1 records HQ incarnation and supply capture | Separate film journal or guest stage execution |
| Protocol 19, reliable host-bound NeedMissionFull 44 and CoopFilmVote 45, W7 MissionState, W8 CoopSupplyBay | Preserve S7 through 43 and reuse typed ordered world delivery. Header carries link generation and round. The existing snapshot mission section carries revision, digest, count, full bodies and bay | Package-local IDs, repurposing the runtime actor row and multiple protocol increments |
| Retain P3 reflected FCoopRecipe, convert its resolved job to P2 FCoopDispatch | One 1.4x calculation with original survivor prefix and alternating shares. Admission uses P2 per-HQ pressure. Preview checks use the golden seed without consuming the provider cache | A second multiplier or a second reflected recipe |
| Let P4 deploy and settle the two wallets and arbitrate the crane | S5 can wait for real drop-offs. The first capturing human goes first. A committed load consumes one turn | Profile and mission double grants, one truck per overlapping allied unit |
| Keep the host simulation across return | The guest needs visible state, clocks, votes, phase and bay. The host retains private AI reservations and queue history | Spawning another director on return or replaying one-shot cues |
| Separate terminal loss run | Both endings are irreversible | Resetting a completed host journal |

## Runtime review

Contracts/CoopMatchContext owns release, freeze, sampling and shutdown. CoopBerlin validates the reviewed sources and runs the host mission frame. CoopEnemyBridge registers actual buildings, fields, targets, patrol roles and film subjects. Unaddressed fleeing units still count, with markers deferred until a roster address exists. CoopEncounterBridge supplies movement, classes, seats and schedules. CoopMapEvents accepts host-only overlap, salvage, visibility and destruction signals. CoopDelivery handles W, repair, ballot and return. A guest resolves map assets and runs readers, local HUD, camera, skip input and supply presentation. Only the host starts the Soviet controller, advances the mission or launches the forces. The cue reader resamples every 100 simulation ms between revisions.

Soviet seat 3 begins Undetected. The forecourt, 150 s survivor and qualifying aimed flights feed P2. AlarmRaised initiates patrol transfer before ActiveWar. The P2 army cap starts at half and increases every 120 s. Pressure grows every 240 s for three increments. A train may leave with surviving passengers on the field. Retain kill accounting across departures. P1 decides relay, rail or both-HQ result. The copied HUD must render it.

## Shared S1 through S7 and adjacent hooks

Each path below existed before the packages. Keep independent main-tree changes in these files.

| Path | Integration change |
|---|---|
| `RTS_Survival/Environment/Net/RTSWorldTimers.cpp` | Leave flag clock to the bay when bound, preserve friendly colour |
| `RTS_Survival/Game/Net/Orders/RTSOrderSession.cpp` | Reject local and remote submissions during the film gate |
| `RTS_Survival/Game/Net/Vision/RTSVisionView.cpp` | Draw film circles and non-mine subjects in presentation only |
| `RTS_Survival/Player/CPPController.h` | Declare gameplay input stack override |
| `RTS_Survival/Game/Net/Events/Tests/RTSNetEventWireTests.cpp` | Update event protocol assertions |
| `RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.cpp` | Bump lobby content key to v2 and use existing hashed rows |
| `RTS_Survival/Game/Net/Orders/RTSOrderActions.cpp` | Report successful aimed execution to host policy |
| `RTS_Survival/Game/Net/Orders/RTSOrderExecutor.cpp` | Reject orders while the co-op gate is closed |
| `RTS_Survival/Game/Net/Players/RTSOwnerLoadout.cpp` | Wait for each arrival grant instead of asking the solo manager |
| `RTS_Survival/Game/Net/Resume/RTSResumeReplica.cpp` | Apply co-op return cut and recalculate canonical bytes |
| `RTS_Survival/Game/Net/Resume/RTSResumeSession.cpp` | Initialize the replacement reader before replay |
| `RTS_Survival/Game/Net/Resume/RTSResumeStream.cpp` | Capture co-op mission and bay in the existing mission section |
| `RTS_Survival/Game/Net/Smoke/M3/RTSStartSmoke.cpp` | Suppress unrelated live setup for standalone co-op drives |
| `RTS_Survival/Game/Net/Start/RTSMapInventory.cpp` | Resolve and poll Berlin inventory and include its digest |
| `RTS_Survival/Game/Net/Start/RTSMapInventory.h` | Retain Berlin gate while the match uses loaded assets |
| `RTS_Survival/Game/Net/Start/RTSMatchLink.cpp` | Admit and dispatch reliable host-bound repair and vote |
| `RTS_Survival/Game/Net/Start/RTSMatchLink.h` | Append control IDs 44 and 45 |
| `RTS_Survival/Game/Net/Start/RTSMatchStart.cpp` | Install and release context, tick, pause and shut down, avoid seeding fixture wallet |
| `RTS_Survival/Game/Net/Start/RTSMatchStart.h` | Retain context with start and expose release and order gate |
| `RTS_Survival/Game/Net/Start/RTSStartTests.cpp` | Update control and version checks |
| `RTS_Survival/Game/Net/State/RTSNetClientWorld.cpp` | Dispatch mission and bay world rows to local reader |
| `RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h` | Keep GC roots for mission view and film presenter |
| `RTS_Survival/Game/Net/State/RTSNetMoveEntry.h` | Change protocol 18 to 19 |
| `RTS_Survival/Game/Net/State/RTSNetStateChannel.h` | Queue co-op world records on the existing stream |
| `RTS_Survival/Game/Net/State/RTSNetWorldRecords.cpp` | Encode and decode typed world payloads |
| `RTS_Survival/Game/Net/State/RTSNetWorldRecords.h` | Retain W7 and allocate W8 with bounded appender |
| `RTS_Survival/Game/Players/RTSSlotSession.cpp` | Require legal frozen setup before slot installation |
| `RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Paratroopers/GA_Paratroopers.cpp` | Track airborne delivery through active policy |
| `RTS_Survival/Player/CPPController.cpp` | Block hover and cinematic pause during co-op takeover. The input stack override lives in CoopInput.cpp |
| `RTS_Survival/RTS_Survival.Build.cs` | Add AssetRegistry for editor validation |
| `RTS_Survival/Resources/Harvester/Harvester.cpp` | Restrict harvest targets while policy is active |
| `Tools/Multiplayer/compare_net_smoke_m3.py` | Route co-op log comparison alongside M3 |
| `Tools/Multiplayer/events_model.py` | Update protocol expectations |
| `Tools/Multiplayer/resume_vectors.txt` | Regenerate S7 snapshot vectors |
| `Tools/Multiplayer/run_net_smoke.ps1` | Add seven case names and return process routing |
| `Tools/Multiplayer/start_known_bytes.txt` | Update control header bytes |
| `Tools/Multiplayer/start_model.py` | Synchronize model controls and protocol |
| `Tools/Multiplayer/test_net_smoke_integration.py` | Update integration expectations |
| `Tools/Multiplayer/test_net_smoke_m3.py` | Update M3 known controls |

## Solo compatibility audit

No changes under RTS_Survival/Missions and no Blueprint or map edits. The table covers every pre-existing Enemy and SupplyPoints path changed since the checkpoint. Each ordinary Enemy hook short-circuits on FCoopEnemyPolicy::Active. It starts null, is assigned in Spawn after Start checks listen-server mode, legal setup and Soviet seat 3, and clears on Stop. The scoped evidence owner only changes inside co-op perception. Standalone uses RTSPlayers::HumanPlayer and keeps AI slot 2. A friend declaration has no runtime branch.

World-specific hooks check the active pointer first and only resolve the caller's world when a policy exists. Evidence ownership lives in that policy. Paired waves bind a weak shared delegate to the policy. Only that delegate suppresses automatic movement. The standalone request and wave types retain their original layout. A supply point has no M_CoopBay before binding and trucks default to zero M_CoopTrip. The original crane placement function is unchanged. Restored guest cargo attaches through the co-op viewer. Each hook has its own fast negative path. Binary identity and runtime traces still require verification.

| Shared path | Guarded responsibility or structural change |
|---|---|
| `RTS_Survival/Enemy/AirDrop/EnemyAirDrop.cpp` | Parachute and landing claims |
| `RTS_Survival/Enemy/AirPatrol/EnemyAirPatrolBase.cpp` | Source control and delivery completion |
| `RTS_Survival/Enemy/AirPatrol/EnemyAirPatrolBase.h` | Friend |
| `RTS_Survival/Enemy/AirSortie/EnemyRunwaySortieBase.cpp` | Runway target |
| `RTS_Survival/Enemy/AirSortie/EnemyRunwaySortieBase.h` | Friend |
| `RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMuster.h` | Friend |
| `RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.cpp` | Army control eligibility |
| `RTS_Survival/Enemy/EnemyController/EnemyRetreatController/EnemyRetreatController.h` | Friend |
| `RTS_Survival/Enemy/EnemyWaves/EnemyWaveController.cpp` | Hold movement only for the active policy spawn delegate |
| `RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h` | Friend |
| `RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.cpp` | Watched unit and squad admission |
| `RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h` | Friend |
| `RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.cpp` | Frozen difficulty |
| `RTS_Survival/Enemy/Skirmish/AirDropField/AirDropFieldComponent.cpp` | War gate and drop reservations |
| `RTS_Survival/Enemy/Skirmish/Difficulty/SkirmishDifficultyBonusComponent.cpp` | Difficulty and promotion |
| `RTS_Survival/Enemy/Skirmish/HarvesterEscort/SkirmishHarvesterEscortComponent.cpp` | Escort debit and orders |
| `RTS_Survival/Enemy/Skirmish/Perception/SkirmishPerceptionComponent.cpp` | Think gate, ability subscription and evidence owner selection |
| `RTS_Survival/Enemy/Skirmish/Perception/SkirmishPerceptionComponent.h` | Friend only. Evidence ownership is held on the active co-op policy |
| `RTS_Survival/Enemy/Skirmish/SkirmishBaseDefenseComponent.cpp` | Quiet defence bounds |
| `RTS_Survival/Enemy/Skirmish/SkirmishColdMortarComponent.cpp` | Mortar strike reservation |
| `RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.cpp` | Defence origins and construction bounds |
| `RTS_Survival/Enemy/Skirmish/SkirmishDefenseLineComponent.cpp` | Origins and planned paths |
| `RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h` | Friend |
| `RTS_Survival/Enemy/Skirmish/SkirmishScoutingComponent.cpp` | Scouting gate, starts and permissions |
| `RTS_Survival/Enemy/Skirmish/SkirmishSupplyCaptureComponent.cpp` | Hostile capture in war |
| `RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.cpp` | Order gate and policy path helper |
| `RTS_Survival/Enemy/Skirmish/Walls/SkirmishWallComponent.cpp` | Origins and wall bounds |
| `RTS_Survival/Enemy/Skirmish/Walls/SkirmishWallTurrets.cpp` | Site permission, mount accounting |
| `RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.cpp` | Quiet bank, training and strategic order checks |
| `RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h` | Friend |
| `RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyBuildingTrainerComponent.cpp` | Reserve and settle jobs |
| `RTS_Survival/SupplyPoints/SupplyPoint.cpp` | Friendly capture, holder change, parking and departure use M_CoopBay |
| `RTS_Survival/SupplyPoints/SupplyPoint.h` | Optional bay, helper and friend |
| `RTS_Survival/SupplyPoints/SupplyPointCraneComponent.h` | Friend only |
| `RTS_Survival/SupplyPoints/SupplyPointSubsystem.cpp` | Route occupant and run through point M_CoopBay |
| `RTS_Survival/SupplyPoints/SupplyPointSubsystem.h` | Friends for bay and smoke truck factory |
| `RTS_Survival/SupplyPoints/SupplyTruckComponent.cpp` | M_CoopTrip selects credit and delivery success |
| `RTS_Survival/SupplyPoints/SupplyTruckComponent.h` | Friend and M_CoopTrip defaults to zero |

The new Enemy/AirPatrol/CoopAirPatrol.cpp, Enemy/AirSortie/CoopRunway.cpp, Enemy/BattalionMuster/CoopMuster.cpp and Enemy/EnemyWaves/CoopEnemyWaves.cpp define policy methods. SupplyPoints/SupplyPointLoading.inl holds the extracted loading implementation included by SupplyPoint.cpp. No new module API export or change to a pre-existing Blueprint signature was found. New events belong to the copied co-op manager only.

## Acceptance and evidence

Run RTS.Net.* and RTS.Coop.* including Integration.OrderedWorld and Integration.Ballot. Use the 14 co-op lines in runs.txt with the existing PowerShell runner. Every case uses RTS_ToCopySmall, clean and loss5, 60 seconds except 120 for return. Fixture activation requires map tests, the lobby fixture and an explicit CoopCase. Baseline M3 checks still apply.

Both logs must begin at revision 1 with matching 64-character setup hashes, seat 3, phase 0, two live HQs and active stage 1. Compare applied revision digests and fields across peers. Stage 2 must appear at 3800 to 5000 ms, completion within 200 ms of the 8000 ms deadline or 45000 ms on return. A failed check rejects the run.

| Case | Additional required observations |
|---|---|
| CoopStart | 16 to 18 human actors including two HQs and four harvesters, one Soviet T-34, two measured host wallet rows of 600, 200, 100 and no grant row on guest |
| CoopAlarm | T-34 in seat 3, issuer 0 to 3 to 4, phase 0 to 1 to 2, army debit 0 to 10 |
| CoopMission | Harness objective active 2 to completed 3, result 1, elapsed timer on both readers |
| CoopMissionLoss | HQ codes 11 to 31 with no loss to 33 with state 4 and result 2 |
| CoopSupply | Human mask 3, representative 2, four spawned truck owners 2, 1, 2, 1 |
| CoopSkip | Synthetic 1250 ms holds, mask 1 retained at least 1000 ms, mask 3 schedules skip and finished phase 4 preserves the stamp |
| CoopResume | ResumeProcess drops and restarts the guest mid-stage. Require generation at least 2, identical cut revision, digest and at least 20 rows, retained vote 1, generation 1 bay preparing for owner 2 with matching positive remaining ms and later revision |

## Outstanding verification and limits

* No compiler, Unreal launch, asset mutation or live processes in INT. Run the build, automation, rendered LAN and negative validation checks in the integrated tree. Follow [editor steps](Coop_EditorSteps_Multiplayer.md) for all content and graph-dependent work, including physical grant effects, mission feedback and debrief.
* The small-map drive checks a harness-defined two-stage journal. CoopStart checks slot selection and initial alarm state without launching the complete Berlin controller. CoopAlarm raises a controlled forecourt fact and advances the transfer using real claim operations. CoopSupply uses the queue and truck factory, with no crane journey. CoopSkip drives ballots without a widget. The return drive uses the S7 process scenario and a synthetic preparation deadline. Verify actual world handoff, AI caps, physical credits, pause, active-bay replacement and held input separately in Berlin.
* The preview is a sample. Runtime resolves again with actual seed, casualties and difficulty. Check all source roles, collision, train timing, fallback settings, map dependencies and rendered camera paths against the reviewed authoring ledger. Recheck aircraft and runner identity on replacement and verify standalone slot 2 traces against the checkpoint.
* Python self-tests exercise acceptance and rejection for every case and common model checks. They cannot establish that the C++ emits the expected observations. The orchestration build must also check both test-enabled and shipping configurations.
