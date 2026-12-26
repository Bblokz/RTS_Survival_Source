// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailObstacles.h"
#include "ShieldRailTestHelpers.h"

namespace ShieldRailObstacleTestsPrivate
{
	constexpr double SnapDistance = 500.0;

	FShieldRailTerrain MakeTerrain(const TArray<FShieldRailObstacle>& Areas)
	{
		FShieldRailTerrain Terrain;
		Terrain.BlockedAreas = Areas;
		return Terrain;
	}

	FShieldRailObstacle MakeRock(const double X, const double Y, const double YawDegrees = 20.0)
	{
		return FShieldRailObstacle::MakeBox(FVector2D(X, Y), YawDegrees, FVector2D(220.0, 160.0));
	}

	bool GetIsClear(const FShieldRailCurve& Curve, const TArray<FShieldRailObstacle>& Areas)
	{
		constexpr double Tolerance = 5.0;
		TArray<FShieldRailFailure> Failures;
		ShieldRailPaths::FindBlockedParts(Curve, Areas, ShieldRailKit::BedHalfWidthAtGround - Tolerance, Failures);
		return Failures.IsEmpty();
	}

	// In the bend of a junction only the sleepers have to be clear; a little of the gravel may run under a rock.
	constexpr double GravelClearance = ShieldRailKit::BedHalfWidthAtGround - 60.0;

	/** @return Whether gravel or the bends of a junction lie on an obstacle. */
	bool GetIsLayoutClear(const FShieldRailNetwork& Network, const TArray<FShieldRailObstacle>& Areas)
	{
		return not ShieldRailLayout::MakeLayout(Network).ContainsByPredicate([&Areas](const FShieldRailPiece& Piece)
		{
			const bool bIsBed = Piece.Type == EShieldRailPieceType::Bed_400;
			const double Clearance = bIsBed ? GravelClearance : ShieldRailKit::HalfGauge;
			return (bIsBed || ShieldRailTestHelpers::GetIsSleeper(Piece)) &&
				Areas.ContainsByPredicate([&Piece, Clearance](const FShieldRailObstacle& Area)
				{
					return Area.GetIsWithin(FVector2D(Piece.GetLocation()), Clearance);
				});
		});
	}

	/** @return For a failed test: the pieces that are in something, with their distance. */
	FString DescribeBlocked(const FShieldRailNetwork& Network, const TArray<FShieldRailObstacle>& Areas)
	{
		FString Text;
		for (const FShieldRailPiece& Piece : ShieldRailLayout::MakeLayout(Network))
		{
			const double Distance = Areas[0].GetDistance(FVector2D(Piece.GetLocation()));
			if (Distance < GravelClearance && Piece.Type == EShieldRailPieceType::Bed_400)
			{
				Text += FString::Printf(TEXT(" bed at %s %.0f"), *Piece.GetLocation().ToCompactString(), Distance);
			}
			if (Distance < ShieldRailKit::HalfGauge && ShieldRailTestHelpers::GetIsSleeper(Piece))
			{
				Text += FString::Printf(TEXT(" sleeper at %s %.0f"), *Piece.GetLocation().ToCompactString(), Distance);
			}
		}
		return Text;
	}

	/** @return Whether the line round the base is open; the short cut between the two platforms may have a dead end. */
	bool GetHasDeadEnd(const FShieldRailNetwork& Network)
	{
		return Network.GetNodes().ContainsByPredicate([&Network](const FShieldRailNode& Node)
		{
			const bool bIsOnShortCut =
				FMath::IsNearlyEqual(Node.Location.X, 2450.0, 1.0) && FMath::Abs(Node.Location.Y) < 2000.0;
			// The track in the hall of the HQ ends there.
			const bool bIsInHall = FMath::Max(FMath::Abs(Node.Location.X), FMath::Abs(Node.Location.Y)) < 2000.0;
			return Network.GetEndsAtNode(Node.Id).Num() == 1 && not bIsOnShortCut && not bIsInHall;
		});
	}

	/** Checks a dragged track that has to get past everything. */
	void TestGoesRound(
		FAutomationTestBase& Test, const FString& Case, const TArray<FVector2D>& Line,
		const TArray<FShieldRailObstacle>& Areas)
	{
		const FShieldRailTrackPlan Plan = ShieldRailPaths::PlanDraggedTrack(
			FShieldRailNetwork(), Line, MakeTerrain(Areas), SnapDistance);
		Test.TestTrue(Case + TEXT(": it is allowed"), Plan.GetIsAllowed());
		Test.TestFalse(Case + TEXT(": it does not stop halfway"), Plan.bStopsAtObstacle);
		Test.TestTrue(Case + TEXT(": it stays clear"), GetIsClear(Plan.Curve, Areas));
		Test.TestTrue(Case + TEXT(": it has no kinks"), ShieldRailTestHelpers::GetIsSmooth(Plan.Curve));
		Test.TestTrue(Case + TEXT(": its bends fit"),
		              Plan.Curve.GetSmallestRadius() >= ShieldRailKit::SmallestRadius * 0.99);
		Test.TestTrue(Case + TEXT(": it starts and ends where it was dragged"),
		              FVector2D::Distance(Plan.Curve.GetPoint(0.0), Line[0]) < 1.0 &&
		              FVector2D::Distance(Plan.Curve.GetPoint(Plan.Curve.GetLength()), Line.Last()) < 1.0);
		double Dragged = 0.0;
		for (int32 Index = 1; Index < Line.Num(); ++Index)
		{
			Dragged += FVector2D::Distance(Line[Index - 1], Line[Index]);
		}
		Test.AddInfo(FString::Printf(TEXT("%s: %.0f dragged, %.0f laid"), *Case, Dragged, Plan.Curve.GetLength()));
		Test.TestTrue(Case + TEXT(": it is not much longer"), Plan.Curve.GetLength() < Dragged * 1.25);
	}

	/** An HQ with a factory, as large as those of the game. */
	TArray<FShieldRailRegion> MakeLargeRegions()
	{
		using ShieldRailTestHelpers::MakeRegion;
		return {
			MakeRegion(1, FVector2D::ZeroVector, 0.0, FVector2D(2000.0, 2000.0), true),
			MakeRegion(2, FVector2D(4800.0, 200.0), 0.0, FVector2D(1900.0, 1800.0))
		};
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailDragRoundTest, "RTS.ShieldRail.Obstacles.DraggedTrackGoesRound",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailDragRoundTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailObstacleTestsPrivate;
	const TArray<FVector2D> Straight = {FVector2D(0.0, 0.0), FVector2D(12000.0, 0.0)};
	TestGoesRound(*this, TEXT("A rock on the line"), Straight, {MakeRock(6000.0, 80.0)});
	TestGoesRound(*this, TEXT("A rock beside it"), Straight, {MakeRock(6000.0, 450.0)});
	TestGoesRound(*this, TEXT("A sandbag wall across it"), Straight,
	              {FShieldRailObstacle::MakeBox(FVector2D(6000.0, 200.0), 85.0, FVector2D(900.0, 60.0))});
	TestGoesRound(*this, TEXT("A wall along it"), Straight,
	              {FShieldRailObstacle::MakeBox(FVector2D(6000.0, 0.0), 5.0, FVector2D(1500.0, 60.0))});
	TestGoesRound(*this, TEXT("Rocks one after the other"), Straight,
	              {MakeRock(3000.0, 100.0), MakeRock(5200.0, -250.0, 70.0), MakeRock(8000.0, 50.0)});
	TestGoesRound(*this, TEXT("A building"), {FVector2D(0.0, 0.0), FVector2D(20000.0, 0.0)},
	              {FShieldRailObstacle::MakeBox(FVector2D(10000.0, 300.0), 15.0, FVector2D(1600.0, 1400.0))});
	TestGoesRound(*this, TEXT("A bend with a rock in it"),
	              {FVector2D(0.0, 0.0), FVector2D(6000.0, 0.0), FVector2D(9000.0, 5000.0)}, {MakeRock(6000.0, 500.0)});

	const TArray<FShieldRailObstacle> AtEnd = {MakeRock(12000.0, 0.0)};
	const FShieldRailTrackPlan OntoRock = ShieldRailPaths::PlanDraggedTrack(
		FShieldRailNetwork(), Straight, MakeTerrain(AtEnd), SnapDistance);
	TestTrue(TEXT("Dragged onto a rock it stops before it"),
	         OntoRock.GetIsAllowed() && GetIsClear(OntoRock.Curve, AtEnd) && OntoRock.Curve.GetLength() > 11000.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailDragStopTest, "RTS.ShieldRail.Obstacles.NoWayRound",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailDragStopTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailObstacleTestsPrivate;
	const TArray<FVector2D> Straight = {FVector2D(0.0, 0.0), FVector2D(12000.0, 0.0)};
	TArray<FShieldRailObstacle> Areas = {
		FShieldRailObstacle::MakeBox(FVector2D(7000.0, 0.0), 0.0, FVector2D(100.0, 40000.0)), MakeRock(3500.0, 0.0)
	};
	const FShieldRailTrackPlan Closed = ShieldRailPaths::PlanDraggedTrack(
		FShieldRailNetwork(), Straight, MakeTerrain(Areas), SnapDistance);
	TestTrue(TEXT("Before a closed wall the part up to it can be laid"), Closed.GetIsAllowed() && Closed.bStopsAtObstacle);
	TestTrue(TEXT("It goes round the rock before it"), GetIsClear(Closed.Curve, Areas));
	TestTrue(TEXT("Up to the wall"), Closed.Curve.GetPoint(Closed.Curve.GetLength()).X > 6000.0);

	FShieldRailNetwork Network;
	ShieldRailTestHelpers::AddStraight(Network, FVector2D(12000.0, 0.0), FVector2D(16000.0, 0.0));
	const FShieldRailTrackPlan FromTrack = ShieldRailPaths::PlanDraggedTrack(
		Network, Straight, MakeTerrain(Areas), SnapDistance);
	TestTrue(TEXT("With only its end joined the part at that end is laid"),
	         FromTrack.GetIsAllowed() && FromTrack.StartJoin.GetIsJoined());

	Areas = {FShieldRailObstacle::MakeBox(FVector2D(6000.0, 0.0), 0.0, FVector2D(9000.0, 2000.0))};
	const FShieldRailTrackPlan Buried = ShieldRailPaths::PlanDraggedTrack(
		FShieldRailNetwork(), Straight, MakeTerrain(Areas), SnapDistance);
	TestTrue(TEXT("Wholly inside a building nothing can be laid"), Buried.Refusal == EShieldRailRefusal::Blocked);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailJoinRoundTest, "RTS.ShieldRail.Obstacles.JoinsAndPlatforms",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailJoinRoundTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailObstacleTestsPrivate;
	FShieldRailNetwork Network;
	const int32 MainId = AddStraight(Network, FVector2D(-8000.0, 0.0), FVector2D(8000.0, 0.0));
	const TArray<FShieldRailObstacle> AtJoin = {MakeRock(0.0, 900.0)};
	const FShieldRailTrackPlan Slid = ShieldRailPaths::PlanDraggedTrack(
		Network, {FVector2D(0.0, 7000.0), FVector2D(0.0, 60.0)}, MakeTerrain(AtJoin), 1500.0);
	TestTrue(TEXT("A join behind a rock slides along the track"),
	         Slid.GetIsAllowed() && Slid.EndJoin.TrackId == MainId && not Slid.bStopsAtObstacle);
	TestTrue(TEXT("The slid track is clear"), GetIsClear(Slid.Curve, AtJoin));
	TestTrue(TEXT("Its junction too"), GetIsLayoutClear(Slid.Network, AtJoin));
	TestFalse(TEXT("All bends fit"), GetHasBadJunction(Slid.Network));

	// From an open end in the middle of a platform, away at an angle, with a rock further on.
	FShieldRailNetwork OnPlate;
	AddStraight(OnPlate, FVector2D(-6000.0, 0.0), FVector2D(0.0, 0.0));
	const TArray<FShieldRailObstacle> PlateAndRock = {
		FShieldRailObstacle::MakeBox(FVector2D(0.0, 300.0), 0.0, FVector2D(1500.0, 1300.0)), MakeRock(5500.0, 2200.0)
	};
	const FShieldRailTrackPlan Leaves = ShieldRailPaths::PlanDraggedTrack(
		OnPlate, {FVector2D(0.0, 0.0), FVector2D(3000.0, 600.0), FVector2D(9000.0, 4200.0)}, MakeTerrain(PlateAndRock),
		SnapDistance);
	TestTrue(TEXT("Over a platform and round a rock"), Leaves.GetIsAllowed() && not Leaves.bStopsAtObstacle);
	TestTrue(TEXT("Clear of the rock"), GetIsClear(Leaves.Curve, {PlateAndRock[1]}));
	TestTrue(TEXT("It keeps its join"), Leaves.StartJoin.Kind == EShieldRailJoinKind::Node);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailLoopRoundTest, "RTS.ShieldRail.Obstacles.LoopsStayClosed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailLoopRoundTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailObstacleTestsPrivate;
	// All round the base, on and beside the loop, with both regions and with the HQ alone.
	for (int32 RegionCount = 1; RegionCount <= 2; ++RegionCount)
	{
		TArray<FShieldRailRegion> Regions = MakeLargeRegions();
		Regions.SetNum(RegionCount);
		const FShieldRailNetwork Plain =
			ShieldRailBaseBuilder::UpdateBase(Regions, FShieldRailTerrain(), FShieldRailNetwork()).Network;
		int32 SpotCount = 0;
		int32 ClosedCount = 0;
		TArray<FString> OpenSpots;
		for (const FShieldRailStretch& Stretch : Plain.GetStretches())
		{
			if (Plain.FindTrack(Stretch.TrackId)->Source == EShieldRailTrackSource::Exit)
			{
				continue;
			}
			for (double Distance = 200.0; Distance < Stretch.Curve.GetLength(); Distance += 500.0)
			{
				const FVector2D Spot = Stretch.Curve.GetPoint(Distance);
				const FShieldRailTerrain Terrain = MakeTerrain({MakeRock(Spot.X, Spot.Y)});
				const FShieldRailBaseResult Base =
					ShieldRailBaseBuilder::UpdateBase(Regions, Terrain, FShieldRailNetwork());
				const bool bIsClosed = GetIsInOnePiece(Base.Network) && not GetHasDeadEnd(Base.Network) &&
					not GetHasBadJunction(Base.Network);
				// Between two platforms there is no way round: there the short cut goes, or keeps a dead end.
				const bool bIsBetween = RegionCount == 2 && FMath::Abs(Spot.X - 2450.0) < 1.0 && FMath::Abs(Spot.Y) < 2400.0;
				if (bIsBetween)
				{
					TestTrue(FString::Printf(TEXT("Both regions keep a route with a rock at %s"), *Spot.ToString()),
					         GetIsInOnePiece(Base.Network) && Base.Network.GetIsRegionLinkedToHQ(2));
				}
				SpotCount += bIsBetween ? 0 : 1;
				ClosedCount += bIsClosed && not bIsBetween ? 1 : 0;
				if (not bIsClosed && not bIsBetween)
				{
					OpenSpots.Add(Spot.ToString());
				}
				TestTrue(FString::Printf(TEXT("The loop is clear of a rock at %s, %s"), *Spot.ToString(),
				                         *DescribeBlocked(Base.Network, Terrain.BlockedAreas)),
				         GetIsLayoutClear(Base.Network, Terrain.BlockedAreas));
				const FShieldRailBaseResult Again = ShieldRailBaseBuilder::UpdateBase(Regions, Terrain, Base.Network);
				TestTrue(FString::Printf(TEXT("Updating changes nothing with a rock at %s"), *Spot.ToString()),
				         Again.NewTrackIds.IsEmpty() && GetLayoutKeys(Again.Network) == GetLayoutKeys(Base.Network));
			}
		}
		AddInfo(FString::Printf(TEXT("%d regions: closed with a rock at %d of %d spots; open at %s"), RegionCount,
		                        ClosedCount, SpotCount, *FString::Join(OpenSpots, TEXT(", "))));
		TestEqual(TEXT("The loop goes round a rock wherever it lies"), ClosedCount, SpotCount);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailLoopKeepsTest, "RTS.ShieldRail.Obstacles.BuiltLoopStays",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailLoopKeepsTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailObstacleTestsPrivate;
	const TArray<FShieldRailRegion> Regions = MakeLargeRegions();
	const FShieldRailNetwork Base = ShieldRailBaseBuilder::UpdateBase(
		Regions, MakeTerrain({MakeRock(-2450.0, 300.0)}), FShieldRailNetwork()).Network;
	const FShieldRailBaseResult WithoutRock = ShieldRailBaseBuilder::UpdateBase(Regions, FShieldRailTerrain(), Base);
	TestTrue(TEXT("Track round a rock stays when the rock is blown up"),
	         WithoutRock.NewTrackIds.IsEmpty() && GetLayoutKeys(WithoutRock.Network) == GetLayoutKeys(Base));
	const FShieldRailBaseResult WithWreck = ShieldRailBaseBuilder::UpdateBase(
		Regions, MakeTerrain({MakeRock(-2450.0, 300.0), MakeRock(4000.0, 2450.0)}), Base);
	TestTrue(TEXT("Track stays when a wreck comes to lie on it"),
	         WithWreck.NewTrackIds.IsEmpty() && GetLayoutKeys(WithWreck.Network) == GetLayoutKeys(Base));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailScatterTest, "RTS.ShieldRail.Obstacles.ScatteredRocks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailScatterTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	using namespace ShieldRailObstacleTestsPrivate;
	constexpr int32 MapCount = 12;
	constexpr int32 RockCount = 60;
	// For a build without optimisation; it is several times faster in the game.
	constexpr double LargestSeconds = 0.35;
	FRandomStream Random(1941);
	TArray<FShieldRailRegion> Regions = MakeLargeRegions();
	Regions.Add(MakeRegion(3, FVector2D(12500.0, -2600.0), 25.0, FVector2D(2200.0, 1900.0)));
	int32 LinkedCount = 0;
	int32 DragCount = 0;
	double SlowestBase = 0.0;
	double SlowestDrag = 0.0;
	for (int32 MapIndex = 0; MapIndex < MapCount; ++MapIndex)
	{
		FShieldRailTerrain Terrain;
		while (Terrain.BlockedAreas.Num() < RockCount)
		{
			const FVector2D Spot(Random.FRandRange(-6000.0, 18000.0), Random.FRandRange(-9000.0, 9000.0));
			const FShieldRailObstacle Rock = MakeRock(Spot.X, Spot.Y, Random.FRandRange(0.0, 180.0));
			const bool bIsOnPlate = Regions.ContainsByPredicate([&Rock](const FShieldRailRegion& Region)
			{
				return Region.GetOutline().GetDoesOverlap(Rock, 0.0);
			});
			if (not bIsOnPlate)
			{
				Terrain.BlockedAreas.Add(Rock);
			}
		}
		// The platform is higher than the ground, and the track lies level on it.
		Terrain.GroundHeight = [&Regions](const FVector2D& Point)
		{
			return Regions.ContainsByPredicate([&Point](const FShieldRailRegion& Region)
			{
				return Region.GetOutline().GetIsWithin(Point, 1.0);
			}) ? 12.0 : 0.0;
		};
		double StartSeconds = FPlatformTime::Seconds();
		const FShieldRailBaseResult Base = ShieldRailBaseBuilder::UpdateBase(Regions, Terrain, FShieldRailNetwork());
		SlowestBase = FMath::Max(SlowestBase, FPlatformTime::Seconds() - StartSeconds);
		LinkedCount += Base.Network.GetIsRegionLinkedToHQ(3) ? 1 : 0;
		TestTrue(FString::Printf(TEXT("Map %d: the base is clear of rocks"), MapIndex),
		         GetIsLayoutClear(Base.Network, Terrain.BlockedAreas));
		TestFalse(FString::Printf(TEXT("Map %d: all bends fit"), MapIndex), GetHasBadJunction(Base.Network));

		FShieldRailTerrain DragTerrain = Terrain;
		for (const FShieldRailRegion& Region : Regions)
		{
			DragTerrain.BlockedAreas.Add(Region.GetOutline());
		}
		StartSeconds = FPlatformTime::Seconds();
		const FShieldRailTrackPlan Plan = ShieldRailPaths::PlanDraggedTrack(
			Base.Network, {FVector2D(-5000.0, 6000.0), FVector2D(5000.0, 5000.0), FVector2D(16000.0, 6500.0)},
			DragTerrain, SnapDistance);
		SlowestDrag = FMath::Max(SlowestDrag, FPlatformTime::Seconds() - StartSeconds);
		DragCount += Plan.GetIsAllowed() && not Plan.bStopsAtObstacle ? 1 : 0;
		TestTrue(FString::Printf(TEXT("Map %d: the dragged track is clear"), MapIndex),
		         not Plan.GetIsAllowed() || GetIsClear(Plan.Curve, DragTerrain.BlockedAreas));
	}
	AddInfo(FString::Printf(
		TEXT("Of %d maps with %d rocks: %d islands linked, %d drags complete; slowest base %.1f ms, slowest drag %.1f ms"),
		MapCount, RockCount, LinkedCount, DragCount, SlowestBase * 1000.0, SlowestDrag * 1000.0));
	TestEqual(TEXT("Every island is linked"), LinkedCount, MapCount);
	TestEqual(TEXT("Every drag gets to its end"), DragCount, MapCount);

	FShieldRailTerrain Closed;
	for (int32 RockIndex = 0; RockIndex < RockCount; ++RockIndex)
	{
		Closed.BlockedAreas.Add(MakeRock(6000.0, (RockIndex - RockCount / 2) * 500.0));
	}
	const double StartSeconds = FPlatformTime::Seconds();
	const FShieldRailTrackPlan Stopped = ShieldRailPaths::PlanDraggedTrack(
		FShieldRailNetwork(), {FVector2D(0.0, 0.0), FVector2D(12000.0, 0.0)}, Closed, SnapDistance);
	const double ClosedSeconds = FPlatformTime::Seconds() - StartSeconds;
	AddInfo(FString::Printf(TEXT("A closed row of rocks: %.1f ms"), ClosedSeconds * 1000.0));
	TestTrue(TEXT("The row stops the track"), Stopped.bStopsAtObstacle);
	TestTrue(TEXT("Planning is quick enough for a preview"),
	         FMath::Max3(SlowestBase, SlowestDrag, ClosedSeconds) < LargestSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailCollectTest, "RTS.ShieldRail.Obstacles.CollectedFromTheMap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailCollectTest::RunTest(const FString& Parameters)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ShieldRailCollectTest"));
	if (not TestNotNull(TEXT("Cube"), Cube) || not TestNotNull(TEXT("World"), World))
	{
		return false;
	}
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	const auto AddCube = [World, Cube](const FVector& Location, const double YawDegrees, const FVector& Scale)
	{
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>();
		Actor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Actor->GetStaticMeshComponent()->SetStaticMesh(Cube);
		Actor->SetActorTransform(FTransform(FRotator(0.0, YawDegrees, 0.0), Location, Scale));
		return Actor;
	};
	AddCube(FVector(6000.0, 0.0, 100.0), 30.0, FVector(1.0, 12.0, 2.0));
	AddCube(FVector(6000.0, 50.0, 50.0), 30.0, FVector(0.5, 0.5, 1.0));
	AddCube(FVector(3000.0, 0.0, 5.0), 0.0, FVector(4.0, 4.0, 0.2));
	AddCube(FVector(3500.0, 0.0, 3000.0), 0.0, FVector(4.0, 4.0, 1.0));
	AddCube(FVector(-3000.0, 0.0, 100.0), 0.0, FVector(4.0, 4.0, 2.0));
	const AActor* Held = AddCube(FVector(0.0, 4000.0, 100.0), 0.0, FVector(4.0, 4.0, 2.0));
	APawn* Tank = World->SpawnActor<APawn>();
	USceneComponent* Hull = NewObject<USceneComponent>(Tank);
	Tank->SetRootComponent(Hull);
	Hull->RegisterComponent();
	AddCube(FVector(8000.0, 0.0, 100.0), 0.0, FVector(4.0, 4.0, 2.0))
		->AttachToActor(Tank, FAttachmentTransformRules::KeepWorldTransform);
	FShieldRailObstacleQuery Query;
	Query.Regions = {ShieldRailTestHelpers::MakeRegion(1, FVector2D(-3000.0, 0.0), 0.0, FVector2D(1500.0, 1500.0), true)};
	Query.IgnoredActors = {Held};
	const TArray<FVector2D> Line = {FVector2D(0.0, 0.0), FVector2D(12000.0, 0.0)};
	Query.Area = ShieldRailObstacles::GetAreaAround(Query.Regions, Line);
	FShieldRailTerrain Terrain;
	const int32 Count = ShieldRailObstacles::AddFromWorld(*World, Query, Terrain);
	TestEqual(TEXT("Only the wall counts: not what is in it, low, high up, on a platform, held or carried by a tank"), Count, 1);
	if (Count == 1)
	{
		TestTrue(TEXT("It lies turned as the wall does"),
		         Terrain.BlockedAreas[0].GetDistance(FVector2D(6000.0, 0.0) + ShieldRailMath::GetRight(
			         FMath::DegreesToRadians(30.0)) * 590.0) <= 0.0 &&
		         Terrain.BlockedAreas[0].GetDistance(FVector2D(6000.0, 590.0)) > 100.0);
		const FShieldRailTrackPlan Plan =
			ShieldRailPaths::PlanDraggedTrack(FShieldRailNetwork(), Line, Terrain, 500.0);
		TestTrue(TEXT("Track goes round it"), Plan.GetIsAllowed() && not Plan.bStopsAtObstacle);
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
