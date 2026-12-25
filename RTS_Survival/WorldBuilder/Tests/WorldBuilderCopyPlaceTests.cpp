// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderCopyPlace.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderCopyPlaceTest, "RTS.WorldBuilder.CopyPlace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Copies of a group stay on the map without losing their distances, and never lie on the originals. */
bool FWorldBuilderCopyPlaceTest::RunTest(const FString&)
{
	constexpr double Half = 10000.0;
	constexpr double Offset = 400.0;
	const FBox2D Middle(FVector2D(-500.0), FVector2D(500.0));
	TestEqual(TEXT("In the middle"), WorldBuilderCopyPlace::FindBeside(Middle, Offset, Half), FVector2D(Offset));
	const FBox2D NorthEast(FVector2D(9000.0), FVector2D(9900.0));
	TestEqual(TEXT("In the north-east corner"), WorldBuilderCopyPlace::FindBeside(NorthEast, Offset, Half), FVector2D(-Offset));
	const FBox2D North(FVector2D(9000.0, 0.0), FVector2D(9900.0, 100.0));
	TestEqual(TEXT("At the north side"), WorldBuilderCopyPlace::FindBeside(North, Offset, Half), FVector2D(-Offset, Offset));
	const FVector2D Kept = WorldBuilderCopyPlace::KeepOnMap(Middle, FVector2D(9900.0, -9900.0), Half);
	TestEqual(TEXT("Pasted over the edge, the whole group stops there"), Kept, FVector2D(9500.0, -9500.0));
	const FBox2D Whole(FVector2D(-Half), FVector2D(Half));
	TestEqual(TEXT("A group as wide as the map stays where it is"), WorldBuilderCopyPlace::KeepOnMap(Whole, FVector2D(Offset), Half),
	          FVector2D::ZeroVector);
	return true;
}

#endif
