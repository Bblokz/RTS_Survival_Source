# M3 merged review decisions after round 4

The owner runs builds, Unreal automation and two-process checks. Round 4 passed Editor automation and all eleven live cases before this revision. Both Shipping targets stopped on the editor-only package hash call. All new C++ and cooked behavior still require verification.

## Compatibility

Protocol 15, world format 6 and lobby setup schema 2 apply to both peers. The RPC envelope remains schema 1. Prepare starts with one balance byte. The canonical frozen bytes include it after the event flag. Ready hashes the applied choice with the prior setup digest. Present (15) echoes the committed proposal and Loaded (16) has no payload. The independent Python vectors cover these changes.

| Decision | Why | Rejected |
|---|---|---|
| Combine build version, canonical map name and IoStore export bundle byte count | Both machines have the same installed build. The dispatcher can query uncompressed size without loading the bundle again. | Calling an editor-only method in Shipping or comparing package names alone |
| Hash readable map file bytes when there is no bundle and refuse an unreadable map | Loose and mounted package files can be compared directly. | Treating two missing sizes as equal |
| Keep the map ID checksum, sorted keys, manifest and class revisions separate | Each can identify a different mismatch. Class revisions use editor saved hashes when available and package names with export sizes otherwise. | Treating an export size as a content hash |

This detects differing build strings, map names, bundle sizes and changes to readable map file bytes. Actor key and manifest differences have independent checks. Equal-size IoStore edits, unenumerated dependencies, bulk data and executable changes with identical build strings can escape detection. This check assumes a common installation and provides no tamper protection.

## Review and evidence

| Findings | Decision and reason | Rejected | Regression evidence to run |
|---|---|---|---|
| 1, 2 | After release only the guest accepts unreliable host anchors. The guest checks Confirm and Echo freshness, validates seats and sends Present at T before BeginPlay. The host waits frozen for this exact proposal and fails at T plus 300 ms. | Letting Seen alone authorize release or startup Abort govern a live session | TerminalControlAndDeadlines and StateMachine cover stale messages, asymmetric loss and a stalled guest |
| 3, 8 | Defer host mission setup to release and use frozen faction, commander, seed and difficulty. Direct test worlds use Breakthrough, Balanced, seed 1729 and Normal. Keep guest mission scheduling and ticks disabled. Install the host vehicle tables before Ready. | Reading local campaign settings or vehicle preferences on both machines | FrozenMission, lobby hash mutation, pre-release mission counter and LobbyApplied. Lobby deliberately starts host Arcade and guest Realistic and requires Arcade on both at tick 1 |
| 4, 9, 10, 20 | Translate authored enemy defaults through EnemySeat. Live captures retain exact owners. Match orders with missing payers cannot use P1 funds or research. Guest shots use human neutral collision permission and allied ignore masks. | Reinterpreting all P2 owners or inheriting a cached solo manager | RolesAndReset, neutral trace, allied traces and capture sequence |
| 11, 12 | Track remote Loaded by 300 s, then Ready within 15 s. Distinguish GuestLoad and GuestReady. Measure tick 1 at the first unpaused post-actor tick. | Timing only the start of release work or waiting for the generic timeout | Deadline tests and comparator fixtures reject missing, early, skewed or late ticks |
| 13, 14, 15 | Retain a 300 s travel watchdog through verification. Hold provider callbacks through cancellation to destroy late successful creates and joins. The adapter owns creation, compatibility, routes and credentials. | Dropping completion delegates or requiring provider-specific service and login code | Backend, LateSession, RequestProof and both lobby runs |
| 21, 23 | Bind selection tiles by selected unit and recycle subscriptions. Slots drives vehicles and squads, checking live P2 hull, child meshes, soldier or puppet, both glass material instances and ownership changes. | Relying on transient paint probes alone | Slots and the missing, duplicate and corrupt row tests |
| 24 | Match whole diagnostics including continuation lines. Normalize only Blueprint instance and weapon laser suffixes. Bound observations per side and scenario using M2 round 16 signatures and saved M2 and M3 counts. Slots has its own profile, including the driven round 5 case. Retire the mission startup errors. | Matching the first line or accepting unlimited repeats | test_net_smoke_review.py covers changed variable, function, missing or extra lines, side, scenario and count |
| 25, 26 | The first logout predicate checks the counted-world flag. The owner approved the additive OpenCoop launcher. | Solo subsystem lookups or changing existing Blueprint entry points | Source guard test and the menu checks in M3_EditorSteps_Multiplayer.md |

Release skew limits remain 50 ms clean and 100 ms under loss. The first completed actor ticks must be within 300 ms of each other and no later than 750 ms after T. Round 4 recorded earlier markers immediately after startup work at 311 to 338 ms on host and 167 to 185 ms on guest. The tick budget includes a frame, the guest receipt and startup work. A lost final receipt can leave a presenting guest without authoritative progress. The host remains frozen and fails startup. Reconnect belongs to S7.

The eight deferred findings are checklists under S5, S6 and the later co-op layer in M3_Design_Multiplayer.md. Finding 27 records verification limits. Live Blueprint callbacks, rendered masks, packaged content, standalone profiling and third-machine admission require owner runs.

## Round 5 timing and diagnostic bounds

In m3r5_all the first world post-actor tick was 1,085,337 us after T on the host and 574,458 us on the guest. The release markers were only 60 us apart. Host frame 755 spent 151 ms reaching the BeginPlay marker. The largest quiet interval ran from +157 ms after release at enemy decision tree setup to +670 ms at squad animation setup. Global ability template loading runs inside that interval. The logs cannot attribute all 513 ms to one call. Later gaps include 99 ms around projectile effects and 47 ms approaching cover registration. Seat activation preceded the marker. The drives started over seven seconds later.

Both peers now queue startup dependencies alongside the class inventory and retain the handles before reporting Ready. The editor also waits for mesh and Niagara compilation on those assets. Profile provider loading is separate from applying settings. Missions, actor startup and simulation stay behind T. Smoke emits RTS_START_PHASE and RTS_START_LOAD during release to isolate remaining synchronous work. The original world callback and the 750 ms lateness and 300 ms skew limits remain in use.

Run python -B Tools/Multiplayer/derive_m3_error_limits.py ../Saved/Multiplayer to reproduce the reviewed table on stdout. Round 16 of M2 and rounds 2 through 5 of M3 supply 94 logs. Use the maximum per full signature, side and scenario, pooling fight variants and combined repeats and separating M3 cases. Exclude the unrelated world after round 3 lobby travel failed. Only observed combat diagnostics in fights, combined and driven Slots receive the larger of two extra occurrences or half the maximum rounded up. Absent signatures have zero allowance. The exact Scavengers Stressed host fight peak was one, giving a limit of three. The missing squad montage peaked at two, giving four. Unknown diagnostics fail startup. Excess reviewed counts fail m3_error_counts with the full signature, total and limit.
