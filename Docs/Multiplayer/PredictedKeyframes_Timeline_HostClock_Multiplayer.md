# Predicted keyframes: move timeline, timers, host clock, wire form, send decision (multiplayer)

The pure-logic core of decision D8 (`HostModel_Design_Multiplayer.md` section 5.1). Plain C++ with no actor,
world, replication or socket in it, so every rule is covered by automation tests that run in seconds.

Code: `RTS_Survival/Game/Net/Keyframes/`. Tests: `RTS_Survival/Game/Net/Keyframes/Tests/`, named
`RTS.Net.Keyframes.*`, compiled only with `WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR` like the visibility grid tests.

**Status.** Three rounds. The first version compiled and its 23 tests passed. After a first adversarial review
the code was reworked (section 6): compiled first try, 44 of 44 tests passed, numbers equal to the Python model.
A second review ported that committed code to Python and found the items of section 8. **The third round has
not been compiled or run** (a performance baseline was being recorded). Its test bounds come from a Python
model of the new logic, about 1.5 times what the model measures, so a bound may be off by a rounding difference
on the first run.

## 1. What each piece is for

| File | Type | Side | Use |
| --- | --- | --- | --- |
| `RTSKeyframeRing.h` | `TRTSKeyframeRing<Entry, N>` | both | Fixed ring in time order; storage of the two timelines. |
| `RTSMoveTimeline.h/.cpp` | `FRTSMoveKeyframe`, `FRTSMoveSample`, `FRTSMovePrediction`, `FRTSMoveTimeline` | both | The client's buffer per unit; the host's copy of what it sent. |
| `RTSTimerPrediction.h/.cpp` | `FRTSTimerPrediction` | both | Training, construction, research, cooldown, capture, deploy: start + expected end. |
| `RTSStepTimeline.h` | `TRTSStepTimeline<Value, N>` | both | Integers and flags that change at a host time, no interpolation. |
| `RTSHostClockEstimate.h/.cpp` | `FRTSHostClockEstimate`, `FRTSHostClockSettings` | client | Estimated host time and the render time to evaluate timelines at. |
| `RTSKeyframeQuantization.h/.cpp` | `FRTSWirePositionGrid`, `FRTSKeyframeWire`, packed structs | both | Pack and unpack with a stated max error. |
| `RTSKeyframeSendDecision.h/.cpp` | `FRTSKeyframeSendRules`, settings, state, decision, record | host | Decides when a unit gets a new prediction; takes the receiver's reports. |
| `RTSKeyframePredictionBuilder.cpp` | `FRTSKeyframeSendRules::BuildPrediction`, `FitPredictionToWireBox` | host | What is in a prediction: the path walk, the yaw along it, the wire box crossing. |

Template types carry Unreal's `T` prefix (`TRTSStepTimeline`, not `FRTSStepTimeline<T>`).

### How they are meant to be used together

Host, per unit and per client that may see it, each host tick:

1. Fill `FRTSUnitMoveState`: time, position, yaw, velocity; the yaw rate if known (`bHasYawRate`); the path
   points ahead + speed + max turn rate if known; `bIsTeleport` when the unit jumped.
2. `Decision = FRTSKeyframeSendRules::Decide(Record, State, Settings, Grid)`. Pure: changes nothing.
3. `Wire = FRTSKeyframeSendRules::Commit(Record, Decision, Grid)`. Stores the standing state and the yaw
   observation, and when the decision sends: puts the prediction in wire form, stamps it with the next sequence
   number and the record's epoch, applies it to `Record.LastSent` (bit for bit what the client will hold),
   notes it as unreported and returns it. Not empty -> put it in the packet.
4. When a report of that client arrives: `FRTSKeyframeSendRules::NoteAck(Record, Epoch, Sequence, Now)`.

`FRTSMoveSendRecord` is the host's memory per unit and client. `Reset()` it when the unit leaves that client's
vision; that starts a new epoch.

Client:

1. Per stamped packet: `Clock.AddSample(hostTimeEpoch, hostStamp, localReceiveTime)`.
2. Per prediction: `Timeline.ApplyPrediction(Prediction, RenderTimeOfLastDrawnFrame)`, then report
   `Timeline.GetLastEpoch()` and `GetLastSequence()` for that unit back to the host.
3. Per frame: `RenderTime = Clock.GetRenderTime(localNow)`, then `Timeline.Evaluate(RenderTime)` for every unit,
   `Timer.GetProgressAt(RenderTime)` for bars, `Steps.Evaluate(RenderTime, Value)` for step values, and
   `Timeline.PruneOlderThan(RenderTime, margin)`. `Clock.ConsumeDidReset()` once per frame.

Section 9 has the rules a caller must keep.

`FTestHostSender` in `Tests/RTSKeyframeTestHelpers.h` and `FKeyframeSimulation` in
`Tests/RTSKeyframeSimulationHarness.h` are this flow.

## 2. Wire sizes

| Value | Bits | Max error | Note |
| --- | --- | --- | --- |
| Time | 32 | 0.5 ms | Milliseconds since match start; range about 49.7 days. A negative time does not fit: `PackTimeChecked` and the pack report say so, and the send decision refuses it. |
| Position | per map | half a step per axis | `FRTSWirePositionGrid`: box + step, default step 2 cm, so 1 cm per axis. |
| Yaw | 16 | 0.0028 degrees | 1/65536 turn; a value just under a full turn wraps to 0. |
| Timer progress | 16 | 1/131070 | 0..1 as 0..65535. |

Position bits depend on the map box and step: `ceil(log2(extent / step + 1))` per axis.

| Map box | Step XY / Z | X + Y + Z bits | Keyframe (time + position + yaw) |
| --- | --- | --- | --- |
| 2 km x 2 km x 300 m | 2 cm / 2 cm | 17 + 17 + 14 = 48 | 96 bits = 12 bytes |
| 2 km x 2 km x 300 m | 2 cm / 4 cm | 17 + 17 + 13 = 47 | 95 bits |
| 1 km x 1 km x 160 m | 2 cm / 2 cm | 16 + 16 + 13 = 45 | 93 bits |

- A prediction is 1 to 4 keyframes (`FRTSMovePrediction::MaxKeyframes`) behind a header of 27 bits: a 16-bit
  sequence number, an 8-bit epoch, the teleport flag and a 2-bit count. 123 to 411 bits on the first map
  (`FRTSKeyframeWire::GetPredictionBits`), plus whatever names the unit.
- A report (ack) is the unit's name plus epoch and sequence, 24 bits; a stamp is the time plus an 8-bit clock
  epoch. Neither has a packed struct here.
- A timer prediction is 81 bits: start, end, progress at start, paused flag.
- The packed structs (`FRTSPackedMoveKeyframe`, `FRTSPackedTimerPrediction`) hold the integers; writing them
  with exactly the bit counts above is the serializer's job and is not here.
- Not done, possible later: keyframes 2..4 of one prediction as a 16-bit time delta and a short position delta
  from the first keyframe; that would roughly halve a multi-keyframe prediction.

## 3. Decisions

### Pitch and roll are not in the keyframe

A keyframe is time, position (with height) and yaw.

- A ground unit gets pitch and roll on the client from the ground under it. The client has the same landscape,
  the single-player code already tilts vehicles that way, and it saves two angles per keyframe.
- Height **is** carried: it costs 13 to 14 bits and spares a ground trace per unit per frame, and bridges,
  ramps and trenches have more than one height at the same X/Y.
- **Aircraft are not covered by this choice.** Section 5 of the design lists yaw/pitch/roll and an aircraft has
  no ground to derive them from. They need either a second timeline for pitch and roll or a keyframe type with
  three angles. Bank can also be derived from the yaw rate `FRTSMoveSample` already gives. To be decided with
  the per-kind measurement of phase 2.

### Never extrapolate past the end of a prediction

After the newest keyframe `Evaluate` holds the last value and sets `bIsPastLast`.

- The end of a prediction is where the host expects the unit to stop or to turn (a path point, the end of the
  horizon). Moving on along the last velocity drives the unit through that corner or past its stopping place,
  and the next keyframe then pulls it back: a visible rubber band. A hold is at worst a short pause.
- It should rarely show: the send decision renews the prediction of a moving unit `MinPredictionLeadSeconds`
  before it ends.
- `bIsPastLast` on a unit that should be moving is the signal that the lead is too short for the line.

### A correction keeps what was drawn

`ApplyPrediction(Prediction, RenderTime)` replaces everything from the prediction's first keyframe on. Before
it does, it looks at the segment the client is drawing in. If the correction would rewrite that segment (its
end keyframe is at or after the correction, or the client is holding past the end), the drawn sample is pinned
as a keyframe at `RenderTime`. The unit then bends from where it is drawn to the corrected keyframe.

The first version had no pin and this note claimed "no jump". That was wrong: replacing the end of the segment
being drawn moves the drawn point in that frame. Measured in the velocity-only simulation: jumps of up to 16 cm
at 437 cm/s and up to 98 cm at 800 cm/s without the pin, under 8 cm at every speed with it.

What is left: the pin keeps the position continuous, not the velocity. A correction is a kink in the drawn
path. Rounding the kink is actor code.

**A late correction is blended in.** The pin only helps when the correction starts after the drawn moment. With
R the render time, T0 the correction's first time and B = R + `MinBlendSeconds` (0.1 s): a correction with T0
before B that would move what is drawn at max(T0, R) by more than 5 cm or 1 degree is not jumped to. The unit
is drawn on in a straight line (yaw along the shortest arc) from what is drawn at R to where the correction is
at B; from B on the curve is the correction's. Position and yaw are continuous at R, and at B the unit is on
the new curve. A late prediction that agrees with what is drawn (the next stretch of a known path) is taken as
it is: blending it would cut the corner both curves have (measured: 12.4 cm on the known route instead of
1.7). The host's copy (`ApplySentPrediction`) neither pins nor blends: nothing is drawn from it.

Old line at 700 cm/s along X, correction 60 cm away and 90 degrees turned, client 0.1 s behind; the most the
unit moves in one 60 Hz frame beyond its own driving, and the largest yaw step:

| Correction late by | Jumped to (committed before) | Blended |
| --- | --- | --- |
| 0 ms | 0 cm, 15 degrees | 0 cm, 15 degrees |
| 30 ms | 0 cm, 21 degrees | 0 cm, 15 degrees |
| 60 ms | 7.7 cm, 38 degrees | 3.0 cm, 15 degrees |
| 80 ms | 31.6 cm, 75 degrees | 5.7 cm, 15 degrees |
| 100 ms | 60.2 cm, 90 degrees | 8.6 cm, 15 degrees |
| 200 ms | 159.1 cm, 90 degrees | 24.2 cm, 15 degrees |

The blend does not make the unit less wrong while the correction is under way; it spreads the catching up
over 0.1 s instead of one frame.

- **Teleport** (`bIsTeleport`): the timeline is emptied first, nothing is pinned or interpolated. The send
  decision sets it for the first prediction of a unit and when the caller's state says `bIsTeleport`.
- **Atomic**: the whole prediction is checked first (1 to 4 keyframes, all finite, in time order). A refused
  prediction changes nothing and does not use up its sequence number.
- **Out of order**: a prediction whose sequence number is not newer than the last one applied returns
  `IgnoredStale` and changes nothing. The compare is wrap-aware over 16 bits (newer = less than 32768 ahead).
- **Epoch**: every prediction carries the 8-bit epoch of the record that sent it. The epoch is compared before
  the sequence number and before the teleport flag. A newer epoch (wrap-aware, less than 128 ahead) is taken
  over whatever its sequence number and empties the timeline first; an older one is `IgnoredStale`, also with
  the teleport flag set. The record counts its epoch up in `Reset` and on a teleport. This is what lets a
  record that starts its numbers anew be heard by a client that still holds number 500 or 40000, and what
  keeps a prediction from before a teleport from wiping the one after it.
- **Render time**: stored as given, not as the highest seen. After a clock reset the render time is lower than
  before, and the pin must use the new one.

### Same time twice is a jump, older is refused

- A keyframe with the same time as the newest is stored behind it. The pair is a teleport at that moment; from
  that moment on the later one counts. No division by zero: a segment is only interpolated when the moment lies
  strictly before its end.
- A keyframe older than the newest is refused with `RejectedOutOfOrder`. Nothing is sorted in.
- A keyframe with a time, position or yaw that is not finite is refused with `RejectedInvalid`; a refused
  correction drops nothing.
- Capacity is 16; see "Ring limits" below.
- A full ring drops its oldest keyframe and says so: `AddedDroppedOldest` when that keyframe was history, or
  `AddedDroppedNeeded` (`AppliedDroppedNeeded` from `ApplyPrediction`) when the drawn moment lies in the segment
  it started. The newest data is never refused: the host's copy would then disagree with the client without the
  host knowing. A timeline that reports `DroppedNeeded` is one whose owner stopped pruning or whose capacity is
  too small for the send rate; treat it as a bug report.

### Ring limits

A timeline holds 16 keyframes inline. What it must hold at once:

- the keyframe the drawn segment starts on, plus whatever the prune margin keeps behind it;
- per correction that arrived and is not drawn past yet: the pin (or the two blend keyframes) and the
  correction's first keyframe. The later keyframes of an older correction are dropped by the next one;
- the keyframes of the newest prediction, up to four.

Measured (model, a unit on a circle, each correction two keyframes, no keyframe that was drawn from lost):

| Corrections per second | Client draws behind by | Prune margin | Most keyframes held |
| --- | --- | --- | --- |
| 60 | 0.12 s | 0.05 s | 14 |
| 30 | 0.3 s | 0 to 0.1 s | 12 to 15 |
| 60 | 0.3 s | any | does not fit: the drawn keyframe is dropped in 162 of 180 frames |
| about 1 (curved route, four keyframes each) | 0.1 s | 1.0 s | 15 to 16 |

In short: what counts is the number of keyframes whose time lies between "render time minus prune margin" and
the end of the newest prediction, plus one or two per correction for the pin or blend. Many small corrections
(first three rows) are limited by how far behind the client draws; few large predictions (last row) by the
prune margin. Keep the margin at or below 0.25 s unless history is needed; the simulation uses 1 s and
reaches the capacity on the curved route without losing a keyframe it draws from. Dropping history is silent
(`AddedDroppedOldest`); dropping the drawn keyframe is reported (`AppliedDroppedNeeded`).

### Host clock: fastest packet in a window, slewed

**The stamp is the host's wall time since match start**: real seconds, monotonic, never paused, never scaled
by game speed, not shortened by a hitch. Pause and game speed are carried separately (open, section 7). The
first version left this open; a stamp that stops (pause) froze the client's clock for as long as the pause and
a hitch of 1 s froze it for 1 s.

- A sample is `hostStamp - localReceiveTime` = true clock offset minus the packet's travel time. Jitter only
  ever adds travel time, so the **largest** sample is the least wrong one. The target offset is the largest
  sample of the last `SampleWindowSeconds` (2 s) of local time. The window is in seconds, not in samples, so
  the behaviour does not change with the packet rate. At most 64 samples are held; more than that in one
  window shortens the window.
- An average was not chosen: it settles on "average travel time", moves with every burst of jitter, and data
  would arrive later than the estimate half of the time.
- A route that became 100 ms slower is followed in about 3.8 s (2 s for the fast samples to leave, 2 s of
  slew) at any packet rate; it was 5.3 s at 10 packets per second and far longer at fewer. A route that became
  faster is seen with the first packet.
- The estimate is "host clock minus the shortest travel time seen lately": the host time of the newest data
  that can have arrived. The interpolation delay therefore only has to cover jitter plus one host tick.
- The applied offset follows the target at no more than 5 % (`MaxSlewRate`). An error above 0.5 s
  (`SnapThresholdSeconds`) is taken over at once.
- **Until the first read the applied offset is the target.** Two packets in the frame before the first read
  used to leave the clock on the first (slower) one, 0.4 s off in the reviewed case, slewing for seconds.
- **Never backwards, never frozen for long.** When the estimate is taken over backwards the answers stand
  still for at most `MaxBackwardHoldSeconds` (0.25 s), then run at `CatchUpRate` (half speed) until the
  estimate has caught up. The first version stood still for the whole step (about 2 s in the test).
- **Interpolation delay changes are slewed** at `DelaySlewRate` (0.1 s per second): the render time runs 10 %
  slow or fast. Raising the delay used to freeze the render time for the whole difference.
- **Epoch of the time base.** `AddSample(epoch, stamp, localReceive)`: the host counts an 8-bit epoch up
  whenever its time base changes and stamps with it. The first stamp of a newer epoch forgets the samples and
  is taken over at once; a stamp of an older epoch (a packet that was under way) is refused. A bare "forget
  the samples" notice was not enough: a packet of the old base that arrived after it seeded the clock wrong
  again (7.9 s wrong after a jump back of 0.3 s; 0.47 s with the epoch). `NotifyHostTimeDiscontinuity(epoch)`
  is for a client that learns of the new epoch before its first stamp.
- **A jump back of more than `MaxBackwardJumpSeconds` (1 s) is a new time base.** The answers go back to it at
  once and `ConsumeDidReset()` says so once. Holding and creeping kept the picture frozen, then slow, for
  twice the jump (21.8 s for 10 s); now 0.13 s with a new epoch, 2.0 s without one (the old samples must leave
  the window first). The same happens when the travel time itself rises by more than the limit: set the limit
  above any rise the line can show, or to 0 for "never back".
- After `ConsumeDidReset` the timelines hold times of the old base. Left alone they show each unit at its first
  keyframe until its next prediction arrives, which replaces them (the times are lower). To repair at once,
  reset the timelines **and** have the host `Reset()` its records for this client: a timeline reset alone
  stays empty for every unit whose record counts as reported.
- **The local time is a monotonic wall clock** (seconds since program start), not world time: world time
  pauses, scales with game speed and is clamped per frame.
- **Heartbeat: at least 5 stamps per second**, whether or not anything else is sent. The estimate is the
  fastest packet of the last 2 s, so it needs enough packets in 2 s to have seen a fast one. Jitter 0 to 40 ms,
  5 minutes, error of the estimated host time:

  | Stamps per second | Worst lateness | Frames more than 10 ms late |
  | --- | --- | --- |
  | 60 | 5 ms | 0 % |
  | 10 | 13 ms | 0 % |
  | 5 | 20 ms | 6 % |
  | 2 | 31 ms | 31 % |
  | 1 | 37 ms | 55 % |
  | 1 per 3 s | 40 ms | 70 % |

  A late clock is not a wrong picture, it is a picture further behind; but lateness that comes and goes is
  drift the viewer sees as units speeding up and slowing down by a few percent.
- No engine clock is read; every time is a parameter.

### Timers

- `FRTSTimerPrediction` is start, end, progress at start and a paused flag. Paused is a flag with frozen
  progress, not an infinite end time, so no arithmetic on infinity.
- While paused the end holds "start + time left", so `Resume(Now)` needs no parameter and the wire form is the
  same 81 bits.
- `CorrectEndTime`, `Pause`, `Resume` are for the host: they restart the prediction at "now" with the progress it
  has there, so a bar never jumps. The client simply replaces its timer with the one it received.
- `CorrectEndTime` on a paused timer keeps it paused with its frozen progress and only changes the time left
  (it used to set the timer running).
- A default-constructed timer is paused at zero progress.

### Step values

`TRTSStepTimeline` is small (the same ring with a value), so it is included. Read at the render time, a step
shows together with the movement it belongs to. Before the first step it answers the first value.

### Send decision: the rules, in order

`FRTSKeyframeSendRules::Decide(Record, State, Settings, Grid)` is the function that sets bandwidth. It is pure;
`Commit` stores its outcome. The prediction is only built when something is sent (or when a moving unit's
prediction is about to end and "would a new one reach further" must be answered).

1. A time, position, yaw, velocity or rate that is not finite -> `RefusedStateNotFinite`, nothing sent, record
   untouched. (It used to be compared as if it were a number: a NaN position was silently held forever.)
2. Time negative or past the wire range -> `RefusedTimeOutOfRange`, nothing sent. (A negative time used to be
   packed as 0, so the host's copy and the unit disagreed every tick.)
3. `State.bIsTeleport` -> send, flagged as teleport.
4. Nothing sent yet -> send, flagged as teleport.
5. The client's position at host-now (the host's copy, evaluated) is further than the position tolerance from
   the unit -> send.
6. Same for yaw and `YawToleranceDegrees` -> send. A tolerance of 180 switches the check off.
7. The unit stands still: send only if the prediction would carry the client's unit away from where it stands.
8. The unit moves: send only if the prediction has less than `MinPredictionLeadSeconds` left **and** the new
   prediction ends at least `MinPredictionExtensionSeconds` later.
9. None of these, but a prediction has gone unreported for longer than the resend wait -> send the unit's
   state **now** as a new prediction (`ResendUnacked`).

**Reports (acks).** The record knows whether its last prediction was reported, when the oldest unreported one
went out, and the round trip measured from the reports. `NoteAck(Record, Epoch, Sequence, Now)`: a report of
the last prediction sent ends the wait; a report of the one before it moves the wait to the last one; a report
of another epoch, of a number not sent, or with nothing waiting returns false. The wait is `ResendAfterSeconds`
(0.25 s) or 1.5 measured round trips, whichever is longer, and doubles with every resend in a row up to 2 s, so
a dead line gets eight messages in ten seconds for a standing unit, not one per tick. What is resent is the
state now, numbered as a new prediction, without the teleport flag. A teleport counts the record's epoch up
instead of flagging every later prediction: whichever prediction of the new epoch arrives first makes the
client start afresh. `ResendAfterSeconds` of 0 switches resends off.

Details that decide how often rules 5 to 8 fire:

- **Wire box.** The unit's position is moved onto the wire box before it is compared, because that is all the
  client can hold; `bIsOutsideWireBox` says it happened. A unit outside the box (an aircraft above its top) sent
  every tick before: its real position never matched the clamped copy.
- **Standing or moving, with hysteresis.** A moving unit becomes standing at or below 5 cm/s and 1 degree/s; a
  standing unit becomes moving above 10 cm/s or 2 degrees/s. The state lives in the record. A speed flipping
  between 4 and 6 cm/s sent every tick before; now 4 sends in 20 s. A speed flipping between 4 and 12 still
  sends every tick: that is beyond the band and is a unit that really starts and stops.
- **Standing deadband.** For a standing unit whose client holds a standing keyframe the position tolerance is
  `StandingPositionToleranceCm` (40 cm, twice the normal one). Reason: the keyframe sent for a standing unit is
  one sample of its jitter, not the middle of it. Jitter of radius r puts later samples up to 2r from that
  sample, so with one tolerance T jitter above T/2 keeps sending, and each send re-centres on another noisy
  sample (143 of 201 ticks in the review's case). With 2T, jitter of any radius below T never sends. The cost:
  a standing unit may be drawn up to 40 cm off after a slow push; a push beyond that is sent.
- **Yaw rate.** `bHasYawRate` says whether the caller knows it. If not: while the unit follows what was sent
  (yaw error within tolerance) its rate is the rate of that prediction. Off it, the rate is measured between
  two committed decisions 0.05 to 0.5 s apart, and used only when the measurement before it agrees within 25 %
  or 2 degrees/s; until then 0. Nothing is measured across a teleport, and a measured rate is never faster than
  `MaxTurnRateDegreesPerSecond` when that is given. Before, one measurement against the newest keyframe sent
  was used at once: yaw noise of 0.2, 0.5 and 1.0 degrees on a standing unit cost 5, 15 and 34 sends in 20 s
  (now 1 each), because the unit counted as turning. A real pivot at 60 degrees/s with no rate given costs one
  more send than before (10 in 20 s; the first correction predicts no turn yet).
- **Yaw tolerance 3 degrees** (was 5). A hull is long: at 3.5 m from the pivot (the end of a 7 m hull) 3 degrees
  are 18 cm, about the position tolerance; 5 degrees are 30 cm. The tolerance should be set per unit kind from
  its length.

What is sent (`BuildPrediction`): a keyframe for now, then

- standing: nothing more (one keyframe; the client holds it for free, forever);
- path known: keyframes at the corners of the path with their arrival times, up to four in all, cut off at
  `MaxPredictionSeconds`;
- path unknown: one keyframe straight ahead along the velocity at `MaxPredictionSeconds`.

Path details:

- **Dense paths are simplified.** A stretch runs from the unit to the furthest path point for which every
  skipped point lies within half the position tolerance of the straight line (at most 64 points per stretch).
  The last keyframe a prediction has room for may leave the path by the whole tolerance, so a path too crooked
  for four keyframes costs error within tolerance, not a prediction per tick.
- **A stretch takes as long as the path it skips**, not as long as the straight line. A zigzag of 10 cm either
  side every 20 cm is 1.41 times as long as its line; timed by the line the client's unit ran ahead and every
  tick sent (201 sends in 20 s, now 6). A stretch that takes no time is skipped.
- **Yaw along the path** (`bYawFollowsPath`, default on). A change of heading of up to 25 degrees between two
  segments is a bend the unit steers through: at the point between them it faces halfway between the two
  headings, and the yaw turns evenly over the stretch. A larger change with `MaxTurnRateDegreesPerSecond`
  given is a corner: the unit arrives facing along the first segment, turns into the second at that rate and
  gets a keyframe where the turn ends, if two slots are free. With a turn rate of 0 a corner is turned evenly
  over the stretch. Before, every stretch ended facing along its own chord and, with a turn rate, got a turn
  keyframe: on an arc that put the yaw up to half a chord's turn off and filled the four keyframes with two
  chords, so every tick sent. Arc of radius 3 / 5 / 10 / 30 m as points every 25 cm, 20 s: 201 / 101 / 67 / 26
  sends before, 23 / 17 / 12 / 6 now (30 / 18 / 11 / 7 with points every 100 cm). Units that reverse or strafe
  set `bYawFollowsPath` false and get "yaw now + rate x time".
- **The path points must be the line the pivot follows, without jitter between points.** The predicted yaw
  faces along them; a noisy point 5 cm aside 25 cm ahead is an 11 degree bend.
- **A path that ends where the unit is** (every point within 1 cm) predicts a hold there for one prediction
  length, whatever the velocity still says. Before, the unit was sent straight on (17 m in 4 s at 437 cm/s)
  and pulled back at the next tick.
- **A segment that crosses the wire box surface gets a keyframe on the surface** (`FitPredictionToWireBox`).
  The wire moves a position outside the box onto the box, which bends a straight segment that crosses it; the
  keyframe makes the bent path the one that is sent. A ground unit leaving the box at an angle: 19 sends in
  20 s before, 6 now; an aircraft diving in through the top: 16 before, 6 now. A full prediction ends on the
  surface instead. Known cost: a unit that weaves in and out across one edge is now predicted faithfully on
  both sides and sends more (41 against 15 in the model's case).
- **The box must be sized per unit kind by the caller.** A unit that stays outside it is drawn on its surface;
  `OutsideWireBoxCm` in every decision is how far that is from the truth (an aircraft 10 m above the box:
  1000). Nothing is sent to fix it, because nothing can be.
- Without a path the predicted yaw is the yaw now plus the yaw rate times the time ahead. A fast turn shortens
  the prediction so it never turns more than 170 degrees: the client turns along the shortest arc.

**No acceleration term.** The review asked to measure one. Pattern: 2 s speeding up at 300 cm/s2, 2 s braking,
for 20 s. Velocity only: 56 sends. With `position + v t + a t2 / 2` placing the predicted end and the horizon
limited to where the chord of that curve stays within tolerance (`sqrt(8 x tolerance / a)`): 56 sends. With a
longer horizon it gets worse (106 at 1.41 x, 201 at 2 x). A keyframe pair is a straight line in time, so the
client's error against a curve is the chord error whatever the end point is; the term buys 0 %, below the 30 %
asked for, and is left out. What would help is a client-side curve (a velocity per keyframe), which is a wire
and evaluation change. `SendDecision.Accelerating` holds the measured 2.8 sends per second as a bound.

**Known leftover.** A moving unit that weaves more than the tolerance around its line (25 cm at 1 Hz) costs 81
sends in 20 s. Each is a real deviation by the rules; a moving deadband would hide real movement. Left for the
per-kind tuning.

Defaults: 20 cm (40 standing), 3 degrees, lead 0.3 s, horizon 4 s. They are guesses; phase 2 sets them per kind.

`MinPredictionLeadSeconds` must cover **one host tick plus the jitter of the line** (travel time above the
fastest packet) **minus the interpolation delay**. The fixed part of the travel time needs no cover: the
client's clock already runs that far behind. (This note said "travel time + interpolation delay + one host
tick"; the delay works the other way.) With the simulation's numbers that is 0.1 + 0.03 - 0.1 = 0.03 s; the
reviewer measured no held frame at a lead of 0.05 s and three at 0. The default of 0.3 s is slack for a lost
or late packet, not a requirement of a clean line.

### Numbers from the simulation (Python model of the third-round logic)

Unit at 437 cm/s on a staircase route with eight corners for 50 s, then standing 10 s. After a corner the unit
turns into the new leg at 180 degrees/s while driving it. Host tick 10 Hz, travel time 50 to 80 ms each way,
client at 60 Hz with a 0.1 s delay, wire step 2 cm, reports travelling back with the same delay and jitter.
Every client frame with a keyframe is measured, the before-first frames included.

| Host knows | Keyframes | Messages | Max error | Max slide per frame | Max yaw error | Held frames |
| --- | --- | --- | --- | --- | --- | --- |
| path + turn rate | 42 | 14 | 1.7 cm | 0.3 cm | 0.05 degrees | 0 |
| velocity + true yaw rate | 47 | 24 | 15 cm | 5.8 cm | 4.5 degrees | 0 |
| velocity only (a transform; rate measured) | 69 | 35 | 15 cm | 5.8 cm | 4.5 degrees | 0 |

The third row is what a caller without the unit's turn rate gets: the first correction of each corner predicts
no turn, so a corner costs one message more. Over speeds 300 to 800 cm/s (velocity only, rate measured): 59 to
75 keyframes, error 10 to 28 cm, slide 1.4 to 4.1 cm.

Curved route (straights and arcs of 10, 5, 8 and 3 m radius as a point every 25 cm, 40 s):

| Host knows | Keyframes | Messages | Max error | Max slide per frame | Max yaw error |
| --- | --- | --- | --- | --- | --- |
| path (committed before) | 235 | 62 | 10.1 cm | 0.4 cm | 4.7 degrees |
| path | 154 | 41 | 19.7 cm | 0.5 cm | 4.7 degrees |
| velocity only, rate measured | 93 | 47 | 20.3 cm | 3.1 cm | 5.8 degrees |

A curve is paid for in tolerance: fewer, longer chords sit closer to the 20 cm the settings allow.

Losses. Each message of the minute lost in turn, worst case over all of them:

| Route | Reports | Max error | Max slide | Recovery | Never recovered | Messages more |
| --- | --- | --- | --- | --- | --- | --- |
| known | none (committed before) | 1493 cm | 249 cm | 11.45 s | 1 of 14 | 0 |
| known | acks | 43 cm | 7.3 cm | 0.35 s | 0 | 2 |
| velocity only | none (committed before) | 1376 cm | 222 cm | 9.45 s | 1 of 35 | 0 |
| velocity only | acks | 101 cm | 16.7 cm | 0.35 s | 0 | 1 |

- A standing unit's only keyframe lost: never drawn before; with acks one resend, drawn from about 0.4 s on.
- The stop keyframe of a drive lost: 1101 cm past the goal for good before; 101 cm for 0.28 s with acks.
- A report lost (each in turn): 1 or 2 messages more, the picture unchanged.
- Round trip of 0.4 s: 15 and 36 messages (one more than without loss): the wait follows the round trip.

A line that misbehaves:

| Case | Before | Now |
| --- | --- | --- |
| one prediction held up 0.4 s (velocity only, 360 degrees/s turns) | 81 cm off, slide 11.9 cm | the same |
| the same + one prediction lost | 1092 cm off, 2.9 s | 81 cm off, recovery within the resend wait |
| jitter spread over 0 to 100 ms, velocity only: max slide | 34.5 cm | 7.3 cm |
| travel time rises 50 -> 150 ms at 700 cm/s: max slide | 82.8 cm | 12.3 cm |

The error in the last two rows (53 and 86 cm) is the lateness itself and is the same before and after.

The tests log one line per run, tagged `RTS_NET_KEYFRAME_SIM...`, with `keyframes= messages= max_error_cm=
max_pop_cm= max_yaw_error_deg= held_frames= before_first_frames= measured_frames= stale= dropped_needed=
recovery_s= resends= final_error_cm= max_keyframes_held= avg_payload_bytes_per_s=`.

## 4. What is NOT here

- **Actors and components.** Nothing reads a unit's state or moves a client actor. Applying `FRTSMoveSample`
  (position, yaw, velocity for the animation, pitch/roll from the ground) is phase 2.
- **Replication and serialization.** No `NetSerialize`, no RPC, no bit writer. The packed structs are the input
  for one.
- **Who calls it.** No subsystem owns the records and timelines or runs the send decision per unit and client.
- **Smoothing the kink of a correction** and hiding a hold at the end of a prediction.
- **Aircraft pitch and roll**, turret yaw and gun state (section 5 of the design lists them; a turret could be
  a second `FRTSMoveTimeline` using only yaw, or a step value for its target).
- **Squad soldiers.** Only a squad centre fits `FRTSMoveTimeline` as it is; soldier offsets are section 5's
  soldier array.
- **Tuning.** All defaults are untested against the game.
- The open design questions of section 7.

## 5. Tests

`RTS.Net.Keyframes.`

- `MoveTimeline.Midpoint`, `.YawWrap`, `.HoldAndClamp`, `.Correction`, `.RingWrap`, `.Prune`, `.RefusedAdds`,
  `.CorrectionKeepsDrawnPast`, `.HighRateCorrectionsKeepHistory`, `.ApplyPredictionAtomic`,
  `.OutOfOrderPrediction`, `.TeleportResets`, `.LateCorrectionBlends`, `.RenderTimeFollowsClockReset`,
  `.NewerEpochStartsAfresh`
- `Timer.Progress`, `Timer.CorrectionAndPause`, `Timer.CorrectEndTimeWhilePaused`, `StepTimeline.Steps`
- `HostClock.ConstantLatency`, `.JitteredSamples`, `.LatencyStep`, `.MonotonicRenderTime`,
  `.HostTimeDiscontinuity`, `.EpochOrdersStamps`, `.SamplesBeforeFirstRead`, `.LatencyRiseDuration`,
  `.DelayChangeIsSlewed`
- `Quantization.Position`, `.YawTimeProgress`, `.KeyframeAndTimer`, `.InfiniteStepRefused`, `.NegativeTime`
- `SendDecision.AsPredictedSendsNothing`, `.StoppedSendsOnce`, `.DeviationSendsCorrection`, `.PredictionShape`,
  `.DensePathDoesNotSendEveryTick`, `.OutsideBoxDoesNotSendEveryTick`, `.StopThresholdHysteresis`,
  `.NonFiniteStateIsRefused`, `.Accelerating`, `.StandingNoiseSendsNothing`, `.PivotInPlace`, `.CurvedPath`,
  `.ZigzagPath`, `.PathEndsOrFoldsBack`, `.UnackedIsResent`, `.NoteAck`, `.RecordEpoch`, `.MeasuredYawRate`,
  `.WireBoxCrossing`
- `Simulation.KnownPath`, `.VelocityOnlyYawRateGiven`, `.VelocityOnlyYawRateMeasured`,
  `.VelocityOnlySpeedSweep`, `.JitterSpikeAndLoss`, `.EachMessageLostInTurn`, `.OnlyKeyframeOrStopLost`,
  `.AckLost`, `.JitterUniform100`, `.CurvedRoute`

`Simulation.VelocityOnly` handed the unit's true turn rate to the rules; it is now two tests, named for what
the host is given. The speed sweep runs without the turn rate and its bounds are 1.5 times the measured
numbers per speed.

## 6. What the review changed

| Finding | Change |
| --- | --- |
| A correction moved the drawn unit in the frame it arrived | `ApplyPrediction` takes the render time and pins the drawn sample first. |
| Clock froze on pause, hitch, a backward step, a longer delay | Stamp defined as wall time; hold capped at 0.25 s then half speed; delay slewed; `NotifyHostTimeDiscontinuity`. |
| Clock window counted samples; slow to follow a slower route | Window of 2 s of local time. |
| Two samples before the first read left the clock on the worse one | The applied offset is the target until the first read. |
| Dense path, unit outside the wire box, speed around the stopped limit, pivot without a rate, standing jitter: a send every tick | Path simplification; compare on the box; hysteresis; measured yaw rate; standing deadband. |
| Path keyframes carried the old yaw | Yaw follows the leg, with a turn keyframe when the turn rate is known. |
| Negative time packed as 0; NaN state compared as a number | Both refused with their own reason; `PackTimeChecked`, `FRTSKeyframePackReport`. |
| The clamped flag of `PackKeyframe` was dropped | Returned as a report; `Commit` and `RoundTripPrediction` pass it on; the decision reports `bIsOutsideWireBox`. |
| A late prediction wiped newer keyframes | Sequence number per prediction; `IgnoredStale`. |
| No way to say "do not interpolate" | `bIsTeleport` on the prediction and on the unit state. |
| Ring of 8 lost the keyframe being drawn at high send rates | Capacity 16; `AddedDroppedNeeded` / `AppliedDroppedNeeded`. |
| `ApplyPrediction` half-applied a prediction with one bad keyframe | Checked as a whole first. |
| `CorrectEndTime` unpaused a paused timer | Stays paused. |
| `FRTSWirePositionGrid::Init` accepted an infinite step | Refused. |
| `Decide` built a prediction every tick | Built only when needed. |
| Acceleration term | Measured, 0 % gain, left out (section 3). |
| Yaw tolerance | 3 degrees, with the hull-length reasoning. |
| Lead comment | Corrected: one host tick + jitter - interpolation delay. |

API that changed for callers: `Decide` takes a `FRTSMoveSendRecord` and the grid; `Commit` is new;
`BuildPrediction` takes the standing state and the yaw rate; `ApplyPrediction` takes the render time and returns
`ERTSPredictionApplyResult`; `PackKeyframe` returns `FRTSKeyframePackReport`; `FRTSUnitMoveState` has
`bHasYawRate`, `bYawFollowsPath`, `MaxTurnRateDegreesPerSecond`, `bIsTeleport`.

## 7. Open design gaps

**1. Loss: decided for unreliable + acknowledged, in the logic.** The record separates "sent" from "reported"
and resends the unit's state when a report stays away (section 3, rule 9). Open for the serializer: how the
report travels (per unit: 24 bits plus the unit's name; or one per packet when predictions are numbered per
packet), and how often. Until the client's reports are wired up, set `ResendAfterSeconds` to 0: with the
default and no reports every unit is resent with the back-off for ever (a message per 2 s each).

**2. Pause and game speed.** The stamp is wall time and never stops. A paused or slowed match therefore needs
its own channel: either a step timeline of "game speed from host time T" that the client applies when it maps
render time to animation and timers, or keyframes in game time with a separate wall-to-game mapping. Timers
(`FRTSTimerPrediction`) are in the same time as keyframes, so a pause must pause them explicitly (the host
calls `Pause` on each and sends it) or the mapping must do it for all at once. Not decided.

**3. Vision enter and leave.** The host must `Reset()` the record when a unit leaves a client's vision and the
client must drop its timeline; the first prediction after re-entry is a teleport (the decision does that for an
empty record). Open: what the client shows between "left" and the reset, whether a last-seen ghost is kept, and
who tells the client that the unit left (a keyframe stream that stops looks the same as a unit standing still).

**4. Wire box per unit kind.** One box per map with 300 m of height does not hold aircraft, and its 2 cm step is
finer than an aircraft needs. Options: a second grid for aircraft (higher box, 8 or 16 cm step), or a height
range per kind. The decision already reports `bIsOutsideWireBox` so such units can be found in play.

**5. Heartbeat stamp.** Decided as a requirement: at least 5 stamped packets per second to every client,
whether or not anything moves (section 3, host clock). Which packet carries the stamp is open (the simulation
stamps every host tick).

**6. Per-client copies.** A timeline is 16 keyframes x 40 bytes plus its counters: about 664 bytes. A record is
a timeline plus the send state: about 730 bytes. 400 units x 3 clients is under 1 MB on the host, but it is
also 1200 `Decide` calls per host tick. `Decide` is a few dozen operations when nothing is built. Building a
prediction on a dense path walks up to 64 points per stretch and compares each candidate with every point it
skips: up to about 2000 point-to-line distances per stretch, three stretches per prediction. That only
happens when a prediction is sent or is about to run out, so on a curve about once per second per unit, not
per tick. If two clients were sent the same prediction they could share a record; vision differs per client, so
they often will not. To be measured, not assumed.

Smaller notes for the integrator:

- The render time passed to `ApplyPrediction` is the one of the last drawn frame. Predictions applied before
  the first frame can pass their own first keyframe's time.
- `AppliedDroppedNeeded`, `bIsOutsideWireBox` and a refused decision are worth a log line or a counter.
- `FRTSMoveSendRecord::Reset` keeps the sequence counter running and counts the epoch up, so a packet from
  before the reset that arrives after it is ignored by the client. A record that is **made anew** (not
  `Reset`) starts at epoch 0 again: give it an epoch after the one the old record used, or the client ignores
  it as stale. Where the old epoch is not known, reset the client's timeline through a reliable message.

## 8. What the second review changed (third round)

| Finding | Change |
| --- | --- |
| H1 A curved path sent four keyframes every tick | Bend-aware yaw: even turn through bends up to 25 degrees, a turn keyframe only for a real corner; the last stretch may use the whole tolerance. |
| H2 A lost prediction was never repaired | Reports: `NoteAck`, `ResendUnacked` after the resend wait, state now as a new prediction, back-off. |
| H3 A late correction was jumped to | Straight blend over `MinBlendSeconds` from what is drawn; host copy through `ApplySentPrediction`. |
| M1 One yaw measurement was used as a turn rate | Two measurements that agree; none across a teleport; clamped to the max turn rate; the sent curve's rate while the unit follows it. |
| M2/M3 Clock: an old packet after the notice; a large jump back froze the picture | Epoch in every stamp; a jump back of more than 1 s is a new time base with `ConsumeDidReset`. |
| M4 The timeline kept the highest render time seen | Stored as given. |
| A re-created record was ignored by a client holding a higher number; a late teleport wiped newer data | Epoch per prediction, compared before sequence and teleport flag. |
| L1 A stretch of no length divided by zero | Stretches are timed by path length; one that takes no time is skipped. |
| L2 A simplified stretch was timed by its straight line | Timed by the summed length of the segments it skips. |
| L3 A unit on its goal with speed left was sent straight on | Predicted to hold. |
| L5 The wire box bent segments that cross it; height error invisible | Keyframe on the surface; `OutsideWireBoxCm`; "size the box per unit kind" stated. |
| L6 Ring limits undocumented | "Ring limits" in section 3. |
| Tests handed the true yaw rate to "velocity only"; loose bounds; a straight-line high-rate test | Both variants, truthfully named; bounds 1.5 times measured; the high-rate test runs on a circle. |

API that changed for callers in this round:

- `FRTSMovePrediction::Epoch`; `FRTSMoveTimeline::ApplyPrediction(Prediction, RenderTime, MinBlendSeconds = 0.1)`,
  `ApplySentPrediction`, `GetHasAppliedPrediction`, `GetLastSequence`, `GetLastEpoch`, `GetIsEpochNewer`.
- `FRTSKeyframeSendRules::NoteAck(Record, Epoch, Sequence, Now)` (the epoch is on top of what was asked for: a
  report of the stay before a `Reset` or teleport must not count), `FitPredictionToWireBox`; reason
  `ResendUnacked`; settings `ResendAfterSeconds`, `YawRateAgreementFraction`,
  `YawRateAgreementDegreesPerSecond`; decision field `OutsideWireBoxCm`; record fields for the report state and
  `Epoch`. `MinTurnForKeyframeDegrees` is gone (`MaxSmoothBendDegrees` took its place).
- `FRTSHostClockEstimate::AddSample(Epoch, Stamp, LocalReceive)`, `NotifyHostTimeDiscontinuity(Epoch)`,
  `ConsumeDidReset`, `GetHostTimeEpoch`; setting `MaxBackwardJumpSeconds`.
- `FRTSKeyframeWire::EpochBits`; the prediction header is 27 bits. `FRTSWirePositionGrid::GetMinCorner`,
  `GetMaxCorner`.

Left as it is, on purpose:

- **A clock whose first packet is a slow one** is seeded on it and corrected by the next faster packet through
  the slew (5 % per second) unless the difference is above the snap threshold. A seed window ("take the best
  of the first N packets before answering") would delay the first picture; not done.
- **A unit weaving across the box edge** sends more than before (41 against 15): the prediction is now right on
  both sides of the edge. The fix is a box that holds the unit.
- **A measured turn rate above the given max turn rate** is clamped, so a caller that gives a max turn rate
  lower than the unit really turns gets a correction per tick while it turns (14 sends against 2 in the
  model's pivot at 45 degrees/s with a stated 30). The max turn rate must be the truth or 0.
- **A travel time that rises by more than 1 s at once** is taken for a new time base (`ConsumeDidReset`).
- **Acceleration**, the weaving unit and the kink of an in-time correction: as in section 3.

## 9. Rules for the caller

Host:

1. **Commit means sent.** Commit a decision only when its prediction really goes into a packet. What becomes of
   the packet is `NoteAck`'s business; a packet the transport refused to take must not be committed.
2. **Commit every decision that was not refused, also `Nothing`.** The standing state and the yaw observation
   live in the record; skipping commits on quiet ticks breaks the measured turn rate and the hysteresis.
3. **Never commit an older decision after a newer one**, and never the same decision twice. Decide and commit
   in one go per unit and receiver.
4. **One record per unit per receiver**, never shared, about 730 bytes. `Reset()` it when the unit leaves that
   receiver's vision. A record made anew for a unit the receiver may still hold needs a later epoch.
5. **Times are host wall-clock seconds since match start** and never run back within an epoch of the clock.
6. **Give the turn rate and the max turn rate when the unit has them**; give path points only when they are the
   pivot's line. Size the wire box per unit kind and watch `OutsideWireBoxCm`.
7. **Stamp at least 5 packets per second per client** with the wall time and the clock epoch.
8. **`ResendAfterSeconds` is 0 until the client's reports arrive**; then 0.25 s or more.

Client:

1. **The render time passed to `ApplyPrediction` is the one of the frame drawn last, from the same clock the
   timeline is evaluated with.** Before the first frame, pass the prediction's own first time.
2. **The local time given to the clock is a monotonic wall clock**, not world time.
3. **Report after every prediction applied** (also a stale one): the unit, `GetLastEpoch()`, `GetLastSequence()`.
   Reports may be lost or doubled.
4. **Prune every frame** with a margin at or below 0.25 s unless history is needed ("Ring limits").
5. **One timeline per unit**, about 664 bytes. Drop it when the unit leaves vision.
6. **On a new clock epoch, or `ConsumeDidReset()`**: the timelines of that host, the host's records for this
   client and the clock belong together. Reset all three (the records through a reliable request), or leave the
   timelines and accept that every unit stands at its first keyframe until its next prediction.
7. `AppliedDroppedNeeded`, `OutsideWireBoxCm` above zero and a refused decision are worth a counter.
