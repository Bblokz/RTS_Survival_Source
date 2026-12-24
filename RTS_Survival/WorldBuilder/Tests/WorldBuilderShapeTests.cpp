// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"

#include <limits>

namespace WorldBuilderShapeTestsPrivate
{
	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		constexpr int32 ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		constexpr int32 Quads = ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Shape test"), TEXT("Test"), ComponentsPerSide);
		Document->Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Grass")});
		return Document;
	}

	FWorldBuilderObject MakeLeaning()
	{
		FWorldBuilderObject Object;
		Object.CatalogId = TEXT("Wall");
		Object.Position = FVector2D(1200.0, -800.0);
		Object.Yaw = 30.f;
		Object.Pitch = 12.f;
		Object.Roll = -20.f;
		Object.Scale = 1.5f;
		Object.Stretch = FVector(2.0, 1.0, 0.5);
		return Object;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderObjectShapeFileTest, "RTS.WorldBuilder.ObjectShapeFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderObjectShapeFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderShapeTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
	FWorldBuilderObject Plain;
	Plain.CatalogId = TEXT("Tree");
	Document->AddObject(Plain);
	Document->AddObject(MakeLeaning());
	// Start positions may not touch the edge of the map.
	Document->Header.Starts.AddDefaulted_GetRef().Position = FVector2D(9000000.0, 0.0);
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (not TestTrue(TEXT("The file loads: ") + Error.ToString(), Loaded.IsValid() && Loaded->Objects.Num() == 2))
	{
		return false;
	}
	for (int32 Index = 0; Index < Loaded->Objects.Num(); ++Index)
	{
		FWorldBuilderObject Object = Loaded->Objects[Index];
		Object.Key = Document->Objects[Index].Key;
		TestTrue(TEXT("An object comes back as it was"), Object == Document->Objects[Index]);
	}
	const FVector2D& Start = Loaded->Header.Starts[0].Position;
	TestTrue(TEXT("A start comes back inside the map"), Start == Loaded->Header.ClampStart(Start) && Start.X > 0.0);

	FWorldBuilderObject& Odd = Document->Objects[1];
	Odd.Pitch = std::numeric_limits<float>::quiet_NaN();
	Odd.Stretch = FVector(900.0, 0.0, 1.0);
	const TSharedPtr<FWorldBuilderDocument> Limited = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (not TestTrue(TEXT("Odd shapes load"), Limited.IsValid() && Limited->Objects.Num() == 2))
	{
		return false;
	}
	const FWorldBuilderObject& Kept = Limited->Objects[1];
	TestTrue(TEXT("Every number is back in its limits"), FMath::IsFinite(Kept.Pitch)
	         && Kept.GetFullScale().GetMin() >= WorldBuilderLimits::MinObjectSideScale - UE_KINDA_SMALL_NUMBER
	         && Kept.GetFullScale().GetMax() <= WorldBuilderLimits::MaxObjectSideScale + UE_KINDA_SMALL_NUMBER);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderObjectShapeMirrorTest, "RTS.WorldBuilder.ObjectShapeMirror",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderObjectShapeMirrorTest::RunTest(const FString&)
{
	using namespace WorldBuilderShapeTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
	const FWorldBuilderObject Source = MakeLeaning();
	const FVector Up = Source.GetRotation().RotateVector(FVector::UpVector);
	const FVector Front = Source.GetRotation().RotateVector(FVector::ForwardVector);
	const auto GetMiddle = [](const FName) { return FVector2D::ZeroVector; };
	const FWorldBuilderMirrorMap Maps[] = {
		{FIntPoint(-1, 0), FIntPoint(0, -1)}, {FIntPoint(-1, 0), FIntPoint(0, 1)}, {FIntPoint(0, 1), FIntPoint(1, 0)}
	};
	for (const FWorldBuilderMirrorMap& Map : Maps)
	{
		const FWorldBuilderObject Copy = WorldBuilderMirror::CopyObject(Document->Header, Source, Map, GetMiddle);
		const auto TestSide = [&](const FVector& Side, const FVector& Local)
		{
			const FVector Wanted(Map.Apply(FVector2D(Side)), Side.Z);
			TestTrue(TEXT("The copy leans the same way as seen in the mirror"),
			         Copy.GetRotation().RotateVector(Local).Equals(Wanted, 0.001));
		};
		TestSide(Up, FVector::UpVector);
		TestSide(Front, FVector::ForwardVector);
		TestTrue(TEXT("The copy has the same size"), Copy.GetFullScale().Equals(Source.GetFullScale()));
	}
	return true;
}

#endif
