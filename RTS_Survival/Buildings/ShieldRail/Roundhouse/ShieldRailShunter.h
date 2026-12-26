// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailRoundhouseKit.h"

/** @brief How fast the parts of a roundhouse move. */
struct FShieldRailShunterSpeeds
{
	double TableDegreesPerSecond = 45.0;
	double WagonSpeed = 350.0;
	double DoorSeconds = 1.6;
};

/** @brief A wagon that is not coupled to the train: in a stall, on the turntable, or between the two. */
struct FShieldRailLooseWagon
{
	int32 Stall = INDEX_NONE;
	// Of the track it stands on, and how far out on that.
	double TrackYaw = 0.0;
	double Radius = 0.0;
	double WagonYaw = 0.0;
	bool bIsCoupled = false;
};

/**
 * @brief Moves the turntable, the doors and the wagons of a roundhouse. Out: the table fetches a wagon from its stall and
 * turns it to the exit, the train pulls it on by one wagon length, and so on. Home: the same the other way round. Everything
 * is relative to the building. Plain data, so that tests can drive it.
 */
class FShieldRailShunter
{
public:
	/**
	 * @brief Starts to put a train together.
	 * @param Stalls Of its wagons, from the motor wagon on.
	 * @param ExitYaw The way out, relative to the building.
	 * @param LineOut From the middle of the turntable to the track, in the world.
	 */
	void StartOut(const TArray<int32>& Stalls, double ExitYaw, const FShieldRailTrainLine& LineOut);
	/** Starts to put a train away whose last wagon stands on the turntable. */
	void StartHome(const TArray<int32>& Stalls, double ExitYaw);
	/** The train goes on with the wagons that are coupled; the others are gone. */
	void Abort();

	/** Which way the table lies while there is nothing to do: at the exit where the train comes home. */
	void SetRestYaw(const double Yaw) { M_RestYaw = Yaw; }

	/**
	 * @brief Time passes.
	 * @param RoomAhead How far the train may come out, for something on the track.
	 * @return Whether the work got done just now.
	 */
	bool Advance(
		double Seconds, const FShieldRailShunterSpeeds& Speeds, FShieldRailTrainMotion& InOutTrain,
		double RoomAhead = TNumericLimits<double>::Max());

	bool GetIsWorking() const { return M_Step != EStep::None; }
	bool GetIsGoingOut() const { return bM_IsGoingOut; }
	double GetTableYaw() const { return M_TableYaw; }
	double GetDoorOpenness(const int32 Stall) const { return M_Doors[Stall]; }
	/** @return By their place in the train. */
	const TArray<FShieldRailLooseWagon>& GetWagons() const { return M_Wagons; }

private:
	enum class EStep : uint8
	{
		None,
		// The table turns to a stall, empty on the way out and with the wagon on the way home; the door opens.
		ToStall,
		// The wagon rolls between the stall and the table.
		Roll,
		// The table turns to the exit, with the wagon on the way out.
		ToExit,
		// The train moves by one wagon length.
		TrainMoves
	};

	TArray<FShieldRailLooseWagon> M_Wagons;
	FShieldRailTrainLine M_LineOut;
	double M_Doors[ShieldRailRoundhouseKit::StallCount] = {};
	double M_TableYaw = 180.0;
	double M_ExitYaw = 180.0;
	double M_RestYaw = 180.0;
	double M_Speed = 0.0;
	int32 M_Current = 0;
	EStep M_Step = EStep::None;
	bool bM_IsGoingOut = false;

	void MoveDoors(double Seconds, const FShieldRailShunterSpeeds& Speeds);
	/** Turns the table until its track lies along a direction. @return Whether it does. */
	bool TurnTable(double Seconds, double Speed, double Yaw, FShieldRailLooseWagon* Load);
	bool Roll(double Seconds, double Speed, double Radius, FShieldRailLooseWagon& Wagon);
	void Couple(FShieldRailTrainMotion& InOutTrain);
	/** @return Whether everything is done. */
	bool StartNextStep(FShieldRailTrainMotion& InOutTrain);
	bool MoveTrain(
		double Seconds, const FShieldRailShunterSpeeds& Speeds, double RoomAhead, FShieldRailTrainMotion& InOutTrain) const;
};
