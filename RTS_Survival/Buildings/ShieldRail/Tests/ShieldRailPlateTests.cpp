// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Algo/Reverse.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailLoopOutline.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPlates.h"
#include "ShieldRailTestHelpers.h"

namespace ShieldRailPlateTestsPrivate
{
	constexpr int32 IslandId = 3;
	constexpr int32 SecondId = 4;
	const FVector2D BarracksHalf(1400.0, 800.0);

	FShieldRailBaseResult Update(
		const TArray<FShieldRailRegion>& Regions, const FShieldRailNetwork& Network = FShieldRailNetwork())
	{
		return ShieldRailBaseBuilder::UpdateBase(Regions, FShieldRailTerrain(), Network);
	}

	const FShieldRailTrack* FindLink(const FShieldRailNetwork& Network)
	{
		return Network.GetTracks().FindByPredicate([](const FShieldRailTrack& Track)
		{
			return Track.Source == EShieldRailTrackSource::Link;
		});
	}

	int32 CountLinks(const FShieldRailNetwork& Network)
	{
		return Network.GetTracks().FilterByPredicate([](const FShieldRailTrack& Track)
		{
			return Track.Source == EShieldRailTrackSource::Link;
		}).Num();
	}

	/** @return The open end of the link, on the island's plate. */
	const FShieldRailNode* FindOpenEnd(const FShieldRailNetwork& Network, const FShieldRailRegion& Island)
	{
		return Network.GetNodes().FindByPredicate([&Network, &Island](const FShieldRailNode& Node)
		{
			return Network.GetEndsAtNode(Node.Id).Num() == 1 &&
				Island.GetOutline().GetDistance(FVector2D(Node.Location)) <= 0.0;
		});
	}

	double GetGapToTrack(const FShieldRailNetwork& Network, const FShieldRailRegion& Plate)
	{
		constexpr double Step = 50.0;
		double Nearest = TNumericLimits<double>::Max();
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			for (double Distance = 0.0; Distance < Stretch.Curve.GetLength(); Distance += Step)
			{
				Nearest = FMath::Min(Nearest, Plate.GetOutline().GetDistance(Stretch.Curve.GetPoint(Distance)));
			}
		}
		return Nearest;
	}

	/** @return A barracks held a few metres off a side of the island, turned a little and by a quarter turn. */
	FShieldRailRegion MakeHeldPlate(const FShieldRailRegion& Island, const int32 SideIndex)
	{
		constexpr double HeldGap = 400.0;
		const FVector2D Outward =
			ShieldRailMath::GetDirection(FMath::DegreesToRadians(Island.YawDegrees + SideIndex * 90.0));
		const double IslandHalf = SideIndex % 2 == 0 ? Island.HalfExtent.X : Island.HalfExtent.Y;
		// With its long side to the island.
		const double Yaw = Island.YawDegrees + (SideIndex + 1) * 90.0 + 12.0;
		return ShieldRailTestHelpers::MakeRegion(
			SecondId, Island.Centre + Outward * (IslandHalf + BarracksHalf.Y + HeldGap), Yaw, BarracksHalf);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailPlateSnapTest, "RTS.ShieldRail.Plates.SecondPlateSharesTheEntry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailPlateSnapTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailPlateTestsPrivate;
	const TArray<FShieldRailRegion> Regions = MakeRegionsWithIsland();
	const FShieldRailRegion& Island = Regions[2];
	const FShieldRailBaseResult Base = Update(Regions);
	int32 SnapCount = 0;
	bool bIsAnyBesideTheTrack = false;
	for (int32 SideIndex = 0; SideIndex < 4; ++SideIndex)
	{
		const FString Case = FString::Printf(TEXT("On side %d"), SideIndex);
		const FShieldRailPlateSnap Snap = ShieldRailPlates::SnapPlate(
			MakeHeldPlate(Island, SideIndex), Regions, FShieldRailTerrain(), Base.Network);
		if (not Snap.bIsSnapped)
		{
			TestTrue(Case + TEXT(" only track keeps a plate away"), Snap.Refusal == EShieldRailRefusal::TooCloseToTrack);
			continue;
		}
		++SnapCount;
		const double QuarterTurns = (Snap.Region.YawDegrees - Island.YawDegrees) / 90.0;
		TestTrue(Case + TEXT(" it takes the angle of the island"),
		         FMath::IsNearlyEqual(QuarterTurns, FMath::RoundToDouble(QuarterTurns), 0.0001));
		TestTrue(Case + TEXT(" the concrete touches"), ShieldRailLoopOutline::GetDoPlatesTouch(Snap.Region, Island));
		TestEqual(Case + TEXT(" it knows its neighbour"), Snap.NeighbourId, IslandId);
		const double TrackGap = GetGapToTrack(Base.Network, Snap.Region);
		TestTrue(Case + TEXT(" it covers no track"), TrackGap >= ShieldRailKit::BedHalfWidthAtGround - 1.0);
		bIsAnyBesideTheTrack |= TrackGap < 660.0;

		TArray<FShieldRailRegion> WithSecond = Regions;
		WithSecond.Add(Snap.Region);
		const FShieldRailBaseResult Grown = Update(WithSecond, Base.Network);
		TestTrue(Case + TEXT(" it needs no track"),
		         Grown.NewTrackIds.IsEmpty() && FMath::IsNearlyZero(Grown.GetNewTrackLength()));
		TestTrue(Case + TEXT(" no track changes"), GetLayoutKeys(Grown.Network) == GetLayoutKeys(Base.Network));
		TestTrue(Case + TEXT(" it has a route"), Grown.Network.GetIsRegionLinkedToHQ(SecondId));
		const FShieldRailTrack* Link = FindLink(Grown.Network);
		TestTrue(Case + TEXT(" a cut link disables both"), Link != nullptr && Grown.Network.GetRegionsThatLoseHQ(
			         Link->Id, Link->GetSectionCount() / 2) == TArray<int32>({IslandId, SecondId}));

		const FShieldRailRegion Third = MakeRegion(5, Snap.Region.Centre + (Snap.Region.Centre - Island.Centre).GetSafeNormal()
		                                           * 1900.0, Island.YawDegrees, BarracksHalf);
		const FShieldRailPlateSnap ThirdSnap =
			ShieldRailPlates::SnapPlate(Third, WithSecond, FShieldRailTerrain(), Grown.Network);
		TestTrue(Case + TEXT(" a third plate does not join"),
		         not ThirdSnap.bIsSnapped && ThirdSnap.Refusal == EShieldRailRefusal::IslandFull);
	}
	TestTrue(TEXT("At least two sides of an island are free"), SnapCount >= 2);
	TestTrue(TEXT("One of them runs beside its track"), bIsAnyBesideTheTrack);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailPlateRefusalTest, "RTS.ShieldRail.Plates.WhereNoneSnaps",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailPlateRefusalTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailPlateTestsPrivate;
	const TArray<FShieldRailRegion> Regions = MakeRegionsWithIsland();
	const FShieldRailRegion& Island = Regions[2];
	const FShieldRailNetwork Network = Update(Regions).Network;

	const FShieldRailRegion Far = MakeRegion(SecondId, Island.Centre + FVector2D(0.0, 5000.0), 33.0, BarracksHalf);
	const FShieldRailPlateSnap FarSnap = ShieldRailPlates::SnapPlate(Far, Regions, FShieldRailTerrain(), Network);
	TestTrue(TEXT("Far away it stays where it is held"), not FarSnap.bIsSnapped && FarSnap.Refusal ==
	         EShieldRailRefusal::None && FarSnap.Region.Centre == Far.Centre && FarSnap.Region.YawDegrees == 33.0);

	const FShieldRailRegion AtBase = MakeRegion(SecondId, FVector2D(0.0, 2500.0), 0.0, BarracksHalf);
	TestFalse(TEXT("The base itself has lanes between its platforms and takes no plate"),
	          ShieldRailPlates::SnapPlate(AtBase, Regions, FShieldRailTerrain(), Network).bIsSnapped);

	for (int32 SideIndex = 0; SideIndex < 4; ++SideIndex)
	{
		const FShieldRailRegion Held = MakeHeldPlate(Island, SideIndex);
		FShieldRailTerrain Blocked;
		Blocked.BlockedAreas.Add(FShieldRailObstacle::MakeBox(Held.Centre, Held.YawDegrees, FVector2D(2500.0, 300.0)));
		const FShieldRailPlateSnap Snap = ShieldRailPlates::SnapPlate(Held, Regions, Blocked, Network);
		TestTrue(TEXT("A plate never lies on blocked ground"), not Snap.bIsSnapped ||
		         not Snap.Region.GetOutline().GetDoesOverlap(Blocked.BlockedAreas[0], 0.0));
		TestTrue(TEXT("And there is a reason when it does not snap"),
		         Snap.bIsSnapped || Snap.Refusal != EShieldRailRefusal::None);
	}

	// An area that lies wholly inside another one, and one that only crosses it with its middle.
	const FShieldRailObstacle Large = FShieldRailObstacle::MakeBox(FVector2D::ZeroVector, 0.0, FVector2D(1000.0, 1000.0));
	const FShieldRailObstacle Small = FShieldRailObstacle::MakeBox(FVector2D::ZeroVector, 45.0, FVector2D(100.0, 100.0));
	const FShieldRailObstacle Strip = FShieldRailObstacle::MakeBox(FVector2D::ZeroVector, 0.0, FVector2D(3000.0, 100.0));
	const FShieldRailObstacle Away = FShieldRailObstacle::MakeBox(FVector2D(1200.0, 0.0), 0.0, FVector2D(100.0, 100.0));
	TestTrue(TEXT("Inside is overlap"), Large.GetDoesOverlap(Small, 0.0) && Small.GetDoesOverlap(Large, 0.0));
	TestTrue(TEXT("Crossing is overlap"), Large.GetDoesOverlap(Strip, 0.0) && Strip.GetDoesOverlap(Large, 0.0));
	TestTrue(TEXT("A metre apart is not"), not Large.GetDoesOverlap(Away, 50.0) && Large.GetDoesOverlap(Away, 150.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailPlatePairTest, "RTS.ShieldRail.Plates.TwoPlatesAtOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailPlatePairTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailPlateTestsPrivate;
	TArray<FShieldRailRegion> Regions = MakeRegionsWithIsland();
	const FVector2D Along = ShieldRailMath::GetDirection(FMath::DegreesToRadians(20.0));
	const FVector2D Aside = ShieldRailMath::GetRight(FMath::DegreesToRadians(20.0));
	Regions.Add(MakeRegion(SecondId, Regions[2].Centre + Aside * 2000.0, 20.0, BarracksHalf));
	const FShieldRailBaseResult Pair = Update(Regions);
	TestEqual(TEXT("Two plates get one link"), CountLinks(Pair.Network), 1);
	TestTrue(TEXT("Both have a route"),
	         Pair.Network.GetIsRegionLinkedToHQ(IslandId) && Pair.Network.GetIsRegionLinkedToHQ(SecondId));
	const FShieldRailRegion& Owner = FindOpenEnd(Pair.Network, Regions[2]) != nullptr ? Regions[2] : Regions[3];
	const FShieldRailRegion& Other = Owner.Id == IslandId ? Regions[3] : Regions[2];
	const FShieldRailNode* OpenEnd = FindOpenEnd(Pair.Network, Owner);
	TestTrue(TEXT("The track runs along the edge they share"),
	         OpenEnd != nullptr && Other.GetOutline().GetDistance(FVector2D(OpenEnd->Location)) < 660.0);
	const FShieldRailBaseResult Again = Update(Regions, Pair.Network);
	TestTrue(TEXT("Updating again changes nothing"),
	         Again.NewTrackIds.IsEmpty() && GetLayoutKeys(Again.Network) == GetLayoutKeys(Pair.Network));
	TArray<FShieldRailRegion> Reversed = Regions;
	Algo::Reverse(Reversed);
	TestTrue(TEXT("The order does not matter"), GetLayoutKeys(Update(Reversed).Network) == GetLayoutKeys(Pair.Network));

	// With a lane between them they are two islands: no concrete, no shared entry.
	Regions[3].Centre = Regions[2].Centre + Aside * 2900.0 + Along * 100.0;
	const FShieldRailBaseResult Apart = Update(Regions);
	TestEqual(TEXT("Plates nine metres apart have a link each"), CountLinks(Apart.Network), 2);
	TestTrue(TEXT("And both have a route"),
	         Apart.Network.GetIsRegionLinkedToHQ(IslandId) && Apart.Network.GetIsRegionLinkedToHQ(SecondId));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSecondEntryTest, "RTS.ShieldRail.Plates.HandLaidSecondEntry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSecondEntryTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailPlateTestsPrivate;
	const TArray<FShieldRailRegion> Regions = {
		MakeRegion(1, FVector2D::ZeroVector, 0.0, FVector2D(3500.0, 3500.0), true),
		MakeRegion(IslandId, FVector2D(14000.0, 0.0), 0.0, FVector2D(1900.0, 1800.0))
	};
	const FShieldRailBaseResult Base = Update(Regions);
	const FShieldRailNode* OpenEnd = FindOpenEnd(Base.Network, Regions[1]);
	if (not TestNotNull(TEXT("The link ends in the open on the plate"), OpenEnd))
	{
		return false;
	}
	FShieldRailTerrain Terrain;
	Terrain.BlockedAreas = {Regions[0].GetOutline(), Regions[1].GetOutline()};
	const FVector2D End(OpenEnd->Location);
	TestTrue(TEXT("It stops before the far side of the plate"), FMath::IsNearlyEqual(End.X, 15300.0, 1.0));
	TArray<FVector2D> Points = {
		End, FVector2D(18500.0, End.Y), FVector2D(18500.0, -6500.0), FVector2D(0.0, -6500.0), FVector2D(0.0, -3950.0)
	};
	for (const bool bIsReversed : {false, true})
	{
		const FString Case = bIsReversed ? TEXT("Dragged to the island") : TEXT("Dragged from the island");
		const FShieldRailTrackPlan Plan = ShieldRailPaths::PlanDraggedTrack(Base.Network, Points, Terrain, 500.0);
		TestTrue(Case + TEXT(" a second entry is allowed"), Plan.GetIsAllowed());
		TestTrue(Case + TEXT(" the track is smooth"), GetIsSmooth(Plan.Curve));
		TestEqual(Case + TEXT(" both entries have a sill"), CountPieces(
			          ShieldRailLayout::MakeLayout(Plan.Network), EShieldRailPieceType::PlatformEntry), 2);
		const FShieldRailNetwork Grown = Update(Regions, Plan.Network).Network;
		const FShieldRailTrack* Link = FindLink(Grown);
		for (int32 SectionIndex = 0; Link != nullptr && SectionIndex < Link->GetSectionCount(); ++SectionIndex)
		{
			TestTrue(Case + TEXT(" no cut of the first link disables the island"),
			         Grown.GetRegionsThatLoseHQ(Link->Id, SectionIndex).IsEmpty());
		}
		Algo::Reverse(Points);
	}
	const FShieldRailTrackPlan Through = ShieldRailPaths::PlanDraggedTrack(
		Base.Network, {FVector2D(14000.0, 6000.0), FVector2D(14000.0, -6000.0)}, Terrain, 0.0);
	TestTrue(TEXT("Track that comes from elsewhere cannot cross a plate"),
	         Through.Refusal == EShieldRailRefusal::Blocked);
	return true;
}

#endif
