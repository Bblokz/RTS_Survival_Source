// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSMoveTimeline.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSTimerPrediction.h"

/** @brief A position as whole steps from the lowest corner of the map box, per axis. */
struct FRTSPackedPosition
{
	uint32 X = 0;
	uint32 Y = 0;
	uint32 Z = 0;
};

/**
 * @brief Turns positions inside a map box into whole steps and back. Set it up once per map with the same box
 * and steps on host and client; the bit counts say how many bits each axis needs on the wire.
 * Max error per axis inside the box: half a step.
 */
struct FRTSWirePositionGrid
{
	static constexpr float DefaultStepCm = 2.f;

	/**
	 * @brief Sets the box positions are packed in.
	 * @param MinCorner Lowest X, Y and Z a unit can have.
	 * @param MaxCorner Highest X, Y and Z a unit can have.
	 * @param StepXYCm Size of one step along X and Y, in cm.
	 * @param StepZCm Size of one step along Z, in cm.
	 * @return False when the box is inside out, a step is not positive, a corner or step is not finite or an axis
	 * needs more than 31 bits; the grid is then left unset.
	 */
	bool Init(const FVector& MinCorner, const FVector& MaxCorner, float StepXYCm = DefaultStepCm,
	          float StepZCm = DefaultStepCm);

	/**
	 * @brief Rounds a position to the nearest step on each axis. A position outside the box lands on the box.
	 * @return False when the position lay outside the box or the grid is unset; OutPacked is still valid.
	 */
	bool Pack(const FVector& Position, FRTSPackedPosition& OutPacked) const;

	/** @return The position the steps stand for; steps past the box are read as the box edge. */
	FVector Unpack(const FRTSPackedPosition& Packed) const;

	/**
	 * @brief The position moved onto the box on every axis it lies outside of: what the far side can know of it.
	 * @param bOutWasOutside Whether an axis was moved. Always false for a grid that was not set up.
	 * @return The position inside the box; the position itself for a grid that was not set up.
	 */
	FVector ClampToBox(const FVector& Position, bool& bOutWasOutside) const;

	/**
	 * @brief The box is the same for every unit, so it must hold every unit kind that is sent through it: size
	 * its height for aircraft, or give aircraft a grid of their own. A unit outside it is drawn on its surface.
	 * @return Lowest corner of the box; zero for a grid that was not set up.
	 */
	FVector GetMinCorner() const { return FVector(M_Min[0], M_Min[1], M_Min[2]); }
	/** @return Highest corner of the box: the last whole step on each axis; zero for a grid that was not set up. */
	FVector GetMaxCorner() const;

	bool GetIsInitialized() const { return bM_IsInitialized; }
	int32 GetBitsX() const { return M_Bits[0]; }
	int32 GetBitsY() const { return M_Bits[1]; }
	int32 GetBitsZ() const { return M_Bits[2]; }
	int32 GetPositionBits() const { return M_Bits[0] + M_Bits[1] + M_Bits[2]; }
	/** @return Largest distance along X or along Y between a position in the box and its round trip, in cm. */
	double GetMaxErrorXYCm() const { return M_Step[0] * 0.5; }
	double GetMaxErrorZCm() const { return M_Step[2] * 0.5; }

private:
	uint32 PackAxis(double Value, int32 Axis, bool& bOutInside) const;
	double UnpackAxis(uint32 Steps, int32 Axis) const;

	// Index 0, 1, 2 is X, Y, Z.
	double M_Min[3] = {0.0, 0.0, 0.0};
	double M_Step[3] = {0.0, 0.0, 0.0};
	// Highest step count on the axis: the far side of the box.
	uint32 M_MaxSteps[3] = {0, 0, 0};
	int32 M_Bits[3] = {0, 0, 0};
	bool bM_IsInitialized = false;
};

/** @brief What packing could not carry: the far side gets the nearest value that fits instead. */
struct FRTSKeyframePackReport
{
	// A position lay outside the wire box and was moved onto it.
	bool bPositionOutsideBox = false;
	// A time was negative, not finite or past the wire range and was moved into it.
	bool bTimeOutOfRange = false;

	bool GetIsExact() const { return not bPositionOutsideBox && not bTimeOutOfRange; }
};

/** @brief One move keyframe as it goes over the wire. */
struct FRTSPackedMoveKeyframe
{
	uint32 TimeMilliseconds = 0;
	FRTSPackedPosition Position;
	uint16 Yaw = 0;
};

/** @brief One timer prediction as it goes over the wire. */
struct FRTSPackedTimerPrediction
{
	uint32 StartMilliseconds = 0;
	uint32 EndMilliseconds = 0;
	uint16 ProgressAtStart = 0;
	bool bIsPaused = false;
};

/**
 * @brief Pure pack and unpack functions for keyframe data. The host keeps the unpacked form of what it sent
 * (RoundTrip*), so the host's copy of a prediction is bit for bit what the client holds.
 */
struct FRTSKeyframeWire
{
	static constexpr int32 TimeBits = 32;
	static constexpr int32 YawBits = 16;
	static constexpr int32 ProgressBits = 16;
	static constexpr int32 SequenceBits = 16;
	static constexpr int32 EpochBits = 8;
	// Sequence number, epoch, teleport flag and the keyframe count (1 to 4).
	static constexpr int32 PredictionHeaderBits = SequenceBits + EpochBits + 1 + 2;
	// Start, end, progress at start and the paused flag.
	static constexpr int32 TimerPredictionBits = TimeBits + TimeBits + ProgressBits + 1;

	// Largest distance between a value and its round trip.
	static constexpr double MaxTimeErrorSeconds = 0.0005;
	static constexpr float MaxYawErrorDegrees = 360.f / 65536.f / 2.f;
	static constexpr float MaxProgressError = 1.f / 65535.f / 2.f;
	// Longest match a time fits in: 2^32 milliseconds, about 49.7 days. Later times read as this.
	static constexpr double MaxTimeSeconds = 4294967.295;

	/** @return Milliseconds since match start, rounded; negative or not finite gives 0, too late the maximum. */
	static uint32 PackTime(double SecondsSinceMatchStart);
	/**
	 * @brief PackTime that says when the time did not fit.
	 * @return False when the time was negative, not finite or past the range; OutMilliseconds is the nearest
	 * time that fits then.
	 */
	static bool PackTimeChecked(double SecondsSinceMatchStart, uint32& OutMilliseconds);
	static double UnpackTime(uint32 Milliseconds);

	/** @return The yaw as 1/65536 of a turn; any angle is accepted, not finite gives 0. */
	static uint16 PackYaw(float YawDegrees);
	/** @return Degrees in (-180, 180]. */
	static float UnpackYaw(uint16 PackedYaw);

	/** @return Progress 0..1 as 0..65535, clamped; not finite gives 0. */
	static uint16 PackProgress(float Progress);
	static float UnpackProgress(uint16 PackedProgress);

	/** @return What did not fit: a position outside the grid's box, a time outside the wire range. */
	static FRTSKeyframePackReport PackKeyframe(const FRTSMoveKeyframe& Keyframe, const FRTSWirePositionGrid& Grid,
	                                           FRTSPackedMoveKeyframe& OutPacked);
	static FRTSMoveKeyframe UnpackKeyframe(const FRTSPackedMoveKeyframe& Packed, const FRTSWirePositionGrid& Grid);
	/**
	 * @param OutReport When given: what did not fit is added to it; flags already set stay set.
	 * @return The keyframe as the receiver will hold it.
	 */
	static FRTSMoveKeyframe RoundTripKeyframe(const FRTSMoveKeyframe& Keyframe, const FRTSWirePositionGrid& Grid,
	                                          FRTSKeyframePackReport* OutReport = nullptr);
	/**
	 * @param OutReport When given: what did not fit in any keyframe is added to it.
	 * @return The prediction as the receiver will hold it, with its sequence number and teleport flag.
	 */
	static FRTSMovePrediction RoundTripPrediction(const FRTSMovePrediction& Prediction,
	                                              const FRTSWirePositionGrid& Grid,
	                                              FRTSKeyframePackReport* OutReport = nullptr);
	/** @return Bits of one keyframe: time, position and yaw. */
	static int32 GetKeyframeBits(const FRTSWirePositionGrid& Grid);
	/** @return Bits of a prediction with this many keyframes: its header and the keyframes. */
	static int32 GetPredictionBits(const FRTSWirePositionGrid& Grid, int32 NumKeyframes);

	static FRTSPackedTimerPrediction PackTimer(const FRTSTimerPrediction& Timer);
	static FRTSTimerPrediction UnpackTimer(const FRTSPackedTimerPrediction& Packed);
};
