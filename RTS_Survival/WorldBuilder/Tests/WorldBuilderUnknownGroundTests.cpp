// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrainData.h"

/** The editor tells the player when ground was painted with a texture that this version of the game does not have. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderUnknownGroundTest, "RTS.WorldBuilder.Terrain.UnknownGroundIsNoticed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderUnknownGroundTest::RunTest(const FString&)
{
	const FName Grass(TEXT("WBTest_Grass"));
	const FName Snow(TEXT("WBTest_Snow"));
	constexpr int32 Quads = 8;
	constexpr int32 SnowLayer = 1;
	constexpr int32 Vertex = 20;
	FWorldBuilderTerrainData Terrain;
	Terrain.Initialise(FIntPoint(Quads, Quads), {Grass, Snow});
	TestFalse(TEXT("A layer that nobody painted is not missed"), Terrain.GetHasPaintOutside({Grass}));
	Terrain.SetLayerWeight(SnowLayer, Vertex, FWorldBuilderTerrainData::FullWeight);
	TestTrue(TEXT("Painted snow is missed"), Terrain.GetHasPaintOutside({Grass}));
	TestFalse(TEXT("Both layers are there, in another order"), Terrain.GetHasPaintOutside({Snow, Grass}));
	return true;
}

#endif
