// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderDoodads.h"

namespace WorldBuilderDoodadTestsPrivate
{
	constexpr double Tolerance = 0.001;
	// The highest key that a map file may hold.
	constexpr int32 HighestKey = 100000000;

	// Where a decal draws the right side and the bottom of its picture, on its own axes.
	const FVector PictureRight = FVector::UpVector;
	const FVector PictureBottom = FVector::RightVector;

	FWorldBuilderDoodadLook MakeDecal(const bool bLooksOut)
	{
		FWorldBuilderDoodadLook Look;
		Look.DecalMaterial = FSoftObjectPath(TEXT("/Game/Test/M_Test.M_Test"));
		Look.DecalSizeCm = FVector2D(800.0, 200.0);
		Look.bDecalLooksOut = bLooksOut;
		return Look;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderDecalPlaceTest, "RTS.WorldBuilder.Doodads.DecalPlace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderDecalPlaceTest::RunTest(const FString&)
{
	using namespace WorldBuilderDoodadTestsPrivate;
	const FTransform Into = WorldBuilderDoodads::GetDecalTransform(MakeDecal(false));
	TestTrue(TEXT("Looks into the ground"), Into.TransformVector(FVector::ForwardVector).Equals(FVector::DownVector, Tolerance));
	TestTrue(TEXT("The right side is on the right"), Into.TransformVector(PictureRight).Equals(FVector::RightVector, Tolerance));
	TestTrue(TEXT("The bottom is at the back"), Into.TransformVector(PictureBottom).Equals(FVector::BackwardVector, Tolerance));

	// These materials turn the picture upside down themselves, so here the bottom of the decal is the top of the picture.
	const FTransform Out = WorldBuilderDoodads::GetDecalTransform(MakeDecal(true));
	TestTrue(TEXT("Looks out of the ground"), Out.TransformVector(FVector::ForwardVector).Equals(FVector::UpVector, Tolerance));
	TestTrue(TEXT("The right side stays on the right"), Out.TransformVector(PictureRight).Equals(FVector::RightVector, Tolerance));
	TestTrue(TEXT("The turned top is forward"), Out.TransformVector(PictureBottom).Equals(FVector::ForwardVector, Tolerance));

	const FVector Size = WorldBuilderDoodads::GetDecalBounds(MakeDecal(false)).GetSize();
	TestEqual(TEXT("The height of the picture lies forward"), Size.X, 200.0, Tolerance);
	TestEqual(TEXT("The width of the picture lies sideways"), Size.Y, 800.0, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderDecalOrderTest, "RTS.WorldBuilder.Doodads.DecalOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderDecalOrderTest::RunTest(const FString&)
{
	using namespace WorldBuilderDoodadTestsPrivate;
	constexpr int32 GhostKey = -1;
	const int32 First = WorldBuilderDoodads::GetSortOrder(0);
	const int32 Second = WorldBuilderDoodads::GetSortOrder(1);
	const int32 Last = WorldBuilderDoodads::GetSortOrder(HighestKey);
	TestTrue(TEXT("A later decal lies on top"), First < Second && Second < Last);
	TestTrue(TEXT("Decals of the match lie on top of all"), Last < 0);
	TestTrue(TEXT("The decal under the cursor is not hidden"), WorldBuilderDoodads::GetSortOrder(GhostKey) >= Last);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderDoodadEntryTest, "RTS.WorldBuilder.Doodads.Entry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderDoodadEntryTest::RunTest(const FString&)
{
	using namespace WorldBuilderDoodadTestsPrivate;
	FWorldBuilderCatalogEntry Entry;
	TestFalse(TEXT("An entry with a Blueprint has no doodad"), Entry.Doodad.GetIsSet());
	Entry.Doodad = MakeDecal(false);
	TestTrue(TEXT("A decal is a decal"), Entry.Doodad.GetIsDecal() && Entry.Doodad.GetIsSet());
	TestFalse(TEXT("A decal is no mesh"), Entry.Doodad.GetIsMesh());

	constexpr int32 FirstCategory = static_cast<int32>(EWorldBuilderCategory::Doodads);
	constexpr int32 NumCategories = static_cast<int32>(EWorldBuilderCategory::Count);
	for (int32 Index = 0; Index < NumCategories; ++Index)
	{
		const EWorldBuilderPalette Palette = WorldBuilderPalettes::Get(static_cast<EWorldBuilderCategory>(Index));
		TestTrue(TEXT("Only decals and doodads are on their tab"),
		         (Palette == EWorldBuilderPalette::Doodads) == (Index >= FirstCategory));
	}
	return true;
}

#endif
