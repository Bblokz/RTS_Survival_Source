# M3 S1 synchronized start

## Entry and release

For direct fixtures the smoke runner supplies -RTSMatch on both processes, selects RTSMatchGameMode on the listen URL and joins on HOST_LISTENING. The run ID is a public test reservation for one remote seat. The mode checks protocol and reservation on admission and rechecks the seat at Login. A running match refuses MatchRunning. Only the runner resolves the endpoint. There is no timed join.

The LAN fixtures instead wait for LOBBY_READY, discover the listing through Null and join through the session adapter. Match admission verifies the frozen setup and consumes the private grant. Both sides independently project the lobby choices into slot rows and compare SlotTable and SlotsApplied before reporting readiness. The positive lobby comparator checks revision 10, guest palette 4, both viewers and enemy Camo against the destination digest. The landscape seed remains separate from the co-op setup seed.

URTSNetMatchBootstrap owns FRTSMatchStart for the marked world. The mode installs it in InitGame. The client installs it at OnWorldComponentsUpdated after the destination driver and URL are assigned, with OnWorldInitializedActors as an idempotent fallback. The game instance ticker services the owner-only ARTSMatchLink with the game clock paused. The host forces replication updates for the owner, game state, link and state channel. The control path shares the send budget. Cleanup removes delegates, drops deferred callbacks and cancels outstanding inventory work.

The pause holds physics, world time and game timers. StartPlay, the replicated begin notification, player restarts, controller setup, early controller ticks, input, pawn AI possession, squad controller repair and gameplay subsystem starts are gated separately. This covers the world subsystem callbacks UE invokes before StartPlay, including seeded blight growth. Cover updates check the gate. The solo start widget cannot release a marked world. Missions and gameplay spawners reached through normal BeginPlay wait for the same release.

On the first world tick at or after T, the context rechecks prerequisites, sets the movement origin and initializes stream capture before restoring deferred work and dispatching BeginPlay. The guest uses HandleBeginPlay locally. The host starts the runtime actor watch at release. Generated bindings are checked after BeginPlay. A binding fault freezes the world and reports failure. The smoke duration and drives use the released match as their origin.

## Decisions

| Decision | Why | Rejected |
|---|---|---|
| Keep the map's authored game state and gate ACPPGameState::OnRep_ReplicatedHasBegunPlay | The Blueprint supplies weapon and balance data. The mode copies the map's class defaults. | A separate ARTSMatchGameState requiring asset reparenting |
| Freeze the existing M2 ID table even with events disabled | Both peers must agree on every address before play. Sorted level and actor keys include reserved proxy and spline ordinals. Generated actors bind at spawn. | Counting spawned actors or accepting a partial table after a delay |
| Discover classes locally and retain async load handles | The map, components, game state, smoke providers and soft class references on loaded defaults supply the initial dependency set. Package revisions and the map digest participate in compatibility. | Trusting the sender's class list or blocking on a synchronous spawn |
| Use an undelayed monotonic clock and an acknowledged future instant | Rendering uses a delayed estimate. A fixed process delay cannot establish readiness. | Starting on login, a timer, or the first movement frame |
| Echo Seen with Confirm and require recent host progress | A guest that cannot verify host receipt must stay held. | Advancing independently or moving T after commit |
| Preserve the legacy path for unmarked worlds | Solo play needs no inventory, wait, clock pump or control actor. | Changing the default map mode or Blueprint API |

## Wire and timing

The merged S1 to S3 protocol 15 retains world format 6. RTSStartWire and start_model.py define the little-endian control layout. A bounded packet has a 16-bit size, a 32-byte header and up to 768 payload bytes. The header scopes messages by schema, kind, nonce, generation, round and sequence. Reliable messages carry Prepare, ManifestPart, Loaded, Ready, Arm, Armed, Commit, Seen, Confirm, Abort, SlotTable and SlotsApplied. Present carries the same proposal reliably with two redundant samples. Probe, Echo and Anchor use replaceable samples. The manifest is limited to 4,096 paths and 1 MiB. SHA-256 uses the engine OpenSSL dependency.

Each side builds a Ready report. The host checks its local report and compares the guest's protocol, format, map and package, setup, ID count and checksum, manifest count and digest, load status, event mode, epoch, clock quality and local prerequisites. Abort reports the first field with expected and actual values. Failure keeps the gate closed.

The guest probes at 10 Hz. Of 12 fresh samples the lowest four RTTs determine the median offset. Maximum offset span is 10 ms, uncertainty is at most 50 ms and newest age is below 300 ms. Load allows 300 seconds and convergence allows 15 seconds after load. T is at least two seconds or eight RTTs ahead, whichever is greater. Armed is due one second before T with two retries available before commit. Seen is due 500 ms before T. The guest requires Confirm and fresh progress at T. The host requires Seen and a matching Present within 300 ms of T. A partition can still prevent one peer from releasing.

## Evidence and limits

Run RTS.Net.Start.* in automation. The Python checks are start_model.py, lobby_model.py, events_model.py --check and the test_net_smoke_m3.py, test_net_smoke_slots.py and test_net_smoke_lobby.py suites. The runner invokes compare_net_smoke_m3.py alongside applicable M1 and M2 checks. The M2 error baseline matches complete diagnostics and counts by side and fixture. See [review decisions](M3_Review1_Fixes_Multiplayer.md). Investigate new errors before changing it.

Standard drives require the barrier. Start holds guest readiness for 12 seconds, StartHost holds host readiness for five seconds and StartOff exercises disabled events. The seven StartBad cases independently inject protocol, format, map count, checksum, missing class, clock and event mode faults into Ready. All cases support clean and loss5 runs. The eight selected additional commands are in Saved/Multiplayer/codex/m3/runs.txt.

Pre-start sampling checks frozen time, physics transforms, a timer sentinel, gameplay spawns, AI possession, mission difficulty initialization, pool state and event activity. The comparator checks ordering, shared T, nonnegative release error, skew up to 50 ms clean or 100 ms under loss, initial stream evidence and applicable tick-zero delivery. The running-seat probe invokes PreLogin in process. Negative fixtures test report handling. They do not launch incompatible binaries or delete installed assets.

S2 now supplies reservations and faction selection. General pause, reconnect and recovery remain later work. No Blueprint assets changed. The new mode copies class defaults and does not execute custom logic from the map's original mode Blueprint. Client construction and component registration can precede the client gate. Placed actors must be inert there. Late streaming, Blueprint-only dependencies, native startup callbacks, pre-play RPC delivery and the completeness of the smoke provider manifest require live validation. Possession is a proxy for AI activation. The sampler cannot prove absence of every possible Blueprint side effect. Round 4 passed the Editor and live suites before these review changes. Both Shipping targets and all new runtime evidence await the next build.
