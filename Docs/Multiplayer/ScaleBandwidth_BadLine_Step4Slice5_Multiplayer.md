# Movement stream at match scale and on a bad line (phase 2, step 4, slice 5)

Status: written and modelled in python; **not compiled, no automation test run, no two-process run yet**.
Every number below that comes from a model or from reading code says so. The runs at the end produce the
measured ones.

## 1. What this slice is for

Slices 1 to 4 proved the movement stream with a dozen units on a clean loopback line. A match has 300 soldiers
and 60 vehicles and is played over a line that loses, delays and reorders packets. This slice

1. drives that many units in a two-process run and measures bytes, send age, drawn position and host cost;
2. replaces the ring order of the movement pass with one waiting line per client, so a shortage is shared
   out fairly and the units on the client's screen go first;
3. lets the client's render delay follow the jitter of the line;
4. writes the later keyframes of an entry against the one before (wire protocol 6): 8 to 16% fewer bytes
   per entry of a moving unit;
5. makes the runner and the comparison able to run and judge a bad line.

## 2. What changed in the game code (all under Game/Net)

### 2.1 One waiting line per client (FRTSNetMoveSender, RTSNetMoveSender_Pass.cpp, RTSNetMoveSchedule.h)

Before: each sender (vehicles, soldiers) walked its rows in ring order from where the last pass was cut, and
the two senders took turns to go first. Under a shortage the sender that went second could starve, a unit's
wait depended on its row, and units nobody sees took room from units on the screen.

Now a pass has three steps:

- **PreparePass** decides every row that is due and stages each entry that must go on a copy of the row's
  record, with its wire bytes. A row whose entry found no room keeps `bIsWaiting` and the time it first
  asked (`WaitingSinceSeconds`); it is decided again from the unit's current state in every pass, so there
  is never more than one entry owed per unit and nothing stale is sent (no backlog).
- The candidates are ordered by **order key = waiting since + a grace when the unit is not on the client's
  screen**, ties by row order from the pass's start row. The grace is twice what the watched units waited in
  the pass before, at least 0.5 s and at most 2 s (`FRTSNetMoveScheduleRule::GetUnseenGraceSeconds`; one
  grace for both senders; section 9.1 says why it is not a fixed 0.5 s).
  The sort is skipped when nobody waited before and the pass is not a mix of watched and unseen units: a
  pass that carries everything costs what it did.
- **RunPassesTogether** fills batches from the two senders, always from the one whose head has the lower
  key. A batch may reach at most 0.1 s past the other sender's head (`MaxJumpAheadSeconds`): without that
  limit the smaller sender filled whole batches with entries younger than the other's (python model:
  vehicles served every 2 passes, soldiers every 7); with a strict order every batch would hold one or two
  entries and the 25 header bytes would eat the budget. One refusal by the budget ends the pass for both.

"On the client's screen" (`FRTSNetMoveWatchRule`): inside a cone around the client's reported view direction
that reaches the corner of a 4:3 screen plus 8 degrees, or within 4000 cm of the camera
(`DistanceAlwaysConsiderUnitInFOV`). Without a reported view every unit counts as watched.

Bounds this gives, all checked by unit tests against a fake clock (RTSNetMoveScheduleTests.cpp) and by
`Tools/Multiplayer/move_pass_model.py`, which mirrors the C++ statement for statement:

| property | bound | test |
|---|---|---|
| (a) oldest due first | an entry that waited is sent before any that asked later | MoveSchedule.OldestFirst |
| (b) screen first | an unseen unit waits at most the grace (0.5 to 2 s) longer than the longest waiting watched unit; in a deep shortage a watched unit gets more than twice the entries of an unseen one and no unseen one starves | MoveSchedule.WatchedFirst |
| (c) even stretch | 60 vehicles + 300 soldiers, one batch a pass: every unit's gap is 6 to 8 passes | MoveSchedule.EvenStretch |
| (d) no backlog | after a shortage one entry per unit is sent, from current state | MoveSchedule.NoBacklog |

Known limit: every due unit is decided in every pass even when the budget carries a tenth of them. The
decide is cheap (no allocation), but under a long shortage it is paid per frame for nothing.
`state_host_net_cost_ms` in the lowered-budget run measures it.

### 2.2 Render delay that follows the line (RTSNetRenderDelayRule.h)

The client drew 0.1 s behind its estimate of the host clock. The estimate follows the fastest packet, so a
packet that takes 80 ms longer than the fastest arrives when the client already drew past it: the unit runs
on its old prediction and snaps. The rule measures per batch how much later than the fastest it came and
wants `max(0.1 s, lateness that 95% of the batches of the last 5 s stay under + 0.05 s)`, capped at 0.3 s,
decided 4 times a second, raised in steps of 10 ms and lowered only when two steps under. The clock estimate
slews to it at its existing rate (0.1 s per second). On a clean line lateness is a few ms and the delay stays
0.1 s exactly. `-RTSNetFixedRenderDelay` (client) switches it off.

A batch is read when the client's frame comes round. After a client frame of half a second the batches that
queued meanwhile are all read at once, the oldest half a second "late", and the line was never slow; saved
runs show client frames of 150 to 700 ms when classes load. So the client's own share is taken off every batch's lateness before it counts: the rule is told every
client frame (`NoteFrame`) and measures a batch from the frame before the last one (`AddSampleOfFrame`); the
socket is read at the start of a frame, before the tick that notes it, so only the frame before the last is
certain to be older than the read that could have found the batch. Before two frames were noted a batch is
left out (section 9.2: the join). Without that one such frame would have raised the delay to 0.3 s on a
clean line and failed `state_render_delay_ms`.
Tests: RenderDelay.FollowsJitter, PassStats.Windows. Python emulation: clean line 0 changes; jitter up to
50 ms 0 changes; lateness 0..90 ms rises to 0.19-0.2 s; awful line capped at 0.3 s and back at 0.1 s six
seconds after the line is clean again.

Not done: nothing shortens a prediction or widens the send rule for a laggy client. The host sends the same
stream whatever the round trip is; only the resend wait follows it (max(0.25 s, 1.5 round trips), existed).

### 2.3 Counters (RTSNetPassStats.h)

`FRTSNetWaitWindow` (waits of the entries sent and of those left, per second, watched and unseen apart, per
sender) and `FRTSNetHostCost` (four pairs of `FPlatformTime::Seconds()` around the host channel's tick, the
unit read, the squad read and the send passes; mean, p95 and max per second).

Single player: the state channel actor exists only for a joined client on a listen server, so none of this
runs without a net driver. No gameplay file outside Game/Net was touched.

## 3. Bytes per entry: what was evaluated and what was built

An entry of a unit on the move was 25 B (2 keyframes, 2-byte id) up to protocol 5.

- **Built: later keyframes written against the one before (protocol 6, FRTSNetMoveEntry).** After the 12
  bits of time a later keyframe has 1 bit "near" and its position either as signed steps from the keyframe
  before (13 + 13 + 10 bits: 81 m along the ground, 20 m in height at the default steps, more than a ground
  unit covers in the 4 s a prediction is long) or in the grid's 56 bits; then 2 bits for the yaw: the same
  (no bits), a signed change of 10 bits (2.8 degrees either way), or the 16 bits. The writer takes the
  shortest form that says the packed values exactly, so the client reads bit for bit what it read before
  and the host's record of what the client holds stays exact. `move_entry_model.py` (now protocol 6):

  | entry of two keyframes, 2-byte id | bytes | against 25 | with its share of a batch (5 entries a batch) |
  |---|---|---|---|
  | march straight on (near, same yaw) | 21 | -16% | -13%, 4.9 B/s per moving soldier at 1.23 entries/s |
  | gentle curve (near, yaw change) | 22 | -12% | -10%, 3.7 B/s |
  | turn (near, yaw in full) | 23 | -8% | -7%, 2.5 B/s |
  | far apart and turned (aircraft) | 26 | +4% | the price of the three form bits |

  One keyframe (a standing unit, a stop) is unchanged: 15 B. For 300 soldiers on the march that is about
  1 to 1.5 KB/s of an expected 9 KB/s of soldier entries. Which form the real mix takes is not known before
  a run: the scale run's `B/entry` per moving soldier and vehicle says it (21 to 23 expected, 25 before).
  Tests: five new known-byte cases in RTS.Net.State.MoveEntry.Wire (march, curve, turn through north, the
  edge of near, one step past it), each with the round trip and every cut-short length refused.

- **Squad grouping** (one squad id, then its soldiers' slots): saves the second id byte and at most ~1.4 B
  of 22.4 B per soldier entry when a whole squad sends in the same pass, which the send rule does not
  arrange. At most 6%: not built.
- **Batch headers**: each sender sends its own batch per pass, so a 60 Hz host sends up to 120 batches a
  second, 25 B each (9 header + 16 assumed RPC overhead) = 3 KB/s, 10-15% of the expected stream. One
  shared batch for both senders would halve that. Not built (the batch kind is in the header); the scale
  run reports `batches/s` and `header_share`.

The wire changed: protocol 6 (FRTSNetWireSetup::CurrentProtocolVersion); a client of protocol 5 refuses the
stream and says so, as for every earlier bump.

## 4. Expected numbers at 300 soldiers + 60 vehicles (before any run)

| what | expected | from |
|---|---|---|
| movement, all marching straight | 11-15 KB/s | 1.23 entries/s per soldier, 2.3-2.6 per vehicle, 21-23 B, + headers |
| movement, a new order per unit every 5 s | about 25 KB/s | move_schedule_model.py |
| D21 caps | 60 KB/s movement, 90 KB/s total | decision D21 |
| per moving unit | 35-70 B/s | the two rows above / 360 |
| volley (all ordered in one frame) | 9-10 KB due at once, bucket holds 6 KB: about 65 ms of waiting, once | 360 x 26 B, burst 0.1 s x 60 KB/s |
| standing, acknowledged | 0 B/s movement; heartbeats only | send rule: nothing due |
| host cost | unknown; budgeted at 1 ms avg, 2 ms p95 per frame | not measured yet |

## 5. Idle cost, by reading

A unit that stands and whose last entry was acknowledged is not due: it is skipped in PreparePass by one
test per row, and looked at by the send rule 4 times a second (the unchanged-decide interval). What remains
per frame is the read: the host still reads position and velocity of every unit pawn and every soldier of
every squad each frame, because that is how it notices that one started to move. That read is the floor of
the host cost and scales with the number of units, not with how many move. `state_scale_idle_cost` judges
the bytes; `state_host_net_cost_ms` reports the standing cost next to the marching cost.

## 6. The scale drive and its checks

`-NetSmokeDriveScale` (ps1 `-DriveScale [-ScaleSoldiers 300] [-ScaleVehicles 60] [-ScaleMarchSeconds 45]`),
files `Game/Net/Smoke/RTSNetSmokeScaleDrive/Plan/Lines`. Timeline from the host's first tick: 8 s wait and a
joined client; spawn 6 units per 0.1 s; squads are added at 5, 9 and 13 s until the soldier count is
reached; march from 17 s for 45 s (each unit a new random place of its area every 5 s at its own moment,
one volley to all 20 s in); then all are told to stand. Three quarters (player 1) stand in the near block,
vehicles and squads in separate halves so hulls do not crush soldiers; one quarter (player 2) in the far
block 20000-36000 cm from it, in nobody's view. Each block is looked for (section 9.4): the ground under the
host's camera first, then 60 places on rings around it; a place must hold 90% of its units and have no unit
of another player that can fight within 18000 cm. The `started` line says what was found
(`near_has_room`, `near_hostile_cm`, `near_sites_read`, the same for far). The client puts its camera 5500 cm above the near block.
Run it alone, with `-Seconds 110` or more (the march ends about 75 s after the client joined and the units
must then stand for 10 s).

Lines: `SCALE` (counts and cumulative bytes by sender, once a second), `SCHED` (budget, deferred, waits),
`COST`, `STRACK` (a sample: every second vehicle, by the bits of its net id above the lowest, and every
fourth soldier; host 10 a second, client 5).

| check | proves | cannot prove |
|---|---|---|
| state_scale_bytes | peak second of the connection's wire bytes <= 90 KB/s and of movement <= 60 KB/s with >= 90% of the units alive and half of them moving; reports B/s, entries/s and B/entry per moving vehicle and soldier, header share | anything about a real match's mix of standing, fighting and moving units; the engine's own traffic for 60 replicated pawns is inside the wire total but not split out |
| state_scale_position_cm | 95% of the drawn rows of moving watched units within 50 cm (vehicles) / 60 cm (soldiers) of the host at the drawn host time, standing rows apart against the same bound; unseen units within that + fastest speed x (0.5 s step + the grace the host used, 0.5 to 2 s); a soldier's host track is read as its steps; fails when the host did not hold the client's view in every second or the far block gave no unseen rows (the split would then be untested) | what it looks like: a sample of units, 5 rows a second, the host track straight between 10 points a second; same-PC clocks |
| state_scale_send_age_ms | no watched entry waited longer than 1.5 x units x 26 B / budget + 0.1 s (325 ms at D21), unseen + the grace the host used + 0.1 s; at the full budget no dry budget away from the volley (no echo) | the wait inside the engine and on the line |
| state_host_net_cost_ms | the channel's tick costs <= 1 ms avg and <= 2 ms p95 per frame (a budget, not a derivation); reports per unit and by part, marching and standing | the engine's packet send, replication of the pawns, a Shipping build's numbers |
| state_scale_idle_cost | from 6 s after the halt, movement <= 300 B/s | that every unit's last entry was acknowledged (it would resend otherwise, which the bytes show) |
| state_scale_even_degradation (only with -MovementBudget under 20000) | under a real shortage: entries of short passes waited about equally (least/longest >= 0.4), watched soldiers wait less than unseen, unseen at most the grace the host used (0.5 to 2 s) + 0.2 s longer, vehicles and soldiers within max(150 ms, half) of each other | per-unit evenness (the unit tests do); what the player sees (state_scale_position_cm, with its bound widened by speed x measured wait, does) |

## 7. Bad line

Engine packet emulation, read from `UNetConnection::CheckOutgoingPacketEmulation` and
`FPacketSimulationSettings::ParseSettings` (UE 5.5):

- every process reads `-Pkt*=` from **its own** command line and applies it to the packets **it sends**
  (`PktIncomingLoss/LagMin/LagMax` are the exceptions). Host flags shape host-to-client, client flags the
  acknowledgements, the view report and orders. So the runner has `-HostPkt` and `-ClientPkt`, never shared.
- one chain, first match wins: `PktLoss` drops (and combines with the rest), else `PktOrder`, else
  `PktJitter`, else `PktLag` (+- `PktLagVariance`), else `PktLagMin/Max`. `PktLag` with variance releases
  packets in the order sent: it is jitter, not reordering. `PktOrder` holds packets and releases them in
  reverse with an even chance per later packet. `PktDup` works only when none of the lag kinds is set.
  The `PktJitter` branch has no `return true` in 5.5: by reading it sends the packet at once **and** late
  (unverified; the presets use Lag + LagVariance for jitter instead).
- compiled out in Shipping (`DO_ENABLE_NET_TEST`).
- the engine numbers its packets: a duplicate or an old one is dropped before any bunch reaches the channel,
  and once it has seen a number of out-of-order sequences it holds early packets back to deliver them in
  order (net.DoPacketOrderCorrection, on by default, NetConnection.cpp). So `PktDup` should reach the state
  channel as nothing and `PktOrder` as a little loss at first and a little lag after. Expected from the
  code, unverified by a run; the channel's own guards (batch numbers, the ack receiver's "arrived twice")
  are what holds if it is wrong.

What each thing does to the stream and what the checks tolerate (the comparison reads the engine's
"PktLoss set to N" lines from both logs and widens bounds only by these rules, naming each in the line):

| emulation | effect | bound moved |
|---|---|---|
| lag L ms host out | client's host clock estimate is L behind (it cannot know); it draws L later; position error at the drawn time is unchanged | clock behind limits + L; render delay window + L; round trip + L (+ client's lag) |
| lag variance / jitter | batches arrive up to the spread late; render delay rises to cover 95% | render delay window up to 300 ms + lag |
| loss p% host out | p% of batches never acked; the entry is resent after max(0.25 s, 1.5 RTT); the unit is drawn on its old course meanwhile | acked share 90% - p; stamps/s x (1 - p); scale position judged at p95 up to 5%, p90 above (share of rows with a missing entry is about p x 0.35 / 0.45) |
| loss client out | lost acks cost nothing: each repeats the 64 batches before it | none |
| dup, order | by reading: absorbed by the engine | order: clock/render/round trip + 100 ms room |

Not moved: the vehicle and soldier position bounds of the small drives (compare_net_smoke.py,
compare_net_smoke_squads.py). They may fail at 5-10% loss on single rows; the squads check already allows
one late repair per resent entry. Those failures are information, not noise, until a run shows otherwise.

Ack window under lag (by arithmetic): the mask covers 64 batches, the host ring 256. At 120 batches a second
that is 0.53 s and 2.1 s. A 300 ms round trip (lag150 both ways) keeps about 36 batches under way: inside
both. The limit is round trip > 256 / batches per second: about 0.9 s at a 144 Hz host. Beyond it every
batch counts as lost and is resent. Halving the batches (section 3) doubles that room.

Matrix (each with `-DriveScale -Seconds 110`, and the small drives once on `loss5` and `lag150`):

    -BadLine loss2 | loss5 | loss10 | lag50 | lag150 | jitter | order | dup | bad

## 8. Known limits

- Nothing was compiled or run. See the report's compile risks.
- Per-unit scaling of bytes and host cost needs a second size: run `-ScaleSoldiers 150 -ScaleVehicles 30`
  beside the full one and compare the per-unit numbers of the two lines.
- A pass that carries everything but mixes watched and unseen units sorts them, and the 0.1 s reach limit
  between the two senders can then split one sender's entries into two batches: up to 25 B more per pass.
- `state_client_longest_frame_ms` is needed by every run; about 100 actors spawned within 15 s may trip it in
  the scale run although nothing in this slice is wrong. Judge it on its own there.
- The texts of the older checks still name 24/25 B entries where they explain themselves; their limits are
  upper bounds and hold.
- Bursty loss (several packets in a row) is not emulated by the flags used; `net.PktLossBurst`-style
  emulation was not looked at.
- The scale drive's units do not fight when the plan found places out of reach (`near_hostile_cm` and
  `far_hostile_cm` of the `started` line >= `safe_cm`): no deaths, no roster churn, no weapon traffic in the
  byte numbers. On a map without such places the plan takes the best it found and the run is of a force under
  fire: units die, and nothing stands still after the halt.
- The cost check times the channel's tick only.
- One client. The budget and the waiting line are per client; two clients double the send cost and the
  read is shared.

## 9. After the first build and runs (s5_small, s5_scale)

### 9.1 Units nobody sees in a long shortage: the grace follows the shortage

Asked: with a fixed grace of 0.5 s, are unseen units in a long shortage served as often as watched ones, only
0.5 s later? Nearly: every unit is sent once per (its wait), and an unseen unit's wait is the watched wait
plus the grace, so the ratio of entries is (watched wait + 0.5) / watched wait. It is large while the watched
units hardly wait and goes to 1 as the shortage deepens. `move_schedule_model.py`, 300 soldiers + 60 vehicles
all turning, a quarter of them unseen, entries per unit in 25 s:

| budget | fixed 0.5 s: watched / unseen | grace 2 x watched wait: watched / unseen | watched wait p95, fixed -> new | unseen wait p95, fixed -> new |
|---|---|---|---|---|
| 20 KB/s | 75.0 / 30.2 (2.5 : 1) | the same (the grace is at its least) | 50 ms | 550 ms |
| 8 KB/s | 27.3 / 17.7 (1.5 : 1) | 29.0 / 12.4 (2.3 : 1) | 667 -> 617 ms | 1167 -> 1817 ms |
| 4 KB/s | 13.1 / 10.2 (1.3 : 1) | 14.3 / 6.7 (2.1 : 1) | 1767 -> 1750 ms | 2250 -> 3667 ms |

With half the units unseen at 8 KB/s the watched wait p95 goes from 583 to 500 ms (unseen 1083 -> 1433 ms),
with three quarters unseen from 450 to 417 ms. A client that pans onto units it did not see finds their
newest entry 0.81 s old on average instead of 0.65 s (8 KB/s, half unseen), and they are first in line from
the next view report.

Decision: the grace is `clamp(2 x longest watched wait of the pass before, 0.5 s, 2 s)`. Why: what the player
looks at is corrected sooner (5 to 15% shorter waits at 8 KB/s) and the bytes for that come from units off
the screen, which the player sees only as dots on the minimap, where a second of staleness is 500 cm at the
fastest walk; the cap keeps them from starving and bounds what a pan can show. The gain is modest because
the budget is what is short: no ordering makes entries. Rejected: the fixed 0.5 s (in a deep shortage it
gives the screen almost no priority); a fixed larger grace (it would hold unseen units back for seconds in a
volley that lasts 0.2 s); a hard interval ratio "unseen N times the watched interval" kept per unit (a
second rule beside the order key, a state per row, and without a cap it starves at low budgets); a peak-held
watched wait instead of the last pass's (modelled: the same numbers within one entry, so not worth a state).
The grace swings within a run (0.5 to 1.1 s in the unit test's deep shortage): all unseen units of a pass
get the same grace, so the order among them does not change, only how they interleave with watched ones.

The unit test that failed (`MoveSchedule.WatchedFirst`, "a watched unit is sent far more often") was wrong in
its bench, not the rule: the units were moved across the view, 100 cm a pass, so 13 of the 100 watched ones
left the 43.8 degree cone within the 125 passes (the nearest after 5) and were unseen from then on; the
fewest "watched" count was 6 against 3. `move_pass_model.py` t2 reproduces both cases (6 : 3 across the view,
70 : 3 along it). The test now moves the units along the view, checks that they kept their side, and has a
deep-shortage part (`move_pass_model.py` t4: 42-45 entries against 15-16; with the fixed grace 38-41 against
19-20). No wire byte changed: the protocol stays 6.

### 9.2 Render delay at the cap after a join (s5_small: state_render_delay_ms, max 303 ms)

The client's frame 5 lasted from the welcome to 1.2 s after the map was loaded; the state channel existed
from 1.2 s before its end. The socket was read several times inside that frame and at the start of frame 6,
each time finding batches up to a second old; no tick had run yet, so nothing was taken off, and with 22
samples two late ones are more than the 5% the rule looks past: the delay went to 0.3 s at once (327 ms at
the first TRACK row) and came down 5 s later. Fixed in the rule (2.2): frames are noted by the rule itself,
a batch is measured from the frame before the last, and left out before two frames were noted. Unit test:
the join case in RenderDelay.FollowsJitter (reads during loading, first frames, then 10 s clean: no change;
a long frame later: no change; a line 200 ms late now and then is still followed).

### 9.3 The small run stood on another site (s5_small: shown-again soldier, entry rates)

In all nine s4 runs the host's camera started above (-22621, -15029); in s5_small above (-10527, -24993).
The drives stand under that camera. Nothing in this slice places a camera or picks a start; why the start
moved was not found from the logs. At the new site the force is 4500 to 11000 cm from the map's ML-20 pits:
the LMG squad ended the run with one soldier and 45 health (four soldiers and full health in s4), and the
"standing" squad walked to new places five times (the host's own TRACK lines show it: Q:5:3 at 907.9,
925.1, 929.5, 947.4 and 969.4 s) and its soldiers were set to a new place at once now and then, each of those
a teleport entry and a new epoch (15 in the run, Q:5:3 has epochs 1 to 5). That explains the numbers: soldier entries by position 488 (s4: 488), by yaw 521 (121), teleports 15
(0): the watched squad's soldiers turned 900 to 1800 degrees each on the host where they turned 23 to 122 in
s4. Vehicles: 2388 entries (2281), of them stopped 88 (22) and running out 87 (26), position 1857 (1924):
the same send rule on vehicles that stopped and started more and were counted as moving for 630 s instead
of 690 s. Bytes per entry fell as built (soldiers 18.9, vehicles 22.0; 23.9 before). In both runs no pass
was cut short and no entry waited, so the new order had nothing to reorder.
`state_soldier_shown_again` failed on its own assumption: it measured the client's rows against the host's
last place of the run. It now measures each row against the host's soldier at the host time the row was
drawn for, while the host's soldier stands (287 of 327 rows in s5_small, none further than 60 cm; 329 of 329
in s4). The client drew the soldier within 1 cm of the host throughout.

### 9.4 The scale run (s5_scale)

- The near vehicle half lay off the navigation mesh (0 spots), so only the 15 far vehicles were planned, and
  the force stood within reach of the same pits: 300 soldiers became 266 and then 221, and 24 units still
  moved after the halt. The plan now looks for both blocks (section 6). `state_scale_bytes` starts its line
  with TOO FEW UNITS and the plan's spots and distances when under 90%.
- Unseen soldiers "p50 118 cm": a measuring error. The host moves a soldier nobody on the host looks at in
  steps of half a second; its lines name the last step's place while the client draws it walking between
  steps. Half a step at 500 cm/s is 125 cm. The check now cuts a soldier's host track down to its steps
  (step_t): the same rows give p50 2.1 cm, p95 304 cm (course changes inside a step, bound 560 cm).
  `over_lost_entry_bound` is now counted against the row's own class bound.
- 426 deferred entries with a full budget: all in the second of the volley (17 short passes, tokens 866 of
  6000): every unit turns in one frame and the bucket holds 0.1 s of budget. Unseen entries waited 128 ms at
  most, watched 29 ms. Outside the volley nothing was deferred.
- Client to host 4.6 KB/s at 92 batches a second: one acknowledgement per batch, about 50 B each on the wire.
  An acknowledgement already names 64 batches, so one per client frame, or one per 50 ms, would carry the
  same and cost a quarter; the price is that much added to the host's round trip samples and resend wait.
  Not built in this slice.


## 10. After the second runs (s5_small2, s5_scale2)

### 10.1 Idle cost: what kept moving after the halt

`state_scale_idle_cost` failed in s5_scale2 with 13 units moving, 1939 B/s and 48 entries/s from 6 s after the
halt, with no fight (nearest hostile unit 18563 cm). Read from the run's lines:

- **Vehicles of the drive: nothing.** From 3 s after the halt `vehicles_moving=0`; none of the 60 sampled
  vehicles got further than 0.4 cm or turned more than 0.21 degrees. The vehicle sender's reasons after the
  halt: stopped 0, running_out 0, resend_standing 0, resend_moving 0.
- **The 10 position entries a second of the vehicle sender are not the drive's.** The sender holds 62 units
  for 60 drive vehicles. It made the same 10 entries a second (9.7 position, `sent_first=2`) in the seconds
  before the drive spawned anything: two units of the map that are always on the move (the map's Pe-2
  aircraft). About 11 entries/s, 200 to 530 B/s, in every second of every run on this map.
- **Soldiers: the far block's, moved in steps.** `soldiers_watched_moving=0`; 9 to 20 soldiers nobody sees
  kept moving. Of 17 sampled soldiers of the far block 8 moved, 4 for the whole 37 s: 250 cm back and forth
  every 0.5 s step at 500 cm/s with a half turn each step (Q:31:3: x 907.6 <-> 1158.6, yaw 173.67 <-> -6.33).
  A soldier the host moves in 0.5 s steps (optimisation level 3) walks 250 cm per step, steps over its spot
  and turns back for it. Each turn is a real change and costs an entry: about 37 entries/s for the block.
  The far Rus squad of the small runs shows the same (flips 45).
- **The drive's halt was a move order** to where each unit stood, so every soldier was on a march of its own
  to a spot of its squad's formation. Likely what set the stepped soldiers off (not proven: the squad's move
  code was not read, and the far Rus squad of the small runs flips the same way under plain lane orders). The
  next run shows it: with the stop order the far soldiers stand, or they are listed as not standing.

So: no defect of the send rule was found. Two changes:

1. The halt is the stop order now (`ERTSUnitOrderKind::StopCommand` through the command router for the human
   player's units, `ICommands::StopCommand` for the others): what the stop key gives. It ends the running move
   and empties the queue.
2. The check judges what it was written for. The host's STRACK lines carry `seq` (entries the sender made for
   the unit so far) and `stopped` (whether the send rule takes it to stand). A sampled unit **stands** when the
   host's own unit stays within 5 cm and 2 degrees of where it was when the judging began; pass = **not one
   entry for a unit that stands**, and 80% of the sample or more standing. Units that did not stand are listed
   with reach, turn and entries, and not judged; so are the units of the senders that are not the drive's.

**Outside Game/Net, for the owner:** a soldier stepped at 0.5 s that has a spot nearer than one step
(speed x step = 250 cm) never arrives. It is the game's movement of optimised soldiers, not the stream; it
costs the host path work and the stream an entry per turn for as long as it lasts. Not changed here.

### 10.2 Where the drives stand: one site per map, the host's camera on it

The small drives measured their lanes from the ground under the host's start camera, and the scale drive
searched around that place. The game puts that camera elsewhere from run to run, at times within reach of the
map's gun pits. Now (RTSNetSmokeDriveSite.h):

- **Sites are looked for over the whole map**: a grid over the navigation mesh's bounds, 4000 cm apart, in a
  fixed order; places within 18000 cm of a hostile unit that can fight are left out before anything else is
  read. Aircraft do not count as hostile (they fly about, and the site must not hang on where one is). The
  safe places are tried nearest to the hostile units first, and a search stops at the first place with all
  the room: ground of the played part of the map rather than one of its corners, and a short search. Replayed
  on the unit places of s5_scale2: 9 hostile units in one corner, 270 to 310 safe places of 400 on a map
  80000 cm across, so safe ground is not scarce on this map.
- **Small drives** (vehicles, squads; removals and hide-and-show use their units): one site, chosen at the
  first drive's start and kept. Room = the places of a 7 x 7 grid, 1200 cm apart, that lie on the navigation
  mesh; the first site with all of them, else the one with the most; it needs 90% of them. Lanes,
  spacings and the squad the host looks at are as before, measured from the site.
- **Scale drive**: near block = the safe site with room for its units (score as before); far block = the same
  search with the near block counted as hostile. No safe site with room for a block: the drive fails
  (`SCALEDRIVE no_site`, then `failed reason=`). Before, a block was put on the best unsafe place.
- **The host's camera** is moved with the camera pawn's `SetActorLocation` (by as much as the middle of its
  screen has to move to lie on the site), what the game itself
  does for the start location; zoom and angle stay. For the scale drive on the near block (switch
  `-NetSmokeScaleHostCameraStays` leaves it). A second later the host writes where the middle of its screen
  then lies. Check `state_drive_site`: no failure, camera placed, screen middle within 1500 cm of the site.
- Started lines carry `site_hostile_cm site_safe_cm site_spots host_camera_placed`; DRIVESITE lines carry the
  search (`sites_of_map safe_sites sites_read search_ms`).

**What changes in the numbers:** in s5_scale2 the host's camera was 25000 cm from the near block, so the host
moved that block's soldiers in steps. With the host looking at the near block they move every frame: expect
more soldier entries a second, a smaller position error for them and a higher host cost than s5_scale2. That
is the case a match has when both players look at the same fight, and it no longer hangs on the start camera.

Not changed: the far lane of the small drives is still placed by where the joined client looks from.

### 10.3 Acknowledgements: one per client frame

Measured in s5_scale2 (a line fitted through the seconds of the run): the upstream is
3100 B/s + 14.7 B per acknowledgement. The 3100 B/s are the engine's own packets (60 to 74 a second whatever
is in them); an acknowledgement rides in a packet that leaves anyway and costs its 11 bytes and a bunch
header. At 135 batches a second (march): 5.0 kB/s.

The engine sends what a frame wrote when the frame ends (`UNetConnection::Tick`); a client RPC written while
the frame takes in batches leaves no sooner. So one message per frame, sent from the channel's tick, reaches
the host at the very moment the message per batch did: no hold, nothing to carry in the message, no wire
change, protocol stays 6. The round trip the host measures and its resend wait are what they were.

- `FRTSNetAckReceiver` counts the batches not reported yet; the tick sends one message while there are some.
- A frame that takes in 32 batches sends at once and counts on (a message names 65; after a hang more wait).
  Half the mask, so every batch is named by two messages.
- A doubled batch asks for no message any more.

The client took in about 2.3 batches per host frame at 58 host frames a second: 135 -> at most 58 messages a
second, **about 5.0 -> 3.9 kB/s** upstream at scale. The 1.5 kB/s named in round 2 was wrong: 3.1 kB/s of the
upstream is not acknowledgements.

Rejected: a 20 ms timer (at these rates 50 instead of 58 messages a second, 120 B/s, for up to 20 ms of hold
on every report and a byte of hold time in each message); a hold byte without the timer (nothing to report).

## 11. After the third runs (s5_small3, s5_scale3, s5_low3)

Upstream at scale fell to 2832 B/s (was 5043) with one acknowledgement per client frame; the idle check
passed (58 sampled standing units, 0 entries); the site search took 0.1 ms. Four failures, all of the test:

- **No far squad at the new site (s5_small3).** The far lane was looked for on rings around the place the
  joined player looks from; from the new site that fell off the map and the drive went on with three squads.
  Now `GetSmallDriveFarSites` (RTSNetSmokeDriveSite.h): safe ground of the map as the second player's units
  see it, with the small site, the joined player's view and the far places taken before counted as enemies.
  Both small drives take their far lane from it. A drive with a joined player and no far lane fails
  (`no_far_lane`, `failed reason=far_lane_not_placed`). Started lines carry `far_sites` and the lane's start.
- **No vehicle rows at scale (s5_scale3, s5_low3).** The vehicle sample was taken from the low bits of the
  net id; vehicle ids lie 8 apart, so a run samples all of them (ids 104, 112, ...: s5_scale2) or none
  (106, 114, ...: s5_scale3). The id is mixed before the sample is taken (30 of 60 for either start). The
  position check now says NO VEHICLE ROWS when vehicles lived and not one row was judged.
- **Oldest first, part (a) of the degradation check (s5_low3).** The ratio "least wait / longest wait of the
  entries of short passes" is no measure of it: an entry was counted as "of a short pass" when the pass
  BEFORE it had left entries, and a pass that leaves only unseen entries rightly sends watched ones that never
  waited (watched mean wait 40 ms, ratio 0.00). No defect in the order was found. The host now measures the
  property itself, per pass and class over both senders (`FRTSNetWaitWindow::NotePassOrder`): for a pass that
  sent entries of a class and left others of it, by how much the oldest one left had waited longer than the
  youngest one sent. SCHED carries `*_order_passes` and `*_ahead_ms`; pass = never above 100 ms (what a batch
  of one sender may reach ahead of the other's) and such passes there were. Unit tests OldestFirst (0 within
  one sender) and EvenStretch (within the reach across two) assert the same numbers.
- **Rows far off at 8000 B/s (s5_low3: watched 429 cm, unseen 1617 cm).** All in the two seconds after the
  volley (every unit ordered in one frame). Q:13:1, unseen: turned about at host time 45.0, its entry
  (seq 50 -> 51) went out at 46.3; the client walked the old course for 1.3 s in the opposite direction:
  2 x 500 cm/s x 1.3 s. The unseen entries of that second waited up to 1322 ms, the watched 640 ms
  (2 x 500 x 0.64 = 640 >= 429). No unit starved and no entry was dropped. The old "lost entry" bound took
  the speed once and the wait of 95% of the seconds; the bound is now the base + 2 x fastest speed x the
  longest wait of the class in the run itself (unseen: + the 0.5 s step), and rows beyond it fail the check on
  a line without loss.

**For the owner, not ours:** after the real stop order the far block's soldiers (second player) stand for
7 s, then whole squads set off together, walk 2000 to 2800 cm in about 4 s and stop on places of a 100/200 cm
grid, several with the same facing (31.3 degrees); some move once more 20 to 30 s later. That is an idle
squad of the AI player being sent to new places by the game (it looks like the idle squads' move to cover),
not the stepped overshoot of section 10.1 and not the stream: each of their entries is a real change.

## 12. Round 5: the host's camera is held on the site

**What moved it (s5_small4, s5_loss10_4).** The game's edge scroll, `UPlayerCameraController::EdgeScroll`
(`Player/Camera/CameraController/PlayerCameraController.cpp`), run every tick from `TickComponent`. It reads
the desktop cursor through `UWidgetLayoutLibrary::GetMousePositionOnViewport`; with the cursor in the outer
2.5% of the viewport it pans the pawn with `AddActorWorldOffset`, speeding up to 230 x 250 = 57500 cm/s. The
host of a smoke run renders offscreen in a 640x360 window, so whether the owner's cursor happens to lie in
that strip of the desktop decides it: that is the variation between runs. It fits the lines: the pawn stood
on the start (-21595,-15029) in every good run and had drifted to (-9096,-24971) and (-1446,-24989) before
the drive in the two bad ones; every end place lies on the playable-area bound of about 25000 cm
(`TryMoveCameraByWorldDelta` refuses a step that leaves it), and 45000 cm in one second (s5_small4) is within
the top speed. The pan has one direction per run, before and after the drive placed the camera: X:Y =
12499:9942 = 1.257 from the start to the place before the drive and 35448:28199 = 1.257 in the second after
it (s5_small4); 2.023 and 2.022 (s5_loss10_4). A cursor that lies still gives exactly that; a focus call
does not. `has_ground=0` there: the middle of the screen lay past the map's edge. No scripted move
(`MoveCameraOverTime`: missions and the skirmish outcome only) and no start-location focus runs that late.
Not proven by a log line of the cursor: the put-back line below writes the cursor, should it happen again.

**The hold** (`RTSNetSmokeDriveSite.cpp`). Placing the camera switches the edge scroll off with the game's
own `SetIsEdgeScrollSuppressed(true)` (what the minimap and the terrain-follow test use); there is no target
to set, the edge scroll adds offsets. `TickDriveSiteCamera`, every tick of a drive that placed the camera:
keeps the flag set (the minimap clears it when a hover ends), compares the pawn's X and Y with where it was
put (no trace), and beyond 200 cm puts it back (height left to the terrain follow), counts it and writes
`DRIVESITE host_camera_put_back` for the first 8 with where the pawn had been moved to, whether the edge
scroll was off and the cursor as a share of the viewport. Once a second it writes `DRIVESITE host_camera`
with the screen middle on the ground, `put_back=N` and `worst_pawn_off_cm`.

At that sample, when the pawn stood on its place all second and the screen middle is still more than
200 cm off, the place itself was wrong (measured from a screen that trailed a pawn in mid-pan): the place is
moved by what the screen is off and the pawn put there (`why=screen_off`, counted the same).

**The checks.** `state_drive_site` judges every sample (ground under the screen middle, within 1500 cm) and
fails on more than 5 put-backs. When it fails, `state_host_presentation_follows_host_view`,
`state_soldier_enters_view_cm` and `state_soldier_shown_again` fail with "host camera was not on the site"
and their own numbers behind it.

## 13. Standing vehicles in s5_loss10_5

Host STRACK lines 78910, 79008 and 79302 show N:290 at 0, 22.4 and 1.2 cm/s, sequence 99, 100, 101.
In that second MOVEWHY (78593 to 79724) adds three running-out predictions and three stops, no retries.
N:338 gains both entries between samples (78899 to 78997). Across the idle window the whole vehicle
sender adds 18 of each and only three standing retries. The old logs cannot assign retries to units.

For a stopped tank holding a standing prediction, the sender now ignores velocity and chassis turn rate
within 8 cm (5 cm plus grid allowance) and 2 degrees of the sent pose. Real starts can wait until they
leave that small region. Teleports bypass the filter. Host STRACK counts committed resends per unit.
The idle check subtracts only measured retries and reports them separately. Old logs keep the full count.
Protocol 6 is unchanged. Repeat the clean and loss10 drives with the camera held to verify in game.

Follow-up (s5_loss10_6). The 14 sends match seven running-out predictions and seven stops, with zero
resends on the five vehicles. The first filter read the oldest retained keyframe. CorrectFrom keeps
earlier history, so the anchor now uses the newest keyframe. The 8 cm limit applies on the ground,
with total 3D displacement bounded by the usual position tolerance (20 cm) to allow suspension bounce.
The 2 degree limit and idle check stay unchanged. No wire changes to protocol 7.

## 14. M1 slice 5 review follow-up

Protocol stays 7. These decisions supersede the corresponding implementation details above.
Test names below are under RTS.Net.State. The new C++ automation cases have not been run.

### M1. RenderDelay.StallBurst

**Decision.** Keep 21 arrival buckets, each spanning less than 250 ms, including both ends of a
five-second window. Sum their 2.5 ms histograms and take rank ceil(0.95 x total batches).
Each batch gets one vote. Rounding lateness up to a bin adds less than 2.5 ms and preserves the
10 ms delay boundaries. Expire by last arrival, so the oldest partial bucket can contribute
less than 250 ms extra history before the next decision. About 34 KiB per rule, one increment
per arrival plus a bucket reset on rollover, at most 21 x 401 counters scanned per decision.

**Why.** A fixed number of arrivals shortened the window precisely when many units moved.
In a Python replay a 300 ms burst with every delayed packet 300 ms late gave one fall after
5.32 s at 150 batches/s and 5.25 s at 300. A real queue with varying lateness can have a lower p95.

**Rejected.** A larger packet ring still has a maximum rate. Taking the percentile of bucket
percentiles or maxima would give a quiet bucket as much weight as a burst.

### M2. RenderDelay.FrameExcess

**Decision.** Keep the two-frame join guard. Discount only individual intervals longer than 100 ms
among the last completed interval and the time since the last tick. Discount the whole qualifying
interval because the oldest queued packet can have waited that long.

**Why.** A normal 20 fps frame takes 50 ms. Two ordinary intervals must leave 120 ms of real jitter
intact for a 170 ms target. The test also queues a burst in a 700 ms hitch.

**Rejected.** Subtracting both ordinary frames hid line jitter. Discarding the join guard repeats
the loading failure in 9.2. Jitter coincident with a hitch can still be underestimated.

### M3. MoveSchedule.Intermittent

**Decision.** Pause an outstanding wait on the first Nothing and reuse its original time if due
again within one second. Repeated Nothing decisions cannot renew the pause. Order resumed entries
alongside continuous waits and build each entry from the current state.

**Why.** One second spans two half-second soldier steps. The Python pass model served the intermittent
row in pass eight of an eight-batch rotation after two dips and checked expiry after a longer pause.

**Rejected.** Rejoining at the tail can starve the row. Keeping old entry bytes would replay stale motion.

### M4 and T1. MoveSender.StandingChassis

**Decision.** Inside the standing envelope of section 13, require three consecutive advancing reads
with horizontal travel along velocity in a consistent direction. The difference of two displacements
from the same anchor cancels grid rounding. Above 10 cm/s count consecutive moving reads. For slower
starts require rising speed reaching at least 4 cm/s. A pivot independently requires three matching
yaw steps and a rate above the stopped limit. Confirmed starts bypass standing hysteresis without
inflating velocity. Teleports, non-tanks and known paths bypass suppression.
Teleports also bypass the unchanged-pose shortcut, so a placement at the same pose starts its epoch. ReadMoveState in
RTSNetHostUnits.cpp currently supplies no path points.

**Why.** At 50 cm/s^2 speed reaches only 5 cm/s after 100 ms. At 50 Hz confirmation occurs at 80 ms.
Three reads exclude a two-frame kick but can take longer than 100 ms below 30 Hz. Tests also cover
15 cm/s reversing, a pivot, a correction retaining older history, a teleport and a non-tank.

TrackPhysicsMovement.h/.cpp defaults are a desired-speed interpolation rate of 40 and a velocity
error gain of 10. ApplyDriveForceStrategyB caps correction at 2500 cm/s^2 times module multiplier
times drive strength, then adds lateral damping. TrackPathFollowingAvoidance.cpp uses strength 1
normally, 0.4 pushing and 0.15 holding, giving caps of 2500, 1000 and 375 cm/s^2 with intact modules.
VehicleModuleBalance.h gives 0.60 for a yellow engine or transmission and 0.50 for a destroyed
transmission. These are source defaults and limits. Actual acceleration depends on tuning, throttle,
physics step, contact and terrain. No per-vehicle runtime acceleration was measured.

**Rejected.** Eight centimetres alone hides a slow start. Speed alone predicts a suspension kick.
A path-only rule would miss the current host reads.

### L1. HostClock.HighRate

**Decision.** Keep the largest host-minus-local offset per 1/40 of the configured window (50 ms
by default), with 41 slots and expiry by last arrival. The old 200 ms burst test now expects four
occupied buckets. The high-rate case checks the fastest packet through two seconds at 150/s.

**Why.** Largest offset means shortest travel. The old baseline may last less than one extra bucket
while fresh traffic continues. The clock still holds its last estimate during silence.

**Rejected.** A fixed packet count discards the baseline early. Averaging offsets biases it toward lag.

### L2. MoveSender.SharedBatchWrap

**Decision.** On each successful channel send release the corresponding slot in both sender rings
before recording any new movement entries. Keep the full 16-bit comparison on acknowledgement.

**Why.** The 256-slot channel ring expires the same slot even on a heartbeat. A silent sender can
otherwise retain a lost entry through a complete wrap. The test follows 70,000 further sends.

**Rejected.** Comparing the 16-bit number alone cannot distinguish two uses of the same number.

### L3. Staging and commit

**Decision.** Prepare the rounded prediction, epoch and sequence once. Stage that decision and its
bytes. Apply the prepared prediction to the live record only after acceptance. The ordinary Commit
uses the same two operations. StandingChassis checks a refused teleport before retry.

**Why.** This avoids copying the roughly 730-byte timeline record and applying discarded predictions
under shortage. No runtime saving has been measured.

**Rejected.** Committing early would advance the timeline on refusal. Rebuilding at acceptance
would repeat packing work and introduce a second opportunity to disagree with the bytes.

### T4. MoveEntry.Malformed

**Decision.** Change the known march entry's second yaw form to 3 with enough trailing bytes for
full yaw. Check valid controls first. Feed TryRead 10,000 seeded buffers from empty to MaxEntryBytes
and check consumed lengths on success.

**Why.** Padding isolates the reserved form from truncation. Random bytes also exercise short reads.

**Rejected.** Requiring every random buffer to fail would reject valid encodings. Length checks
alone cannot prove memory safety without running the reader under instrumentation.

### Follow-up on M4 and T1 after m1_scale_bad and m1_scale_low

**Why.** Each false start was a short impulse followed by a stop. The following deltas are from
the last resting pose before that impulse. STRACK logs 3D speed and samples about every 100 ms.
It cannot show which individual read confirmed a drive or pivot.

| Run, host.log lines | Unit and sequence | Ground travel | Yaw change | Height excursion | Sampled speeds (cm/s) |
|---|---|---:|---:|---:|---|
| bad 90447-91183 incl. UNIT 90571 | N:210 107-109 then retry 110 | 0.45 cm | +0.15 deg | 0 cm | 0, 8.8, 4.1, 0.3 |
| bad 97103-97495 | N:434 118-120 | 4.79 cm | -1.13 deg | 1.5 cm | 0, 24.3, 6.2, 6.1, 0 |
| low 80548-80842 | N:338 99-101 | 4.90 cm | -0.49 deg | 0.6 cm | 0, 59.2, 6.7, 0.3 |

For each of 30 sampled vehicles per run, take the first stopped=0 row in the seven seconds
after marching began and the rows either side. Median speed on the moving row was 80.25 and
91.1 cm/s respectively. Across both runs 53/60 retained at least 60% of that speed one row later.
Height moved at most 0.4 cm from the preceding row. Slow starts included pronounced turns
(N:338 in low turned 4.57 degrees at just 5.2 cm/s).

**Decision.** Inside the standing envelope require three or more aligned reads spanning 80 ms
per axis. Restart on reversal, a drop below 60% of peak rate, a jump above triple peak or a
gap over 250 ms. Start measuring drives at 1 cm/s and keep the rising-speed check below the
moving threshold. Require 0.20 degrees of net pivot. A vertical excursion of 0.5 cm during
confirmation extends the span to 160 ms, including for a real climb within the envelope.
Exiting the envelope still bypasses confirmation.

**Rejected.** Monotone travel alone admits all three slides. A 5 cm floor hides a 50 cm/s^2
start that travels just 0.25 cm in 100 ms. Three reads alone get less selective at higher rates.

MoveSender.StandingChassis includes reconstructed intermediate reads and a gradual yaw variant.
Python checks rejected the reconstructed impulses and linear interpolations of the logged samples
at 50, 60, 90 and 120 Hz. At 50 Hz the level acceleration, pivot and reverse confirmed at 100 ms.
The new C++ cases and both scale runs still need in-engine verification.
