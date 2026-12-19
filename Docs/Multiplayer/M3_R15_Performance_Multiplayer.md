# Round 15 performance and Orders follow-up

## How to read the audit

The comparison starts at a6081d8c. The machine-local index in Saved/Multiplayer/codex/m3/hooks15.tsv lists paths, line numbers and source lines for added network, role and policy symbols in gameplay source outside Game/Net and Game/Coop. It includes guarded bodies and definitions. Its counts are source references, not executions. It is a lexical index and cannot establish the instructions executed in an optimized binary. The table describes added work in a standalone process with no network worlds. A separate world sharing the process with a network match can take the slow path and still uses world-specific lookups.

| Area | Round 14 additions on the solo path | Round 15 solo path |
|---|---|---|
| CPPController tick, camera, bindings and input | World resolution and separate policy and binding checks | Active start counter before world resolution. Native input, vision and routing use inline role or registration guards |
| Commands, attack, targeting, projectile, turret, crew, grenades | Eager actor, world or virtual owner lookup before a fire or connection check | Loaded network world count first. Where a world is already in hand the driver pointer suffices |
| World objects, wall and vehicle collision, crystal slots and seeded spawning | World resolution and event lookup or resource reads | Network world count before the extra work |
| Selection, HUD, health cursor, fog and minimap | Tag lookup, visibility function calls and per-icon owner argument evaluation | Guards outside HUD and custom minimap loops. Legacy icon builder reads the original flags and default colour. Eligibility and death tag calls short circuit |
| Team colour | Role tests per primitive and match-only object creation callbacks | Role outside the primitive loop. Mesh creation, world drain and child-spawn listeners live only during registration. No global physics-creation or render-dirty listener |
| Wallet, trainer, resource and tech, owner HUD | Out-of-line read-only, guest and control tests, occasional world and slot resolution | Inline network or role guard. Queue invalidation, trainer completion observations and guest economy work behind roles |
| Local viewer, orders, notices, voice lines and victory checks | Function and context checks even for the first player | Inline solo player and local control defaults before match lookups. Existing solo controller, wallet and technology lookups retained |
| Enemy, mission, supply, fog participation and barrier | Active policy pointer, role, start or bay tests | Same gates where already cheap. One-human solo masks and standalone AI seat 2 retained |
| Logout, travel | Per-instance logout gate and network counter tied to game instance | Per-instance logout gate retained. World subsystem balances the fast counter through travel and teardown |

A category can have several independent entry points. No attribution of the Berlin recording deltas to an individual hook is possible from aggregate timings. Re-record the quiet chain with the same settings before drawing a conclusion about total game-thread cost.

## Timings and limits

All figures below are microseconds of game-thread wall time per released simulation frame unless marked otherwise. PERF records pool 120-frame windows per endpoint in tenths of a microsecond rounded upward. The comparator computes arithmetic mean, nearest-rank p95 and maximum over the pooled samples. Frame intervals also report p50 and p99. Partial final windows are excluded. Frame intervals include scheduling, sleep and test logging. Component times exclude the drive itself. Owner timing covers host capture/publish and local display tick plus guest presentation on receipt. Transport decoding and network I/O are separate. Vision measures synchronization through fog refresh. Dirty cells are diagnostic only.

| System | Host mean / p95 | Guest mean / p95 |
|---|---:|---:|
| Owner | 20 / 60 | 30 / 90 |
| Vision | 60 / 180 | 50 / 150 |
| Team paint | 15 / 15 | 15 / 15 |
| Mission manager | 8 / 24 | 8 / 24 |
| Enemy policy and phase | 8 / 24 | 8 / 24 |
| Patrol handoff | 3 / 9 | 3 / 9 |
| Wave shares | 3 / 9 | 3 / 9 |
| Supply bay | 4 / 12 | 4 / 12 |
| Film and skip vote | 3 / 9 | 3 / 9 |
| Mission state replication | 8 / 24 | 8 / 24 |

The co-op limits reserve a few microseconds for idle checks and more for journal, phase and replication work. Nested scopes subtract child time. The clocks compile only with map tests. Outside co-op, a nonzero co-op counter is an error in measured smoke frames. In co-op a missing or entirely idle mission stream fails. Other categories can be legitimately idle. A small-map case exercises selected production code, including the journal and reader, and cannot measure the full authored Berlin campaign.

In round 14 Orders, the host recorded owner mean 13.31 and vision mean 71.63. Guest means were 23.89 and 38.30. The old logs only have window percentiles. Host owner averaged 170.91 for those p95 values, with about eight expensive frames per 120, consistent with the quarter-second audit at 60 Hz. This is timing evidence for the cadence, not a breakdown inside a capture. Changes reuse weapon lists, avoid unrelated seat invalidations, avoid rebuilding unchanged client rows and isolate late actors for retries. The 50 ms dirty and 250 ms reconciliation intervals stay in force.

Vision pairs reordered sources by identity, compares only changed chords, caches cargo and published rows and updates explored upload bytes in place. Hidden attachment maintenance revisits at most 16 roots per frame, with immediate concealment and a full restore pass. Visibility and targeting changes apply in the current frame. The scan cap does not bound total CPU for simultaneous changes or a snapshot. All new limits require fresh runs.

## Load case

CoopLoad runs with the co-op lobby, arrival columns and two live wallets on RTS_ToCopySmall. Each HQ receives one real tank training order. To stage the additional force before the measurement, the drive requests 36 four-man squads and 24 tanks per side directly through the player-specific async spawner. These groups bypass queue payment and build time. Host completion is checked separately for both real training orders. Guest movement and training use guest requests.

After 30 simulation seconds the host starts the Soviet policy in ActiveWar. A repeating HQ source supplies a fixture recipe of 14 units per 10 base units, subject to normal pressure and dispatch. The test requires construction and attacks toward both HQs, actual shooter samples inside each camera cone in at least five common seconds, and a 180-second active window. The cone samples measure camera direction and shooter position, not rendered pixels. Fire stops at the end of the window and aim is closed for drain. Two snapshots compare living keys, HP, level, modules and combat. The generic smoke checks remain active. Load-specific checks use M1 watched position limits, M2 delivery drain, bandwidth, active and overall event/total/presentation costs of 0.08/0.40/0.05 ms, M3 costs and the mission journal. Synthetic subscenarios such as the scripted fight listener leaving and the scale idle march remain separate runs.

## Orders

The apartment facet was validated before the decoder had copied its six bytes. The guest could not reconstruct occupants to issue evacuation. The controller also needs the owner byte from pawn bindings because it has no movement stream. Validation now follows bounded body extraction and owner apply includes squad controllers. The existing selectable supplies evacuation. The Jager grenade button preferred slot 7, a collision also seen in the saved solo Berlin log. Match setup preserves an occupied slot and selects an available slot for the grenade. Solo setup is unchanged.

OrdersLive checks entry, evacuation, corresponding per-soldier socket transitions, and one additional request for a nonexistent apartment. The host must refuse that request with Placement. Each submitted id must have one matching terminal result. A local preflight refusal has no network id and is reported as local. It fails the live case instead of disappearing.
