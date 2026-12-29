// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailTrainMotion.h"

/** What a train was told to do. */
enum class EShieldRailTrainOrder : uint8
{
	Stand,
	// Round the loop; up and down on what is left while it is cut.
	Patrol,
	GoTo,
	// Back into the roundhouse, last wagon first.
	Home
};

/** Why an order cannot be followed. */
enum class EShieldRailTrainFault : uint8
{
	None,
	NoRoundhouse,
	NotBuilt,
	// The loop is not complete: something is not built yet, or it is cut.
	LoopNotBuilt,
	LoopIsCut,
	LoopTooShort,
	NoWay,
	// The crane has not laid the track of the roundhouse yet, or all of it is cut.
	NoExit,
	BaseLost,
	// A wagon stands on cut track.
	StuckOnCut
};

/** @brief One way into a roundhouse: from its track to where the last wagon stands on the turntable. */
struct FShieldRailTrainHome
{
	int32 TrackId = INDEX_NONE;
	FShieldRailSpot InnerEnd;
	// Of the turntable.
	FVector TableCentre = FVector::ZeroVector;
	int32 ExitIndex = INDEX_NONE;
};

/**
 * @brief Decides where a train drives: makes its line longer on a patrol, turns it back where the track ends, and finds the way
 * home. The wagons keep their order, so the train comes home with its last wagon first. Plain data, so that tests can drive it.
 */
class FShieldRailTrainPilot
{
public:
	void Order(EShieldRailTrainOrder Order, const FVector2D& Goal = FVector2D::ZeroVector);
	EShieldRailTrainOrder GetOrder() const { return M_Order; }
	/** Something stays in the way: it stops, and the other end leads. */
	void TurnBack();
	/** @return Whether the last order is done: it stands at the goal, or with its last wagon on the turntable. */
	bool GetIsDone() const { return bM_IsDone; }
	/** @return Whether the track under it is cut, so that it cannot move. */
	bool GetIsStuck() const { return bM_IsStuck; }
	/** @return Why it stands although it has an order. */
	EShieldRailTrainFault GetFault() const { return M_Fault; }
	/** @return Whether the loop is closed, for a patrol that goes round. */
	bool GetIsLapClosed() const { return bM_IsLapClosed; }
	/** @return Which exit it comes home by. */
	int32 GetHomeExit() const { return M_HomeExit; }

	/**
	 * @brief Drives a train on.
	 * @param Network The track.
	 * @param Revision Of the track; a new one makes it look for a new way.
	 * @param Homes The ways into its roundhouse that are laid.
	 * @param Seconds Time that passes.
	 * @param RoomAhead How far it may come, for something in the way.
	 * @param InOutMotion The train.
	 */
	void Drive(
		const FShieldRailNetwork& Network, int32 Revision, const TArray<FShieldRailTrainHome>& Homes, double Seconds,
		double RoomAhead, FShieldRailTrainMotion& InOutMotion);

	/** @brief Whether a patrol can go round. @return None, or why not; it then drives up and down. */
	static EShieldRailTrainFault CheckLoop(
		const FShieldRailNetwork& Network, const FVector2D& Near, int32 WagonCount);

	/** @return The way out over an exit and as far round the loop as the track goes; from the middle of the turntable. */
	static FShieldRailTrainLine MakeWayOut(const FShieldRailNetwork& Network, const FShieldRailTrainHome& Home);

	/** @return How much track a train finds beyond the best exit of a roundhouse; endless where it can go round. */
	static double GetRoomOutside(const FShieldRailNetwork& Network, const FShieldRailRegion& Region);
	/** @return Whether the longest train gets clear of its exit; else it could only drive back in. */
	static bool GetHasWayOut(const FShieldRailNetwork& Network, const FShieldRailRegion& Region);

private:
	EShieldRailTrainOrder M_Order = EShieldRailTrainOrder::Stand;
	EShieldRailTrainFault M_Fault = EShieldRailTrainFault::None;
	FVector2D M_Goal = FVector2D::ZeroVector;
	int32 M_Revision = INDEX_NONE;
	int32 M_HomeExit = INDEX_NONE;
	double M_TurnSeconds = 0.0;
	double M_LapLength = 0.0;
	bool bM_HasToPlan = false;
	// Brakes, and then the other end leads.
	bool bM_HasToReverse = false;
	bool bM_IsDone = true;
	bool bM_IsStuck = false;
	bool bM_IsLapClosed = false;
	// The line ends on the turntable.
	bool bM_IsLastRun = false;

	void Plan(const FShieldRailNetwork& Network, const TArray<FShieldRailTrainHome>& Homes, FShieldRailTrainMotion& Motion);
	void PlanPatrol(const FShieldRailNetwork& Network, const TArray<FShieldRailTrainHome>& Homes, FShieldRailTrainMotion& Motion);
	void PlanGoTo(const FShieldRailNetwork& Network, const TArray<FShieldRailTrainHome>& Homes, FShieldRailTrainMotion& Motion);
	void PlanHome(const FShieldRailNetwork& Network, const TArray<FShieldRailTrainHome>& Homes, FShieldRailTrainMotion& Motion);
	/** Not straight in: looks where the train has to change its leading end, once or more, to come in last wagon first. */
	void PlanHomePastSwitch(
		const FShieldRailNetwork& Network, const TArray<FShieldRailTrainHome>& Homes, FShieldRailTrainMotion& Motion);
	void OnLineEnds(double Seconds, FShieldRailTrainMotion& Motion);
	void Refuse(EShieldRailTrainFault Fault, FShieldRailTrainMotion& Motion);
};
