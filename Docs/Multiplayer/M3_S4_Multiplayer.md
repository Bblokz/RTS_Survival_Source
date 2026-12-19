# M3 S4 validated orders

> This stage report records the original handoff. See [the merged implementation and remaining checks](M3_S4toS7_Integration_Multiplayer.md) for current interfaces and versions.

## Delivery status

This is a scratch source patch for integration. It requires the S1 link, state-channel methods and shared wire assignments in integrate_S4.md. It has not been built or exercised in Unreal. The Python payload and log tests use synthetic data. They cannot establish runtime acceptance, economy parity or LAN timing. Keep S4 open until integration and the live checks below.

## Implementation

Game/Net/Orders contains the codec, per-generation inbox and feedback session, server resolver, command executor, placement validation, line assembler and test drive. Game/Net/Players/RTSSeatAuthority owns the second human's nonreplicated resources, tech, frozen commander choices, abilities and training catalogue. The seat belongs to the match world and is independent of the order session. The first human keeps the original controller managers. S5 supplies the guest view and production economy initialization. The fixture starts with 10000 extra units of each of the three basic construction resources.

Submit remains synchronous for solo. In an admitted match the router returns a pending ID. A local host submits to its own inbox. The remote connection submits through reliable OrderPart frames. Selection and formation ghosts stay local. The host resolves current bindings, verifies the grant for every source before dispatch and rechecks independent units immediately before invoking the existing router. The queue remembers the issuing seat and target order kind so owner and visibility checks can run again at its front. AI and scripted commands do not acquire a network issuer.

Expansion registration and trainer requirement snapshots register cleanup actions on FRTSOrderReservation. Early failure runs them once in reverse acquisition order. A successful dispatch commits them. Paid cancellation copies the amount before teardown, suppresses the legacy pre-destruction refund and refunds the copy only after the expansion has gone. RTS.Net.Orders.Reservation exercises the cleanup stack at each acquisition boundary and re-enters it during rollback.

The host drains the local inbox first, then the guest inbox in sequence. Both paths use the same decoder and execution logic. There is one 2-second assembly, at most 32 deferred requests, a 256-receipt replay window, an order bucket of 20/s with burst 40 and a framed byte bucket of 32 KiB/s with burst 64 KiB. Frames are capped by the existing serializer. Three malformed inputs close the session. A sequence gap requires reconnect and a new generation. Pending requests query after two seconds. An expired query cannot repeat a purchase.

The HUD hook draws a pending count, a localized refusal and crosses over resolved refused sources. Each submission and terminal receipt is also exposed through FRTSOrderFeedback::Notice. The preview ID keeps subsequent placement clicks from duplicating the job until its result. Cancellation detaches that preview. Success can close the matching mode, while refusal leaves the ghost available. Placement payments and resource state remain with host gameplay. Session teardown releases the HUD and spawn delegates.

## Decisions

| Decision | Why | Rejected |
|---|---|---|
| Encode a canonical shape for each type and unit kind, with the ability derived from the kind | A malformed flag, trailing field, duplicate source or conflicting ability can be rejected without a world | Serializing the router structure |
| Use the existing frozen inventory and live bindings, including when effects are disabled | Index resolution must survive the effects-off regression | Using the event playback switch as the order permission |
| Recompute formations, terrain, trainer options, costs, requirements and expansion sockets on the host | Guest previews, soldier endpoints and pricing may be out of date | Copying preview actors or accepting quoted prices |
| Keep the existing ICommands executor and inspect the resulting training count | AddToQueue returns whether training started. An append behind a running item can succeed with a false return | Treating every false trainer return as failure and unregistering a live requirement |
| Use the placed expansion incarnation and parent membership to authorize cancellation | A delayed cancellation cannot refund another object that reused a slot | Taking refund flags or amounts from input |
| Rebuild extended line layouts by revision and emit each as ordered parts with local origins | Relative offsets can exceed int16 before a line reaches 38 pieces | Truncation, saturated offsets and multiple gameplay actors |
| Use full replacements for subsequent extended line changes | The older piece-change format has byte indices and assumes a single compact baseline | Applying deltas against an incomplete layout |
| Resolve the authored research template on the host and reject ambiguity | The current research cost and requirements are authored on tech widgets | Sending a duration or resource table from a guest |
| Keep the chosen commander deck as frozen data on the seat | The lobby choices are available without a second profile UI | Spawning another human controller or audio pool |
| Resolve soft construction assets on the game thread, then recheck the owner and slot | The old asynchronous completion callback belongs to the local preview controller | Delegating authoritative spawn completion to a guest preview |

## Entry audit and checks

The numerical order of the variants is the order in Player/PlayerCommandRouter/RTSPlayerCommand.h. The Python coverage test reads both declarations. The automation shapes test checks each kind, allowed flag combinations, truncation and extra bytes.

| Entry | Match path | Live check |
|---|---|---|
| CPPController movement, drag, Shift, attack move and SquadMovePreviewComponent | One group intent. The server plans the whole formation | Compare endpoints, actual living soldiers, facing and three Shift queues followed by replace and stop |
| CPPController unit ability, hotkey, target and location helpers | Collect filtered sources in input order and submit at the end of the helper lifetime | Exercise all 46 kinds with invalid and valid sources and a mixed queue result |
| Idle, hold, aggro, preference, conversion and shell | Use existing settings or cover commands and resolved weapon mount | Check the selected mount and actual stance after receipt |
| TrainingMenuManager add, Shift add, hold, release, remove and controller rally | Submit catalogue keys before snapshot creation. Host recreates the requirement and queue item | Check second append, held queue removal, release, charged ticks and final refund |
| TechItem and unit research | Host checks the tree or owning research component | Confirm prerequisite and duplicate denial and only one spend |
| Global ability buttons, target clicks and strip clicks | Aiming and cancelling the local activation are presentation. Execution uses the host's loaded ability, payment and completion | Test the mission tier, charges, cooldown, resource cost and actual effect |
| SellModeComponent and RTSSellRules | Clicked component or trench piece resolves on the host with its verified seller | Confirm owner, teardown and refund once |
| Nomadic and field construction, field defence | The network branch precedes static preview creation | Verify footprint, reservation, queue denial and destruction of rejected previews |
| Expansion preview, instant unpack, construction and cancellation | Placement uses parent slot and pose. Unsubmitted preview cancellation is local | Compare paid progress and packed state, race two claims on one socket |
| FieldTrenchPlacement, BarbedWirePlacement and TrenchModificationPlacement | Send anchors or piece, kit and position. Only the server starts construction | Verify 1, 38 and 39 pieces, slope refusal, modification payment and visibility on both machines |
| Selection, groups, hover, local camera, cursor and rotation previews | No wire fields for these | Verify no request before confirmation |
| Blueprint graphs, campaign cards and deck UI | No Blueprint assets changed. The inspected activation cancel only resets local aim. No new in-match card mutation was identified in the router | Inspect cooked graphs and any grant or card buttons outside these C++ entry points before sign-off |

## Verification and release gaps

Run python -B Tools/Multiplayer/orders_model.py and python -B Tools/Multiplayer/compare_orders.py --self-test. Both passed in the scratch tree. The first checks payload examples, SHA256, command coverage, malformed input, packet ordering and line boundaries. The second runs a complete synthetic pair and corrupts observations. In Unreal run RTS.Net.Orders plus the existing line tests. Run -M3Case Orders using the tagged fixture specified in the integration notes. A missing fixture must fail the smoke check.

Open work and assumptions follow.

* The shared writer must allocate the R and W discriminators, update compatibility, install the seat/session and route the transport. S7 must own rotation, pause, recovery and hand-back. S5 must consume the notice and refresh private state on expiry. S6 must authorize revealed mines. The interim rule denies all field mines.
* The table drive needs a dedicated map and stateful trainer, technology, cargo, expansion and ability fixtures. No map assets were supplied or edited in this source-only tree. The drive samples queue totals, actor and piece counts and the three resource balances. Exact per-unit targets, charged amounts and classes, per-source execution order, identical P1/P2 canonical logs, client piece presentation and real controller input remain live acceptance work. Frame measurements in the driver measure submission, not the presented HUD frame.
* Preflight reuses existing command checks. It does not independently model every ability's internal transitions, ammunition and cancellation state. Queue-front checks cover source owner and target relationship, not every intervening membership or grant change. A void rally or global ability call is not a verified downstream effect. The global ability payment and finish path needs live re-entrant destruction and rollback tests.
* Expansion loads are synchronous and may stall a frame on a cache miss. The server uses conservative footprint and terrain checks. Exact parity with every solo placement exception, shortened line, snap and obstacle case remains unverified. A separate durable job ledger, in-world failure injection at every placement step and async cancellation tests are absent. The session revision is not a private owner-stream revision.
* The authority uses the shared training catalogue, loaded widget templates and commander settings. Missing or ambiguous research templates fail closed. Card modifiers, script and Blueprint-only paths, AI regressions and listen-server presentation still need inspection on the integrated project. The Python tests cannot cover these facts.
