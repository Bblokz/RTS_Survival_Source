// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailMeetings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailNetwork.h"
#include "ShieldRailTrainMotion.h"

/** @brief A single car as the train sees it: how it goes on, and which way it points. */
struct FShieldRailCarOnTrack
{
	FShieldRailMover Mover;
	FVector2D Forward = FVector2D(1.0, 0.0);
};

/** @brief The armoured train as the single cars see it: the track it covers and where it is going to be. */
struct FShieldRailTrainPresence
{
	// From the back end of the train on: first what it covers, then the way it still goes.
	FShieldRailWay Way;
	double Length = 0.0;
	double Speed = 300.0;

	bool GetIsThere() const { return Length > 0.0 && Way.Points.Num() > 1; }
	/** @param bDrives Without it the way ends at the front. */
	static FShieldRailTrainPresence Make(const FShieldRailTrainMotion& Motion, bool bDrives);
	/** @return The train as a car that is long behind its front. */
	FShieldRailMover MakeMover() const;
};

/** How a car and the train come together. */
enum class EShieldRailTrainMeeting : uint8
{
	None,
	// The car comes up to the side or the back of the train: it only has to wait.
	CarRunsIntoTrain,
	// The front of the train comes to the car, or the car to the front.
	InFrontOfTrain
};

enum class EShieldRailWayGivingStep : uint8
{
	// As it does now; also when there is nothing better, and then the train waits.
	GoOn,
	// Its place is off the way of the train, what it drives to is not.
	Hold,
	// To its goal, on a way that does not meet the train.
	ToGoal,
	// Out of the way of the train; its goal has to wait.
	MakeWay
};

/** @brief What a car does about the train. */
struct FShieldRailWayGiving
{
	EShieldRailWayGivingStep Step = EShieldRailWayGivingStep::GoOn;
	// Only for MakeWay.
	FShieldRailWay Way;
};

/** @brief What a car has to know to make way. */
struct FShieldRailWayGivingQuery
{
	FShieldRailCarOnTrack Car;
	// The same car on a way to its goal over the closed track; not driving when there is none, or when it is there.
	FShieldRailMover Onward;
	bool bIsMakingWay = false;
	// The place where it waits can be its goal; then there is nowhere to go on to.
	bool bIsAtGoal = false;
	// Where others stand or are going to wait.
	TArray<FVector> Taken;
};

/**
 * The armoured train goes first. Whatever it would run into waits before the train's way, takes another way, waits on other
 * track, or drives on in front of it. The train brakes for a car that is still in its way, and never drives through one. Plain
 * functions, so that tests can drive cars and a train without a world.
 */
namespace ShieldRailTrainRightOfWay
{
	/** @return How a car meets the train when both go on as they do now. */
	EShieldRailTrainMeeting FindMeeting(const FShieldRailCarOnTrack& Car, const FShieldRailTrainPresence& Train);
	/** @return How far the train may come before it has to stand, for the cars on its way. */
	double GetRoomAhead(const FShieldRailTrainPresence& Train, const TArray<FShieldRailCarOnTrack>& Cars);
	/** @return Whether a car that drives has to stop now, because the train is right in front of it. */
	bool GetMustHold(const FShieldRailMover& Car, const FShieldRailTrainPresence& Train);
	/** @return Whether the way of a car is free of the train where that is now. */
	bool GetIsWayOpen(const FShieldRailMover& Car, const FShieldRailTrainPresence& Train);
	/**
	 * @brief Copies the track with the part under the train closed, so that no car plans a way through it.
	 * @param Network The track.
	 * @param Train The train.
	 * @param Cars Where cars stand; the piece of track under one stays open, so that it can leave.
	 */
	FShieldRailNetwork CloseTrackUnder(
		const FShieldRailNetwork& Network, const FShieldRailTrainPresence& Train, const TArray<FVector>& Cars);
	/**
	 * @brief Decides what a car does about the train.
	 * @param ClosedNetwork The track with the part under the train closed.
	 * @param Query The car.
	 * @param Train The train.
	 */
	FShieldRailWayGiving Decide(
		const FShieldRailNetwork& ClosedNetwork, const FShieldRailWayGivingQuery& Query, const FShieldRailTrainPresence& Train);
	/**
	 * @brief Finds a way for a car to drive on in front of the train, for when it can go nowhere else.
	 * @param Network With the track under the train closed.
	 * @param Car The car.
	 * @param Train The train.
	 * @param OutWay The way.
	 * @return False when it cannot get farther away than it is.
	 */
	bool FindWayAhead(
		const FShieldRailNetwork& Network, const FShieldRailMover& Car, const FShieldRailTrainPresence& Train,
		FShieldRailWay& OutWay);
}
