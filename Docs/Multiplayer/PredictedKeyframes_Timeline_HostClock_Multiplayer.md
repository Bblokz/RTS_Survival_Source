# Predicted keyframes: move timeline, timers, host clock, wire form, send decision (multiplayer)

The pure-logic core of decision D8 (`HostModel_Design_Multiplayer.md` section 5.1). Plain C++ with no actor,
world, replication or socket in it, so every rule is covered by automation tests that run in seconds.

Code: `RTS_Survival/Game/Net/Keyframes/`. Tests: `RTS_Survival/Game/Net/Keyframes/Tests/`, named
`RTS.Net.Keyframes.*`, compiled only with `WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR` like the visibility grid tests.

**Status.** The first version compiled and its 23 tests passed (simulation: 39 keyframes, 1.73 cm). After an
adversarial review (a Python port of the logic, fuzzed) the code was reworked; section 6 lists what changed.
**The rework has not been compiled or run** (a performance baseline was being recorded). Its test bounds come
from a Python model of the reworked logic, so a bound may be off by a rounding difference on the first run.

## 1. What each piece is for

| File | Type | Side | Use |
| --- | --- | --- | --- |
| `RTSKeyframeRing.h` | `TRTSKeyframeRing<Entry, N>` | both | Fixed ring in time order; storage of the two timelines. |
| `RTSMoveTimeline.h/.cpp` | `FRTSMoveKeyframe`, `FRTSMoveSample`, `FRTSMovePrediction`, `FRTSMoveTimeline` | both | The client's buffer per unit; the host's copy of what it sent. |
| `RTSTimerPrediction.h/.cpp` | `FRTSTimerPrediction` | both | Training, construction, research, cooldown, capture, deploy: start + expected end. |
| `RTSStepTimeline.h` | `TRTSStepTimeline<Value, N>` | both | Integers and flags that change at a host time, no interpolation. |
| `RTSHostClockEstimate.h/.cpp` | `FRTSHostClockEstimate`, `FRTSHostClockSettings` | client | Estimated host time and the render time to evaluate timelines at. |
| `RTSKeyframeQuantization.h/.cpp` | `FRTSWirePositionGrid`, `FRTSKeyframeWire`, packed structs | both | Pack and unpack with a stated max error. |
| `RTSKeyframeSendDecision.h/.cpp` | `FRTSKeyframeSendRules`, settings, state, decision | host | Decides when a unit gets a new prediction and what is in it. |

Template types carry Unreal's `T` prefix (`TRTSStepTimeline`, not `FRTSStepTimeline<T>`).

### How they are meant to be used together

Host, per unit and per client that may see it, each host tick:

1. Fill `FRTSUnitMoveState`: time, position, yaw, velocity; the yaw rate if known (`bHasYawRate`); the path
   points ahead + speed + max turn rate if known; `bIsTeleport` when the unit jumped.
2. `Decision = FRTSKeyframeSendRules::Decide(Record, State, Settings, Grid)`. Pure: changes nothing.
3. `Wire = FRTSKeyframeSendRules::Commit(Record, Decision, Grid)`. Stores the standing state, and when the
   decision sends: puts the prediction in wire form, numbers it, applies it to `Record.LastSent` (bit for bit
   what the client will hold) and returns it. Not empty -> put it in the packet.

`FRTSMoveSendRecord` is the host's memory per unit and client. `Reset()` it when the unit leaves that client's
vision.

Client:

1. Per stamped packet: `Clock.AddSample(hostStamp, localReceiveTime)`.
2. Per prediction: `Timeline.ApplyPrediction(Prediction, RenderTimeOfThisFrame)`.
3. Per frame: `RenderTime = Clock.GetRenderTime(localNow)`, then `Timeline.Evaluate(RenderTime)` for every unit,
   `Timer.GetProgressAt(RenderTime)` for bars, `Steps.Evaluate(RenderTime, Value)` for step values, and
   `Timeline.PruneOlderThan(RenderTime, margin)`.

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

- A prediction is 1 to 4 keyframes (`FRTSMovePrediction::MaxKeyframes`) behind a header of 19 bits: a 16-bit
  sequence number, the teleport flag and a 2-bit count. 115 to 403 bits on the first map
  (`FRTSKeyframeWire::GetPredictionBits`), plus whatever names the unit.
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

- **Teleport** (`bIsTeleport`): the timeline is emptied first, nothing is pinned or interpolated. The send
  decision sets it for the first prediction of a unit and when the caller's state says `bIsTeleport`.
- **Atomic**: the whole prediction is checked first (1 to 4 keyframes, all finite, in time order). A refused
  prediction changes nothing and does not use up its sequence number.
- **Out of order**: a prediction whose sequence number is not newer than the last one applied returns
  `IgnoredStale` and changes nothing. The compare is wrap-aware over 16 bits (newer = less than 32768 ahead).

### Same time twice is a jump, older is refused

- A keyframe with the same time as the newest is stored behind it. The pair is a teleport at that moment; from
  that moment on the later one counts. No division by zero: a segment is only interpolated when the moment lies
  strictly before its end.
- A keyframe older than the newest is refused with `RejectedOutOfOrder`. Nothing is sorted in.
- A keyframe with a time, position or yaw that is not finite is refused with `RejectedInvalid`; a refused
  correction drops nothing.
- Capacity is 16. The client holds the keyframes between its render time and host-now (one per correction that
  arrived in that span) plus a prediction of up to four; at 30 corrections per second and 0.15 s behind that
  is about ten. Eight was too few: the keyframe the drawn segment starts on was dropped.
- A full ring drops its oldest keyframe and says so: `AddedDroppedOldest` when that keyframe was history, or
  `AddedDroppedNeeded` (`AppliedDroppedNeeded` from `ApplyPrediction`) when the drawn moment lies in the segment
  it started. The newest data is never refused: the host's copy would then disagree with the client without the
  host knowing. A timeline that reports `DroppedNeeded` is one whose owner stopped pruning or whose capacity is
  too small for the send rate; treat it as a bug report.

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
- `NotifyHostTimeDiscontinuity()`: for a small jump of the stamps the host knows about. Forgets the samples
  and takes the next one over at once. A jump back of 0.3 s is right again in 0.4 s with it and in 7.8 s
  without. It keeps the answers monotonic, so a large jump back (10 s) takes about 20 s to catch up at half
  speed: a new time base (new match, host migration) wants `Reset()` on the clock and the timelines. The notice
  must reach the client in order with the stamps (in the stamped stream itself); how is the serializer's step.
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
- **Yaw rate.** `bHasYawRate` says whether the caller knows it. If not, it is measured: the yaw now against the
  newest keyframe sent, when that keyframe is 0.05 to 0.5 s old; otherwise the rate of the prediction the unit
  is evidently following (yaw error within tolerance), otherwise 0. A pivot at 60 degrees/s with no rate given
  sent every tick before (it counted as standing); now 9 sends in 20 s, 8 with the rate given. Limit: yaw noise
  of 0.2 degrees per tick measures as 2 degrees/s, the moving limit. Callers that know the rate should give it.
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
  A point every 25 cm used to fill the four keyframes with the next metre, so every tick renewed: 201 sends of
  4 keyframes in 20 s; now 6 sends of 3.
- **Yaw follows the leg** (`bYawFollowsPath`, default on): the yaw at the end of a stretch is the direction of
  the stretch. With `MaxTurnRateDegreesPerSecond` given, the turn into a stretch ends after `turn / rate`
  seconds and gets a keyframe of its own there, if two slots are free; with 0 the yaw turns evenly over the
  stretch. Before, path keyframes carried "yaw now + rate x time", i.e. the old heading, and every corner cost
  a yaw correction. Units that reverse or strafe set `bYawFollowsPath` false and get the old behaviour.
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

### Numbers from the simulation (Python model of the reworked logic)

Unit at 437 cm/s on a staircase route with eight corners for 50 s, then standing 10 s. After a corner the unit
turns into the new leg at 180 degrees/s while driving it (the first version turned in zero time, which made any
yaw measurement meaningless). Host tick 10 Hz, travel time 50 to 80 ms, client at 60 Hz with a 0.1 s delay,
wire step 2 cm. Every client frame with a keyframe is measured, the before-first frames included.

| Host knows | Keyframes | Messages | Max error | Max jump per frame | Max yaw error | Held frames | Payload |
| --- | --- | --- | --- | --- | --- | --- | --- |
| path + turn rate | 42 | 14 | 1.7 cm | 0.3 cm | 0.05 degrees | 0 | about 9 bytes/s |
| velocity + yaw rate | 47 | 24 | 15 cm | 5.8 cm | 4.5 degrees | 0 | about 10 bytes/s |

Six frames at the start are before the first keyframe (the client draws 0.1 s behind and shows the unit at its
first position). Velocity only over speeds 300 to 800 cm/s: error 10 to 28 cm, jump 1.4 to 4.9 cm.

A line that misbehaves (velocity only, the unit turning at 360 degrees/s so a corner is several predictions):

| Case | Max error | Held frames | Wrong for |
| --- | --- | --- | --- |
| one prediction held up 0.4 s, sequence rule | 81 cm | 0 | the corner shows 0.4 s late |
| the same without the sequence rule | 1497 cm | 206 | 3.4 s |
| the same + one prediction lost | 1092 cm | 150 | 2.9 s |

The last row is the price of sending predictions unacknowledged: section 7.

The tests log one line per run: `RTS_NET_KEYFRAME_SIM`, `RTS_NET_KEYFRAME_SIM_VELOCITY_ONLY`,
`RTS_NET_KEYFRAME_SIM_SPEED_SWEEP speed_cm_per_s=N`, `RTS_NET_KEYFRAME_SIM_SPIKE`,
`RTS_NET_KEYFRAME_SIM_SPIKE_AND_LOSS`, each followed by `keyframes= messages= max_error_cm= max_pop_cm=
max_yaw_error_deg= held_frames= before_first_frames= measured_frames= stale= dropped_needed= recovery_s=
avg_payload_bytes_per_s=`.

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
  `.OutOfOrderPrediction`, `.TeleportResets`
- `Timer.Progress`, `Timer.CorrectionAndPause`, `Timer.CorrectEndTimeWhilePaused`, `StepTimeline.Steps`
- `HostClock.ConstantLatency`, `.JitteredSamples`, `.LatencyStep`, `.MonotonicRenderTime`,
  `.HostTimeDiscontinuity`, `.SamplesBeforeFirstRead`, `.LatencyRiseDuration`, `.DelayChangeIsSlewed`
- `Quantization.Position`, `.YawTimeProgress`, `.KeyframeAndTimer`, `.InfiniteStepRefused`, `.NegativeTime`
- `SendDecision.AsPredictedSendsNothing`, `.StoppedSendsOnce`, `.DeviationSendsCorrection`, `.PredictionShape`,
  `.DensePathDoesNotSendEveryTick`, `.OutsideBoxDoesNotSendEveryTick`, `.StopThresholdHysteresis`,
  `.NonFiniteStateIsRefused`, `.Accelerating`, `.StandingNoiseSendsNothing`, `.PivotInPlace`
- `Simulation.KnownPath`, `.VelocityOnly`, `.VelocityOnlySpeedSweep`, `.JitterSpikeAndLoss`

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

**1. Loss: reliable or acknowledged.** The host's record assumes every prediction arrives. One lost prediction
leaves the client on old data until the host's own rules fire again: up to one prediction length (4 s) of a
frozen or wrong unit, 15 m off in the simulation. The sequence number is in place for either answer:

- *Reliable channel for predictions.* Nothing is lost, the record is always right, no extra code here. Cost: a
  lost packet delays every later prediction on that channel until the resend (head-of-line blocking). Unreal's
  reliable RPCs are per actor channel, so one manager actor for all units means one unit's loss delays all
  units; and a burst of reliable calls can overflow the reliable buffer and drop the connection. Late
  predictions are still useful (they carry their own time), so the damage is latency in bursts, not errors.
- *Unreliable + acknowledge.* The client reports the highest sequence it applied per unit (or per packet); the
  host keeps "sent" apart from "acknowledged" and resends the current state of a unit whose prediction was
  not acknowledged within about one round trip. No blocking, and what is resent is the newest state, not the
  lost one. Cost: an ack path, a second timeline or flag per record, and the record must be able to say "the
  client may hold either of two predictions" when deciding (compare against the acknowledged one).
- A cheap middle: unreliable, and the stamped heartbeat carries a checksum or the last sequence per visible
  unit, so the client asks for what it misses.

To be decided with the serializer. Until then `MinPredictionLeadSeconds` of 0.3 s does not cover a loss.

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

**5. Heartbeat stamp.** The client's clock needs a stamp now and then even when nothing moves. `AddSample` is
independent of predictions, so any stamped packet will do; with a 2 s window, fewer than one stamp per 2 s
leaves the clock on a single sample. Which packet carries it, and how often, is open (the simulation stamps
every host tick).

**6. Per-client copies.** A record per unit and per client is about 16 keyframes x 40 bytes plus a few flags:
roughly 0.7 kB. 400 units x 3 clients is under 1 MB, but it is also 1200 `Decide` calls per host tick. If two
clients were sent the same prediction they could share a record; vision differs per client, so they often will
not. To be measured, not assumed.

Smaller notes for the integrator:

- The render time passed to `ApplyPrediction` is the one of the last drawn frame. Predictions applied before
  the first frame can pass their own first keyframe's time.
- `AppliedDroppedNeeded`, `bIsOutsideWireBox` and a refused decision are worth a log line or a counter.
- `FRTSMoveSendRecord::Reset` keeps the sequence counter running so a late old packet stays recognisable; the
  client's `FRTSMoveTimeline::Reset` forgets the last sequence, so the first prediction after it is accepted
  whatever its number. A packet from before the reset that arrives after it would be accepted too; the
  vision enter/leave design has to rule that out (an epoch per vision stay, or the reliable channel).
