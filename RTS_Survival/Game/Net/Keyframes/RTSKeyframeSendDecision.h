// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeQuantization.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSMoveTimeline.h"

/** Why the host sends a new prediction for a unit, or why it does not. */
enum class ERTSKeyframeSendReason : uint8
{
	// The client draws the unit within tolerance and has enough prediction left.
	Nothing,
	// Nothing was sent for this unit yet.
	NoPredictionSent,
	// The caller said the unit jumped: the client must not interpolate towards it.
	Teleport,
	// The client draws the unit further from where it is than the position tolerance.
	PositionOutOfTolerance,
	// The client draws the unit turned further from its facing than the yaw tolerance.
	YawOutOfTolerance,
	// The unit stands still but the prediction would move or turn the client's unit on.
	StoppedBeforePredictionEnd,
	// The unit still moves and the prediction ends soon; the new one reaches further.
	PredictionRunningOut,
	// The receiver did not report a prediction it was sent for longer than the resend wait: it may be lost, so
	// the unit's state now goes out as a new prediction.
	ResendUnacked,
	// Nothing sent: a time, position, yaw, velocity or rate of the unit is not a finite number.
	RefusedStateNotFinite,
	// Nothing sent: the time is negative or past what the wire can carry.
	RefusedTimeOutOfRange
};

/** @brief The numbers that decide how many keyframes a unit costs. One set per unit kind. */
struct FRTSKeyframeSendSettings
{
	// Distance between the unit and where the client draws it above which a correction is sent.
	float PositionToleranceCm = 20.f;
	// The same for a unit that stands still while the client holds a position sent for a standing unit. Twice
	// the position tolerance: jitter that stays within the position tolerance of a spot then never sends,
	// wherever in that jitter the sent position happened to lie.
	float StandingPositionToleranceCm = 40.f;
	// Angle between the unit's yaw and the yaw the client draws above which a correction is sent. At the end of
	// a 7 m hull (3.5 m from the pivot) 3 degrees are 18 cm, 5 degrees 30 cm. 180 or more switches the yaw
	// check off (a squad centre has no facing).
	float YawToleranceDegrees = 3.f;
	// A moving unit counts as standing still once its speed is at or below the stopped speed and its yaw rate
	// at or below the stopped yaw rate. A unit that stands still counts as moving once either is above its
	// moving value. The gap keeps a unit that creeps around one limit from flipping every tick.
	float StoppedSpeedCmPerSecond = 5.f;
	float MovingSpeedCmPerSecond = 10.f;
	float StoppedYawRateDegreesPerSecond = 1.f;
	float MovingYawRateDegreesPerSecond = 2.f;
	// A moving unit gets its next prediction when the one sent has less than this left. Must cover one host
	// tick plus the jitter of the line (travel time above the fastest packet) minus the client's interpolation
	// delay; the fixed part of the travel time and the delay itself need no cover.
	double MinPredictionLeadSeconds = 0.3;
	// How far ahead one prediction reaches. Longer costs fewer keyframes on a straight run and more error when
	// the unit does something else.
	double MaxPredictionSeconds = 4.0;
	// A prediction that is running out is only replaced by one that ends at least this much later; a unit on
	// its way to the point the client already knows gets nothing.
	double MinPredictionExtensionSeconds = 0.05;
	// When the caller gives no yaw rate it is measured between two decisions in a row, if they lie this far
	// apart in time. Closer, the noise of the yaw is larger than the turn; further, the turn is an old one.
	double MinYawRateMeasureSeconds = 0.05;
	double MaxYawRateMeasureSeconds = 0.5;
	// A measured yaw rate is only used when the measurement before it gave the same rate within this fraction,
	// or within this many degrees per second, whichever allows more. One tick of yaw noise, or a yaw that snaps,
	// then predicts no spin.
	float YawRateAgreementFraction = 0.25f;
	float YawRateAgreementDegreesPerSecond = 2.f;
	// A prediction the receiver did not report (FRTSKeyframeSendRules::NoteAck) within this time is taken for
	// lost. The wait in use is never shorter than 1.5 times the round trip measured from the reports, and
	// doubles with every resend in a row. Zero or less: no resends, a lost prediction is never repaired.
	double ResendAfterSeconds = 0.25;
};

/** @brief What a unit does on the host at one moment: the input of the send decision. */
struct FRTSUnitMoveState
{
	// Host wall-clock seconds since match start; not negative.
	double TimeSeconds = 0.0;
	FVector Position = FVector::ZeroVector;
	float YawDegrees = 0.f;
	FVector Velocity = FVector::ZeroVector;
	// Whether YawRateDegreesPerSecond is the unit's turn rate. False: the rate is measured between decisions.
	bool bHasYawRate = false;
	float YawRateDegreesPerSecond = 0.f;
	// The points the unit will pass from here on, nearest first: the line its pivot follows, without jitter
	// between points (the predicted yaw faces along them). Empty: unknown, the prediction is a straight line
	// along Velocity. Points may lie close together; the prediction skips the ones a straight line between its
	// neighbours passes within half the position tolerance. The view is only read during the call.
	TConstArrayView<FVector> PathPointsAhead;
	// Speed along the path points; zero or less means the length of Velocity.
	float PathSpeedCmPerSecond = 0.f;
	// On a known path the unit faces along the leg it drives. False for a unit that reverses or strafes: its
	// predicted yaw is then the yaw now plus the yaw rate times the time ahead, as without a path.
	bool bYawFollowsPath = true;
	// How fast the unit turns into a new leg at a corner. Zero: unknown, the predicted yaw turns evenly over
	// the whole leg. A measured yaw rate is never taken to be faster than this.
	float MaxTurnRateDegreesPerSecond = 0.f;
	// The unit was moved without driving there: the receiver must forget what it held.
	bool bIsTeleport = false;
	// Sustained chassis motion can establish a start before speed alone crosses the hysteresis band.
	bool bHasConfirmedChassisStart = false;
};

/**
 * @brief What the host remembers per unit and per receiver between ticks: what that receiver holds and the
 * little state the decision needs. One record per unit per receiver, never shared. Call Reset when the unit
 * leaves the receiver's vision. About 730 bytes.
 */
struct FRTSMoveSendRecord
{
	// The receiver's timeline as far as the host knows: every prediction sent, in its wire form.
	FRTSMoveTimeline LastSent;
	uint16 NextSequence = 0;
	// The stay every prediction of this record is stamped with: see FRTSMovePrediction::Epoch. Reset and a
	// teleport count it up. A record that is made anew for a unit the receiver may still hold a timeline of
	// must be given an epoch after the one used before; a default record starts at zero again.
	uint8 Epoch = 0;
	// Whether the unit counted as standing still at the last decision.
	bool bIsStopped = false;
	// Whether the last prediction sent was the single keyframe of a standing unit.
	bool bLastSentWasStanding = false;

	// Whether a prediction was sent that the receiver has not reported yet.
	bool bHasUnackedPrediction = false;
	bool bHasSentPrediction = false;
	uint16 LastSentSequence = 0;
	double LastSendTimeSeconds = 0.0;
	// When the oldest prediction went out that may still be unreported.
	double OldestUnackedSendTimeSeconds = 0.0;
	// The wait before the next resend; doubles with every resend in a row.
	double ResendWaitSeconds = 0.0;
	// Time between sending a prediction and its report, as far as measured: jumps up at once, falls slowly.
	// May be set from the connection's round trip when a record is made; Reset keeps it.
	double RoundTripSeconds = 0.0;

	// The unit's yaw at the last decision taken into the record, and the turn rate measured at it.
	bool bHasObservedYaw = false;
	bool bHasMeasuredYawRate = false;
	double ObservedYawTimeSeconds = 0.0;
	float ObservedYawDegrees = 0.f;
	float MeasuredYawRateDegreesPerSecond = 0.f;

	/**
	 * Forgets what was sent and starts a new epoch. The sequence numbers go on. Reset the receiver's timeline
	 * with it where that is known to be possible; the new epoch makes the receiver do so on its own otherwise.
	 */
	void Reset();
};

/** @brief The answer of the send decision, with the numbers it was taken on. */
struct FRTSKeyframeSendDecision
{
	ERTSKeyframeSendReason Reason = ERTSKeyframeSendReason::Nothing;
	// What to send, before it is put in wire form; empty unless GetShouldSend.
	FRTSMovePrediction Prediction;
	// Where the client draws the unit now against where it is; zero when nothing was sent before.
	float PositionErrorCm = 0.f;
	float YawErrorDegrees = 0.f;
	// The yaw rate the decision worked with: the caller's, the one of the prediction the unit follows, or the
	// measured one.
	float YawRateDegreesPerSecond = 0.f;
	// Whether the unit counts as standing still from this decision on; goes into the record.
	bool bIsStopped = false;
	// The unit lies outside the wire box. The client can only be told the nearest spot on the box, so the
	// axes outside it are left out of the position check: such a unit does not send every tick.
	bool bIsOutsideWireBox = false;
	// How far the client draws the unit from where it is because of that, on top of PositionErrorCm: the
	// distance from the unit to the box. An aircraft above a box that is too low shows here.
	float OutsideWireBoxCm = 0.f;

	// Carried from Decide to Commit: the moment and yaw decided on, the yaw rate measured at it and the
	// resend setting.
	double TimeSeconds = 0.0;
	double ResendAfterSeconds = 0.0;
	float YawDegrees = 0.f;
	float MeasuredYawRateDegreesPerSecond = 0.f;
	bool bHasMeasuredYawRate = false;

	bool GetShouldSend() const;
	bool GetWasRefused() const;
};

/**
 * @brief Host side: decides per unit, per receiver and per host tick whether a new prediction goes out. Call
 * Decide, then Commit with the same record; send what Commit returns when it is not empty.
 *
 * Rules for the caller:
 * - Commit means sent. Only commit a decision whose prediction really goes into a packet; what comes of the
 *   packet is the business of NoteAck.
 * - Commit every decision that was not refused, also the ones that send nothing: the standing state and the
 *   yaw observation live in the record.
 * - Never commit an older decision after a newer one, and never commit a decision twice.
 * - One record per unit per receiver. Reset it when the unit leaves that receiver's vision.
 */
struct FRTSKeyframeSendRules
{
	// A prediction of a turning unit ends before it has turned further than this: a larger turn would be drawn
	// the other way round, because the client turns along the shortest arc.
	static constexpr float MaxPredictedTurnDegrees = 170.f;
	// Path points closer than this to the point before them add no keyframe.
	static constexpr double MinPathSegmentCm = 1.0;
	// Path points looked at for one straight stretch of a prediction. A stretch costs up to this many squared
	// over two point-to-line distances, and a prediction has at most three stretches.
	static constexpr int32 MaxPathPointsPerStretch = 64;
	// A change of heading of at most this between two path segments is a bend the unit steers through: its yaw
	// there lies between the two headings. A larger one is a corner: the unit arrives facing along the first
	// segment and then turns into the second at its turn rate, with a keyframe where the turn ends.
	static constexpr float MaxSmoothBendDegrees = 25.f;
	// A turn must end at least this long before its leg does to get a keyframe of its own.
	static constexpr double MinSecondsBetweenTurnAndLegEnd = 0.02;
	// The resend wait never grows past this.
	static constexpr double MaxResendWaitSeconds = 2.0;
	// The resend wait is at least the measured round trip times this.
	static constexpr double ResendRoundTripFactor = 1.5;
	static constexpr double ResendBackoffFactor = 2.0;
	// How fast the measured round trip falls towards a shorter measurement.
	static constexpr double RoundTripBlend = 0.125;

	/**
	 * @brief The rules, in this order: state not finite or time out of range -> refuse. Teleport -> send. Nothing
	 * sent yet -> send. Position error above tolerance -> send. Yaw error above tolerance -> send. Standing still:
	 * send only if the prediction ends somewhere else. Moving: send only if the prediction has less than the lead
	 * left and a new one reaches further. None of these, but a prediction unreported for longer than the resend
	 * wait -> send. Changes nothing; the prediction is only built when it is needed. Cost: a few dozen operations,
	 * plus the path walk of BuildPrediction when a prediction is built.
	 * @param Record What the receiver holds for this unit and the state of the last decision.
	 * @param Actual The unit on the host now. Its time must not lie before that of the last committed decision.
	 * @param Settings Tolerances and prediction length.
	 * @param Grid The wire box. A grid that was not set up means no box.
	 * @return The reason and, when it is a reason to send, the prediction: a correction from Actual.TimeSeconds.
	 */
	static FRTSKeyframeSendDecision Decide(const FRTSMoveSendRecord& Record, const FRTSUnitMoveState& Actual,
	                                       const FRTSKeyframeSendSettings& Settings,
	                                       const FRTSWirePositionGrid& Grid);

	/**
	 * @brief Takes a decision into the record: the standing state and yaw observation always, and when it sends,
	 * the prediction in its wire form with the next sequence number and the record's epoch, applied to the
	 * record's copy of the receiver's timeline and noted as unreported. A teleport starts a new epoch.
	 * To commit is to say the prediction was sent: see the rules for the caller on this struct.
	 * @param OutReport When given: what of the prediction did not fit the wire.
	 * @return The prediction to put in the packet, as the receiver will hold it; empty when nothing is sent.
	 */
	static FRTSMovePrediction Commit(FRTSMoveSendRecord& Record, const FRTSKeyframeSendDecision& Decision,
	                                 const FRTSWirePositionGrid& Grid, FRTSKeyframePackReport* OutReport = nullptr);

	/**
	 * @brief Let a budgeted sender write exact bytes before it knows whether the batch will go out.
	 * @param Record Source of the next sequence and epoch.
	 * @param Decision Decision for this record.
	 * @param Grid Receiver's position grid.
	 * @param OutReport Optional packing diagnostics.
	 * @return Rounded prediction to retain for CommitPrepared, empty for no send.
	 */
	static FRTSMovePrediction PrepareWirePrediction(const FRTSMoveSendRecord& Record,
	                                               const FRTSKeyframeSendDecision& Decision,
	                                               const FRTSWirePositionGrid& Grid,
	                                               FRTSKeyframePackReport* OutReport = nullptr);

	/**
	 * @brief Apply exactly the prediction accepted by the transport without packing it twice.
	 * @param Record Same record used for preparation.
	 * @param Decision Original decision with its observation data.
	 * @param WirePrediction Result of PrepareWirePrediction for this decision.
	 */
	static void CommitPrepared(FRTSMoveSendRecord& Record, const FRTSKeyframeSendDecision& Decision,
	                           const FRTSMovePrediction& WirePrediction);

	/**
	 * @brief The receiver reported the newest prediction it took over (FRTSMoveTimeline::GetLastEpoch and
	 * GetLastSequence). A report of the last prediction sent ends the wait for a resend and measures the round
	 * trip. Reports may arrive late, twice or not at all: a lost report costs one resend.
	 * @param NowSeconds Host wall-clock time of the report's arrival, on the clock of FRTSUnitMoveState.
	 * @return False when the report is not of this record's epoch, names a prediction that was not sent or
	 * nothing was waiting for a report; nothing changed then.
	 */
	static bool NoteAck(FRTSMoveSendRecord& Record, uint8 Epoch, uint16 Sequence, double NowSeconds);

	/**
	 * @brief The prediction for a unit: a keyframe for now, then, when it moves or turns, the corners of its path
	 * with the time it reaches each (or one point straight ahead), cut off at the prediction length. A stretch
	 * that skips path points takes as long as the skipped segments are long together, and a unit that faces
	 * along its path ends it facing along its last segment. A unit whose path ends where it is, is predicted to
	 * stay there whatever its velocity says.
	 * @param bIsStopped Whether the unit counts as standing still: one keyframe.
	 * @param YawRateDegreesPerSecond The turn rate to predict with where the yaw does not follow the path.
	 * @return One keyframe for a unit that stands still, otherwise two to FRTSMovePrediction::MaxKeyframes.
	 */
	static FRTSMovePrediction BuildPrediction(const FRTSUnitMoveState& Actual,
	                                          const FRTSKeyframeSendSettings& Settings, bool bIsStopped,
	                                          float YawRateDegreesPerSecond);

	/**
	 * @brief The wire moves a position outside the box onto the box, which bends a straight segment that crosses
	 * the box surface. Gives the first such segment a keyframe on the surface, so the bent path is sent as it
	 * will be drawn; without room for another keyframe the prediction ends on the surface.
	 * @param InOutPrediction A prediction as BuildPrediction makes it.
	 * @param Grid The wire box. A grid that was not set up changes nothing.
	 */
	static void FitPredictionToWireBox(FRTSMovePrediction& InOutPrediction, const FRTSWirePositionGrid& Grid);
};
