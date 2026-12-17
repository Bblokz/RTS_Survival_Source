// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeRing.h"

/**
 * @brief "At this host time the unit is here, facing this way." Pitch and roll are not carried: a ground unit
 * gets them on the client from the ground under it. Height is carried, so bridges and ramps need no trace.
 */
struct FRTSMoveKeyframe
{
	// Host wall-clock seconds since match start.
	double TimeSeconds = 0.0;
	FVector Position = FVector::ZeroVector;
	float YawDegrees = 0.f;
};

/** @brief What a move timeline answers for one moment. */
struct FRTSMoveSample
{
	FVector Position = FVector::ZeroVector;
	// In (-180, 180].
	float YawDegrees = 0.f;
	// Cm per second along the segment the moment lies in; zero while a value is held.
	FVector Velocity = FVector::ZeroVector;
	float YawRateDegreesPerSecond = 0.f;
	// False when the timeline holds no keyframe or the moment is not a finite number; nothing else is filled then.
	bool bIsValid = false;
	// The moment lies before the oldest keyframe: the oldest value is returned.
	bool bIsBeforeFirst = false;
	// The moment lies after the newest keyframe: the newest value is held, the prediction has run out.
	bool bIsPastLast = false;
};

/**
 * @brief What the host sends in one go: where the unit is now, then where the host expects it at later moments.
 * The first keyframe is the moment of sending; a receiver drops everything it held from that moment on.
 */
struct FRTSMovePrediction
{
	static constexpr int32 MaxKeyframes = 4;

	FRTSMoveKeyframe Keyframes[MaxKeyframes];
	int32 NumKeyframes = 0;
	// Counts up per unit and receiver with every prediction sent, wrapping at 65536. A receiver ignores a
	// prediction that is not newer than the last one it took over.
	uint16 Sequence = 0;
	// Counts the stays of the unit with this receiver, wrapping at 256: a new one starts when the unit comes
	// into the receiver's vision and when it is teleported. A receiver takes over the first prediction it gets
	// of a newer stay whatever its sequence number and forgets what it held; one of an older stay is ignored.
	uint8 Epoch = 0;
	// The unit is not where the receiver last drew it by movement (it entered vision, it was teleported): the
	// receiver forgets what it held instead of interpolating towards the first keyframe. Only the prediction
	// that starts the stay carries it; a receiver that misses that one starts afresh on the new epoch.
	bool bIsTeleport = false;

	bool GetIsEmpty() const { return NumKeyframes <= 0; }
	/** @return Time of the last keyframe; zero when empty. */
	double GetEndTime() const { return NumKeyframes > 0 ? Keyframes[NumKeyframes - 1].TimeSeconds : 0.0; }
	/** @return False when the prediction is full and the keyframe was left out. */
	bool AddKeyframe(const FRTSMoveKeyframe& Keyframe);
};

/** How taking over a prediction ended. */
enum class ERTSPredictionApplyResult : uint8
{
	Applied,
	// Taken over, but the timeline was full of keyframes the drawn moment still needs and lost the oldest.
	AppliedDroppedNeeded,
	// Not newer than the last prediction taken over (it arrived late or twice), or of an older stay: nothing
	// changed.
	IgnoredStale,
	// Empty, too many keyframes, a value that is not finite or keyframes not in time order: nothing changed.
	RejectedInvalid
};

/**
 * @brief The short buffer of keyframes a client draws one unit from, and the host's copy of what it sent last.
 * Feed it ApplyPrediction as packets arrive and call Evaluate with the render time.
 * Holds its keyframes inline and never allocates.
 */
struct FRTSMoveTimeline
{
	// Every correction that is not drawn past yet costs its keyframes (up to FRTSMovePrediction::MaxKeyframes)
	// and one more for the drawn moment it bends from; the history a prune margin can keep is what is left of
	// the capacity. See "Ring limits" in the note for what fits.
	static constexpr int32 Capacity = 16;
	// A correction that starts less than this after the drawn moment is not jumped to: see ApplyPrediction.
	static constexpr double DefaultMinBlendSeconds = 0.1;
	// A late correction that moves the drawn unit by no more than this is taken as it is: the unit follows a
	// prediction that only reaches further, and a blend would cut the corners both curves agree on.
	static constexpr double BlendMinJumpCm = 5.0;
	static constexpr float BlendMinTurnDegrees = 1.f;

	/**
	 * @brief Appends a keyframe that is not older than the newest one held. A keyframe with the same time as the
	 * newest is kept as well: the pair is a jump at that moment and the later one counts from then on.
	 * @return Whether it was stored; a keyframe older than the newest is refused and reported. When the timeline
	 * is full the oldest keyframe goes; the result says so, and says it differently (AddedDroppedNeeded) when the
	 * drawn moment lies in the segment that keyframe started. History kept by a prune margin goes without that.
	 */
	ERTSKeyframeAddResult AddKeyframe(const FRTSMoveKeyframe& Keyframe);

	/**
	 * @brief Drops every keyframe at or after the keyframe's time, then adds it. Does not protect what is being
	 * drawn; ApplyPrediction does.
	 * @return Whether it was stored; a keyframe that is not finite is refused and nothing is dropped.
	 */
	ERTSKeyframeAddResult CorrectFrom(const FRTSMoveKeyframe& Keyframe);

	/**
	 * @brief Client side: takes over a whole prediction, replacing everything from its first keyframe's time on,
	 * without moving the unit under the viewer. With R the render time, T0 the prediction's first time and
	 * B = R + MinBlendSeconds:
	 * - T0 at or after B: the curve from T0 on is the prediction's. When that rewrites the segment being drawn,
	 *   what is drawn at R is kept as a keyframe, so the path bends from there.
	 * - T0 before B (the correction is late) and the prediction would move or turn what is drawn at max(T0, R)
	 *   by more than BlendMinJumpCm or BlendMinTurnDegrees: the unit is drawn on in a straight line, yaw along
	 *   the shortest arc, from what is drawn at R to where the prediction is at B; from B on the curve is the
	 *   prediction's. Position and yaw are continuous at R and the unit is on the new curve at B.
	 * - A prediction of a newer epoch or with the teleport flag replaces everything, without a blend.
	 * @param Prediction Checked as a whole first; a refused or stale prediction changes nothing.
	 * @param RenderTime The moment of the frame drawn last, from the clock the timeline is evaluated with. It
	 * is stored as given: after a clock reset it may be lower than before.
	 * @param MinBlendSeconds Zero or less: a late correction is jumped to.
	 * @return Whether it was taken over, ignored as stale or refused.
	 */
	ERTSPredictionApplyResult ApplyPrediction(const FRTSMovePrediction& Prediction, double RenderTime,
	                                          double MinBlendSeconds = DefaultMinBlendSeconds);

	/**
	 * @brief Host side: takes a prediction into the copy of what a receiver was sent, exactly as sent. Nothing
	 * is drawn from this copy, so nothing is kept or blended.
	 * @return Whether it was taken over, ignored as stale or refused.
	 */
	ERTSPredictionApplyResult ApplySentPrediction(const FRTSMovePrediction& Prediction);

	/**
	 * @brief Where the unit is drawn at a moment: straight line between the two keyframes around it, yaw along
	 * the shortest arc. Before the oldest keyframe the oldest value, after the newest the newest value.
	 * @return The sample; bIsValid is false for an empty timeline.
	 */
	FRTSMoveSample Evaluate(double TimeSeconds) const;

	/**
	 * @brief Drops the keyframes no moment from TimeSeconds - MarginSeconds on can need. The newest keyframe at or
	 * before that moment stays: it is the start of the segment the moment lies in. Also tells the timeline that
	 * TimeSeconds is being drawn, which a full timeline uses to report a drop that hurts.
	 * @return How many keyframes were dropped.
	 */
	int32 PruneOlderThan(double TimeSeconds, double MarginSeconds);

	/** Forgets the keyframes, the last sequence number and epoch and the drawn moment. */
	void Reset();

	bool GetIsEmpty() const { return M_Keyframes.IsEmpty(); }
	int32 GetNumKeyframes() const { return M_Keyframes.Num(); }
	/** @param Index 0 is the oldest keyframe; must be below GetNumKeyframes(). */
	const FRTSMoveKeyframe& GetKeyframe(const int32 Index) const { return M_Keyframes[Index]; }
	/** @return Index of the newest keyframe at or before TimeSeconds; INDEX_NONE when every keyframe is later. */
	int32 FindKeyframeAtOrBefore(const double TimeSeconds) const { return M_Keyframes.FindLastAtOrBefore(TimeSeconds); }
	/** @return Time of the oldest keyframe; zero when empty. */
	double GetFirstTime() const { return M_Keyframes.IsEmpty() ? 0.0 : M_Keyframes[0].TimeSeconds; }
	/** @return Time of the newest keyframe, the moment the prediction ends; zero when empty. */
	double GetLastTime() const { return M_Keyframes.IsEmpty() ? 0.0 : M_Keyframes.Last().TimeSeconds; }

	/** @return Whether a prediction was taken over since construction or Reset: the next two say which. */
	bool GetHasAppliedPrediction() const { return bM_HasSequence; }
	/** @return Sequence number of the last prediction taken over: what a client reports back to the host. */
	uint16 GetLastSequence() const { return M_LastSequence; }
	uint8 GetLastEpoch() const { return M_LastEpoch; }

	/** @return Whether Sequence comes after Than, also across the wrap from 65535 to 0. Equal is not newer. */
	static bool GetIsSequenceNewer(uint16 Sequence, uint16 Than);
	/** @return Whether Epoch comes after Than, also across the wrap from 255 to 0. Equal is not newer. */
	static bool GetIsEpochNewer(uint8 Epoch, uint8 Than);

private:
	void NoteRenderTime(double RenderTime);
	/** @return Applied when the prediction may be taken over, else why not. Changes nothing. */
	ERTSPredictionApplyResult CheckPrediction(const FRTSMovePrediction& Prediction) const;
	/** @return Whether the prediction voids what is held: a teleport, or the first of another epoch. */
	bool GetStartsAfresh(const FRTSMovePrediction& Prediction) const;
	/** Replaces everything from the prediction's first time on by its keyframes and notes its numbers. */
	ERTSPredictionApplyResult StorePrediction(const FRTSMovePrediction& Prediction);
	/** @return Whether the prediction is late for BlendEndTime and would move what is drawn. */
	bool GetNeedsBlend(const FRTSMovePrediction& Prediction, double BlendEndTime) const;
	/** Draws on from what is drawn now to where the prediction is at BlendEndTime, then along the prediction. */
	ERTSPredictionApplyResult BlendIn(const FRTSMovePrediction& Prediction, double BlendEndTime);
	/** @return Whether a correction from CorrectionTime would rewrite the segment drawn at M_RenderTime. */
	bool GetCorrectionRewritesDrawnSegment(double CorrectionTime) const;
	int32 RemoveKeyframesBeforeSegmentOf(double TimeSeconds);

	TRTSKeyframeRing<FRTSMoveKeyframe, Capacity> M_Keyframes;
	// The moment the owner last said it draws at.
	double M_RenderTime = 0.0;
	uint16 M_LastSequence = 0;
	uint8 M_LastEpoch = 0;
	bool bM_HasRenderTime = false;
	// Whether M_LastSequence and M_LastEpoch are those of a prediction taken over.
	bool bM_HasSequence = false;
};
