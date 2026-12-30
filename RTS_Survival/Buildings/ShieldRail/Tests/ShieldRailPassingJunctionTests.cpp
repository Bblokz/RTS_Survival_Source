// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailMeetings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPassing.h"
#include "ShieldRailTestHelpers.h"

/** A passing bay beside a line where another track branches off: it goes straight over that branch. */
namespace ShieldRailPassingJunctionTests
{
	constexpr double LineLength = 20000.0;
	constexpr double Middle = LineLength * 0.5;
	constexpr double BranchLength = 7000.0;

	/** @return A line along X with a branch in its middle, which leaves it at this angle to the side of positive Y. */
	FShieldRailNetwork MakeY(const double Degrees)
	{
		FShieldRailNetwork Network;
		const int32 LineId = ShieldRailTestHelpers::AddStraight(
			Network, FVector2D(0.0, 0.0), FVector2D(LineLength, 0.0));
		const FVector2D Node(Middle, 0.0);
		ShieldRailTestHelpers::AddStraight(
			Network, Node, Node + ShieldRailMath::GetDirection(FMath::DegreesToRadians(Degrees)) * BranchLength,
			FShieldRailJoin::MakeTrack(LineId, Middle));
		return Network;
	}

	FVector2D GetBranchPoint(const double Degrees, const double Along)
	{
		return FVector2D(Middle, 0.0) + ShieldRailMath::GetDirection(FMath::DegreesToRadians(Degrees)) * Along;
	}

	FShieldRailTrackPlan PlanAt(
		const FShieldRailNetwork& Network, const FVector2D& Point,
		const EShieldRailPassingKind Kind = EShieldRailPassingKind::Bay)
	{
		FShieldRailPassingRequest Request;
		Request.Kind = Kind;
		Request.Point = Point;
		return ShieldRailPassing::Plan(Network, Request, FShieldRailTerrain());
	}

	int32 FindPlainCrossing(const FShieldRailNetwork& Network)
	{
		const FShieldRailNode* Node = Network.GetNodes().FindByPredicate([&Network](const FShieldRailNode& Candidate)
		{
			return Network.GetIsPlainCrossing(Network.GetEndsAtNode(Candidate.Id));
		});
		return Node == nullptr ? INDEX_NONE : Node->Id;
	}

	bool FindWay(
		const FShieldRailNetwork& Network, const FVector2D& From, const FVector2D& To, FShieldRailWay& OutWay)
	{
		return ShieldRailTravel::FindRoute(
			Network, ShieldRailTravel::FindNearestSpot(Network, From), ShieldRailTravel::FindNearestSpot(Network, To),
			OutWay);
	}

	double GetLargestGap(const FShieldRailWay& First, const FShieldRailWay& Second)
	{
		double Largest = 0.0;
		for (const FVector& Point : First.Points)
		{
			Largest = FMath::Max(Largest, Second.GetGapTo(Point, 0.0));
		}
		return Largest;
	}

	/** @return Pairs of sleepers whose middles are nearly on one spot. */
	int32 CountDoubleSleepers(const TArray<FShieldRailPiece>& Pieces)
	{
		constexpr double SameSpot = 50.0;
		const TArray<FShieldRailPiece> Sleepers = Pieces.FilterByPredicate(
			[](const FShieldRailPiece& Piece) { return ShieldRailTestHelpers::GetIsSleeper(Piece); });
		int32 Count = 0;
		for (int32 First = 0; First < Sleepers.Num(); ++First)
		{
			for (int32 Second = First + 1; Second < Sleepers.Num(); ++Second)
			{
				Count += FVector::Dist2D(Sleepers[First].GetLocation(), Sleepers[Second].GetLocation()) < SameSpot ? 1 : 0;
			}
		}
		return Count;
	}

	/** With -RailLayoutCsv=<folder>: writes the pieces, to draw the plan of a junction without the graphics card. */
	void WriteLayout(const TArray<FShieldRailPiece>& Pieces, const FString& Name)
	{
		FString Folder;
		if (not FParse::Value(FCommandLine::Get(), TEXT("RailLayoutCsv="), Folder))
		{
			return;
		}
		TArray<FString> Lines = {TEXT("type,bent,x,y,yaw,endx,endy,tx,ty,ex,ey")};
		for (const FShieldRailPiece& Piece : Pieces)
		{
			const FVector Place = Piece.bIsBent ? Piece.Start : Piece.Transform.GetLocation();
			Lines.Add(FString::Printf(
				TEXT("%d,%d,%.1f,%.1f,%.2f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f"), static_cast<int32>(Piece.Type), Piece.bIsBent ? 1 : 0,
				Place.X, Place.Y, Piece.Transform.Rotator().Yaw, Piece.End.X, Piece.End.Y, Piece.StartTangent.X,
				Piece.StartTangent.Y, Piece.EndTangent.X, Piece.EndTangent.Y));
		}
		FFileHelper::SaveStringArrayToFile(Lines, *(Folder / Name + TEXT(".csv")));
	}

	int32 CountFrogsNear(const TArray<FShieldRailPiece>& Pieces, const FVector& Place, const double Reach)
	{
		return ShieldRailTestHelpers::CountFrogs(Pieces.FilterByPredicate([&Place, Reach](const FShieldRailPiece& Piece)
		{
			return FVector::Dist2D(Piece.GetLocation(), Place) < Reach;
		}));
	}

	FShieldRailMover MakeMover(const FShieldRailNetwork& Network, const FVector2D& From, const FVector2D& To)
	{
		FShieldRailMover Mover;
		Mover.bIsDriving = FindWay(Network, From, To, Mover.Way);
		Mover.Location = Mover.Way.GetLocation(0.0);
		return Mover;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailPassingOverBranchTest, "RTS.ShieldRail.Passing.OverBranch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailPassingOverBranchTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailPassingJunctionTests;
	const FVector2D Left(1500.0, 0.0);
	const FVector2D Right(LineLength - 1500.0, 0.0);
	for (const double Degrees : {40.0, 60.0, 75.0, 90.0, 105.0, 120.0, 140.0})
	{
		const FString Name = FString::Printf(TEXT("Branch at %.0f degrees"), Degrees);
		const FShieldRailNetwork Y = MakeY(Degrees);
		FShieldRailTrackPlan Plan = PlanAt(Y, FVector2D(Middle, 300.0));
		if (not TestTrue(FString::Printf(TEXT("%s: the bay fits, refusal %d"), *Name, static_cast<int32>(Plan.Refusal)),
		                 Plan.GetIsAllowed()))
		{
			continue;
		}
		Plan.Network.SetTrackBuilt(Plan.TrackId, true);
		const FShieldRailNetwork& Network = Plan.Network;
		const int32 CrossingId = FindPlainCrossing(Network);
		TestTrue(Name + TEXT(": it lies on the side of the mouse"), Plan.Curve.GetPoint(Plan.Curve.GetLength() * 0.5).Y > 300.0);
		if (not TestTrue(Name + TEXT(": it goes over the branch"), CrossingId != INDEX_NONE))
		{
			continue;
		}
		const FVector Crossing = Network.FindNode(CrossingId)->Location;
		AddInfo(FString::Printf(TEXT("%s: bay from %.0f to %.0f, crossing at %.0f"), *Name, Plan.Curve.GetPoint(0.0).X - Middle,
		                        Plan.Curve.GetPoint(Plan.Curve.GetLength()).X - Middle, Crossing.X - Middle));
		TestFalse(Name + TEXT(": all junctions fit"), ShieldRailTestHelpers::GetHasBadJunction(Network));

		const TArray<FShieldRailPiece> Before = ShieldRailLayout::MakeLayout(Y);
		const TArray<FShieldRailPiece> After = ShieldRailLayout::MakeLayout(Network);
		WriteLayout(After, FString::Printf(TEXT("over_branch_%.0f"), Degrees));
		const int32 FrogCount = CountFrogsNear(After, Crossing, 700.0);
		TestTrue(FString::Printf(TEXT("%s: rails that cross have frogs, %d"), *Name, FrogCount), FrogCount >= 4);
		TestEqual(Name + TEXT(": no two sleepers in one place"), CountDoubleSleepers(After), CountDoubleSleepers(Before));
		FShieldRailNetwork Without = Network;
		Without.RemoveTrack(Plan.TrackId);
		TestTrue(Name + TEXT(": without the bay the junction is as it was"),
		         ShieldRailTestHelpers::GetLayoutKeys(Without) == ShieldRailTestHelpers::GetSortedKeys(Before));

		// Every way between the three legs stays what it was, over the same bends.
		const FVector2D Branch = GetBranchPoint(Degrees, BranchLength - 1000.0);
		const TPair<FVector2D, FVector2D> Trips[] = {{Left, Right}, {Left, Branch}, {Branch, Left}, {Right, Branch}, {Branch, Right}};
		for (const TPair<FVector2D, FVector2D>& Trip : Trips)
		{
			FShieldRailWay Old;
			FShieldRailWay New;
			const bool bAreFound = FindWay(Y, Trip.Key, Trip.Value, Old) && FindWay(Network, Trip.Key, Trip.Value, New);
			const FString TripName = FString::Printf(TEXT("%s, from %s to %s"), *Name, *Trip.Key.ToString(), *Trip.Value.ToString());
			if (TestTrue(TripName + TEXT(": there is a way"), bAreFound))
			{
				TestTrue(FString::Printf(TEXT("%s: it is as long, %.0f and %.0f"), *TripName, Old.GetLength(), New.GetLength()),
				         FMath::Abs(Old.GetLength() - New.GetLength()) < 60.0);
				// Points of a way are a metre apart.
				const double Gap = GetLargestGap(New, Old);
				TestTrue(FString::Printf(TEXT("%s: over the same track, %.0f"), *TripName, Gap), Gap < 110.0);
			}
		}

		for (const bool bFromLeft : {true, false})
		{
			const FShieldRailMover Waiter = MakeMover(Network, bFromLeft ? Left : Right, bFromLeft ? Right : Left);
			const FShieldRailMover Passer = MakeMover(Network, bFromLeft ? Right : Left, bFromLeft ? Left : Right);
			FShieldRailWaitingPlace Place;
			const bool bHasPlace = ShieldRailMeetings::FindWaitingPlace(Network, Waiter, Passer, {}, Place);
			TestTrue(Name + TEXT(": a cart can wait for another one"), bHasPlace);
			TestTrue(FString::Printf(TEXT("%s: off the crossing, %.0f"), *Name, FVector::Dist2D(Place.Location, Crossing)),
			         bHasPlace && FVector::Dist2D(Place.Location, Crossing) > 600.0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailPassingNoTurnTest, "RTS.ShieldRail.Passing.NoTurnOnCrossing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailPassingNoTurnTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailPassingJunctionTests;
	const FVector2D Left(1500.0, 0.0);
	const FVector2D Branch = GetBranchPoint(90.0, BranchLength - 1000.0);
	FShieldRailTrackPlan Plan = PlanAt(MakeY(90.0), FVector2D(Middle, 300.0));
	if (not TestTrue(TEXT("The bay fits"), Plan.GetIsAllowed()))
	{
		return false;
	}
	FShieldRailNetwork& Network = Plan.Network;
	Network.SetTrackBuilt(Plan.TrackId, true);
	const int32 LineId = Network.GetTracks()[0].Id;
	const FShieldRailSpot Start = ShieldRailTravel::FindNearestSpot(Network, Left);
	const int32 StartNodeId = Network.FindStretch(Start.StretchId)->StartNodeId;
	const int32 BranchEndId = Network.FindStretch(ShieldRailTravel::FindNearestSpot(Network, Branch).StretchId)->EndNodeId;
	const auto GetIsBranchReached = [&Network, StartNodeId, BranchEndId]()
	{
		return Network.GetNodesReachableFrom({StartNodeId}).Contains(BranchEndId);
	};
	FShieldRailWay Way;
	const int32 CutBefore = Network.GetSectionAt(LineId, Middle - 1000.0);
	const int32 CutBehind = Network.GetSectionAt(LineId, Middle + 1000.0);
	Network.SetSectionCut(LineId, CutBefore, true);
	TestTrue(TEXT("With one cut the bay leads round it"), GetIsBranchReached() && FindWay(Network, Left, Branch, Way));
	Network.SetSectionCut(LineId, CutBehind, true);
	TestFalse(TEXT("With a cut on both sides of the switch there is no way"), FindWay(Network, Left, Branch, Way));
	TestFalse(TEXT("And the base knows that"), GetIsBranchReached());
	TestTrue(TEXT("Past it there still is"), FindWay(Network, Left, FVector2D(LineLength - 1500.0, 0.0), Way));

	// Track that nobody may lie across stays in the way.
	for (const EShieldRailTrackSource Source : {EShieldRailTrackSource::Spur, EShieldRailTrackSource::Exit, EShieldRailTrackSource::Supply})
	{
		FShieldRailNetwork Kept;
		const int32 KeptLineId = ShieldRailTestHelpers::AddStraight(Kept, FVector2D(0.0, 0.0), FVector2D(6000.0, 0.0));
		FShieldRailNewTrack NewTrack = ShieldRailTestHelpers::MakeNewTrack(FShieldRailJoin::MakeTrack(KeptLineId, 3000.0));
		NewTrack.Source = Source;
		int32 KeptId = INDEX_NONE;
		Kept.AddTrack(FShieldRailCurve::MakeStraight(FVector2D(3000.0, 0.0), FVector2D(3000.0, 4000.0)), NewTrack, KeptId);
		const FShieldRailTrackPlan Other = PlanAt(Kept, FVector2D(3000.0, 300.0));
		TestTrue(TEXT("It goes to the other side there"),
		         Other.GetIsAllowed() && Other.Curve.GetPoint(Other.Curve.GetLength() * 0.5).Y < -300.0);
	}
	return true;
}

#endif
