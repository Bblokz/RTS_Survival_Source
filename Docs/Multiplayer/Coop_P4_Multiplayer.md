# P4 Berlin players, supply and films

## Scope

The source lives in `RTS_Survival/Game/Coop/Players`. The match adapter owns two openings, the authoritative film director and a reference to the crane coordinator. Keep the host context for the entire match. A guest replacement gets a new presenter, the current world facets and the P1 journal. The guest has no arrival jobs, dispatch authority, cargo rewards or mission continuation.

`SupplyPoints` contains the opt-in adapters. An unbound point keeps its legacy capture and loading path. The original loading implementation is included from SupplyPointLoading.inl to keep SupplyPoint.cpp within its previous length. No solo sessions, mission code, widgets, shared match files or assets were edited.

## Decisions

| Decision | Why | Rejected |
|---|---|---|
| Freeze two independent start assignments and resolve each faction at release. | Swapped starts and duplicate factions must still route to the right seat, camera and two explicit field members. | Nearest resource and owner-one defaults |
| Use reviewed lists with preloaded exact classes and a fixed slot per request. | The host can issue one synchronous spawn and retry collision on a projected alternate without an outstanding async completion. | Random thinning, type substitution and a second mission arrival subsystem |
| Claim each deployment grant before notifying the owner manager. | Re-entry, redeploy and reconnect must leave two independent opening balances. | Profile bonuses, concurrent S5 startup grant and difficulty scaling |
| Use the point's existing quarter-second sample, one lease and separate return trips. | Allied replacement preserves progress. A returning truck must not block the partner after exit. | Another search timer, one shared return pointer and two simultaneous approaches |
| Commit turns on successful loading and credit by original trip at destination. | Pre-load loss preserves the turn. Loaded cargo survives a change of side without changing wallets. | Paying on dispatch, redistributing lost cargo or paying twice on a repeated callback |
| Let host simulation stamps drive every local shot and continuation. | Seek, freeze and replacement must agree even if the viewer missed an edge. | Local finish callbacks, solo tour takeover and global time changes |
| Keep one completed hold per authenticated endpoint. | Separate physical holds count. Delegated armies grant no new vote. | Trusted masks, simultaneous presses and a local fast-forward |

## Arrival contract

The headquarters trucks appear 18.8 seconds into the opening film, as in Ger_Berlin (`FCoopPlayers::ArrivalOffset`, set in `FCoopMatchContext::Deploy`). Earlier they came before the title, and their sight lit up the ground behind it. A skipped film brings the trucks at once. Orders stay blocked until both headquarters stand. The P4 fixture uses no offset.

Team colours: `RTSMatchRegistration::QueuePaint` colours a finished mesh at once. Only a new mesh waits in the queue for its construction. Before this, a captured flag waited behind the parts of new units for seconds.

The HQ is separate. Strike receives eight of thirteen units. The centre has III J, its commander and Wespe. The south has PaK 38 and the 251 mortar. Breakthrough and Italian receive seven of eleven. The centre has IV F1 and its commander. The south has PaK 38 and the exact IV/70 Siege class. Every north column includes two Pz I harvesters and Scavengers. These counts round 60 percent of the whole non-HQ force.

Start markers, entry and line projections, owner binding, available classes and distinct crater members are setup checks. A skipped opening only brings the deployment forward and never cancels it. The first ready HQ drop-off receives 600 Radixite, 200 metal and 100 vehicle parts through its S5 manager and capacity path. The second seat can finish first. Harvester orders wait for the deployment outcomes so the opening balances can be observed before income. Recorded destruction settles the HQ requirement without granting a missing base. An invalid spawn, failed order or setup timeout is a setup error.

## Supply contract

Bind only the neutral supply crane. The relay has supplies disabled. Human seat bits share one capture representative. Retain the representative through an allied substitution and use the lower seat on a fresh tie. AI opposition stalls the normal capture sample.

The capturer goes first. A successful load changes the next owner. A mobile HQ can miss its turn, a destroyed one is ineligible and each owner can have at most one outstanding run. The one-shot mask belongs to the capture generation. Empty survivors are recalled on team change. A loaded survivor can still pay its original owner. The guest needs the point owner and both actor identities resolved before applying the bay facet. The snapshot includes capture interpolation, timing, lease, trip and cargo presentation. Queue decisions stay on the host.

## Film and S7 contract

Opening, Reichstag and Sturmovik use cues 1, 2 and 3. P1 retains the film fields. P2 supplies the runway crossing, subject identity and death. Ordinary starts and unanimous votes use a rate-adjusted 500 ms lead capped at natural end for a skip. The presenter seeks by simulation time, uses the stamped aircraft position or authored trajectory, and supplies camera reveal circles to local drawing only.

A one-second Space hold sends a reliable completed vote. The host checks possible viewing time, active interval, instance, endpoint, round, generation and pause state. Acknowledgement comes from applied vote bits. Freeze removes the prompt and partial press, pauses presentation and retains committed state. Restore the journal before the pose. Resume at the S1 barrier. End Wait and timeout retain accepted votes and permit natural completion. Close the local screen before results.

## Verification and outstanding work

- Five worldless tests under `RTS.Coop.Players` cover arrival lists and grant claims, supply state, film boundaries, voting across pause and bay serialization. The matrix repeats the fixed policy across nine faction pairs and five difficulties. It cannot verify spawned actors, wallet callbacks or Blueprint classes.
- The opt-in drive is in `Game/Net/Smoke/Coop/P4`. It controls the reverse deployment gate, synthetic hold edges and duplicate votes. The shared fixture supplies world actions and matched local readback. The six cases cover players, supply, films, resume, End Wait and timeout. Run `python -B Tools/Multiplayer/coop/P4/test_players.py -v` for comparator fixtures. Passing synthetic logs do not establish multiplayer behavior.
- The sibling handoff `Saved/Multiplayer/codex/m3/integrate_P4.md` records hook locations, wire layout, run lines, expected observations and editor setup. Protocol IDs, P1/P2/P5 adapters, S4 execution checks, S5 startup suppression, S6 draw hooks, S7 restore, controller input and shared fixture wiring are integration work. The parallel package implementations were absent from this checkout.
- The P5 map writer must create and cook the two data assets, tag both starts and fields, verify navigation, configure the crane and relay, copy the sequence and hold widget, and implement screen save and restore in the co-op overlay. Verify shot timings, route sampling, audio seek, both clients' visibility and input after travel in editor.
- This package was source-only. The orchestrator owns compilation, native automation, two-process runs, standalone regression and runtime cost checks. No editor or binary asset access was used.
