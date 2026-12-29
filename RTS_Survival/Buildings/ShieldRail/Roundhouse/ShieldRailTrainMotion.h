// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailTrainLine.h"

/** Measurements of the wagons; keep them equal to _AssetSource/ShieldRail/build_train.py. All in centimetres. */
namespace ShieldRailTrainKit
{
	constexpr double HalfWagon = 450.0;
	constexpr double HalfWidth = 238.0;
	constexpr double HalfEndWidth = 140.0;
	// Where the ends start to get narrower, from the middle.
	constexpr double StraightHalf = 325.0;
	// From the middle of a wagon to its bogies.
	constexpr double BogieOffset = 270.0;
	// From middle to middle of two coupled wagons.
	constexpr double WagonPitch = 1020.0;
	constexpr int32 LargestWagonCount = 4;

	constexpr double GetTrainLength(const int32 WagonCount)
	{
		return WagonCount <= 0 ? 0.0 : (WagonCount - 1) * WagonPitch + 2.0 * HalfWagon;
	}
}

/** @brief Where a wagon stands: on its two bogies. The ends of a wagon are the same, but wagon one always looks away from the rest. */
struct FShieldRailWagonSeat
{
	FTransform Body;
	// Relative to nothing: in the world, the front one first.
	FTransform Bogies[2];
};

/**
 * @brief How an armoured train moves: a line of track, how far its leading end has come, and its speed. It drives both ways;
 * the wagons keep their order, so that on the way back the last one leads. Plain data, so that tests can drive it.
 */
class FShieldRailTrainMotion
{
public:
	/** Puts the train on a line with its leading end at a distance; behind it has to be room for the wagons. */
	void PutOn(const FShieldRailTrainLine& Line, double FrontDistance, int32 WagonCount);
	/** One more or one less at the back, which has to stand on the line already. */
	void SetWagonCount(int32 WagonCount) { M_WagonCount = WagonCount; }
	int32 GetWagonCount() const { return M_WagonCount; }

	const FShieldRailTrainLine& GetLine() const { return M_Line; }
	double GetFront() const { return M_Front; }
	double GetBack() const { return M_Front - GetLength(); }
	double GetLength() const { return ShieldRailTrainKit::GetTrainLength(M_WagonCount); }
	double GetSpeed() const { return M_Speed; }
	double GetTrackAhead() const { return M_Line.GetLength() - M_Front; }
	bool GetIsMotorLeading() const { return bM_IsMotorLeading; }
	bool GetIsStanding() const { return M_Speed <= 0.0; }

	/** @return Where a new way has to start: at the leading end, or behind the bend it is in. */
	double GetPlanStart() const { return M_Line.GetPlanStart(M_Front); }
	/** Drives on along a new line from GetPlanStart; an empty one stops the train there. */
	void GoOnAlong(const FShieldRailTrainLine& Next);
	/** The line ends as near as the train can stop, but behind the bend of a junction. */
	void StopHere();
	/** The leading wagon stays behind on the turntable, or a new one is there; the others do not move. */
	void DropLeadingWagon();
	/** Changes the leading end. Only while it stands. */
	void Reverse();
	/** @return The train as it is after it drove on to a place on its line and changed its leading end there. */
	FShieldRailTrainMotion GetTurnedAt(double Front) const;

	/**
	 * @brief Drives on.
	 * @param Seconds Time that passes.
	 * @param TopSpeed How fast it may be; zero brakes.
	 * @param RoomAhead How far it may come from here on, for something in the way.
	 */
	void Advance(double Seconds, double TopSpeed, double RoomAhead);
	/** @return How far it still comes when it brakes now. */
	double GetBrakingLength() const;

	/** @param WagonIndex From the motor wagon on. */
	FShieldRailWagonSeat GetSeat(int32 WagonIndex) const;
	/** @return The distance along the line of a wagon's middle. */
	double GetWagonDistance(int32 WagonIndex) const;
	/** Forgets the line that the train has left behind. */
	void ForgetLineBehind();

private:
	FShieldRailTrainLine M_Line;
	double M_Front = 0.0;
	double M_Speed = 0.0;
	int32 M_WagonCount = 0;
	bool bM_IsMotorLeading = true;
};
