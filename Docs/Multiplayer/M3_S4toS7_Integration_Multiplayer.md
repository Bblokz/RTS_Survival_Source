# M3 S4 through S7 integration

The merged tree follows checkpoint 242f83e7. Native compilation and live verification are pending. The four stage reports record the worktree implementations. The [editor checklist](M3_EditorSteps_Multiplayer.md) identifies full scenarios still blocked.

## Wire and lifetime

The shared protocol is 16. World records use format 7. Control kinds 1 through 16 retain the checkpoint layout including Present and Loaded. The reliable header remains 32 bytes and the payload limit is 768. Runtime LinePart and world MissionState each use 7 in their own enum.

| Control IDs | Purpose |
| --- | --- |
| 17 through 22 | Bind, unbind, intent fragments, receipts and receipt recovery |
| 23 through 29 | Private baseline, rows, end, delta, acknowledgement, repair and notices |
| 30 and 31 | Vision changes and mine knowledge |
| 32 through 36 | Test drop notice, liveness, pause, rights and inventory |
| 37 through 43 | Snapshot begin, part, receipt, section acknowledgement, replacement, end and applied |

The private frame adds OrderPose at field 26. Field 14 carries host-evaluated trainer requirements. Protocol and record models live under Tools/Multiplayer. The integration test checks the enum against independent header bytes.

## Decisions

| Decision | Why | Rejected |
| --- | --- | --- |
| Use one control queue with admission and generation checks before dispatch. | Orders, private changes and fog must share the same reliable sequence. | Independent counters on the same actor |
| Use the admitted driver for vision, the current unit owner for payment and delegated focus for sourceless actions. | A returning PC must not own the wallet or inherit stale rights. | Treating the first controller as the economic owner |
| Keep presentation queries separate from authoritative ability and discount evaluation. | Building the takeover view queries the actual managers. Reading the unfinished frame would feed its own results back into validation. | Applying the guest mirror to the host |
| Reuse S1 timing and readiness on return, rebinding the map after deferred actor initialization. | The host keeps simulation and setup while the fresh guest reconstructs a paused replica. | Repeating host startup grants or mission initialization |
| Keep spectator regression cases separate from gameplay-controller cases. | The original map lacks the guaranteed tagged starts, frozen gameplay setup and storage prerequisites. | Creating a second local HUD or silently granting actions to a spectator |

The ten merge conflicts combined the S4 validation and placement paths with S5 manager selection, private HUD and controller restrictions. The lobby retains cancellation, watchdog and reservation retry handling. The integration retains host balance, deferred mission startup, the enemy-seat mapping and scenario-specific error bounds.

## S5 scope

* Trainer rows carry both unit and technology requirements, AND or OR, individual results, mission restrictions and the primary and secondary statuses used by the training widget. The host checks a fresh request and owns per-job snapshots. The guest receives display state. Executable requirement UObjects and arbitrary Blueprint graphs have no portable schema.
* UPlayerResourceManager tracks quantities, storage and energy. UTrainerComponent charges progress and records paid costs. The S4 reservation is a scoped rollback guard. There is no separate population cap, durable reserve balance or continuous flow ledger in these paths. A second deduction or a rate guessed from balance changes would change the economy. New rules would need an authoritative producer, unit costs, release events and a defined treatment of paused jobs.
* The legal frozen deck contains Scavengers or Jager and a Pz38t training unlock with variant. These choices do not have a consumable count, a consume command or a spend event. Commander ability charges have their own rows. Consumable inventory requires a card definition with consumption rules and a host action.
* Stable command serials join target identity, position, rotation and order kind. Guest pending feedback waits for the receipt revision to appear in the private frame. Generic feedback cannot reconstruct every ability-specific preview, target mode or cancellation permission. Those decisions live in distinct controller, ability and Blueprint paths without a shared per-command query. The host continues to validate the actual action.

## Verification scope

OrderGuard submits a guest move against an actual P1 binding and requires a Foreign refusal on both peers at the same tick. OwnerWire uses the permanent guest seat with seeded smoke storage. It spends 37 metal, damages the first delta base, verifies the prior displayed wallet survives repair, and refunds 37. Both endpoints must agree on every applied digest and see a P1 vision source. The host checks P1 metal at each mutation. Existing M1, M2 and S1 checks still apply. Neither run proves a gameplay HUD or full reconnect.

The staged S7 readback and memory limitations, specialized projectile visuals, remaining asynchronous freeze paths and Windows-only protected return storage are detailed in [S7](M3_S7_Multiplayer.md). Berlin mission-specific serialization belongs to S8. The smoke comparator requires real observations for all mandatory checks.


RTSResumeFixture samples runtime line pieces, walls, wrecks, mines, initialized pools and private job timers. It compares first completion ticks with the deadline ticks and uses aggregate P2 completion counters. This requires isolated jobs. Full return acceptance still needs a delegated gameplay driver, negative admission attempts and live client and transport measurements listed in the [editor checklist](M3_EditorSteps_Multiplayer.md). Missing evidence fails the comparator.

## Round 7 regression and two-process checks

The old drive counted only immediate acceptance. In the combined run the host actually accepted 1,018 P1 commands while the drive recorded no P1 squad orders and repeatedly reset the queue. Slots reproduced this with 1,000 accepts. Treat the pending id as submission and judge the movement by the original M1 checks. Only the M2 fight uses an AI opponent at seat 2 and no co-op inboxes. Its local stand command must continue down the game router. For normal seat 2 movement, a test-only client RPC supplies input to the guest. The guest submits through S4. A spectator can submit only an exact outstanding host script once, subject to normal ownership and execution checks. Protocol 16 control bytes are unchanged.

The magazine check was verifying a health-bar delegate three seconds after setup. NullRHI cannot display that widget or a Niagara beam. Networked headless worlds skip Niagara beam presentation. Round 8 restored the same magazine tracking and verification on rendered and headless peers. The host still runs weapon logic. Combined had one overcharged-beam vehicle in each round. StopFire also stops the beam, so repeated queue replacement can repeatedly validate a missing visual. The old logs cannot attribute every validation to a call site.

### Live smoke evidence

* OrdersLive and OwnerLive check foreign and stale sources, move, shift move, stop, attack ground, dig in, HQ deployment and training. OwnerLive overlaps research with the order sequence. OrdersLive starts it after training is requested. The time from script dispatch to both the receipt and an applied owner revision covering a successful execution must be at most one second clean or two seconds under loss5. This measures presentation data, not rendered pixels or time to complete construction.
* Check the entire outgoing and applied P2 frame digest by revision, job and order rows, the P2 research transition and a P1-only technology marker. Compare the guest wallet to its last authoritative frame every half second between deliveries. A distinct private marker tests a specific leak path.
* VisionLive compares five sampled cells and both allied sources. The guest must hide the enemy mine before the grant and expose it afterwards, with at least five samples per phase outside the propagation window.
* ResumeProcess requires the killed guest's gate results, pause within 5.5 seconds of the kill request, a different process recovering the seat, a shared snapshot proof and frozen tick, release within 100 ms of each other and a new P2 move. Compare both tanks at the end by network key, health within the existing 0.5 HP quantization tolerance, owner, life, position within 50 cm and yaw within five degrees. Only the measured whole seconds between process death request and simulation pause are deducted from the expected guest digest count. ResumeTakeover requires the host to move the P2 tank after the shortened deadline, with at most 300 ms of scheduling delay. Neither test replaces the extended authored scenarios.

## Round 8 observations and decisions

* Keep the drive-site camera criterion. Finding the site already moved the camera. The live harness now maintains it and samples it each host frame.
* In Orders the initial metal was 10,000 and the final amount was 9,963. The failed boolean at revision 200 (Owner revision 11) occurred during effect loading. A Pending row with no duration means completion awaiting an effect, while a timed row means research in progress. Both peers now compare the corresponding manager state at the published revision. The guest also compares each wallet with its previous revision immediately before replacement. The comparator matches sorted resource ids and amounts by revision alongside the full digest. Gate 4 uses the confirmed owner balance when available and retains the original baseline for every other resource.
* A six-second strategic thinking timer runs on the small map without an assigned stochastic tree. Round 8 counts were 17 for Orders and Owner, 16 for combined, 10 for Vision and takeover, and 14 for return. Only that full host signature receives a new per-case bound. The rule adds half the measured peak rounded up, with at least two extra occurrences. Validate each guest process independently with the original per-boot error limits.
* The vision source field is a bitmask. Earlier samples included unrelated actors from both seats. Wait for a source near each tank, continue checking concealment while they register, and pair samples within the same phase of the reveal. In both traces the host had one initial zero mask and the guest had eight. Subsequent masks were seven.
* The guest controller has no server pawn under S5. Its local camera now binds before the HUD callback, using the map camera class or the existing camera Blueprint. The minimap can allocate its terrain target before GameState component BeginPlay. The subsequent capture uses that same target. Other viewers' camera copies must never subscribe to the local HUD.
* S6 temporarily hides screen-space widgets before fog registration. NativeDestruct used to erase the tracked weapon that NativeConstruct required. Retain the weak delegate across Slate removal and rebind a replacement widget during verification. Failure after rebinding remains an error. The old logs lack individual widget removal events, so the exact teardown sequence needs runtime confirmation.
* The loss fight recorded Scavenger 0 in the Panzer IV crew at Y 6588 and the pistol soldier at Y 6678. The roster fell from two to one at shock release and the surviving squad moved to Y 6678. The corpse was still in the shock source list. EndSuppression now clears the source without trying to unblock a destroyed weapon. Living weapon validation remains active. An empty recorded cue returns no sound and reports its identity as a warning.
* ResumeProcess reached authenticated PreLogin at 02:58:18.666 and Login at 02:58:24.516. The five-second timer had already discarded the reservation attempt. Allow 30 seconds for this loading phase, capped by the original return deadline. The five-second heartbeat timeout is unchanged. Check client-first.log and client-return.log separately and retain client.log for the combined state comparisons.

## Round 9 return and view checks

Protocol 17 appends a single byte to each host-to-client Bind with a Pawn address, including snapshot layout rows. It is the unit's seat, 0 for neutral or 255 for no unit owner. Unbind and guest order addresses keep their original encoding. The guest waits for the replicated pawn and uses the RTS component's ownership path. The snapshot digest reads back the actor's owner. Only the host chooses it. A fog source can have an explicit viewer, so its vision owner cannot serve as unit ownership.

Layout resolution uses the current roster generation. Event playback still checks the generation carried by each event. The replacement process reports section application and repair, waiting order addresses, restored counts and Flak88 pit owners. The smoke check requires a shared release before comparing end units. A timeout handover is only a success in ResumeTakeover.

The camera follows an intact original drive squad departing after a stop. The old 37-second timeout could select the stationary host-view squad because of motion during spawn. A later tank crew is also outside the original lanes. The first 22 seconds over the remote squad and the entry sample and distance requirements are unchanged.
