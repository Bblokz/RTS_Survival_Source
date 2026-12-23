// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "ForgeMeltTestHelpers.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ForgeMelt/ForgeMeltCrossings.h"

namespace ForgeMeltCrossingTestsPrivate
{
	constexpr double GorgeMiddle = 5000.0;
	constexpr double GorgeHalfWidth = 1000.0;

	/** @brief A network with one new channel, and what the crossings made of it. */
	struct FCase
	{
		FForgeMeltNetwork Network;
		int32 ChannelId = INDEX_NONE;
		FForgeMeltCrossingResult Result;

		TArray<double> GetLids() const
		{
			const FForgeMeltChannel* Channel = Network.FindChannel(ChannelId);
			return Channel == nullptr ? TArray<double>() : Channel->LidCentres;
		}
	};

	FCase PlanPart(const FForgeMeltRoutePart& Part, const FForgeMeltTerrain& Terrain)
	{
		FCase Case;
		FForgeMeltNetwork Before;
		// The tap only takes a channel that leaves it in its own direction.
		Before.SetTap(FVector::ZeroVector, Part.Curve.GetYawAt(0.0), 0.0);
		Case.Network = Before;
		Case.ChannelId = ForgeMeltTestHelpers::AddPart(
			Case.Network, ForgeMeltTestHelpers::GetTapId(Case.Network), Part);
		Case.Result = ForgeMeltCrossings::AddLids(Before, {Case.ChannelId}, Terrain, Case.Network);
		return Case;
	}

	FCase PlanStraight(const FVector2D& End, const FForgeMeltTerrain& Terrain)
	{
		return PlanPart(ForgeMeltTestHelpers::MakeFlowPart(FVector2D::ZeroVector, End), Terrain);
	}

	/** @return A straight channel along +X whose bed is so far above the ground. */
	FForgeMeltRoutePart MakeRaisedPart(const double Length, const double Gap)
	{
		FForgeMeltRoutePart Part = ForgeMeltTestHelpers::MakeFlowPart(FVector2D::ZeroVector, FVector2D(Length, 0.0));
		for (FForgeMeltKnot& Knot : Part.Knots)
		{
			Knot.Ground = Knot.Bed - Gap;
		}
		return Part;
	}

	/** @return Ground that is only open in an endless strip square to a direction, at some distance from the tap. */
	FForgeMeltTerrain MakeGorge(const FVector2D& Direction)
	{
		FForgeMeltTerrain Terrain;
		Terrain.GetIsPassable = [Direction](const FVector2D& Point)
		{
			return FMath::Abs(FVector2D::DotProduct(Point, Direction) - GorgeMiddle) < GorgeHalfWidth;
		};
		return Terrain;
	}

	/** @return Whether every lid of the shorter line lies on the longer one too. */
	bool GetKeepsLids(const TArray<double>& Shorter, const TArray<double>& Longer)
	{
		constexpr double Tolerance = 0.1;
		for (const double Lid : Shorter)
		{
			const bool bIsKept = Longer.ContainsByPredicate([Lid, Tolerance](const double Other)
			{
				return FMath::IsNearlyEqual(Lid, Other, Tolerance);
			});
			if (not bIsKept)
			{
				return false;
			}
		}
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltCrossingBarriersTest, "RTS.ForgeMelt.Crossings.Barriers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltCrossingBarriersTest::RunTest(const FString& Parameters)
{
	constexpr double Tolerance = 0.1;
	int32 ChannelId = INDEX_NONE;
	FForgeMeltNetwork Network = ForgeMeltTestHelpers::MakeStraightNetwork(8000.0, ChannelId);
	TestEqual(TEXT("A channel on the ground is one barrier"), ForgeMeltCrossings::GetBarriers(Network).Num(), 1);

	Network.SetLids(ChannelId, {2400.0});
	const FForgeMeltChannel* Channel = Network.FindChannel(ChannelId);
	if (not TestNotNull(TEXT("The channel is there"), Channel))
	{
		return false;
	}
	const int32 BrokenPart = Channel->GetPartAt(6000.0);
	const FVector2D BrokenRange = Channel->GetPartRange(BrokenPart);
	Network.SetPartBroken(ChannelId, BrokenPart, true);
	const TArray<FForgeMeltBarrier> Barriers = ForgeMeltCrossings::GetBarriers(Network);
	if (not TestEqual(TEXT("A lid and a destroyed part leave three barriers"), Barriers.Num(), 3))
	{
		return false;
	}
	TestEqual(TEXT("The first ends at the lid"), Barriers[0].EndDistance, 2000.0, Tolerance);
	TestEqual(TEXT("The second starts after the lid"), Barriers[1].StartDistance, 2800.0, Tolerance);
	TestEqual(TEXT("The second ends at the gap"), Barriers[1].EndDistance, BrokenRange.X, Tolerance);
	TestEqual(TEXT("The third starts after the gap"), Barriers[2].StartDistance, BrokenRange.Y, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltCrossingUnderpassTest, "RTS.ForgeMelt.Crossings.Underpass",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltCrossingUnderpassTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltCrossingTestsPrivate;
	const FCase High = PlanPart(MakeRaisedPart(20000.0, ForgeMeltRules::UnderpassBedHeight + 20.0), FForgeMeltTerrain());
	TestEqual(TEXT("A high channel blocks nothing"), ForgeMeltCrossings::GetBarriers(High.Network).Num(), 0);
	TestEqual(TEXT("A high channel needs no lid"), High.Result.LidCount, 0);
	TestFalse(TEXT("A high channel closes nothing"), High.Result.bClosesLastWay);

	const FCase Low = PlanPart(MakeRaisedPart(8000.0, ForgeMeltRules::UnderpassBedHeight - 20.0), FForgeMeltTerrain());
	TestEqual(TEXT("A lower one is a barrier"), ForgeMeltCrossings::GetBarriers(Low.Network).Num(), 1);
	TestEqual(TEXT("There is no lid on piers"), Low.Result.LidCount, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltCrossingRoadTest, "RTS.ForgeMelt.Crossings.Road",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltCrossingRoadTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltCrossingTestsPrivate;
	constexpr double Tolerance = 1.0;
	const FVector2D End(4400.0, 0.0);
	TestEqual(TEXT("A short line in the open gets no lid"), PlanStraight(End, FForgeMeltTerrain()).Result.LidCount, 0);

	FForgeMeltTerrain Terrain;
	Terrain.Roads.Add({{FVector2D(1650.0, -3000.0), FVector2D(2850.0, 3000.0)}});
	const TArray<double> Lids = PlanStraight(End, Terrain).GetLids();
	if (not TestEqual(TEXT("A road gets one lid"), Lids.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("It lies on the road"), Lids[0], 2250.0, Tolerance);

	FForgeMeltTerrain Aside;
	Aside.Roads.Add({{FVector2D(2250.0, 500.0), FVector2D(2250.0, 5000.0)}});
	TestEqual(TEXT("A road that does not cross gets none"), PlanStraight(End, Aside).Result.LidCount, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltCrossingGorgeTest, "RTS.ForgeMelt.Crossings.Gorge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltCrossingGorgeTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltCrossingTestsPrivate;
	constexpr double Tolerance = 300.0;
	const TArray<double> AllDegrees = {0.0, 30.0, 45.0, 90.0, 200.0};
	for (const double Degrees : AllDegrees)
	{
		const FVector2D Direction = ForgeMeltMath::GetDirection(FMath::DegreesToRadians(Degrees));
		const FCase Case = PlanStraight(Direction * 10000.0, MakeGorge(Direction));
		const TArray<double> Lids = Case.GetLids();
		TestFalse(FString::Printf(TEXT("The way stays open at %.0f degrees"), Degrees), Case.Result.bClosesLastWay);
		if (TestEqual(FString::Printf(TEXT("A gorge gets one lid at %.0f degrees"), Degrees), Lids.Num(), 1))
		{
			TestEqual(FString::Printf(TEXT("It lies in the middle at %.0f degrees"), Degrees), Lids[0], GorgeMiddle, Tolerance);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltCrossingClosedTest, "RTS.ForgeMelt.Crossings.ClosesLastWay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltCrossingClosedTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltCrossingTestsPrivate;
	const FForgeMeltTerrain Gorge = MakeGorge(FVector2D(1.0, 0.0));
	// Too high for a lid and too low to drive under.
	const FCase Case = PlanPart(MakeRaisedPart(10000.0, 200.0), Gorge);
	TestEqual(TEXT("No lid fits"), Case.Result.LidCount, 0);
	TestTrue(TEXT("The last way is closed"), Case.Result.bClosesLastWay);
	const FVector2D Offset = Case.Result.ClosedWayLocation - FVector2D(GorgeMiddle, 0.0);
	TestTrue(TEXT("The place is in the gorge"), Offset.Size() <= GorgeHalfWidth);

	const FCase Open = PlanPart(MakeRaisedPart(12000.0, 200.0), FForgeMeltTerrain());
	TestFalse(TEXT("A long way round is no closed way"), Open.Result.bClosesLastWay);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltCrossingStairTest, "RTS.ForgeMelt.Crossings.Stair",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltCrossingStairTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltCrossingTestsPrivate;
	constexpr int32 StepCount = 12;
	constexpr double StairStart = 2000.0;
	constexpr double WayX = 4200.0;
	FForgeMeltTerrain Terrain;
	Terrain.Roads.Add({{FVector2D(WayX, -3000.0), FVector2D(WayX, 3000.0)}});
	Terrain.GetIsPassable = [](const FVector2D& Point) { return FMath::Abs(Point.X - WayX) < GorgeHalfWidth; };

	// A stair cannot start on the tap itself.
	int32 FlowId = INDEX_NONE;
	const FForgeMeltNetwork Before = ForgeMeltTestHelpers::MakeStraightNetwork(StairStart, FlowId);
	FForgeMeltNetwork Network = Before;
	const int32 StairId = ForgeMeltTestHelpers::AddPart(
		Network, ForgeMeltTestHelpers::GetEndNodeId(Network, FlowId),
		ForgeMeltTestHelpers::MakeStairPart(FVector2D(StairStart, 0.0), 0.0, StepCount, 50.0));
	const FForgeMeltCrossingResult Result = ForgeMeltCrossings::AddLids(Before, {StairId}, Terrain, Network);
	const FForgeMeltChannel* Stair = Network.FindChannel(StairId);
	if (not TestNotNull(TEXT("The stair is there"), Stair))
	{
		return false;
	}
	TestEqual(TEXT("A stair gets no lid"), Stair->LidCentres.Num(), 0);
	TestEqual(TEXT("It counts none"), Result.LidCount, 0);
	TestTrue(TEXT("It closes the way"), Result.bClosesLastWay);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltCrossingGrowTest, "RTS.ForgeMelt.Crossings.StaysWhileGrowing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltCrossingGrowTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltCrossingTestsPrivate;
	constexpr double Longest = 20000.0;
	const TArray<double> AllDegrees = {0.0, 33.0};
	for (const double Degrees : AllDegrees)
	{
		const FVector2D Direction = ForgeMeltMath::GetDirection(FMath::DegreesToRadians(Degrees));
		TArray<double> Lids;
		for (double Length = 2000.0; Length <= Longest; Length += 100.0)
		{
			const TArray<double> NextLids = PlanStraight(Direction * Length, FForgeMeltTerrain()).GetLids();
			if (not GetKeepsLids(Lids, NextLids))
			{
				AddError(FString::Printf(TEXT("A lid moved at %.0f degrees when the line became %.0f long"), Degrees, Length));
				return false;
			}
			Lids = NextLids;
		}
		TestTrue(TEXT("A long line gets lids"), Lids.Num() >= 2);
		TestTrue(TEXT("It gets few of them"), Lids.Num() <= 5);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltCrossingCostTest, "RTS.ForgeMelt.Crossings.Cost",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltCrossingCostTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltCrossingTestsPrivate;
	constexpr double CellSize = 200.0;
	constexpr int32 RunCount = 5;
	TMap<FIntPoint, int32> AskedCells;
	FForgeMeltTerrain Terrain;
	Terrain.GetIsPassable = [&AskedCells](const FVector2D& Point)
	{
		++AskedCells.FindOrAdd(FIntPoint(FMath::FloorToInt32(Point.X / CellSize), FMath::FloorToInt32(Point.Y / CellSize)));
		return true;
	};
	const FVector2D End(20000.0, 0.0);
	PlanStraight(End, Terrain);
	int32 MostAsked = 0;
	for (const TPair<FIntPoint, int32>& Cell : AskedCells)
	{
		MostAsked = FMath::Max(MostAsked, Cell.Value);
	}
	TestEqual(TEXT("No cell is asked about twice"), MostAsked, 1);

	const double StartSeconds = FPlatformTime::Seconds();
	for (int32 RunIndex = 0; RunIndex < RunCount; ++RunIndex)
	{
		PlanStraight(End, FForgeMeltTerrain());
	}
	// Only told, as it depends on the machine and the build; the aim is 3 ms.
	AddInfo(FString::Printf(TEXT("FORGE_MELT_CROSSINGS 200 m line: %.2f ms, %d cells asked"),
	                        (FPlatformTime::Seconds() - StartSeconds) * 1000.0 / RunCount, AskedCells.Num()));
	return true;
}

#endif
