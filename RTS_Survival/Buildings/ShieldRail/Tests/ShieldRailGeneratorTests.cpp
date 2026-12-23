// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Algo/Reverse.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailLinkGenerator.h"
#include "ShieldRailTestHelpers.h"

namespace ShieldRailGeneratorTestsPrivate
{
	FShieldRailBaseResult MakeBase(
		const TArray<FShieldRailRegion>& Regions, const FShieldRailTerrain& Terrain = FShieldRailTerrain())
	{
		return ShieldRailBaseBuilder::UpdateBase(Regions, Terrain, FShieldRailNetwork());
	}

	FShieldRailTerrain MakeBlocked(const TArray<FBox2D>& Areas)
	{
		FShieldRailTerrain Terrain;
		for (const FBox2D& Area : Areas)
		{
			Terrain.BlockedAreas.Add(FShieldRailObstacle::MakeBox(Area.GetCenter(), 0.0, Area.GetExtent()));
		}
		return Terrain;
	}

	FShieldRailObstacle MakeCrater(const FVector2D& Centre, const double Radius)
	{
		constexpr int32 CornerCount = 8;
		TArray<FVector2D> Corners;
		for (int32 CornerIndex = 0; CornerIndex < CornerCount; ++CornerIndex)
		{
			Corners.Add(Centre + ShieldRailMath::GetDirection(UE_DOUBLE_TWO_PI * CornerIndex / CornerCount) * Radius);
		}
		return FShieldRailObstacle::MakePolygon(Corners);
	}

	int32 CountDeadEnds(const FShieldRailNetwork& Network)
	{
		int32 Count = 0;
		for (const FShieldRailNode& Node : Network.GetNodes())
		{
			Count += Network.GetEndsAtNode(Node.Id).Num() == 1 ? 1 : 0;
		}
		return Count;
	}

	/** @return Whether some track comes nearer to an area than the gravel is wide. */
	bool GetIsAnyTrackIn(const FShieldRailNetwork& Network, const TArray<FShieldRailObstacle>& Areas)
	{
		for (const FShieldRailPiece& Piece : ShieldRailLayout::MakeLayout(Network))
		{
			const bool bIsIn = Piece.Type == EShieldRailPieceType::Bed_400 &&
				Areas.ContainsByPredicate([&Piece](const FShieldRailObstacle& Area)
				{
					return Area.GetIsWithin(FVector2D(Piece.GetLocation()), ShieldRailKit::BedHalfWidthAtGround - 20.0);
				});
			if (bIsIn)
			{
				return true;
			}
		}
		return false;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailLoopsTest, "RTS.ShieldRail.Loops.OneAndTwoRegions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailLoopsTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailGeneratorTestsPrivate;
	const FShieldRailBaseResult One = MakeBase(
		{MakeRegion(1, FVector2D::ZeroVector, 0.0, FVector2D(1600.0, 1450.0), true)});
	TestEqual(TEXT("One region has four corners"), One.Network.GetNodes().Num(), 4);
	TestEqual(TEXT("And four sides"), One.Network.GetStretches().Num(), 4);
	TestTrue(TEXT("4.5 metres from the platform"), FMath::IsNearlyEqual(GetTrackLength(One.Network), 15800.0, 1.0));

	const FShieldRailBaseResult Two = MakeBase(MakeTwoRegions());
	TestEqual(TEXT("Two regions share a side"), Two.Network.GetStretches().Num(), 7);
	TestEqual(TEXT("With two joints"), Two.Network.GetNodes().Num(), 6);
	TestTrue(TEXT("The shared side is laid once"), FMath::IsNearlyEqual(GetTrackLength(Two.Network), 26600.0, 1.0));
	TestFalse(TEXT("All bends fit"), GetHasBadJunction(Two.Network));
	TestTrue(TEXT("It is one loop"), GetIsInOnePiece(Two.Network) && CountDeadEnds(Two.Network) == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailOffsetRegionsTest, "RTS.ShieldRail.Loops.DifferentSizesWithOffset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailOffsetRegionsTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailGeneratorTestsPrivate;
	for (const double Offset : {0.0, 700.0, 2200.0})
	{
		TArray<FShieldRailRegion> Regions = MakeTwoRegions(Offset);
		Regions[1].HalfExtent.Y = 1900.0;
		const FShieldRailBaseResult Base = MakeBase(Regions);
		const FString Case = FString::Printf(TEXT("With an offset of %.0f"), Offset);
		TestTrue(Case + TEXT(" it is one loop"), GetIsInOnePiece(Base.Network) && CountDeadEnds(Base.Network) == 0);
		TestFalse(Case + TEXT(" all bends fit"), GetHasBadJunction(Base.Network));
		TestTrue(Case + TEXT(" both regions have a route"), Base.Network.GetIsRegionLinkedToHQ(2));
	}
	// Turned as a whole, with a small building against a big one.
	const FVector2D Aside = ShieldRailMath::GetDirection(FMath::DegreesToRadians(30.0));
	const FVector2D Up = ShieldRailMath::GetRight(FMath::DegreesToRadians(30.0));
	const FShieldRailBaseResult Turned = MakeBase({
		MakeRegion(1, FVector2D::ZeroVector, 30.0, FVector2D(1000.0, 550.0), true),
		MakeRegion(2, Aside * 3700.0 + Up * 300.0, 30.0, FVector2D(1800.0, 1800.0))
	});
	TestTrue(TEXT("A turned base is one loop"),
	         GetIsInOnePiece(Turned.Network) && CountDeadEnds(Turned.Network) == 0);
	TestFalse(TEXT("All its bends fit"), GetHasBadJunction(Turned.Network));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailBlockedSidesTest, "RTS.ShieldRail.Loops.BlockedSides",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailBlockedSidesTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailGeneratorTestsPrivate;
	const FBox2D North(FVector2D(-6000.0, 2100.0), FVector2D(8000.0, 5000.0));
	const FBox2D South(FVector2D(-6000.0, -5000.0), FVector2D(8000.0, -1600.0));
	const FBox2D West(FVector2D(-6000.0, -5000.0), FVector2D(-1850.0, 5000.0));
	const FBox2D East(FVector2D(5350.0, -5000.0), FVector2D(8000.0, 5000.0));

	const FShieldRailTerrain NorthBlocked = MakeBlocked({North});
	const FShieldRailBaseResult ThreeSides = MakeBase(MakeTwoRegions(), NorthBlocked);
	const FShieldRailRegionReport* Report = ThreeSides.FindRegion(1);
	TestTrue(TEXT("The blocked side is dropped"), Report != nullptr && Report->DroppedSides.Num() == 1 &&
	         Report->DroppedSides[0] == EShieldRailRefusal::Blocked);
	TestTrue(TEXT("The other three stay"), Report != nullptr && Report->LoopSideCount == 3);
	TestTrue(TEXT("Both regions keep a route"), ThreeSides.Network.GetIsRegionLinkedToHQ(2));
	TestFalse(TEXT("Nothing is laid on the blocked ground"),
	          GetIsAnyTrackIn(ThreeSides.Network, NorthBlocked.BlockedAreas));

	const FShieldRailBaseResult Spur = MakeBase(MakeTwoRegions(), MakeBlocked({North, South, West, East}));
	TestEqual(TEXT("With all outer sides blocked the shared one is left"), Spur.Network.GetStretches().Num(), 1);
	TestTrue(TEXT("It still serves both regions"), Spur.Network.GetIsRegionLinkedToHQ(2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSteepSideTest, "RTS.ShieldRail.Loops.SteepSide",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSteepSideTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailGeneratorTestsPrivate;
	FShieldRailTerrain Slope;
	Slope.GroundHeight = [](const FVector2D& Point) { return FMath::Max(0.0, (Point.Y - 1500.0) * 0.9); };
	const FShieldRailBaseResult Base = MakeBase(MakeTwoRegions(), Slope);
	const FShieldRailRegionReport* Report = Base.FindRegion(1);
	TestTrue(TEXT("The side up the slope is dropped"), Report != nullptr && not Report->DroppedSides.IsEmpty());
	TestTrue(TEXT("What is left is one piece"), GetIsInOnePiece(Base.Network));
	for (const FShieldRailStretch& Stretch : Base.Network.GetStretches())
	{
		TestTrue(TEXT("No track is too steep"), GetSteepestDegrees(Stretch.Curve) < 6.4);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailLinksTest, "RTS.ShieldRail.Links.RoundObstacles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailLinksTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailGeneratorTestsPrivate;
	const FShieldRailNetwork Network = MakeBase(MakeTwoRegions()).Network;
	FShieldRailLinkRequest Request;
	Request.Region = MakeRegion(3, FVector2D(2000.0, -9000.0), 10.0, FVector2D(1300.0, 1200.0));
	Request.AllRegions = MakeTwoRegions();
	Request.AllRegions.Add(Request.Region);
	FShieldRailTerrain Crater;
	Crater.BlockedAreas.Add(MakeCrater(FVector2D(2000.0, -4900.0), 1500.0));
	TArray<FShieldRailLinkRoute> Routes;
	const EShieldRailRefusal Refusal = ShieldRailLinkGenerator::FindRoutes(Network, Request, Crater, 3, Routes);
	TestTrue(TEXT("There is a way round a crater"), Refusal == EShieldRailRefusal::None);
	TestTrue(TEXT("And at least one other"), Routes.Num() >= 2);
	for (const FShieldRailLinkRoute& Route : Routes)
	{
		TArray<FShieldRailFailure> Failures;
		ShieldRailPaths::FindBlockedParts(
			Route.Curve, Crater.BlockedAreas, ShieldRailKit::BedHalfWidthAtGround, Failures);
		TestTrue(TEXT("A route stays clear of the crater"), Failures.IsEmpty());
		TestTrue(TEXT("Its bends fit"), Route.Curve.GetSmallestRadius() >= ShieldRailKit::SmallestRadius * 0.99);
		TestTrue(TEXT("It is smooth"), GetIsSmooth(Route.Curve));
		TestTrue(TEXT("It connects"), GetIsInOnePiece(Route.Network));
		TestFalse(TEXT("Its junction fits"), GetHasBadJunction(Route.Network));
	}

	const FShieldRailTerrain Wall = MakeBlocked({FBox2D(FVector2D(-30000.0, -4200.0), FVector2D(30000.0, -3500.0))});
	TestTrue(TEXT("There is no way through a closed wall"),
	         ShieldRailLinkGenerator::FindRoutes(Network, Request, Wall, 3, Routes) == EShieldRailRefusal::NoRoute);
	TestTrue(TEXT("And no route is given"), Routes.IsEmpty());

	// The platforms of the game are 12 high; on a slope one side of them stands much higher.
	for (const double PlatformTop : {12.0, 60.0, 110.0})
	{
		FShieldRailTerrain Raised;
		Raised.GroundHeight = [Platform = Request.Region.GetOutline(), PlatformTop](const FVector2D& Point)
		{
			return Platform.GetIsWithin(Point, 1.0) ? PlatformTop : 0.0;
		};
		const FString Case = FString::Printf(TEXT("From a platform of %.0f high"), PlatformTop);
		ShieldRailLinkGenerator::FindRoutes(Network, Request, Raised, 1, Routes);
		TestEqual(Case + TEXT(" there is a way"), Routes.Num(), 1);
		for (const FShieldRailLinkRoute& Route : Routes)
		{
			TestTrue(Case + TEXT(" the track lies level up to the edge"),
			         FMath::IsNearlyEqual(Route.Curve.GetHeight(300.0), PlatformTop, 0.1) &&
			         FMath::IsNearlyEqual(Route.Curve.GetHeight(Route.LengthOnPlatform - 1.0), PlatformTop, 0.5));
			TestTrue(Case + TEXT(" it is not too steep"), GetSteepestDegrees(Route.Curve) < 6.4);
			TestTrue(Case + TEXT(" it ends on the ground"),
			         FMath::IsNearlyZero(Route.Curve.GetHeight(Route.Curve.GetLength()), 1.0));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailBaseUpdateTest, "RTS.ShieldRail.Base.UpdateIsStable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailBaseUpdateTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailGeneratorTestsPrivate;
	TArray<FShieldRailRegion> Regions = MakeRegionsWithIsland();
	const FShieldRailBaseResult First = MakeBase(Regions);
	TestTrue(TEXT("The same regions give the same track"),
	         GetLayoutKeys(First.Network) == GetLayoutKeys(MakeBase(Regions).Network));
	Algo::Reverse(Regions);
	TestTrue(TEXT("In whatever order they are given"),
	         GetLayoutKeys(First.Network) == GetLayoutKeys(MakeBase(Regions).Network));

	FShieldRailNetwork CutNetwork = First.Network;
	const int32 LoopTrackId = CutNetwork.GetTracks()[0].Id;
	CutNetwork.SetSectionCut(LoopTrackId, 1, true);
	const FShieldRailBaseResult Again = ShieldRailBaseBuilder::UpdateBase(Regions, FShieldRailTerrain(), CutNetwork);
	TestTrue(TEXT("Updating again adds nothing"), Again.NewTrackIds.IsEmpty());
	TestTrue(TEXT("And changes nothing, cuts included"),
	         GetLayoutKeys(Again.Network) == GetLayoutKeys(CutNetwork));

	// A new region against the south side of the HQ.
	Regions.Add(MakeRegion(4, FVector2D(0.0, -3800.0), 0.0, FVector2D(1600.0, 1450.0)));
	const FShieldRailBaseResult Grown = ShieldRailBaseBuilder::UpdateBase(
		Regions, FShieldRailTerrain(), First.Network);
	TestFalse(TEXT("A new region gets track"), Grown.NewTrackIds.IsEmpty());
	TestTrue(TEXT("Its price is the new track only"),
	         Grown.GetNewTrackLength() > 5000.0 && Grown.GetNewTrackLength() < 16000.0);
	TestTrue(TEXT("It has a route"), Grown.Network.GetIsRegionLinkedToHQ(4));
	const TSet<uint64> GrownKeys(GetLayoutKeys(Grown.Network));
	for (const FShieldRailPiece& Piece : ShieldRailLayout::MakeLayout(First.Network))
	{
		if (Piece.GetLocation().X > 6000.0)
		{
			TestTrue(TEXT("Track on the far side does not change"), GrownKeys.Contains(Piece.GetKey()));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailLargeBaseTest, "RTS.ShieldRail.Base.TenRegionsWithIslands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailLargeBaseTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailGeneratorTestsPrivate;
	TArray<FShieldRailRegion> Regions = MakeTwoRegions();
	Regions.Add(MakeRegion(3, FVector2D(9500.0, 500.0), 20.0, FVector2D(1300.0, 1200.0)));
	const FVector2D IslandAlong = ShieldRailMath::GetDirection(FMath::DegreesToRadians(10.0));
	Regions.Add(MakeRegion(4, FVector2D(2000.0, -9000.0), 10.0, FVector2D(1300.0, 1200.0)));
	Regions.Add(MakeRegion(
		5, FVector2D(2000.0, -9000.0) + IslandAlong * 3500.0, 10.0, FVector2D(1300.0, 1200.0)));
	Regions.Add(MakeRegion(6, FVector2D(-7500.0, 1000.0), 0.0, FVector2D(1800.0, 1800.0)));
	Regions.Add(MakeRegion(7, FVector2D(0.0, 3800.0), 0.0, FVector2D(1600.0, 1450.0)));
	Regions.Add(MakeRegion(8, FVector2D(3800.0, 3800.0), 0.0, FVector2D(1300.0, 1450.0)));
	Regions.Add(MakeRegion(9, FVector2D(0.0, 7600.0), 0.0, FVector2D(1600.0, 1450.0)));
	Regions.Add(MakeRegion(10, FVector2D(9500.0, 8000.0), -30.0, FVector2D(1500.0, 1200.0)));
	FShieldRailTerrain Terrain;
	Terrain.BlockedAreas.Add(MakeCrater(FVector2D(2000.0, -4900.0), 1200.0));

	const double StartSeconds = FPlatformTime::Seconds();
	const FShieldRailBaseResult Base = MakeBase(Regions, Terrain);
	const double BuildSeconds = FPlatformTime::Seconds();
	const TArray<FShieldRailPiece> Pieces = ShieldRailLayout::MakeLayout(Base.Network);
	const double EndSeconds = FPlatformTime::Seconds();
	AddInfo(FString::Printf(
		TEXT("Ten regions: %.1f ms to plan, %.1f ms to lay out %d pieces"), (BuildSeconds - StartSeconds) * 1000.0,
		(EndSeconds - BuildSeconds) * 1000.0, Pieces.Num()));
	TestTrue(TEXT("From nothing it takes far less than a quarter of a second"), EndSeconds - StartSeconds < 0.25);
	for (const FShieldRailRegionReport& Report : Base.Regions)
	{
		TestTrue(FString::Printf(TEXT("Region %d has a route"), Report.RegionId), Report.bIsLinkedToHQ);
	}
	TestFalse(TEXT("All bends fit"), GetHasBadJunction(Base.Network));
	return true;
}

#endif
