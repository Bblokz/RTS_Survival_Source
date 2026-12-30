// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailTrainMotion.h"

struct FShieldRailMover;
struct FShieldRailTrainPresence;

enum class EShieldRailSupplyStage : uint8
{
	// Out of sight, past the edge of the map.
	Waiting,
	Arriving,
	Unloading,
	Leaving
};

enum class EShieldRailSupplyEvent : uint8
{
	None,
	SetOff,
	Docked,
	// The goods are in.
	Delivered,
	Gone
};

/** @brief What the train may do now. */
struct FShieldRailSupplyLeave
{
	bool bCanSetOff = true;
	// The building stands and has supply.
	bool bCanUnload = true;
	// The building is gone, or sold: turn back.
	bool bMustLeave = false;
	double RoomAhead = UE_DOUBLE_BIG_NUMBER;
};

struct FShieldRailSupplyTimes
{
	double WaitSeconds = 120.0;
	double UnloadSeconds = 12.0;
	double TopSpeed = 700.0;
};

/**
 * @brief The round of a supply train: it comes out of its tunnel, drives to the building, unloads and backs out again. Plain data,
 * so that tests can drive it. Distances run along the line towards the building, whichever way the train goes.
 */
class FShieldRailSupplyRun
{
public:
	// The line starts this far before the track does, so that the whole train is out of sight there.
	static constexpr double LengthBeforeTrack = 5000.0;
	static constexpr int32 WagonCount = 4;

	/** @param Track From the end in the tunnel to where the front of the train stops. */
	void SetTrack(const TArray<FVector>& Track);
	bool GetHasTrack() const { return M_Line.GetLength() > LengthBeforeTrack; }
	/** Counts a part of the wait as done already. */
	void SkipWait(const double Seconds) { M_StageSeconds += Seconds; }

	EShieldRailSupplyEvent Advance(double Seconds, const FShieldRailSupplyLeave& Leave, const FShieldRailSupplyTimes& Times);

	EShieldRailSupplyStage GetStage() const { return M_Stage; }
	bool GetIsOut() const { return M_Stage != EShieldRailSupplyStage::Waiting; }
	const FShieldRailTrainMotion& GetMotion() const { return M_Motion; }
	/** @return How far the train reaches, from its lower to its higher end. */
	FVector2D GetSpan() const;
	/** @return How far it can go on before a part of the line; unset when that is behind or under it. */
	TOptional<double> GetRoomTo(const FVector2D& Part) const;
	bool GetHasPassed(const FVector2D& Part) const;
	/** @return Whether a wagon is out of the tunnel far enough to be seen. */
	bool GetIsWagonShown(int32 WagonIndex) const;
	const FShieldRailTrainLine& GetLine() const { return M_Line; }

private:
	FShieldRailTrainLine M_Line;
	FShieldRailTrainMotion M_Motion;
	EShieldRailSupplyStage M_Stage = EShieldRailSupplyStage::Waiting;
	double M_StageSeconds = 0.0;

	bool GetIsLeaving() const { return M_Stage == EShieldRailSupplyStage::Leaving; }
	void SetStage(EShieldRailSupplyStage Stage);
	EShieldRailSupplyEvent Wait(const FShieldRailSupplyLeave& Leave, const FShieldRailSupplyTimes& Times);
	EShieldRailSupplyEvent Arrive(double Seconds, const FShieldRailSupplyLeave& Leave, const FShieldRailSupplyTimes& Times);
	EShieldRailSupplyEvent Unload(const FShieldRailSupplyLeave& Leave, const FShieldRailSupplyTimes& Times);
	EShieldRailSupplyEvent DriveOut(double Seconds, const FShieldRailSupplyLeave& Leave, const FShieldRailSupplyTimes& Times);
};

/** Where the supply track crosses other track: who has the crossing first keeps the others off. */
namespace ShieldRailSupplyCrossing
{
	// From the middle of a car to the crossing: half the car, half the width of the train and a hand.
	constexpr double ClearOfCrossing = 760.0;
	// A car that is parked stands at least 700 from a junction.
	constexpr double ParkedClear = 690.0;

	/** @return Whether a car stands on the crossing, or is so near that it cannot stop before it any more. */
	bool GetIsTakenBy(const FShieldRailMover& Car, const FVector2D& Crossing, double Speed);
	// The armoured train, from its front to the crossing: it brakes from full speed within this.
	constexpr double RoomForArmouredTrain = 1800.0;
	/** @return How far the armoured train can come before a crossing; zero while it stands on it, unset when it does not go there. */
	TOptional<double> GetTrainRoom(const FShieldRailTrainPresence& Train, const FVector2D& Crossing);
	/** @return Whether a car has to brake now for a crossing that the supply train has. */
	bool GetMustHold(const FShieldRailMover& Car, const FVector2D& Crossing, double Speed);
}
