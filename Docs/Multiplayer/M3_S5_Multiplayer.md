# M3 S5 guest controller and private owner state

> This stage report records the original handoff. See [the merged implementation and remaining checks](M3_S4toS7_Integration_Multiplayer.md) for current interfaces and versions.

## Status

Scratch implementation against the S1–S3 source snapshot. It needs S4 and shared integration before compilation. The handoff is Saved/Multiplayer/codex/m3/integrate_S5.md. No Unreal build, automation, asset edit or two-process run was performed here. The stage has not passed acceptance.

## Decisions

| Decision | Why | Rejected |
|---|---|---|
| Bind a controller to an admitted S3 seat and a local player before presentation setup. | The host owns the remote endpoint but has no second listener. | Testing HasAuthority or renaming the second fixed-name pool |
| Keep the P2 economy on S4's permanent seat actor. | A connection can be replaced while production continues. The grant flag belongs to the wallet. | Storing the wallet in a disposable remote controller |
| Require both original HQ grants before the first publication. | A zero wallet or P1 preview gives the guest incorrect affordability. | Enabling input on S1 release alone |
| Resolve the frozen S2 presets against the installed card catalog and variant data. | Faction training layouts and class selection must agree with the host without opening either player's save. | Mutating the global spawn table or loading the guest profile |
| Use one confirmed base and one immutable transaction per guest generation. | Acknowledgement covers an exact digest. Missing or corrupt deltas cannot partially change the display. | Applying individual pieces directly to managers |
| Use stable job serials and S4 actor addresses. | Reordering, delayed puppet creation and cancellation must not transfer a job's identity. | Indexing a job by queue offset |
| Give the guest passive manager data and a presentation delegate. | Existing getters and widgets need values without host gameplay callbacks. | Running research, payment, cooldown and production timers on both peers |
| Keep radio on M2 and send supply announcements privately. | A semantic cue needs one path and a bounded lifetime. | Broadcasting private feedback and filtering it after playback |
| Alternate human trucks at the existing bay. | The team holds the point and each wallet receives its own delivery. | Crediting both wallets from a single truck |

## Runtime

* Game/Net/Players/RTSControllerBinding and the RTSLocalController and RTSLocalAudio inlines gate local setup, bind start, orientation and commander, and deactivate remote project components. The start uses the numeric PlayerStartTag selected by S3. The host remote endpoint remains available to S4. The local guest skips solo startup and navigator creation. The host reads P1 directly.
* RTSOwnerLoadout, training layout, player managers, faction variant lookup, spawn, storage, energy, harvest, sale, trench, prices, ability and supply hooks route economic operations. The two S2 training cards unlock their configured options. The armour choice selects a variant. The mission supplies the full starting resources for each HQ. Loss after the grant does not trigger a replacement grant.
* RTSOwnerSession owns the publisher, mirror, presentation and smoke state. It accepts only the expected direction on the admitted connection. RTSOwnerWire.h is the only S5 C++ mapping to shared control symbols. IDs and protocol versions belong to the integrator.
* RTSOwnerPublisher sorts changed keys, writes explicit tombstones and emits bounded chunks. Positive income alone can wait 100 ms. Accepted S4 results can force a revision even when the resulting values match. An outstanding transaction holds back the next capture. A fresh baseline after a repair is limited to one request per simulation second. Replies require the exact last base or sent revision and digest, with complete consumption.
* RTSOwnerMirror stages up to 8192 live rows and validates the canonical digest before swapping. A failed delta requests a baseline. Duplicate revisions, stale notices and expired notices cannot replay effects. Reset the generation with a fresh session. S7 must retain the permanent seat, pause the display clock and gate hand-back.
* GameUI/Coop/RTSOwnerCapture records resource balances and capacity, supply and demand, HQ and drop-off addresses, build radius, expansion slot and socket metadata, jobs, payments, holds, rally, tech state, field defense modifier, equipped cards, commander, variant, ability costs, availability, charges, cooldowns, commands, queued targets and magazine counts. Timer display uses a simulation stamp, rate, deadline, hold flag and revision. The guest clamps progress and waits for authoritative completion.
* RTSOwnerView refreshes passive getters, queue contents and costs, tech progress, the global toolbar, commands, storage, ammunition, rally marker, build zone list, HQ reference and socket occupancy. Late actors resolve by S4 address. The tech item removes its presentation subscription on teardown and refreshes on reopen. S4 receipts wait for a matching revision. Minimap input stays on the owning controller. S6 owns filtering and fog textures.
* The inlines contain moved definitions from large source files. Include each inline once at its original source location. No new exported API is required.

## Verification

The standalone Python wire model and owner comparator tests each passed three tests. They exercise canonical bytes and digest, malformed input, missing, duplicate and corrupted observations, peer mismatches and time bounds. The source diff passed whitespace and size checks. RTS.Net.Owner.Roles, Atomic, Hostile and Display are authored for Unreal automation. They cover seat and activation rules, detach, atomic publication, exact amounts, tombstones, repair, hostile replies, notices, receipt ordering and timer display.

The Owner fixture uses S4 submission on the guest controller, the actual minimap rally route and M2 voice. It attempts ten HUD reopens, one continuing harvest order for two deliveries, three training requests for the support card option, hold, cancellation, release, one technology, one ability and rally. The comparator requires 20 paired digests within one second and 30 timer observations within 100 ms. The smoke intentionally damages the first delta base once. The handoff specifies editor setup, comparator changes and clean and loss runs.

## Outstanding work and limits

* Shared control allocation, start, game mode, command serials, S4 receipt fences, state-channel lookup, paused reconnect, smoke entry points and the comparator dispatcher are integrator-owned. The scratch checkout alone cannot link. S4's merge must preserve its owner-aware technology application, wallet and training routing. S6 and S7 combined behavior remains untested.
* Blueprint controller startup, local camera creation and reporting, the cover, HUD graph reads, actual listener count, team colours, audio and fixture tags require the editor. The map and the later Berlin arrival provider must supply both HQs, working storage, mission settings and class inventory. Missing initial HQ setup leaves interaction blocked. Co-op content for other factions and arbitrary decks is outside the two frozen S2 presets.
* Population, separate reservation and continuous income/drain ledgers were not found on the inspected wallet. They are not inferred from balance differences. Only current wallet amounts, storage, energy and per-job paid costs are authoritative here. Full requirement graphs, consumable card inventory and every command target mode or cancellation right are not independently serialized. Card use in the fixture means training a card-unlocked option. It does not prove a separate consumable ability. Zone and rally rows need verification against the actual widget and preview consumers.
* Capture scans S4 bindings and walks queues on publication opportunities. TQueue snapshots temporarily drain and restore in order on the game thread. Cost at high unit counts and high RTT has not been measured. Acknowledgement backpressure can coalesce rapid intermediate changes. The host must enforce a timeout or disconnect for invalid or withheld replies.
* Smoke checks measure wallet and energy getters against row digests, P1 wallet stability, tech display duplicates and selected gameplay completion hooks. They cannot establish every Blueprint listener, every guest simulation path, all P1 state, individual card and ability outcomes or every rendered widget. Snapshot sampling is revision-based. The remaining fields in each observed digest come from the committed rows. Loss, reconnect, single-player regression and rendered acceptance still require the integrated executable.
