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
	// The unit is not where the receiver last drew it by movement (it entered vision, it was teleported): the
	// receiver forgets what it held instead of interpolating towards the first keyframe.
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
	// Not newer than the last prediction taken over (it arrived late or twice): nothing changed.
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
	static constexpr int32 Capacity = 16;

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
	 * @brief Takes over a whole prediction: replaces everything from its first keyframe's time on. What was drawn
	 * at RenderTime stays as drawn: a correction for a later moment bends the path from there, it does not move
	 * the unit under the viewer. A teleport prediction replaces everything.
	 * @param Prediction Checked as a whole first; a refused or stale prediction changes nothing.
	 * @param RenderTime The moment the receiver draws at now. The host's own copy passes the time of sending.
	 * @return Whether it was taken over, ignored as stale or refused.
	 */
	ERTSPredictionApplyResult ApplyPrediction(const FRTSMovePrediction& Prediction, double RenderTime);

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

	/** Forgets the keyframes, the last sequence number and the drawn moment. */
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

	/** @return Whether Sequence comes after Than, also across the wrap from 65535 to 0. Equal is not newer. */
	static bool GetIsSequenceNewer(uint16 Sequence, uint16 Than);

private:
	void NoteRenderTime(double RenderTime);
	/** @return Whether a correction from CorrectionTime would rewrite the segment drawn at M_RenderTime. */
	bool GetCorrectionRewritesDrawnSegment(double CorrectionTime) const;
	int32 RemoveKeyframesBeforeSegmentOf(double TimeSeconds);

	TRTSKeyframeRing<FRTSMoveKeyframe, Capacity> M_Keyframes;
	// The latest moment the owner said it draws at.
	double M_RenderTime = 0.0;
	uint16 M_LastSequence = 0;
	bool bM_HasRenderTime = false;
	bool bM_HasSequence = false;
};
