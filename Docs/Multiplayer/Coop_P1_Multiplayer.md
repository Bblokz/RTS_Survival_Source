# P1 Berlin co-op missions

## Delivery

Source-only work in Game/Coop/Missions, Game/Net/Smoke/Coop/P1 and Tools/Multiplayer/coop/P1.
All files are new. Include untracked files when preparing the patch. The shared writer's instructions
are in Saved/Multiplayer/codex/m3/integrate_P1.md in the project root.

The manager is an inert placed actor. Release requires listen authority, a world generation, six kinds
of P5 target bindings, valid stage classes and resolved Berlin difficulty values. The enclosing context
must enforce admission, release, ownership, pause and map identity. No subsystem, class lookup, timer,
map scan or shared runtime hook is installed by P1 in an ordinary game.

## Decisions

| Decision | Why | Rejected |
|---|---|---|
| Keep authored instances on ACoopMissionManager and never load them through AMissionManager | The solo startup and completion paths depend on widgets, callbacks, a controller and class links | Dummy solo manager, shared manager flags |
| Reflect one passive common parent and four co-op siblings | Preserve inherited authoring types and isolate solo native entry points | Derived solo behavior, editing Missions or reusing solo Blueprints |
| Stable IDs, parallel armed stages and an explicit due queue | A removed stage changes indices. The host can complete concurrent work without UI or audio | Serial progression, latent Blueprint waits |
| Maintain FCoopMissionFacts per world and resolve economic owners on the host | Late sight and early target death must commute. Packing, disconnect and loading do not kill an HQ | Guest simulation, actor disappearance as loss |
| Drive the relay from elapsed simulation time under the previous boundary's occupancy | Two seats or two infantry in the area still advance at one second per second | Counting bodies as a multiplier, wall time |
| Check all train occurrences and an explicit Berlin victory flag | Dispatch, exit and troop clearance are different events | Importing Intro victory, ending on the last departure |
| Resolve final victory after both HQ observations | Either lost HQ is a defeat (owner 2026-12-22) and takes precedence over a victory in the same step | Defeat only when both HQs are lost, victory on destroying the Soviet HQ |
| Grant a rescue to its triggering owner, with seat one winning same-step ties | Preserve indivisible Berlin amounts and economic ownership | Splitting or duplicating a squad |
| Allocate Forge and train relief to a living HQ with fewer relief grants, then lower seat | Neither relief has a sole human trigger. Recipients and grant IDs persist in the journal | Assigning all drops to host or rerunning the grant on rejoin |
| Use one validated full/delta/cue reader for both viewers | The host can run headless. A restore can seek a current film or loop without replaying old edges | Replicated mission UObjects, streaming text, widget callbacks as triggers |
| Keep the host scheduler and facts through S7. Replace the viewer from canonical rows | The host stays authoritative during reconnection and takeover | Serializing host execution graphs to a guest |

## Host flow

The context owns FCoopMissionSession, keeps the placed manager alive through the world and creates
one GC-visible UCoopMissionView per viewer. A frame is a value copy at a released host boundary.
Use a fresh frame, feed current unit positions and S6 sight, then P2 and P4 observations. The session
overlays cumulative facts. Bind every target to a distinct stable key, excluding the new Soviet HQ.
Register HQ bodies before sending a destruction transition for their current incarnation.

Steps reject stale world generations and repeated ticks. Due work drains in due, stage and job order.
The manager dispatches copied local effects after commit. External commands route via ICoopMissionServices.
New notifications from those callbacks enter the next frame. Freeze with no calls to Step. Retain all
pending work, including explicit post-completion Forge intel and drop and first train relief.
A failed step is fatal for that match. Never retry a partially dispatched step.

| ID | Stage | Authoritative rule |
|---|---|---|
| 1 | Arrival | Two seat deployments, one opening instance. Join Finished with OpeningReady. |
| 2 | KeepHQ | Both explicit home states are in Match, including during Arrival. |
| 3 | Patrols | Arm Central, North and South once after the configured delay. End on all three source endings. |
| 4 | StayUndetected | Arm P2 watch after Arrival. The first valid alarm fails stealth. |
| 5 | StopRunners | First flee opens the objective. Zero removes markers and hides the plate. Alarm closes it. |
| 6 | ReachLeitturm | Apply the selected roof count once. Either human in the approach unlocks the relay. |
| 7 | HoldRelay | Lower on first allied infantry, stall during absence or enemy infantry occupancy, raise at 150 s, then finish delay. |
| 8 | ResponseForce | Request Reichstag on alarm. Finished selects the line and starts base hold with one prior completed sabotage bonus. |
| 9 | Counterattack | Preparation timer, numbered rail jobs, departure-based spacing and prior exit gate. Require closed jobs and cleared troops. |
| 10 | RailYard | Two unique allied salvage facts. The bonus requires completion before alarm, including its wait. |
| 11 | RaidReichstag | Count bound factory deaths even before proximity. |
| 12 | ForgeStation | Either seat's sight, crew edges, three prior or current losses, then independent intel and relief jobs. |
| 13 | CellarPeople | Discovery, reveal, one rescue and ping. |
| 14 | DemeterPod | Timed plate, line and match-local lore. |
| 15 | Ju52Crash | One survivor grant to the discovering seat, authored rim/rally and ping. |
| 16 | FieldHospital | First grant and ping, second grant after the squad interval to the same seat, final wait. |

The old SupplyPoint stage has no ID. P4 can publish a team capture edge. No objective, supply tutorial,
campaign travel, profile write or automatic division reward follows it. A match end fails remaining
unfinished active objectives except KeepHQ on victory. The result row is the only debrief authority.

## Serialization and recovery

FCoopMissionCodec uses explicit little-endian writes and bounded reads. FCoopRow defines field order.
Rows are sorted by kind then ID. Removals sort as the removed type. Only changed rows and new cue edges
are emitted. Relay progress uses the Timer row and DisplayElapsed, avoiding a continuous progress stream.
The W body is at most 728 bytes. Full and delta transactions commit atomically after validation.
On a gap fence the dependent HUD, request one replacement and fail a second inconsistent attempt.
On Busy retain the W body and retry it after draining live cues. Never skip ahead in the ordered stream.

For S7 capture FCoopMissionCut after the last flushed step. Apply to a newly bound generation and check
the canonical row CRC, revision and row count. The restored watermark suppresses historical cues.
The picture resolves actor markers through the current S6 visibility callback on every sample.
A missing address is hidden. Public marker coordinates are signed centimetres. Film camera work belongs to P4.

## Evidence and outstanding work

The Python comparator self-tests cover seven positive scenarios and reject missing, stale, reordered,
late, divergent and replayed evidence. The UE automation group RTS.Coop.Mission covers catalogue,
passive teardown, 16 exits, simultaneous loss, contested transfer, exact boundaries, target identity,
maximum transaction, missing parts, stale links, replacement, cue ordering, tombstones and restore.

Unreal, native compilation, automation and two-process tests are forbidden in this worktree. None is claimed.
The source-level tests do not establish cooked package parity. The original graphs, level instances and
settings cannot be inspected here. Verify the manifest, grant payloads, cue assets, geometry, delay values,
actual train victory edge and late game behavior in the copied level. Shared W/R registration, S4–S7
adapters, HUD and debrief binding, P2/P4 world services, P5 asset checks and the map save remain with
their assigned owners. No solo asset or code changes are required.
