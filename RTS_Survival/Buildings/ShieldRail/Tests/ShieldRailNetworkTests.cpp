// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "ShieldRailTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailJoinAnglesTest, "RTS.ShieldRail.Network.JoinAngles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailJoinAnglesTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	for (const double Degrees : {15.0, 45.0, 90.0})
	{
		FShieldRailNetwork Network;
		const int32 MainId = AddStraight(Network, FVector2D(-5000.0, 0.0), FVector2D(5000.0, 0.0));
		const FVector2D BranchEnd = ShieldRailMath::GetDirection(FMath::DegreesToRadians(Degrees)) * 4500.0;
		const int32 BranchId = AddStraight(
			Network, FVector2D::ZeroVector, BranchEnd, FShieldRailJoin::MakeTrack(MainId, 5000.0));
		const FString Case = FString::Printf(TEXT("Joining at %.0f degrees"), Degrees);
		TestTrue(Case + TEXT(" is accepted"), BranchId != INDEX_NONE);
		TestEqual(Case + TEXT(" splits the track"), Network.GetStretches().Num(), 3);
		TestEqual(Case + TEXT(" adds two nodes"), Network.GetNodes().Num(), 4);
		TestTrue(Case + TEXT(" keeps everything connected"), GetIsInOnePiece(Network));
		TestFalse(Case + TEXT(" leaves no bad junction"), GetHasBadJunction(Network));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRefusedJoinsTest, "RTS.ShieldRail.Network.RefusedTracks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRefusedJoinsTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	FShieldRailNetwork Network;
	const int32 MainId = AddStraight(Network, FVector2D(-5000.0, 0.0), FVector2D(5000.0, 0.0));
	const TArray<uint64> KeysBefore = GetLayoutKeys(Network);
	int32 TrackId = INDEX_NONE;
	const auto TryAdd = [&Network, &TrackId](const FVector2D& From, const FVector2D& To, const FShieldRailJoin& Join)
	{
		return Network.AddTrack(FShieldRailCurve::MakeStraight(From, To), MakeNewTrack(Join), TrackId);
	};
	const FVector2D Shallow = ShieldRailMath::GetDirection(FMath::DegreesToRadians(8.0)) * 4000.0;
	TestTrue(TEXT("A crossing at 8 degrees is too shallow"),
	         TryAdd(-Shallow, Shallow, FShieldRailJoin()) == EShieldRailRefusal::CrossingTooShallow);
	TestTrue(TEXT("A join at 8 degrees is too shallow"),
	         TryAdd(FVector2D::ZeroVector, Shallow, FShieldRailJoin::MakeTrack(MainId, 5000.0)) ==
	         EShieldRailRefusal::CrossingTooShallow);
	TestTrue(TEXT("Three metres of track is too short"),
	         TryAdd(FVector2D(0.0, 3000.0), FVector2D(300.0, 3000.0), FShieldRailJoin()) == EShieldRailRefusal::TooShort);
	TestTrue(TEXT("Track three metres beside other track is too close"),
	         TryAdd(FVector2D(-4000.0, 300.0), FVector2D(4000.0, 300.0), FShieldRailJoin()) ==
	         EShieldRailRefusal::TooCloseToTrack);
	TestTrue(TEXT("A join on track that is not there is refused"),
	         TryAdd(FVector2D(0.0, 3000.0), FVector2D(0.0, 6000.0), FShieldRailJoin::MakeTrack(999, 0.0)) ==
	         EShieldRailRefusal::InvalidJoin);
	TestTrue(TEXT("Refused track leaves the network as it was"), GetLayoutKeys(Network) == KeysBefore);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailCrossingTest, "RTS.ShieldRail.Network.Crossing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailCrossingTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	FShieldRailNetwork Network;
	AddStraight(Network, FVector2D(-4000.0, 0.0), FVector2D(4000.0, 0.0));
	const int32 CrossingId = AddStraight(Network, FVector2D(0.0, -4000.0), FVector2D(0.0, 4000.0));
	TestTrue(TEXT("A square crossing is accepted"), CrossingId != INDEX_NONE);
	TestEqual(TEXT("Both tracks are split"), Network.GetStretches().Num(), 4);
	TestEqual(TEXT("They share one node"), Network.GetNodes().Num(), 5);
	TestTrue(TEXT("You can turn from one onto the other"), GetIsInOnePiece(Network));
	Network.RemoveTrack(CrossingId);
	TestEqual(TEXT("Removing one makes the other whole again"), Network.GetStretches().Num(), 1);
	TestEqual(TEXT("The shared node is gone"), Network.GetNodes().Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailCutSurvivesJoinTest, "RTS.ShieldRail.Network.CutSurvivesJoin",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailCutSurvivesJoinTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	FShieldRailNetwork Network;
	const int32 MainId = AddStraight(Network, FVector2D(-5000.0, 0.0), FVector2D(5000.0, 0.0));
	Network.SetSectionCut(MainId, 2, true);
	const double SectionLength = Network.FindTrack(MainId)->GetSectionLength();
	const auto GetCutLength = [&Network]()
	{
		double Length = 0.0;
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			for (const FVector2D& Cut : Network.GetCutsOnStretch(Stretch))
			{
				Length += Cut.Y - Cut.X;
			}
		}
		return Length;
	};
	TestTrue(TEXT("One section is cut"), FMath::IsNearlyEqual(GetCutLength(), SectionLength, 0.1));
	const int32 BranchId = AddStraight(
		Network, FVector2D::ZeroVector, FVector2D(0.0, 4000.0), FShieldRailJoin::MakeTrack(MainId, 5000.0));
	TestTrue(TEXT("The join is accepted"), BranchId != INDEX_NONE);
	TestTrue(TEXT("The same length is cut after a join"), FMath::IsNearlyEqual(GetCutLength(), SectionLength, 0.1));
	TestEqual(TEXT("The section keeps its number"), Network.GetSectionAt(MainId, SectionLength * 2.5), 2);
	Network.SetSectionCut(MainId, 2, false);
	TestTrue(TEXT("Repairing takes the cut away"), GetCutLength() < 0.1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRemoveSectionTest, "RTS.ShieldRail.Network.RemoveSection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRemoveSectionTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	FShieldRailNetwork Network;
	const int32 TrackId = AddStraight(Network, FVector2D(0.0, 0.0), FVector2D(8000.0, 0.0));
	Network.RemoveSection(TrackId, 5);
	TestEqual(TEXT("Two parts are left"), Network.GetStretches().Num(), 2);
	TestEqual(TEXT("Each has two ends"), Network.GetNodes().Num(), 4);
	TestTrue(TEXT("One section is missing"), FMath::IsNearlyEqual(GetTrackLength(Network), 7200.0, 0.1));
	TestTrue(TEXT("The gap is where the section was"), Network.FindStretchOnTrack(TrackId, 4400.0) == nullptr);
	TestFalse(TEXT("The parts are not connected"), GetIsInOnePiece(Network));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailClosedLoopTest, "RTS.ShieldRail.Network.ClosedLoop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailClosedLoopTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	constexpr double Radius = 2000.0;
	FShieldRailCurve Circle;
	Circle.Segments.Add({FVector2D::ZeroVector, 0.0, UE_DOUBLE_TWO_PI * Radius, 1.0 / Radius});
	FShieldRailNetwork Network;
	int32 TrackId = INDEX_NONE;
	const EShieldRailRefusal Refusal = Network.AddTrack(Circle, MakeNewTrack(), TrackId);
	TestTrue(TEXT("A closed loop is accepted"), Refusal == EShieldRailRefusal::None);
	TestEqual(TEXT("It is one stretch"), Network.GetStretches().Num(), 1);
	TestEqual(TEXT("It has one node"), Network.GetNodes().Num(), 1);
	const TArray<FShieldRailPiece> Pieces = ShieldRailLayout::MakeLayout(Network);
	TestEqual(TEXT("It has no buffer stops"), CountPieces(Pieces, EShieldRailPieceType::BufferStop), 0);
	const int32 BranchId = AddStraight(
		Network, Circle.GetPoint(UE_DOUBLE_PI * Radius), FVector2D(0.0, 9000.0),
		FShieldRailJoin::MakeTrack(TrackId, UE_DOUBLE_PI * Radius));
	TestTrue(TEXT("Track can branch off from it"), BranchId != INDEX_NONE);
	return true;
}

namespace ShieldRailNetworkTestsPrivate
{
	/** @return How far along a loop track a link joins it, if one does. */
	TOptional<double> GetLinkDistance(const FShieldRailNetwork& Network, const int32 LoopTrackId)
	{
		for (const FShieldRailStretch& Link : Network.GetStretches())
		{
			const FShieldRailTrack* Track = Network.FindTrack(Link.TrackId);
			if (Track == nullptr || Track->Source != EShieldRailTrackSource::Link)
			{
				continue;
			}
			for (const FShieldRailStretch& Loop : Network.GetStretches())
			{
				if (Loop.TrackId == LoopTrackId &&
					(Loop.StartNodeId == Link.StartNodeId || Loop.StartNodeId == Link.EndNodeId))
				{
					return Loop.TrackStart;
				}
			}
		}
		return TOptional<double>();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRouteToHQTest, "RTS.ShieldRail.Network.RouteToHQ",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRouteToHQTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailNetworkTestsPrivate;
	const FShieldRailBaseResult Base = ShieldRailBaseBuilder::UpdateBase(
		MakeRegionsWithIsland(), FShieldRailTerrain(), FShieldRailNetwork());
	const FShieldRailNetwork& Network = Base.Network;
	for (const int32 RegionId : {1, 2, 3})
	{
		TestTrue(FString::Printf(TEXT("Region %d has a route"), RegionId), Network.GetIsRegionLinkedToHQ(RegionId));
	}
	int32 LinkCount = 0;
	for (const FShieldRailTrack& Track : Network.GetTracks())
	{
		if (Track.Source == EShieldRailTrackSource::Link)
		{
			++LinkCount;
			const int32 MiddleSection = Track.GetSectionCount() / 2;
			TestTrue(TEXT("A cut link takes the route of its island"),
			         Network.GetRegionsThatLoseHQ(Track.Id, MiddleSection) == TArray<int32>({3}));
			TestFalse(TEXT("Its nodes are named"), Network.GetNodesThatLoseHQ(Track.Id, MiddleSection).IsEmpty());
		}
	}
	TestEqual(TEXT("The island has one link"), LinkCount, 1);

	// Everything on a loop has a second way round, so only a cut on the junction itself takes the link's route.
	// A shorter cut does not close a stretch; see SmallestClosingCut.
	constexpr double JunctionReach = 50.0;
	int32 JunctionCutCount = 0;
	for (const FShieldRailTrack& Track : Network.GetTracks())
	{
		if (Track.Source == EShieldRailTrackSource::Link)
		{
			continue;
		}
		for (int32 SectionIndex = 0; SectionIndex < Track.GetSectionCount(); ++SectionIndex)
		{
			const double From = SectionIndex * Track.GetSectionLength();
			const double To = From + Track.GetSectionLength();
			const FString Case = FString::Printf(TEXT("Loop track %d section %d"), Track.Id, SectionIndex);
			const TArray<int32> LostRegions = Network.GetRegionsThatLoseHQ(Track.Id, SectionIndex);
			const TOptional<double> LinkDistance = GetLinkDistance(Network, Track.Id);
			if (LinkDistance.IsSet() && LinkDistance.GetValue() > From + JunctionReach &&
				LinkDistance.GetValue() < To - JunctionReach)
			{
				++JunctionCutCount;
				TestTrue(Case + TEXT(" holds the junction and takes the island's route"), LostRegions == TArray<int32>({3}));
				continue;
			}
			TestTrue(Case + TEXT(" takes no region's route"), LostRegions.IsEmpty());
			TestTrue(Case + TEXT(" takes no node's route"), Network.GetNodesThatLoseHQ(Track.Id, SectionIndex).IsEmpty());
		}
	}
	TestTrue(TEXT("The link joins the loop at no more than one section"), JunctionCutCount <= 1);
	return true;
}

#endif
