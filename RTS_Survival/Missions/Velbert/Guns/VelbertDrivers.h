// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"

class AActor;
class AVelbertDirector;
struct FVelbertFighterNumbers;

enum class EVelbertDriverPhase : uint8
{
	// Not asked for yet.
	Waiting,
	Loading,
	Living,
	Dead,
	// Could not be made, or was taken off the map.
	Gone
};

/** One unit of Shield that drives a road and then stands at a post: a howitzer, an ammunition truck or an escort. */
struct FVelbertDriver
{
	FEnemyPlacementUnit Kind;
	TWeakObjectPtr<AActor> Unit;
	// Tells the answer of the spawner whom it belongs to, also after others were removed.
	int32 Id = INDEX_NONE;
	EVelbertDriverPhase Phase = EVelbertDriverPhase::Waiting;
	// A howitzer or a truck; the others are escort.
	bool bIsMain = false;

	// Where it appears.
	FVector Start = FVector::ZeroVector;
	double StartYaw = 0.0;

	TArray<FVector> Way;
	int32 NextPoint = 0;
	// Numbers of the points of the way where the lane of a pad begins or ends.
	TArray<int32> Mouths;
	// The pad it left last.
	FVector OldPost = FVector::ZeroVector;
	// Farthest from the middle of a lane on this drive; -1 = it was in none.
	double WorstLaneCm = -1.0;
	FVector Post = FVector::ZeroVector;
	double PostYaw = 0.0;
	bool bIsOnRoad = false;
	// Since this drive began and the unit was on the map.
	float RoadSeconds = 0.f;

	float UntilOrder = 0.f;
	bool bNeedsOrder = false;
	// Until its first order it waits, so that a convoy does not start as one block.
	bool bHasStarted = false;
	// Orders at the post that did not bring it into place.
	int32 PostTries = 0;

	double NearestCm = TNumericLimits<double>::Max();
	float SecondsWithoutProgress = 0.f;
	int32 StuckOrders = 0;

	bool GetIsLiving() const { return Phase == EVelbertDriverPhase::Living; }
	bool GetIsComing() const { return Phase == EVelbertDriverPhase::Waiting || Phase == EVelbertDriverPhase::Loading; }
};

/** @brief Driving and standing of the units above. No list is kept here; the parts own their drivers. */
namespace VelbertDrivers
{
	/** @brief The spawner answered. A unit that nobody waits for any more is taken off the map again. */
	void TakeArrived(FVelbertDriver* Driver, AActor* Unit);
	/** @return True when it was alive at the last look and is dead now. */
	bool NoticeDeath(FVelbertDriver& Driver);
	/** @brief Takes the unit off the map without a death. */
	void Remove(FVelbertDriver& Driver);
	/** @brief Deals more damage than any unit has health; the next look finds it dead. */
	void Kill(const FVelbertDriver& Driver);

	/**
	 * @brief Adds a road behind the one it may still drive.
	 * @param DelaySeconds Pause before it starts, so that a convoy does not start as one block.
	 */
	void SendOn(FVelbertDriver& Driver, const TArray<FVector>& Way, const FVector& Post, double PostYaw, float DelaySeconds);
	/** @brief The same for a howitzer: out through the lane of the pad it stands on, and in through the lane of the new one. */
	void SendThroughLanes(FVelbertDriver& Driver, const TArray<FVector>& Way, const FVector& Post, double PostYaw, float DelaySeconds,
	                      double LaneCm);
	/** @brief Orders, arrival and what to do when it is stuck. */
	void StepRoad(FVelbertDriver& Driver, float Seconds, const FVelbertFighterNumbers& Numbers);
	/** @brief Keeps an idle unit at its post and turned to its yaw. */
	void StepPost(FVelbertDriver& Driver, float Seconds, const FVelbertFighterNumbers& Numbers);
	void TurnTo(FVelbertDriver& Driver, double Yaw);

	/**
	 * @brief Puts a late vehicle at its post when the player sees neither the vehicle nor the post.
	 * @return False when it is seen, the post is taken or it is a crew with a gun; it keeps driving then.
	 */
	bool TryPutAtPost(const AVelbertDirector& Director, FVelbertDriver& Driver);

	FVector GetPlace(const FVelbertDriver& Driver);
	/** @brief Turrets aim but never shoot. Call it every step: a crew gets its gun later than its soldiers. */
	void HoldFire(const FVelbertDriver& Driver);
}
