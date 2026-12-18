// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief Pure. Which places the client of a move sender may have on its screen, as far as the host knows: a cone
 * around where its camera looks that holds the corners of the screen, and everything close to the camera.
 * The move pass asks it for one thing: when the send budget cannot carry every entry that is owed, a unit the
 * client can see goes before a unit it cannot.
 * Without a view every place counts as watched: a client that told nothing is not served worse than before.
 */
struct FRTSNetMoveWatchRule
{
	// The most square screen the cone is made for: the corner of a 4:3 screen lies further from the middle,
	// measured in angle, than that of any wider one with the same horizontal field of view.
	static constexpr double NarrowestAspect = 4.0 / 3.0;
	// Added to the corner's angle: a unit that enters the screen within the time an entry may wait must
	// already count as watched, and the report of the view is up to a quarter of a second old.
	static constexpr double MarginDegrees = 8.0;

	FVector Location = FVector::ZeroVector;
	FVector Forward = FVector::ForwardVector;
	// Cosine of the angle between Forward and the edge of the cone.
	double CosConeAngle = -1.0;
	double NearDistanceSquared = 0.0;
	bool bHasView = false;

	/**
	 * @param CosHalfFov Cosine of half the camera's horizontal field of view.
	 * @param NearDistanceCm Everything closer to the camera than this counts as watched in any direction.
	 */
	static FRTSNetMoveWatchRule Make(const FVector& ViewLocation, const FVector& ViewForward, const double CosHalfFov,
	                                 const double NearDistanceCm)
	{
		FRTSNetMoveWatchRule Rule;
		Rule.Location = ViewLocation;
		Rule.Forward = ViewForward.GetSafeNormal();
		const double HalfFovRadians = FMath::Acos(FMath::Clamp(CosHalfFov, -1.0, 1.0));
		// A view of half a turn or more has no cone worth testing: everything counts.
		if (Rule.Forward.IsNearlyZero() || HalfFovRadians >= UE_DOUBLE_HALF_PI - 0.01)
		{
			return Rule;
		}
		const double TanHalfWidth = FMath::Tan(HalfFovRadians);
		const double TanHalfHeight = TanHalfWidth / NarrowestAspect;
		const double CornerRadians = FMath::Atan(FMath::Sqrt(TanHalfWidth * TanHalfWidth + TanHalfHeight * TanHalfHeight));
		const double ConeRadians = FMath::Min(CornerRadians + FMath::DegreesToRadians(MarginDegrees), UE_DOUBLE_PI);
		Rule.CosConeAngle = FMath::Cos(ConeRadians);
		Rule.NearDistanceSquared = FMath::Square(FMath::Max(NearDistanceCm, 0.0));
		Rule.bHasView = true;
		return Rule;
	}

	bool GetIsWatched(const FVector& Place) const
	{
		if (not bHasView)
		{
			return true;
		}
		const FVector ToPlace = Place - Location;
		const double DistanceSquared = ToPlace.SizeSquared();
		if (DistanceSquared <= NearDistanceSquared)
		{
			return true;
		}
		// Dot >= cos * distance, without the square root of a normalisation; the distance is not zero here.
		const double Along = FVector::DotProduct(Forward, ToPlace);
		if (CosConeAngle >= 0.0)
		{
			return Along >= 0.0 && Along * Along >= CosConeAngle * CosConeAngle * DistanceSquared;
		}
		return Along >= 0.0 || Along * Along <= CosConeAngle * CosConeAngle * DistanceSquared;
	}
};

/** What one step of a move pass did. */
enum class ERTSNetMovePassStep : uint8
{
	// A batch went out; there may be more to send.
	Sent,
	// The transport took no batch: nothing more goes out in this pass.
	Refused,
	// Nothing is left to send.
	Nothing
};

/**
 * @brief Pure. The order entries go out in when a pass cannot carry all of them (FRTSNetMoveSender).
 * Every unit that is owed an entry and is not sent one waits since the pass that first found it owed. The
 * longest waiting goes first, so no unit is passed over twice while another is served twice, and the time
 * between two entries of a unit stretches by the same amount for all. A unit the client cannot see counts as
 * having waited a grace less: it is served after every watched unit that waits up to that much shorter, and
 * never waits more than that much longer than the longest waiting watched unit.
 * The grace follows the shortage. With a fixed half second a deep shortage, in which watched units wait a
 * second themselves, gave an unseen unit nearly as many entries as a watched one, only half a second later:
 * bytes for what nobody looks at, taken from what the player does look at. So the grace is
 * UnseenGraceWatchedWaits times what the watched units waited in the pass before, never under
 * UnseenGraceSeconds and never over MaxUnseenGraceSeconds. In the model (Tools/Multiplayer/move_schedule_model.py,
 * 360 units at 8 KB/s) a watched unit then gets 2.3 entries for each of an unseen one where the fixed grace
 * gave 1.5, and the watched wait a tenth shorter; an unseen unit is never held back more than two seconds
 * behind the watched ones, so none starves. When the client's view moves onto it it is a watched unit from the
 * next view report on and, having waited longest, the first in line.
 * A unit that waits is decided anew in every pass from where it is then: however long it waited, it is owed
 * one entry of its newest state, so the end of a shortage leaves no backlog to send.
 * Two senders that share a budget (vehicles, soldiers) are served as one line. A batch holds entries of one
 * sender only, so the sender whose turn it is may fill its batch with entries that wait up to
 * MaxJumpAheadSeconds less long than the other sender's next one, and no further: a batch per entry would spend
 * the budget on headers, a batch filled without limit would serve the sender with fewer units several times as
 * often per unit.
 */
struct FRTSNetMoveScheduleRule
{
	// The least grace: in a short shortage (a volley of orders) the unseen units step back this far.
	static constexpr double UnseenGraceSeconds = 0.5;
	static constexpr double UnseenGraceWatchedWaits = 2.0;
	// The most an unseen unit is ever held back behind the watched ones: the bound on how stale it gets.
	static constexpr double MaxUnseenGraceSeconds = 2.0;
	static constexpr double MaxJumpAheadSeconds = 0.1;

	/** @param WatchedWaitSeconds The longest a watched unit had waited when the pass before was made. */
	static double GetUnseenGraceSeconds(const double WatchedWaitSeconds)
	{
		return FMath::Clamp(UnseenGraceWatchedWaits * WatchedWaitSeconds, UnseenGraceSeconds, MaxUnseenGraceSeconds);
	}

	static double GetOrderKeySeconds(const double WaitingSinceSeconds, const bool bIsWatched,
	                                 const double UnseenGraceForPassSeconds)
	{
		return bIsWatched ? WaitingSinceSeconds : WaitingSinceSeconds + UnseenGraceForPassSeconds;
	}
};
