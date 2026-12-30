// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Algo/Count.h"
#include "Algo/Reverse.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailLoopOutline.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPlateMesh.h"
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
	// The link lies in the way on one side of the plate, also when that side is nearer; the other side is free.
	for (const double X : {13700.0, 14000.0, 14300.0})
	{
		const FString Case = FString::Printf(TEXT("Track over the plate at %.0f"), X);
		const FShieldRailTrackPlan Through = ShieldRailPaths::PlanDraggedTrack(
			Base.Network, {FVector2D(X, 6000.0), FVector2D(X, -6000.0)}, Terrain, 0.0);
		TestTrue(Case + FString::Printf(TEXT(" goes round it, refusal %d"), static_cast<int32>(Through.Refusal)),
		         Through.GetIsAllowed() && not Through.bStopsAtObstacle);
		TestTrue(Case + TEXT(" is smooth"), GetIsSmooth(Through.Curve));
		constexpr double Step = 50.0;
		double Gap = TNumericLimits<double>::Max();
		for (double Distance = 0.0; Distance < Through.Curve.GetLength(); Distance += Step)
		{
			Gap = FMath::Min(Gap, Regions[1].GetOutline().GetDistance(Through.Curve.GetPoint(Distance)));
		}
		TestTrue(Case + TEXT(" stays off the concrete"), Gap >= ShieldRailKit::BedHalfWidthAtGround - 1.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailPlateKerbTest, "RTS.ShieldRail.Plates.StripedKerbs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailPlateKerbTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailPlateTestsPrivate;
	using namespace ShieldRailTestHelpers;
	using FKerbs = TArray<FShieldRailPlateKerb>;
	const FShieldRailRegion Plate = MakeRegion(IslandId, FVector2D(500.0, -300.0), 25.0, FVector2D(1900.0, 1800.0));
	const FShieldRailPlateShape Whole = ShieldRailPlateMesh::MakeShape(Plate, {Plate}, FShieldRailNetwork());
	const auto CountCuts = [](const FShieldRailPlateShape& Shape)
	{
		return Algo::Count(Shape.bIsCornerCut, true);
	};
	TestEqual(TEXT("All corners of a plate by itself are cut"), static_cast<int32>(CountCuts(Whole)), 4);
	TestEqual(TEXT("It has a kerb on every side and corner"), Whole.Kerbs.Num(), 8);
	TestTrue(TEXT("The kerb of a side stops where the corner is cut"),
	         Whole.Kerbs[0] == FShieldRailPlateKerb{0, FVector2D(-1500.0, 1500.0)});

	// A smaller plate a quarter turn round against the +X side, 200 aside.
	const FVector2D Aside = FVector2D(1900.0 + BarracksHalf.Y, 200.0).GetRotated(25.0);
	const FShieldRailRegion Second = MakeRegion(SecondId, Plate.Centre + Aside, 115.0, BarracksHalf);
	const FShieldRailPlateShape Shared = ShieldRailPlateMesh::MakeShape(Plate, {Plate, Second}, FShieldRailNetwork());
	const FKerbs OnSide = Shared.Kerbs.FilterByPredicate([](const FShieldRailPlateKerb& Kerb) { return Kerb.Side == 0; });
	TestFalse(TEXT("A corner stays when the second plate is nearer than the cut"), Shared.bIsCornerCut[0]);
	TestEqual(TEXT("The other corners are still cut"), static_cast<int32>(CountCuts(Shared)), 3);
	if (TestEqual(TEXT("The kerb stops where the plates touch"), OnSide.Num(), 2))
	{
		TestEqual(TEXT("It ends at the second plate"), OnSide[0].Range.Y, -1200.0, 1.0);
		TestEqual(TEXT("The rest runs on to the corner"), OnSide[1].Range.X, 1600.0, 1.0);
		TestEqual(TEXT("All the way"), OnSide[1].Range.Y, 1800.0, 1.0);
	}
	const FShieldRailPlateShape OfSecond = ShieldRailPlateMesh::MakeShape(Second, {Plate, Second}, FShieldRailNetwork());
	TestEqual(TEXT("The second plate only loses its corners on the open side"), static_cast<int32>(CountCuts(OfSecond)), 2);
	TestEqual(TEXT("And has no kerb on the shared side"), OfSecond.Kerbs.Num(), 5);

	const TArray<FShieldRailRegion> Regions = {
		MakeRegion(1, FVector2D::ZeroVector, 0.0, FVector2D(2000.0, 2000.0), true),
		MakeRegion(IslandId, FVector2D(14000.0, 0.0), 25.0, FVector2D(1900.0, 1800.0))
	};
	const FShieldRailNetwork Network = Update(Regions).Network;
	TArray<FShieldRailPiece> Pieces = ShieldRailLayout::MakeLayout(Network);
	const FShieldRailPiece* Sill = Pieces.FindByPredicate([](const FShieldRailPiece& Piece)
	{
		return Piece.Type == EShieldRailPieceType::PlatformEntry;
	});
	const FShieldRailPlateShape WithTrack = ShieldRailPlateMesh::MakeShape(Regions[1], Regions, Network);
	if (not TestNotNull(TEXT("The island has a sill"), Sill))
	{
		return false;
	}
	const FVector2D Local = (FVector2D(Sill->GetLocation()) - Regions[1].Centre).GetRotated(-25.0);
	const int32 SillAxis = FMath::Abs(FMath::Abs(Local.X) - Regions[1].HalfExtent.X) < 1.0 ? 0 : 1;
	const int32 SillSide = SillAxis + (Local[SillAxis] > 0.0 ? 0 : 2);
	// Sides 1 and 2 run towards -X and -Y.
	const double SillAlong = Local[1 - SillAxis] * (SillSide == 1 || SillSide == 2 ? -1.0 : 1.0);
	const FKerbs BesideSill = WithTrack.Kerbs.FilterByPredicate([SillSide](const FShieldRailPlateKerb& Kerb)
	{
		return Kerb.Side == SillSide;
	});
	// On the near side the block of the sill reaches the cut corner.
	TestEqual(TEXT("All corners of the island are cut"), static_cast<int32>(CountCuts(WithTrack)), 4);
	TestEqual(TEXT("No loose block is left between the sill and the corner"), WithTrack.Kerbs.Num(), 8);
	if (TestEqual(TEXT("One kerb is left beside the sill"), BesideSill.Num(), 1))
	{
		const double Gap = SillAlong > 0.0 ? SillAlong - BesideSill[0].Range.Y : BesideSill[0].Range.X - SillAlong;
		TestEqual(TEXT("It ends in the block of the sill"), Gap, ShieldRailPlateMesh::EntryHalfWidth, 5.0);
	}
	const FShieldRailPlateShape OfHQ = ShieldRailPlateMesh::MakeShape(Regions[0], Regions, Network);
	TestEqual(TEXT("Only the exit opens the kerb of the HQ"), OfHQ.Kerbs.Num(), 9);

	// The line of the cut corners, against the gravel of the loop that bends round them.
	const FVector2D CutMiddle = Regions[0].HalfExtent - FVector2D(ShieldRailPlateMesh::CornerCut * 0.5);
	double Nearest = TNumericLimits<double>::Max();
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		for (double Distance = 0.0; Distance < Stretch.Curve.GetLength(); Distance += 20.0)
		{
			Nearest = FMath::Min(Nearest, FVector2D::Distance(Stretch.Curve.GetPoint(Distance), CutMiddle));
		}
	}
	TestTrue(FString::Printf(TEXT("The loop's gravel lies clear of a cut corner (%.0f)"), Nearest),
	         Nearest >= ShieldRailKit::BedHalfWidthAtGround);

	const TPair<FShieldRailRegion, FShieldRailPlateShape> Plates[] = {{Regions[1], WithTrack}, {Plate, Shared}, {Second, OfSecond}};
	for (const TPair<FShieldRailRegion, FShieldRailPlateShape>& Shown : Plates)
	{
		const auto Sections = ShieldRailPlateMesh::MakeMesh(Shown.Key, Shown.Value);
		for (const FShieldRailPlateSection& Section : Sections)
		{
			TestTrue(TEXT("Every surface has triangles"), not Section.Triangles.IsEmpty());
			for (int32 Index = 0; Index + 2 < Section.Triangles.Num(); Index += 3)
			{
				const FVector& First = Section.Vertices[Section.Triangles[Index]];
				const FVector Cross = FVector::CrossProduct(
					Section.Vertices[Section.Triangles[Index + 2]] - First,
					Section.Vertices[Section.Triangles[Index + 1]] - First);
				TestTrue(TEXT("Triangles face outwards"),
				         FVector::DotProduct(Cross.GetSafeNormal(), Section.Normals[Section.Triangles[Index]]) > 0.99);
			}
		}
	}
	return true;
}

#endif
