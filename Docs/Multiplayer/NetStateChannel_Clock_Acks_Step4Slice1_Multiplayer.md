# State channel with host clock and acknowledgements: step 4 slice 1 (multiplayer)

Status: written 2026-12-17 with the code. Built and run twice by the coordinator: run `Saved/Multiplayer/s4_slice1`
(three smoke checks passed, one unit test failed, section 8) and run `s4_slice1b` with the owner decisions and
that run's fixes (compiles, 86 of 86 unit tests, three smoke checks passed, single-player checks unchanged).
**The review fixes of section 9 are not compiled and not run**: they changed the acknowledgement message (11
bytes), the ring (256), the heartbeat cadence, the send path, when the rate cap is raised and how the clock is
read. Slice 1 of `UnitMovementReplication_Step4_Plan_Multiplayer.md`: the channel, the clock and
the acknowledgements. **No unit keyframes yet.** Follows the owner decisions D18 (soldiers are squad puppets,
not replicated actors), D20 (aircraft attitude as a second stream later) and D21 (one 90 KB/s budget, movement at
most 60 KB/s). Paths are relative to `Source/RTS_Survival/` unless they start
with `Tools/` or `Docs/`. `Engine:` = `Engine/Source/Runtime/Engine/` of the source engine (5.5).

## 1. What exists

| Piece | File | What it does |
| --- | --- | --- |
| `URTSNetMatchBootstrap` (UCLASS 1) | `Game/Net/State/RTSNetMatchBootstrap.h/.cpp` | Game instance subsystem. Listens to `FGameModeEvents::OnGameModePostLoginEvent`. For a remote player on the host of a networked world it spawns one `ARTSNetStateChannel` owned by that player's controller and gives it the match's clock start |
| `ARTSNetStateChannel` (UCLASS 2) | `Game/Net/State/RTSNetStateChannel.h/.cpp` | `AInfo`, replicates, only relevant to its owner. Host instance: ticks after physics, sends a heartbeat batch every 66 ms (`FRTSNetHeartbeatSchedule`), takes acknowledgements, sets up the unit pawns, raises the connection's rate cap once the client has answered. Client instance: no tick; feeds `FRTSHostClockEstimate` from each batch (it never asks the clock for a time) and answers with an acknowledgement |
| `FRTSNetMoveBatchWriter` / `FRTSNetMoveBatchReader` | `Game/Net/State/RTSNetMoveBatch.h/.cpp` | Pure. Header pack and unpack with an entry-kind byte, entries as whole-byte blobs, 900 byte cap, refusal of payloads that cannot be a batch |
| `FRTSNetAckMessage`, `FRTSNetAckReceiver`, `FRTSNetSentBatchRing` | `Game/Net/State/RTSNetAckWindow.h/.cpp` | Pure. The client's newest number + 64-bit mask; the host's ring of its last 256 batches, which tells acknowledged from lost. Both sized for about 100 batches a second: the mask reaches back 0.64 s, the ring 2.5 s |
| `FRTSNetHeartbeatSchedule` | `Game/Net/State/RTSNetHeartbeatSchedule.h` | Pure. When a batch is owed for its clock stamp alone: every 0.066 s counted from the due time, at most one per frame, no burst after a stall |
| `FRTSNetSendBudget` | `Game/Net/State/RTSNetSendBudget.h` | Pure. One total bucket (90,000 bytes/s) with a lower bucket inside it for the movement class (60,000 bytes/s); events and heartbeats count against the total only. The connection's `IsNetReady` answer is an input |
| `FRTSNetHostPawnRegistry` | `Game/Net/State/RTSNetHostPawnRegistry.h/.cpp` | Host only. Sets `bAlwaysRelevant`, `SetReplicatingMovement(false)` and `SetNetUpdateFrequency(2)` on every replicating `ATankMaster` (vehicles, nomadic vehicles, trains: `ATrainUnit` is an `ATankMaster` and stays registered) and `AAircraftMaster`, from outside the classes. **Soldiers (`ASquadUnit`) are not touched** (D18) |
| Unit tests | `Game/Net/State/Tests/*.cpp` | 18 tests under `RTS.Net.State.` (Batch 5, Ack 6, Budget 5, Heartbeat 2) |
| Smoke probe | `Game/Net/Smoke/RTSNetSmokeStateProbes.h/.cpp` | One `STATE` line per digest and side (inside `RTS_WITH_MAP_TESTS`) |
| Smoke checks | `Tools/Multiplayer/compare_net_smoke.py`, `run_net_smoke.ps1` | `state_pawns_arrive`, `state_clock_within_ms`, `state_ack_round_trip` |

No `RTS_SURVIVAL_API`, no USTRUCT, no UENUM (three plain `enum class`), no replicated property, no Blueprint. Two UFUNCTIONs (the RPCs).
No gameplay class was edited.

### Flow

```
HOST                                                      CLIENT
PostLogin of a remote player (URTSNetMatchBootstrap)
  spawn ARTSNetStateChannel, Owner = that controller ───► arrives with the first RPC (the engine replicates the
  InitHostClock(start of the match's clock, epoch 0)       actor before it sends an RPC on an unopened channel)
BeginPlay (host): budget from -RTSNetMoveBudget=,
  unit pawns of the world set up, OnActorSpawned bound
Tick (TG_PostPhysics, also while paused):
  heartbeat due (every 66 ms)? BeginBatch -> TrySendBatch:
  IsNetReady + budget ok -> NoteSent -> ────────────────► ClientReceiveState: reader -> AddSample(epoch, stamp,
  ClientReceiveState(9 bytes)                              FPlatformTime) -> NoteBatchReceived
ServerAckState: NoteAck(newest, mask)  ◄───────────────── ServerAckState(11 bytes), one per batch received
  first one: "client has answered"; from the next tick
  the connection's rate cap is raised and kept raised
  newly confirmed batch numbers -> OnBatchesAcked
Owner or its connection gone: Destroy()
```

Not from the plan's slice 1 list, on purpose:
- **The four set-up properties** (wire box, protocol version) are left for slice 2, where the first keyframes need
  them. Without them the channel needs no `GetLifetimeReplicatedProps`.
- **The batch writer is byte based, not an `FBitWriter`.** The header is byte aligned and its bytes are what a
  bit writer gives for the same five fields in the same order. Entries are appended as whole-byte blobs; slice 2
  may pack its entries with a bit writer and hand over the bytes, or change the entry part. The unit test
  "round trip bit for bit against `FRTSKeyframeWire::GetPredictionBits`" belongs with the entries (slice 2).
- **The ring holds no entry lists yet** (unit, epoch, sequence per batch): `NoteAck` reports the batch numbers it
  confirmed for the first time (`FRTSNetAckedBatches`, up to 65, newest first) and the channel hands them to
  `ARTSNetStateChannel::OnBatchesAcked`, which is empty in this slice and is where slice 2 hangs its lists.
- **The client acknowledges inside the receive call**, one message per batch, and has no tick. With heartbeats
  that is about 15 per second (one per host frame when the host runs below 15 frames a second). When several
  batches arrive per frame (slice 2) this becomes "once per frame".

## 2. Wire format

Little endian. Sizes are the RPC payload (`TArray<uint8>`), without the engine's bunch and packet headers.

**Batch**, host to client, `ClientReceiveState`, unreliable, at most 900 bytes:

| Bytes | Field | Notes |
| --- | --- | --- |
| 0 | Clock epoch, 8 bits | 0 for the whole match in this slice |
| 1 to 4 | Host stamp, 32 bits | Whole milliseconds of host wall time since the match's clock start, rounded down. Wraps after 49.7 days (not handled) |
| 5 to 6 | Batch number, 16 bits | Per client, from 0, wraps at 65536. Compared with serial arithmetic (`FRTSNetMoveBatch::GetBatchesAhead`) |
| 7 | Entry count, 8 bits | 0 = heartbeat |
| 8 | Entry kind, 8 bits | `ERTSNetBatchEntryKind`: 0 = movement prediction, 1 = aircraft attitude (D20, reserved, nothing writes it yet). Every entry of a batch is of this kind; a second stream gets its own batches. Of no meaning in a heartbeat. The reader hands the byte on as sent; the caller passes over a batch of a kind it does not know |
| 9.. | Entries | None in this slice. A reader refuses a payload with fewer bytes than entries |

Known value (independent Python model): epoch 7, stamp 0x12345678, number 0xBEEF, no entries, kind 0 =
`07 78 56 34 12 EF BE 00 00`. The kind is one byte per batch, not per entry: a per-entry kind would cost about
7% of a 15 byte movement entry.

Refused whole by the reader: shorter than 9 bytes, longer than 900, a heartbeat with bytes after its header, an
entry count larger than the bytes behind the header.

**Acknowledgement**, client to host, `ServerAckState`, unreliable, exactly 11 bytes:

| Bytes | Field | Notes |
| --- | --- | --- |
| 0 | Message kind, 8 bits | 1 = batch acknowledgement. Room for the camera view of slice 3 |
| 1 to 2 | Newest batch number received | |
| 3 to 10 | Mask, 64 bits | Bit N set: batch `newest - 1 - N` was received |

Known value: newest 0xBEEF, mask 0x8000000000000036 = `01 EF BE 36 00 00 00 00 00 00 80`. Every message repeats
the last 65 batches, so the host still learns of a batch when up to 64 messages in a row are lost. The widths are
the constants `FRTSNetAckMessage::MaskBatches` (64) and `FRTSNetSentBatchRing::Capacity` (256, must divide 65536).

**Host clock.** Stamp zero is `FPlatformTime::Seconds()` at the moment the first channel of a world is made
(`URTSNetMatchBootstrap::GetOrStartHostClock`); every channel of that world shares it. Wall time: it does not
pause or scale (the channel ticks while paused). The client passes `FPlatformTime::Seconds()` as its local time.

**Budget (D21).** One budget per client, enforced by the channel: 90,000 bytes per real second in all, of which
the movement class may use at most 60,000, so 30,000 always stay free for events and heartbeats. Two buckets,
each max(its rate x 0.1 s, 916 bytes); a send names its class (`ERTSNetSendClass`: Movement, Events, Heartbeat).
Movement must fit both buckets and is taken from both; events and heartbeats count against the total only. The
answer says why a send was refused: connection not ready, over the total, or over the class limit. In this slice
only heartbeats are sent, counted as 9 + 16 bytes; the 16 are an assumed size of the engine's headers, not
measured, and too low for a batch that travels alone: a lone heartbeat is about 60 bytes on the wire (packet
header, bunch header, the RPC's field header and the array's element count around the 9 bytes), so about 0.9 KB/s
at 15 a second. A heartbeat that is refused uses no batch number and is tried again next frame.

**Heartbeat cadence.** A batch is owed every 0.066 s, counted from when the last one was due
(`FRTSNetHeartbeatSchedule`), and the tick sends at most one. A host with frames shorter than that sends 15.15 a
second whatever its frame rate (21 frames a second included: counted from the send time it would be 10.5); a
host with longer frames sends one per frame: 10 a second at 10 frames, 5 at 5, which is the least the client's
clock wants. More than one interval behind, the schedule starts again from now. Any batch that goes out counts
(`TrySendBatch` tells the schedule), so movement batches of slice 2 replace heartbeats.

**One send path (F3, F6).** `ARTSNetStateChannel::BeginBatch` starts a batch in the writer with the stamp of now
and the number the next send gets; `TrySendBatch` is the only caller of the RPC: it asks `IsNetReady` for that
one batch, takes the budget for its class, and only then records the batch in the ring, tells the heartbeat
schedule and sends. Refused: no batch number used.
Host command line: `-RTSNetMoveBudget=<bytes per second>` sets the total (the plan's name; it is the whole budget,
not the movement share), `-RTSNetMovementBudget=<bytes per second>` the movement limit (never above the total).
Values below 1000 are raised to 1000; 0 or no option gives the defaults.

**Engine rate cap (B4).** Not touched until the client's first acknowledgement arrives
(`GetHasClientAnswered`): the join's burst of world replication stays under the engine's default of 100,000
bytes/s, because the client does not read its socket for about 1.2 s and its receive buffer is 32 KB. From the
next tick on, and again in any tick that finds it lower, `Connection->CurrentNetSpeed` of this one connection is
raised to 1,000,000. The driver-wide `MaxClientRate` and `MaxInternetClientRate` are no longer changed: they only
clamp a net speed message of the client (`World.cpp:6591`), which is sent once on connect, before login; if one
came later the tick would lift the value again a frame later. Runtime only; no ini is written.
The cap is not "1 MB/s whatever happens": per tick the engine credits at most `CurrentNetSpeed / DesiredTickRate`
bytes (`NetConnection.cpp:4506-4514,4811-4817`; the desired tick rate is the engine's frame rate limit, capped by
the net driver's `MaxNetTickRate`, 120 in `BaseEngine.ini:1724`), so a host at F frames a second can send about
`1,000,000 x F / DesiredTickRate`. At 120 that is under the 90,000 of the budget below about 11 host frames a
second; with the project's `FixedFrameRate=60` in force it would be 60 and about 5.4 (which of the two applies at
runtime was not checked). The engine's own replication (unit
pawns, everything else) is paid from the same cap and is not counted in the channel's budget.

## 3. Engine facts

Read in the engine source for this slice:

| Fact | Where |
| --- | --- |
| `FGameModeEvents::GameModePostLoginEvent` is broadcast with (game mode, player controller) from `DispatchPostLogin` | `Engine:Classes/GameFramework/GameModeBase.h:640,660`, `Engine:Private/GameModeBase.cpp:1048` |
| A joining player's controller gets its player (the connection) before `PostLogin` runs | `Engine:Private/LevelActor.cpp:1058-1059` |
| `APlayerController::GetNetConnection` is null without a player; `AActor::GetNetConnection` goes through the owner | `Engine:Private/PlayerController.cpp:294-298`, `Engine:Private/Actor.cpp:1549-1552` |
| An unreliable RPC that is not a multicast is dropped without a return value when `IsNetReady(0)` is false | `Engine:Private/NetDriver.cpp:2607-2612` |
| `IsNetReady(false)` is `QueuedBits + SendBuffer.GetNumBits() <= 0`; non-const, returns int32 | `Engine:Private/NetConnection.cpp:2543-2569`, `Engine:Classes/Engine/NetConnection.h:1002` |
| An RPC on an actor without a channel opens the channel on the server and replicates the actor first | `Engine:Private/NetDriver.cpp:2660-2690,2775-2790` |
| A client RPC on an authority actor whose owner has no connection is absorbed, not run locally (top owner is a player controller) | `Engine:Private/Actor.cpp:5100-5113` |
| A client without an owning connection cannot send a server RPC (warning) | `Engine:Private/NetDriver.cpp:7737` |
| A server RPC needs no `WithValidation` | `Engine:Classes/GameFramework/PlayerController.h:2313,2449` |
| Owner test comes first in relevancy, also for an actor without a root | `Engine:Private/ActorReplication.cpp:386` |
| Pawn relevancy: always relevant first; a hidden pawn without root collision is not relevant | `Engine:Private/Pawn.cpp:1244-1249` |
| `bAlwaysRelevant` is a public bit; `SetReplicatingMovement`, `SetNetUpdateFrequency` are public; direct access to `NetUpdateFrequency` is deprecated in 5.5 | `Engine:Classes/GameFramework/Actor.h:290,843,4433,4500` |
| `OnActorSpawned` is broadcast at the end of `SpawnActor`, in the frame of the spawn | `Engine:Private/LevelActor.cpp:750` |
| The client's net speed message is clamped to `MaxClientRate`; it is sent once, on connect, before login | `Engine:Private/World.cpp:6585-6592`, `Engine:Private/PendingNetGame.cpp:378` |
| `MaxClientRate`, `MaxInternetClientRate`, `CurrentNetSpeed` are public members | `Engine:Classes/Engine/NetDriver.h:894,898`, `NetConnection.h` |
| `AInfo` has no tick, does not replicate, is hidden and has no movement replication by default (the channel switches tick and replication on) | `Engine:Private/Info.cpp:43-49` |
| `FPlatformTime::Seconds()` on Windows is the performance counter plus a constant: the same value in two processes of one PC | `Core/Public/Windows/WindowsPlatformTime.h:23-30` |
| `UNetConnection::FindActorChannelRef` is public and non-const | `Engine:Classes/Engine/NetConnection.h:685` |

Assumed, not read or not provable by reading:
- That the client has loaded the level when `PostLogin` runs, so the first heartbeat is not refused by
  `IsLevelInitializedForActor` (`Engine:Private/NetDriver.cpp:2672`). If it is, the first batches are simply lost.
- That nothing in the unit Blueprints sets the three replication values back after the registry set them.
- That 16 bytes is near the engine's cost per RPC when several batches share a packet (a lone one costs about 60).
- That UHT accepts private RPC declarations with explicitly declared `_Implementation` functions (usual practice).
- Seamless travel: players that travel with the host do not pass `PostLogin`; such a client would get no channel.
  The game has no seamless travel today.

## 4. How single player is excluded

| Thing | In a standalone game |
| --- | --- |
| `URTSNetMatchBootstrap` | Exists: one object per game instance. No tick. `Initialize` adds one delegate to an engine event, `Deinitialize` removes it. Per player login (once per map start) one call that returns at `FRTSNetRole::GetIsNetworkedMatch` (one pointer test). Members: one handle, one weak pointer, one double. Allocates nothing after `Initialize` |
| `ARTSNetStateChannel` | Never spawned: the only spawn sits behind the test above and behind "the player has a connection". If something spawned one anyway, its `BeginPlay` switches its tick off and it does nothing |
| Pawn registry, `OnActorSpawned` handler, budget, command line read | Only in the host channel's `BeginPlay` |
| Rate cap of a connection | Only in the host channel's tick, after a client's acknowledgement |
| Unit pawns | Untouched: `bAlwaysRelevant`, movement replication and update frequency keep their class defaults |
| Smoke probe | `URTSNetSmokeSubsystem` is only created with `-NetSmokeHost` / `-NetSmokeClient` |
| Shipping | The two classes and the pure code compile in Shipping. The probe is inside `RTS_WITH_MAP_TESTS`, the tests inside `WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR` |

Gates used: `FRTSNetRole::GetIsNetworkedMatch` (bootstrap, channel `BeginPlay`) and
`FRTSNetRole::GetIsConnectedClient` (bootstrap, channel `BeginPlay`, `ClientReceiveState`).

## 5. What a networked match changes for the client's view

**Soldiers (D18).** Soldiers and team weapon crews will not be engine-replicated: the client's squads will hold
local puppets, fed by the squad roster of slice 3. This slice therefore leaves `ASquadUnit` exactly as it is: not
always relevant, engine movement on, default update rate. Today they still replicate by class default, so a
client keeps seeing them or not as in `step3_final` (not at all for runtime-spawned ones: nothing near the
viewer). **Switching soldier replication off on the host is slice 3 work, not done here.**

**Vehicle and aircraft pawns stand still on the client in this slice.** The registry switches engine movement replication off, as
the brief asked, and the keyframes that replace it come in slice 2. A pawn appears where it was when it was first
sent and stays there. `compare.txt` will show larger position errors for replicated pawns than `step3_final` did:
that is this, not a regression. The plan's slice 1 text set `bAlwaysRelevant` only; to go back to that for a run,
the two other lines in `FRTSNetHostPawnRegistry::TryRegister` are the place.

**Attached vehicles do not attach on the client (B1, open for slice 2).** The engine sends what an actor is
attached to only while the actor replicates its movement (`AttachmentReplication` is active on
`IsReplicatingMovement()`, `Engine:Private/ActorReplication.cpp:565`). With movement replication off, a vehicle
that the host attaches to another actor (carried, towed, loaded) stays unattached on the client. Slice 2 must
carry the attach state in its entries or leave movement replication on while a pawn is attached. A TODO marks the
line in `FRTSNetHostPawnRegistry::TryRegister`.

**Trains (B2).** `ATrainUnit` is an `ATankMaster`, so trains are registered like vehicles: always relevant, no
engine movement, standing still on the client until slice 2 gives them keyframes. Left so on purpose.

## 6. Checks and what they cannot see

Unit tests (`RTS.Net.State.*`), each compares against known values and fails on a wrong one:
- `Batch.HeaderKnownBytes`, `Batch.EntriesRoundTrip` (0, 1, 7, 255 entries), `Batch.ClosesAt900Bytes`,
  `Batch.RefusesBadPayloads`, `Batch.StampAndNumberRules`.
- `Ack.MessageKnownBytes`, `Ack.ReceiverMask`, `Ack.ReceiverMaskAcrossWrap` (fails with plain number comparison),
  `Ack.SentRingRoundTrip`, `Ack.SentRingLostAndLateAcks`, `Ack.SentRingKeeps256AndWraps`.
- `Budget.TakeAndRefill`, `Budget.ConnectionNotReady`, `Budget.MovementLimitLeavesRoom` (movement refused by its
  own limit while an event of the same size passes), `Budget.RateRules`, `Budget.SustainedRates` (ten seconds at
  20, 60 and 120 fps with movement asked first: movement gets 60 KB/s, events the 30 KB/s that are left).
- `Heartbeat.StampsPerSecond` (20 s at 60, 21, 10 and 5 host frames a second: 304, 304, 201 and 101 batches;
  fails for a schedule that counts from the send time, which gives 12 a second at 60 and 10.5 at 21),
  `Heartbeat.DueRules` (a late frame is made up, no burst after a stall, an early batch restarts the interval).
- Known values come from independent Python models (scratchpad `netstate_model.py`, `netstate_budget_model.py`,
  `netstate_heartbeat_model.py`), which use the same numbers as the tests: the first keeps the set of received
  numbers and derives the mask, where the C++ shifts.

Smoke run (`Tools/Multiplayer/run_net_smoke.ps1`). Both sides log a `STATE` line per digest; the comparison judges
and prints `RTS_NET_SMOKE STATE_CHECK PASS|FAIL <name> <numbers>`; the runner fails the run on a FAIL **and on a
missing line** (no python, no comparison).

| Check | Passes when | Cannot see |
| --- | --- | --- |
| `state_pawns_arrive` | Of the client's samples of its last 10 s, paired with the host sample nearest in time (0.75 s): in half or more the client's count of **vehicle and aircraft** pawns **with an open actor channel** equals the host's count of replicating vehicle and aircraft pawns, and the host has at least one | Soldiers: not counted (D18; they come with the squad roster in slice 3). Which pawns (a count, not ids). Whether a pawn is in the right place or state. **On the default smoke map (`RTS_ToCopySmall`) the check cannot fail for the registry (D1):** the only such pawns are the two map-placed PE-2, which exist on the client anyway, sit near the viewer and get their channel with or without `bAlwaysRelevant`. It fails when no channel opens at all, not when the registry does nothing. The proof needs a vehicle spawned at runtime far from the viewer: the driver run of slice 2 |
| `state_clock_within_ms` | From 1 s after the client's first stamp: the estimate is never more than 2 ms ahead of the host clock, 95% of the samples are at most 20 ms behind, **none more than 50 ms behind**, and the client received 5 or more stamps per second on average. Each sample is the clock **as it stands at the time of the probe's line** (`PeekHostTime` at the line's `t`), not right after a batch came in | Other PCs: the check relies on both processes reading one clock. Loss, delay and jitter of a real line (loopback has none). The render time (100 ms behind by design; the check compares the host time). Clock drift between two PCs. The slew of a clock that something reads every frame: nothing reads it in this slice, the probe only peeks |
| `state_ack_round_trip` | Of the host's batches whose fate is known (left the ring, or older than 1 s), leaving out the first 3 s of the channel: 20 or more, 90% or more acknowledged, mean round trip of that stretch under 100 ms (from the cumulative `rtt_sum_ms` and `rtt_count`) | Which batches were lost. Whether a refused batch would have been lost (held sends are logged: `held_not_ready`, `held_over_budget`). Loss in one direction against the other |

Why the clock bounds are what they are: the estimate is the fastest stamp of the last 2 s. A stamp is taken in
the channel's tick, leaves at the end of that host frame and is read at the start of the client's next frame, so
the estimate lags by the rest of the host's frame plus up to a client frame, plus less than 1 ms of rounding down.
It cannot lead: a stamp is never later than its time and never arrives before it was sent. Measured on loopback
(`s4_slice1`): average -1.5 ms, between -2.0 and -1.3 ms, 9.6 stamps/s; `s4_slice1b`: -2.2 to -1.2 ms. The limits
(20 ms behind, 2 ms ahead) leave room for a slow host frame and none for a wrong clock. Those figures are without
the first seconds: in both runs the clock started late (section 9, C1: -112.6, -65.5, -15.6 ms in the first three
lines of `s4_slice1b`) and the check, which then began 3 s after the first stamp and took 95%, did not see it. It
now begins after 1 s and has the worst-sample limit; on the numbers of `s4_slice1b` it fails (-65.5 ms at the
second line).
The first seconds that are still left out: 1 s after the first stamp for the clock, 3 s of the channel for the
acknowledgement share and round trip (the join burst, section 8 point 2).

Also logged per second and not judged: `net_speed` (settles whether the raised cap holds), `client_answered`, `saturated_frames`,
`budget`, `budget_movement`, `bytes_sent`, `rtt_max_ms`, `pawns_set_up`, `clock_samples`. Not logged: the connection's
`DesiredTickRate` (plan F9); it is a local value of the engine's tick.

## 7. Compile risks

The first two versions compiled at the first try, so the five points below held. Not compiled since (section 9):
- `uint64` mask: `%016llX` with `uint64` in two test error strings; `TestTrue(a == b)` is used for the mask
  instead of a `TestEqual` overload; two `static_assert` in `RTSNetAckWindow.cpp`.
- `UE_ARRAY_COUNT` into a `constexpr int32` and `FString::ChrN` in `RTSNetAckWindowTests.cpp`.
- `ARTSNetStateChannel::PeekHostTime` copies `FRTSHostClockEstimate` (needs it copyable: a plain struct today).
- `OnBatchesAcked` has two parameters it does not use yet (no warning-as-error for that in this module so far).
- The host `STATE` line has one more `%d` (`client_answered`).
- `Engine/NetDriver.h` is still included by `RTSNetStateChannel.cpp` though the driver is no longer touched.

1. UHT on the two new headers (specifiers, the plain struct before the UCLASS in `RTSNetStateChannel.h`).
2. `FOnActorSpawned::FDelegate::CreateUObject` with a private member function of the channel.
3. `TestEqual` overloads in the tests: `uint8` and `uint16` values are cast to `int32`; `uint32` and `bool` pairs
   use the template overload, as `RTSSeededMapRollTests.cpp` does.
4. Format strings of the two `STATE` lines (`%lld` with `int64`, `%d` with `int32`).
5. `TArray::SetNumUninitialized(Count, EAllowShrinking::No)` (5.4 and later).

## 8. Findings of the first run (`Saved/Multiplayer/s4_slice1`) and what was changed for them

1. **`RTS.Net.State.Budget.TakeAndRefill` failed: a test error, not a budget bug.** The test refilled for
   `10.02 - 10.0` seconds at 1000 bytes/s and then asked for exactly the 60 bytes it expected. In doubles that
   difference is a hair under 0.02, the bucket held 59.9999999999998 bytes and the budget rightly refused 60.
   The test now uses times that are whole multiples of 1/64 s (exact in a double), and it states the behaviour it
   tripped over: the budget counts fractions of a byte, a send is whole bytes, and a bucket with 0.875 bytes
   refuses one byte. The budget code was not changed for this. `Budget.MovementLimitLeavesRoom` uses exact times
   for the same reason.
2. **Largest round trip 1267 ms: start-up, not loss and not a late channel.** The host sends from the frame of
   `PostLogin` (host `CLIENT_JOINED` t=...545.692). The client had not begun play in the host's map until 1.27 s
   later (`CLIENT_IN_MAP` t=...546.963); the host's second digest shows 10 batches sent and no acknowledgement.
   The client then took the first 13 batches in one burst and answered each: 1267 ms for the first, 100 ms less
   for each next one (13 round trips around a mean of 667 ms = 8.7 s, which is the 436.8 ms mean over 20 of the
   host's third digest). Every one of them was acknowledged. After that the mean is about 12 ms.
   Changed: the host logs the cumulative `rtt_sum_ms` and `rtt_count`, and the check takes the mean of the judged
   stretch only (the first 3 s of the channel left out, limit 100 ms). `rtt_max_ms` stays "since the channel's
   start" and is printed, not judged. Not changed: the host does not wait for a first answer before it sends;
   13 heartbeats cost 117 bytes. Worth knowing for slice 2: **keyframes sent in that first second arrive up to
   1.3 s old**, so the host should not start unit predictions for a client before its first acknowledgement.
3. `held_not_ready=1`, `saturated_frames=2`: the connection had no room in the first two frames after login (the
   join burst); the heartbeat was held one frame and no batch number was used. `net_speed=1000000` held all run.
4. `state_pawns_arrive` counted 10 = 10 in that run **with soldiers** (8 of the 10). With D18 the count is
   vehicles and aircraft only: on this map the two map-placed PE-2.

## 9. Review fixes after the second run (`s4_slice1b`); not compiled, not run

| Id | What was wrong or missing | What changed |
| --- | --- | --- |
| C1 | **The client's clock started late and slewed in for seconds.** `ClientReceiveState` asked `FRTSHostClockEstimate::GetHostTime` for a log value. That call is not a read: its first use ends the clock's rule "until the first read the applied offset is the best stamp so far", and it came with the first, stalest batch of the join burst. Measured: -112.6, -65.5, -15.6 ms, then -1.3 | The receive call only adds the sample. Nothing in this slice asks the clock for a time. `ARTSNetStateChannel::PeekHostTime` answers from a copy of the clock, for the probe. The keyframe core was not touched |
| B4 | The rate cap was raised at BeginPlay, driver-wide, before the client could read | Raised after the first acknowledgement, on that connection only, re-asserted per tick (section 2) |
| C2 | Heartbeat "100 ms after the last send" gave fewer than 10 a second and little margin over 5 at low frame rates | `FRTSNetHeartbeatSchedule`, 0.066 s by due time, unit-tested (section 2) |
| F2 | No way to ask whether the client answered; newly confirmed batch numbers were dropped | `GetHasClientAnswered`, `OnBatchesAcked` |
| F3, F6 | The heartbeat had its own send code | `BeginBatch` + `TrySendBatch` for every batch; `IsNetReady` asked per batch there (it was asked once per tick, which was once per send only because a tick sent one batch) |
| F4 | Ring 64 and mask 32 were sized for 10 batches a second | Ring 256, mask 64, message 11 bytes; tests and model updated |
| D2 | The clock check sampled right after `AddSample` and skipped 3 s | Sampled at the probe's time, judged from 1 s, worst-sample limit (section 6) |
| D3 | The Python models used other numbers than the tests | Same numbers |
| B1, B2, D1 | Not written down | Sections 5 and 6 |

Old runs: `compare_net_smoke.py` still reads `s4_slice1` and `s4_slice1b` (tried on copies of their
`results.txt`); their client lines hold the estimate at the arrival of the last batch. With the 1 s start and the
worst-sample limit the clock check of `s4_slice1b` now fails (worst -65.5 ms), as it should have. That of
`s4_slice1` still passes, on value: its lines read -45.7 (first, not judged), -15.3, -5.6, -2.0 ms, so the same
defect stayed inside the limits there. **The check catches a late-starting clock in one of the two recorded
runs**; a limit that caught both would sit near the 20 ms a slow host frame may cost. The 50 ms worst-sample
limit is this slice's own choice, not a measured bound.

## 10. Rules for slice 2

1. **One time base (F1).** A keyframe's time must be the value the stamp is made of: `FPlatformTime::Seconds()`
   minus the match's clock start, sampled once per host frame and used for every keyframe and every batch of that
   frame. Not world time: the stamp does not pause or scale, world time does. So a pause and a time dilation
   need either stop keyframes for every moving unit or a bump of the clock epoch. The epoch is the constant
   `MatchClockEpoch` in `RTSNetMatchBootstrap.cpp` and `InitHostClock` sets it once: it needs a setter on the
   channel (and the bootstrap has to tell every channel) before anything can bump it.
2. **No movement before the first acknowledgement (C3, section 8 point 2).** Until `GetHasClientAnswered` the
   client may not be reading; what is sent then arrives up to 1.3 s old or not at all.
3. **`NoteSent` is not "arrived".** `TrySendBatch` asks `IsNetReady` first, but the engine can still drop the
   packet later (socket, line). Loss is handled by the acknowledgements only: an entry counts as delivered when
   `OnBatchesAcked` names its batch, never because it was sent.
4. **The client's receive buffer is 32 KB (F5)** (`ClientDesiredSocketReceiveBufferBytes`, `IpNetDriver.cpp:748`).
   A client that does not read for a frame of 100 ms at 90 KB/s has 9 KB waiting; a hitch of 0.4 s overruns the
   buffer and the rest is lost without a trace on either side. The budget's burst (0.1 s) must not grow, and a
   start-up or catch-up burst of keyframes must be spread over frames.
5. **Bounds checks in the entry parser (F7).** `FRTSNetMoveBatchReader::TryRead` only proves that the payload has
   at least one byte per entry. Each entry's own length must be checked against the bytes left before it is
   read, an entry that does not fit ends the batch, and a count that the bytes cannot hold is refused; the
   payload comes off the network. The same on the host for `ServerAckState` when a second message kind is added.
6. **`TArray<uint8>` as an RPC parameter is serialised element by element (F8)**, with its count in front. It is
   correct, and at 100 batches of 900 bytes a second it is 90,000 small writes and reads a second per client.
   Measure it in slice 5 before changing the parameter type.
7. **The 900 bytes have about 44 bytes of margin.** A full batch with the engine's packet, bunch and RPC headers
   stays just under the packet size, so it travels in one packet as an unreliable bunch. A packet handler that
   adds bytes (encryption) would make the engine split a full batch into partial bunches, which are sent
   reliably. With such a handler `FRTSNetMoveBatch::MaxBatchBytes` must come down by its overhead. Several
   batches of one frame may share a packet, so one lost packet can lose more than one batch.
8. **Attached pawns (B1)**: section 5.
9. **Sizes are constants**: the mask and the ring assume about 100 batches a second. More than that, or a client
   that answers less than once per 64 batches, and batches go unconfirmed though they arrived.
10. **A refused batch is begun again, not kept.** `TrySendBatch` leaves a refused batch in the one writer, but its
   header is only right when nothing is sent between `BeginBatch` and `TrySendBatch`: the stamp is of that
   frame and the number is the next one, which a heartbeat in between takes (and its `BeginBatch` overwrites the
   writer). Build the entries again next frame; with predictions they are newer anyway.
