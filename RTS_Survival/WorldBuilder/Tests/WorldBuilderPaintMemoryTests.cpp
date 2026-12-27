// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderPaintMemory.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace WorldBuilderPaintMemoryTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr uint8 Full = FWorldBuilderTerrainData::FullWeight;
	constexpr int32 MudVertex = 5;
	constexpr int32 OtherVertex = 20;

	const FName City(TEXT("City"));
	const FName Desert(TEXT("Desert"));
	const FName Forest(TEXT("Forest"));

	TArray<FName> GetLayers(const FName Landscape)
	{
		return Landscape == City ? TArray<FName>{TEXT("Rubble"), TEXT("Mud"), TEXT("Grass")}
			: Landscape == Desert ? TArray<FName>{TEXT("Sand"), TEXT("Gravel"), TEXT("Grass")}
			: TArray<FName>{TEXT("Moss"), TEXT("Needles")};
	}

	/** A map in the builder, which goes from one landscape to the other as the screen does it. */
	struct FBench
	{
		FBench() : Map(MakeShared<FWorldBuilderDocument>())
		{
			constexpr int32 Quads = 7;
			Map->Header.LandscapeId = City;
			Map->Terrain.Initialise(FIntPoint(Quads, Quads), GetLayers(City));
		}

		void Go(const FName Landscape)
		{
			Memory.Change(Map, Landscape);
			Map->Header.LandscapeId = Landscape;
			// What UWorldBuilderTerrain does with it in the new level.
			FWorldBuilderTerrainData Shown;
			Shown.Initialise(Map->Terrain.GetQuadCount(), GetLayers(Landscape));
			WorldBuilderPaint::Convert(Map->Terrain, Shown);
			Shown.GetMutableHeights() = Map->Terrain.GetHeights();
			Map->Terrain = Shown;
		}

		void Paint(const TCHAR* const Layer, const int32 Vertex)
		{
			Map->Terrain.SetLayerWeight(Map->Terrain.GetLayerNames().IndexOfByKey(FName(Layer)), Vertex, Full);
		}

		uint8 Get(const TCHAR* const Layer, const int32 Vertex) const
		{
			return Map->Terrain.GetWeights(Map->Terrain.GetLayerNames().IndexOfByKey(FName(Layer)))[Vertex];
		}

		TSharedRef<FWorldBuilderDocument> Map;
		FWorldBuilderPaintMemory Memory;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPaintMemoryBackTest, "RTS.WorldBuilder.PaintMemory.ComesBack",
	WorldBuilderPaintMemoryTestsPrivate::Flags)

bool FWorldBuilderPaintMemoryBackTest::RunTest(const FString&)
{
	using namespace WorldBuilderPaintMemoryTestsPrivate;
	FBench Bench;
	Bench.Paint(TEXT("Mud"), MudVertex);
	Bench.Go(Desert);
	TestEqual(TEXT("The desert has no mud, so it shows its own ground there"), Bench.Get(TEXT("Sand"), MudVertex), Full);
	Bench.Go(Forest);
	Bench.Go(City);
	TestEqual(TEXT("The mud is back after two other landscapes"), Bench.Get(TEXT("Mud"), MudVertex), Full);
	TestEqual(TEXT("The rest of the city is as it was"), Bench.Get(TEXT("Rubble"), OtherVertex), Full);
	Bench.Go(Desert);
	Bench.Go(City);
	return TestEqual(TEXT("It also comes back the second time"), Bench.Get(TEXT("Mud"), MudVertex), Full);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPaintMemoryNewPaintTest, "RTS.WorldBuilder.PaintMemory.NewPaintStays",
	WorldBuilderPaintMemoryTestsPrivate::Flags)

bool FWorldBuilderPaintMemoryNewPaintTest::RunTest(const FString&)
{
	using namespace WorldBuilderPaintMemoryTestsPrivate;
	constexpr float HillCm = 400.f;
	FBench Bench;
	Bench.Paint(TEXT("Mud"), MudVertex);
	Bench.Paint(TEXT("Mud"), OtherVertex);
	Bench.Go(Desert);
	Bench.Paint(TEXT("Grass"), OtherVertex);
	Bench.Map->Terrain.GetMutableHeights()[MudVertex] = HillCm;
	constexpr int32 GravelVertex = 30;
	Bench.Paint(TEXT("Gravel"), GravelVertex);
	Bench.Go(City);
	TestEqual(TEXT("Grass that was painted in the desert is still there in the city"), Bench.Get(TEXT("Grass"), OtherVertex), Full);
	TestEqual(TEXT("Beside it the old mud is back"), Bench.Get(TEXT("Mud"), MudVertex), Full);
	TestEqual(TEXT("The ground keeps its new shape"), Bench.Map->Terrain.GetHeights()[MudVertex], HillCm);
	Bench.Go(Desert);
	return TestEqual(TEXT("The desert has its gravel again too"), Bench.Get(TEXT("Gravel"), GravelVertex), Full);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderPaintMemoryOtherMapTest, "RTS.WorldBuilder.PaintMemory.OtherMap",
	WorldBuilderPaintMemoryTestsPrivate::Flags)

bool FWorldBuilderPaintMemoryOtherMapTest::RunTest(const FString&)
{
	using namespace WorldBuilderPaintMemoryTestsPrivate;
	FBench Bench;
	Bench.Paint(TEXT("Mud"), MudVertex);
	Bench.Go(Desert);
	FBench Next;
	Bench.Map = Next.Map;
	Bench.Go(Desert);
	Bench.Go(City);
	return TestEqual(TEXT("A map never gets the paint of another one"), Bench.Get(TEXT("Rubble"), MudVertex), Full);
}

#endif
