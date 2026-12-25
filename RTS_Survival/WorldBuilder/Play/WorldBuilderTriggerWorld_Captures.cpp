// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "EngineUtils.h"
#include "RTS_Survival/CaptureMechanic/CaptureActor/CaptureActor.h"
#include "RTS_Survival/Environment/LookoutTower/LookoutTowerCaptureActor.h"
#include "RTS_Survival/Environment/OreHeapStation/OreHeapStation.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "WorldBuilderMissionSubsystem.h"

// Bunkers, guns, towers and stations that squads capture. They are found once, at the start: most are gone afterwards.

namespace WorldBuilderCapturesPrivate
{
	constexpr double ReplacementRadiusCm = 600.0;
	// The working bunker or gun is there at once or after it has loaded.
	constexpr double LongestLoadSeconds = 5.0;

	FWorldBuilderCaptureSight LookAt(const ACaptureActor* const Point)
	{
		FWorldBuilderCaptureSight Sight;
		if (not IsValid(Point))
		{
			return Sight;
		}
		Sight.CapturingPlayer = Point->GetCapturingPlayer(Sight.SecondsLeft);
		const ALookoutTowerCaptureActor* const Tower = Cast<ALookoutTowerCaptureActor>(Point);
		const AOreHeapStation* const Station = Cast<AOreHeapStation>(Point);
		Sight.bSaysHolder = Tower || Station;
		Sight.bIsUntaken = not Point->GetWasCaptured();
		Sight.HoldingPlayer = Tower ? Tower->GetHoldingPlayer() : Station ? Station->GetHoldingPlayer() : INDEX_NONE;
		return Sight;
	}

	/** @return What has come to the place of a capture point since it was captured, or null. */
	AActor* FindReplacement(const UWorld& World, const FVector2D& Place, const int32 Player, const double SinceSeconds)
	{
		for (TActorIterator<AActor> Each(&World); Each; ++Each)
		{
			const bool bIsNew = Each->GetGameTimeSinceCreation() <= SinceSeconds && not Each->GetParentActor();
			const bool bIsNear = bIsNew && FVector2D::Distance(FVector2D(Each->GetActorLocation()), Place) <= ReplacementRadiusCm;
			if (bIsNear && not Each->IsA<ASquadController>() && not Each->IsA<ASquadUnit>()
				&& FRTSPlayers::GetOwningPlayerOfActor(*Each) == Player)
			{
				return *Each;
			}
		}
		return nullptr;
	}
}

void FWorldBuilderTriggerWorld::RememberCapturePoints()
{
	bool bAsksForThem = false;
	for (FWorldBuilderTrigger Trigger : M_Mission.M_Document->Mission.Triggers)
	{
		Trigger.ForEachStatement([&bAsksForThem](const FWorldBuilderStatement& Statement)
		{
			bAsksForThem |= Statement.Kind == EWorldBuilderStatementKind::CaptureTaken
				|| Statement.Kind == EWorldBuilderStatementKind::CaptureIsHeld;
		});
	}
	for (TActorIterator<ACaptureActor> Point(M_Mission.GetWorld()); bAsksForThem && Point; ++Point)
	{
		FCapturePoint& Added = M_CapturePoints.AddDefaulted_GetRef();
		Added.Actor = *Point;
		Added.Place = FVector2D(Point->GetActorLocation());
	}
	M_CapturesSeenSeconds = M_Mission.GetWorld()->GetTimeSeconds();
}

void FWorldBuilderTriggerWorld::AdvanceCapturePoints()
{
	const double Now = M_Mission.GetWorld()->GetTimeSeconds();
	const float PassedSeconds = static_cast<float>(Now - M_CapturesSeenSeconds);
	M_CapturesSeenSeconds = Now;
	for (FCapturePoint& Point : M_CapturePoints)
	{
		const int32 Player = Point.Watch.Look(WorldBuilderCapturesPrivate::LookAt(Point.Actor.Get()), PassedSeconds);
		if (Player != INDEX_NONE)
		{
			// It may have happened right after the last look.
			Point.CapturedSeconds = Now - PassedSeconds;
			M_Captures.Add({Point.Place, Player});
			Report(FString::Printf(TEXT("player %d has captured something at (%.0f, %.0f)"), Player, Point.Place.X, Point.Place.Y));
		}
		FindReplacementOf(Point, Now);
	}
}

void FWorldBuilderTriggerWorld::FindReplacementOf(FCapturePoint& Point, const double Now) const
{
	using namespace WorldBuilderCapturesPrivate;
	const bool bStands = Point.Actor.IsValid() && LookAt(Point.Actor.Get()).bSaysHolder;
	const double SinceSeconds = Now - Point.CapturedSeconds;
	if (Point.Watch.GetHolder() == INDEX_NONE || bStands || Point.bHasReplacement || SinceSeconds > LongestLoadSeconds)
	{
		return;
	}
	Point.Replacement = FindReplacement(*M_Mission.GetWorld(), Point.Place, Point.Watch.GetHolder(), SinceSeconds);
	Point.bHasReplacement = Point.Replacement.IsValid();
}

bool FWorldBuilderTriggerWorld::GetIsHeldBy(const FCapturePoint& Point, const TArray<uint8>& Players)
{
	const int32 Holder = Point.Watch.GetHolder();
	const bool bIsTheirs = Holder != INDEX_NONE && Players.Contains(static_cast<uint8>(Holder));
	const ACaptureActor* const Actor = Point.Actor.Get();
	if (not bIsTheirs || WorldBuilderCapturesPrivate::LookAt(Actor).bSaysHolder)
	{
		return bIsTheirs;
	}
	// When nothing was found in its place, nobody can tell whether it was lost again.
	return not Point.bHasReplacement || RTSFunctionLibrary::RTSIsValid(Point.Replacement.Get());
}

int32 FWorldBuilderTriggerWorld::CountCaptures(const int32 PointKey, const EWorldBuilderTriggerSide Side) const
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	const TArray<uint8> Players = ListPlayers(Side);
	int32 Count = 0;
	for (const FCapture& Capture : M_Captures)
	{
		Count += Region && Players.Contains(static_cast<uint8>(Capture.Player)) && Region->GetContains(Capture.Place) ? 1 : 0;
	}
	return Count;
}

TOptional<FVector2D> FWorldBuilderTriggerWorld::FindLastCapture(const int32 PointKey, const EWorldBuilderTriggerSide Side) const
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	const TArray<uint8> Players = ListPlayers(Side);
	const int32 Last = M_Captures.FindLastByPredicate([Region, &Players](const FCapture& Capture)
	{
		return Region && Players.Contains(static_cast<uint8>(Capture.Player)) && Region->GetContains(Capture.Place);
	});
	return Last == INDEX_NONE ? TOptional<FVector2D>() : TOptional<FVector2D>(M_Captures[Last].Place);
}

bool FWorldBuilderTriggerWorld::GetHoldsCapture(const int32 PointKey, const EWorldBuilderTriggerSide Side) const
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	const TArray<uint8> Players = ListPlayers(Side);
	return Region && M_CapturePoints.ContainsByPredicate([Region, &Players](const FCapturePoint& Point)
	{
		return Region->GetContains(Point.Place) && GetIsHeldBy(Point, Players);
	});
}
