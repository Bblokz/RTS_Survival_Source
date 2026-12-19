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

The magazine check was verifying a health-bar delegate three seconds after setup. NullRHI cannot display that widget or a Niagara beam. Networked headless worlds skip that tracking and beam presentation. The host still runs weapon logic. Combined had one overcharged-beam vehicle in each round. StopFire also stops the beam, so repeated queue replacement can repeatedly validate a missing visual. The old logs cannot attribute every validation to a call site.

### Live smoke evidence

* OrdersLive and OwnerLive check foreign and stale sources, move, shift move, stop, attack ground, dig in, HQ deployment and training. OwnerLive overlaps research with the order sequence. OrdersLive starts it after training is requested. The time from script dispatch to both the receipt and an applied owner revision covering a successful execution must be at most one second clean or two seconds under loss5. This measures presentation data, not rendered pixels or time to complete construction.
* Check the entire outgoing and applied P2 frame digest by revision, job and order rows, the P2 research transition and a P1-only technology marker. Compare the guest wallet to its last authoritative frame every half second between deliveries. A distinct private marker tests a specific leak path.
* VisionLive compares five sampled cells and both allied sources. The guest must hide the enemy mine before the grant and expose it afterwards, with at least five samples per phase outside the propagation window.
* ResumeProcess requires the killed guest's gate results, pause within 5.5 seconds of the kill request, a different process recovering the seat, a shared snapshot proof and frozen tick, release within 100 ms of each other and a new P2 move. Compare both tanks at the end by network key, health within the existing 0.5 HP quantization tolerance, owner, life, position within 50 cm and yaw within five degrees. Only the measured whole seconds between process death request and simulation pause are deducted from the expected guest digest count. ResumeTakeover requires the host to move the P2 tank after the shortened deadline, with at most 300 ms of scheduling delay. Neither test replaces the extended authored scenarios.
