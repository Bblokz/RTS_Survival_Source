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
	// delay; the fixed part of the travel time and the delay itself need no cover. More is needed to survive a
	// lost prediction.
	double MinPredictionLeadSeconds = 0.3;
	// How far ahead one prediction reaches. Longer costs fewer keyframes on a straight run and more error when
	// the unit does something else.
	double MaxPredictionSeconds = 4.0;
	// A prediction that is running out is only replaced by one that ends at least this much later; a unit on
	// its way to the point the client already knows gets nothing.
	double MinPredictionExtensionSeconds = 0.05;
	// When the caller gives no yaw rate it is measured against the newest keyframe sent, if that keyframe is
	// between these ages. Older, the turn since then says nothing about the turn now.
	double MinYawRateMeasureSeconds = 0.05;
	double MaxYawRateMeasureSeconds = 0.5;
};

/** @brief What a unit does on the host at one moment: the input of the send decision. */
struct FRTSUnitMoveState
{
	// Host wall-clock seconds since match start; not negative.
	double TimeSeconds = 0.0;
	FVector Position = FVector::ZeroVector;
	float YawDegrees = 0.f;
	FVector Velocity = FVector::ZeroVector;
	// Whether YawRateDegreesPerSecond is the unit's turn rate. False: the rate is measured from what was sent.
	bool bHasYawRate = false;
	float YawRateDegreesPerSecond = 0.f;
	// The points the unit will pass from here on, nearest first. Empty: unknown, the prediction is a straight
	// line along Velocity. Points may lie close together; the prediction skips the ones a straight line
	// between its neighbours passes within half the position tolerance. The view is only read during the call.
	TConstArrayView<FVector> PathPointsAhead;
	// Speed along the path points; zero or less means the length of Velocity.
	float PathSpeedCmPerSecond = 0.f;
	// On a known path the unit faces along the leg it drives. False for a unit that reverses or strafes: its
	// predicted yaw is then the yaw now plus the yaw rate times the time ahead, as without a path.
	bool bYawFollowsPath = true;
	// How fast the unit turns into a new leg. Zero: unknown, the predicted yaw turns evenly over the whole leg.
	float MaxTurnRateDegreesPerSecond = 0.f;
	// The unit was moved without driving there, or this receiver must start afresh.
	bool bIsTeleport = false;
};

/**
 * @brief What the host remembers per unit and per receiver between ticks: what that receiver holds and the
 * little state the decision needs. Reset it when the unit leaves the receiver's vision.
 */
struct FRTSMoveSendRecord
{
	// The receiver's timeline as far as the host knows: every prediction sent, in its wire form.
	FRTSMoveTimeline LastSent;
	uint16 NextSequence = 0;
	// Whether the unit counted as standing still at the last decision.
	bool bIsStopped = false;
	// Whether the last prediction sent was the single keyframe of a standing unit.
	bool bLastSentWasStanding = false;

	/** Forgets what was sent; the sequence numbers go on, so a late old packet stays recognisable. */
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
	// The yaw rate the decision worked with: the caller's, or the measured one.
	float YawRateDegreesPerSecond = 0.f;
	// Whether the unit counts as standing still from this decision on; goes into the record.
	bool bIsStopped = false;
	// The unit lies outside the wire box. The client can only be told the nearest spot on the box, so the
	// axes outside it are left out of the position check: such a unit does not send every tick.
	bool bIsOutsideWireBox = false;

	bool GetShouldSend() const;
	bool GetWasRefused() const;
};

/**
 * @brief Host side: decides per unit, per receiver and per host tick whether a new prediction goes out. Call
 * Decide, then Commit with the same record; send what Commit returns when it is not empty.
 */
struct FRTSKeyframeSendRules
{
	// A prediction of a turning unit ends before it has turned further than this: a larger turn would be drawn
	// the other way round, because the client turns along the shortest arc.
	static constexpr float MaxPredictedTurnDegrees = 170.f;
	// Path points closer than this to the point before them add no keyframe.
	static constexpr double MinPathSegmentCm = 1.0;
	// Path points looked at for one straight stretch of a prediction.
	static constexpr int32 MaxPathPointsPerStretch = 64;
	// A turn into a new leg smaller than this gets no keyframe of its own.
	static constexpr float MinTurnForKeyframeDegrees = 1.f;
	// A turn must end at least this long before its leg does to get a keyframe of its own.
	static constexpr double MinSecondsBetweenTurnAndLegEnd = 0.02;

	/**
	 * @brief The rules, in this order: state not finite or time out of range -> refuse. Teleport -> send. Nothing
	 * sent yet -> send. Position error above tolerance -> send. Yaw error above tolerance -> send. Standing still:
	 * send only if the prediction ends somewhere else. Moving: send only if the prediction has less than the lead
	 * left and a new one reaches further. Changes nothing; the prediction is only built when it is needed.
	 * @param Record What the receiver holds for this unit and the state of the last decision.
	 * @param Actual The unit on the host now.
	 * @param Settings Tolerances and prediction length.
	 * @param Grid The wire box. A grid that was not set up means no box.
	 * @return The reason and, when it is a reason to send, the prediction: a correction from Actual.TimeSeconds.
	 */
	static FRTSKeyframeSendDecision Decide(const FRTSMoveSendRecord& Record, const FRTSUnitMoveState& Actual,
	                                       const FRTSKeyframeSendSettings& Settings,
	                                       const FRTSWirePositionGrid& Grid);

	/**
	 * @brief Takes a decision into the record: the standing state always, and when it sends, the prediction in
	 * its wire form with the next sequence number, applied to the record's copy of the receiver's timeline.
	 * @param OutReport When given: what of the prediction did not fit the wire.
	 * @return The prediction to put in the packet, as the receiver will hold it; empty when nothing is sent.
	 */
	static FRTSMovePrediction Commit(FRTSMoveSendRecord& Record, const FRTSKeyframeSendDecision& Decision,
	                                 const FRTSWirePositionGrid& Grid, FRTSKeyframePackReport* OutReport = nullptr);

	/**
	 * @brief The prediction for a unit: a keyframe for now, then, when it moves or turns, the corners of its path
	 * with the time it reaches each (or one point straight ahead), cut off at the prediction length.
	 * @param bIsStopped Whether the unit counts as standing still: one keyframe.
	 * @param YawRateDegreesPerSecond The turn rate to predict with where the yaw does not follow the path.
	 * @return One keyframe for a unit that stands still, otherwise two to FRTSMovePrediction::MaxKeyframes.
	 */
	static FRTSMovePrediction BuildPrediction(const FRTSUnitMoveState& Actual,
	                                          const FRTSKeyframeSendSettings& Settings, bool bIsStopped,
	                                          float YawRateDegreesPerSecond);
};
