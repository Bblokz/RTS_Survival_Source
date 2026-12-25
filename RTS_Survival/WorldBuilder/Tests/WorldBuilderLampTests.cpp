// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/DirectionalLightComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutoMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderLampEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderCloudShadows.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderLight.h"
#include "WorldBuilderOldFiles.h"

#include <limits>

namespace WorldBuilderLampTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	// Lights and light function; the numbers are in the map files.
	const TSet<uint8> LightSections = {16, 17};
	constexpr double Close = 0.1;

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		constexpr int32 ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Light test"), TEXT("Test"), ComponentsPerSide);
		constexpr int32 Quads = ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		Document->Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Grass")});
		return Document;
	}

	FWorldBuilderLamp MakeLamp(FWorldBuilderDocument& Document, const FVector2D& Position, const float Yaw,
	                           const EWorldBuilderLampKind Kind)
	{
		FWorldBuilderLamp Lamp;
		Lamp.Key = Document.TakeKey();
		Lamp.Position = Position;
		Lamp.Yaw = Yaw;
		Lamp.Look = WorldBuilderLamps::MakeLook(Kind);
		return Lamp;
	}

	bool GetIsInLimits(const FWorldBuilderLamp& Lamp)
	{
		FWorldBuilderLamp Limited = Lamp;
		WorldBuilderLamps::KeepInLimits(Limited);
		return Limited == Lamp;
	}

	/** The lights of a flat map with a mouse that looks straight down, and an undo history. */
	struct FBench
	{
		FBench()
			: Document(MakeMap())
		{
			Lamps.Begin(*Document, [](const FVector2D&) { return 0.0; },
			            [this](FWorldBuilderEdit&& Edit) { Keep(MoveTemp(Edit)); }, [] {});
		}

		void Keep(FWorldBuilderEdit&& Edit)
		{
			if (not Edit.GetIsEmpty())
			{
				History.Add(MoveTemp(Edit));
			}
		}

		bool Click(const FVector2D& Place)
		{
			const bool bIsForLamps = Press(Place);
			Lamps.Release();
			return bIsForLamps;
		}

		bool Press(const FVector2D& Place)
		{
			constexpr double EyeHeight = 5000.0;
			constexpr bool bPlacesMore = false;
			return Lamps.Press({FVector(Place, EyeHeight), FVector::DownVector, Place}, bPlacesMore);
		}

		void Drag(const FVector2D& From, const FVector2D& To)
		{
			Press(From);
			Lamps.Hold(To);
			Lamps.Release();
		}

		TSharedRef<FWorldBuilderDocument> Document;
		FWorldBuilderHistory History;
		FWorldBuilderLampEditor Lamps;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderLampFileTest, "RTS.WorldBuilder.LampFile", WorldBuilderLampTestsPrivate::Flags)

bool FWorldBuilderLampFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderLampTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderLampKind::Count); ++Index)
	{
		Document->Lamps.Add(MakeLamp(*Document, FVector2D(Index * 500.0, -Index * 250.0), Index * 30.f,
		                             static_cast<EWorldBuilderLampKind>(Index)));
		TestTrue(TEXT("A ready-made light is inside the limits"), GetIsInLimits(Document->Lamps.Last()));
	}
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (not TestTrue(TEXT("The file loads: ") + Error.ToString(), Loaded.IsValid() && Loaded->Lamps.Num() == Document->Lamps.Num()))
	{
		return false;
	}
	TSet<int32> Keys;
	for (int32 Index = 0; Index < Loaded->Lamps.Num(); ++Index)
	{
		FWorldBuilderLamp Lamp = Loaded->Lamps[Index];
		Keys.Add(Lamp.Key);
		Lamp.Key = Document->Lamps[Index].Key;
		TestTrue(TEXT("A light comes back as it was"), Lamp == Document->Lamps[Index]);
	}
	TestEqual(TEXT("Every light has a key of its own"), Keys.Num(), Loaded->Lamps.Num());

	const TSharedPtr<FWorldBuilderDocument> Old =
		FWorldBuilderDocument::FromBytes(FWorldBuilderOldFile::Make(Document->ToBytes(), LightSections), Error);
	if (TestTrue(TEXT("A file from before the lights loads: ") + Error.ToString(), Old.IsValid()))
	{
		TestTrue(TEXT("It has no lights"), Old->Lamps.IsEmpty());
		TestTrue(TEXT("It keeps the clouds of its landscape"), Old->LightFunction == FWorldBuilderLightFunction());
		TestTrue(TEXT("The rest is there"), Old->Header.Name == Document->Header.Name && Old->Lighting == Document->Lighting);
	}

	FWorldBuilderLamp& Odd = Document->Lamps[0];
	Odd.Position = FVector2D(99000.0, -99000.0);
	Odd.Yaw = std::numeric_limits<float>::infinity();
	Odd.Look.Color = FLinearColor(-5.f, std::numeric_limits<float>::quiet_NaN(), 900.f);
	Odd.Look.Brightness = 1000.f;
	Odd.Look.RadiusCm = std::numeric_limits<float>::infinity();
	Odd.Look.HeightCm = -4000.f;
	Odd.Look.Cone = std::numeric_limits<float>::quiet_NaN();
	const TSharedPtr<FWorldBuilderDocument> Limited = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (not TestTrue(TEXT("An odd light loads"), Limited.IsValid() && Limited->Lamps.Num() == Document->Lamps.Num()))
	{
		return false;
	}
	const double Half = Limited->Header.GetHalfExtentCm();
	TestTrue(TEXT("Every number is back in its limits"), GetIsInLimits(Limited->Lamps[0]));
	TestTrue(TEXT("A light far away comes back to the edge"), Limited->Lamps[0].Position.Equals(FVector2D(Half, -Half), Close));

	Document->Lamps[1].Look.Shape = static_cast<EWorldBuilderLampShape>(200);
	TestFalse(TEXT("A file with an unknown shape is refused"), FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error).IsValid());
	const FWorldBuilderLamp Copy = Document->Lamps[2];
	Document->Lamps.Init(Copy, WorldBuilderLampLimits::MaxLamps + 1);
	TestFalse(TEXT("A file with too many lights is refused"), FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderLampAimTest, "RTS.WorldBuilder.LampAim", WorldBuilderLampTestsPrivate::Flags)

bool FWorldBuilderLampAimTest::RunTest(const FString&)
{
	using namespace WorldBuilderLampTestsPrivate;
	FWorldBuilderLamp Lamp;
	Lamp.Look = WorldBuilderLamps::MakeLook(EWorldBuilderLampKind::Searchlight);
	Lamp.Position = FVector2D(1000.0, 500.0);
	const FVector2D Place(1000.0, 1700.0);
	WorldBuilderLamps::AimAt(Lamp, Place);
	TestTrue(TEXT("It shines the way of the place"), FMath::IsNearlyEqual(Lamp.Yaw, 90.f, 0.1f));
	TestTrue(TEXT("Its middle meets the ground there"), WorldBuilderLamps::GetAim(Lamp).Equals(Place, 1.0));
	WorldBuilderLamps::AimAt(Lamp, Lamp.Position);
	TestTrue(TEXT("Straight down it keeps its direction"), FMath::IsNearlyEqual(Lamp.Yaw, 90.f, 0.1f)
		&& FMath::IsNearlyEqual(Lamp.Look.Tilt, WorldBuilderLampLimits::MaxTilt));
	WorldBuilderLamps::AimAt(Lamp, FVector2D(90000.0, 500.0));
	const double Reached = FVector2D::Distance(WorldBuilderLamps::GetAim(Lamp), Lamp.Position);
	TestTrue(TEXT("Its middle stays within its reach"), Reached <= Lamp.Look.RadiusCm);
	for (int32 Rhythm = 0; Rhythm < static_cast<int32>(EWorldBuilderLampRhythm::Count); ++Rhythm)
	{
		float Least = 10.f;
		float Most = 0.f;
		for (int32 Step = 0; Step < 400; ++Step)
		{
			constexpr double StepSeconds = 0.05;
			const float Share = WorldBuilderLamps::GetRhythm(static_cast<EWorldBuilderLampRhythm>(Rhythm), 3, Step * StepSeconds);
			Least = FMath::Min(Least, Share);
			Most = FMath::Max(Most, Share);
		}
		TestTrue(TEXT("The brightness stays between dark and a little over its full strength"), Least > 0.f && Most < 1.3f);
		TestEqual(TEXT("Only a steady light does not change"), Most - Least < 0.05f, Rhythm == 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderLampEditTest, "RTS.WorldBuilder.LampEdit", WorldBuilderLampTestsPrivate::Flags)

bool FWorldBuilderLampEditTest::RunTest(const FString&)
{
	using namespace WorldBuilderLampTestsPrivate;
	FBench Bench;
	const TArray<FWorldBuilderLamp>& Lamps = Bench.Document->Lamps;
	Bench.Lamps.StartPlacing(EWorldBuilderLampKind::Searchlight);
	TestTrue(TEXT("The first click places"), Bench.Click(FVector2D(1000.0, 0.0)) && Lamps.Num() == 1);
	TestFalse(TEXT("One click places one light"), Bench.Lamps.GetIsPlacing());
	if (Lamps.Num() != 1)
	{
		return false;
	}
	const FWorldBuilderLamp Placed = Lamps[0];
	TestTrue(TEXT("The placed light is selected"), Bench.Lamps.GetSelected() == &Lamps[0]);
	const FVector2D Aim = WorldBuilderLamps::GetAim(Placed);
	Bench.Drag(Aim, FVector2D(1000.0, 2000.0));
	TestTrue(TEXT("Dragging the ring aims"), WorldBuilderLamps::GetAim(Lamps[0]).Equals(FVector2D(1000.0, 2000.0), 5.0)
		&& Lamps[0].Position == Placed.Position);
	Bench.Drag(Placed.Position, FVector2D(-3000.0, 400.0));
	TestTrue(TEXT("Dragging the light moves it"), Lamps[0].Position.Equals(FVector2D(-3000.0, 400.0), Close));
	TestFalse(TEXT("A click beside it lets go"), Bench.Click(FVector2D(9000.0, 9000.0)));
	TestTrue(TEXT("Nothing is selected then"), Bench.Lamps.GetSelected() == nullptr);

	// From the side the bulb is far from the place on the ground behind it.
	const FVector Bulb(Lamps[0].Position, Lamps[0].Look.HeightCm);
	const FVector Eye = Bulb + FVector(4000.0, 0.0, 1500.0);
	constexpr bool bPlacesMore = false;
	TestTrue(TEXT("The bulb is clicked from the side"),
	         Bench.Lamps.Press({Eye, (Bulb - Eye).GetSafeNormal(), FVector2D(-9000.0, 400.0)}, bPlacesMore));
	Bench.Lamps.Release();

	Bench.Lamps.DuplicateSelected();
	TestTrue(TEXT("A copy has the same look and is selected"), Lamps.Num() == 2 && Lamps[1].Look == Lamps[0].Look
		&& Bench.Lamps.GetSelected() == &Lamps[1] && Lamps[1].Key != Lamps[0].Key);
	Bench.Lamps.DeleteSelected();
	TestEqual(TEXT("Delete takes away one"), Lamps.Num(), 1);
	const FWorldBuilderLamp Copied = Lamps[0];
	const FVector2D Elsewhere(2000.0, -2500.0);
	TestTrue(TEXT("A pasted light stands where the player wants it"), Bench.Lamps.Paste(Copied, Elsewhere) && Lamps.Num() == 2
		&& Lamps[1].Position.Equals(Elsewhere, Close) && Lamps[1].Look == Copied.Look && Lamps[1].Key != Copied.Key
		&& Bench.Lamps.GetSelected() == &Lamps[1]);
	Bench.Lamps.DeleteSelected();
	const int32 Steps = Bench.History.GetUndoCount();
	Bench.Lamps.Select(Lamps[0].Key);
	Bench.Lamps.ChangeShown([](FWorldBuilderLamp& Lamp) { Lamp.Look.Brightness = 1.f; }, false);
	Bench.Lamps.ChangeShown([](FWorldBuilderLamp& Lamp) { Lamp.Look.Brightness = 100.f; }, true);
	TestEqual(TEXT("A slider makes one step"), Bench.History.GetUndoCount(), Steps + 1);
	TestEqual(TEXT("Its value stays in the limits"), Lamps[0].Look.Brightness, WorldBuilderLampLimits::MaxBrightness);
	while (Bench.History.Undo(*Bench.Document, Bench.Document->Terrain))
	{
		Bench.Lamps.CheckSelection();
	}
	TestTrue(TEXT("Undo takes all lights away"), Lamps.IsEmpty() && not Bench.Lamps.GetSelected());
	Bench.History.Redo(*Bench.Document, Bench.Document->Terrain);
	TestTrue(TEXT("Redo brings the first one back"), Lamps.Num() == 1 && Lamps[0] == Placed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderLampMirrorTest, "RTS.WorldBuilder.LampMirror", WorldBuilderLampTestsPrivate::Flags)

bool FWorldBuilderLampMirrorTest::RunTest(const FString&)
{
	using namespace WorldBuilderLampTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
	const TArray<FWorldBuilderLamp> Laid = {
		MakeLamp(*Document, FVector2D(-5000.0, 2000.0), 30.f, EWorldBuilderLampKind::Searchlight),
		// Stands in the north, where the copy goes.
		MakeLamp(*Document, FVector2D(6000.0, 1000.0), 0.f, EWorldBuilderLampKind::CampFire),
		MakeLamp(*Document, FVector2D(0.0, -3000.0), 0.f, EWorldBuilderLampKind::StreetLamp)
	};
	Document->Lamps = Laid;
	const auto GetMiddle = [](FName) { return FVector2D::ZeroVector; };
	FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Skirmish);
	Options.Way = EWorldBuilderMirrorWay::Flip;
	Options.Side = EWorldBuilderMirrorSide::South;
	FWorldBuilderEdit Edit;
	WorldBuilderMirror::MirrorContent(Options, GetMiddle, *Document, Edit);
	if (not TestEqual(TEXT("One copy, and the light on the seam is its own"), Document->Lamps.Num(), 3))
	{
		return false;
	}
	const FWorldBuilderLamp& Copy = Document->Lamps.Last();
	TestTrue(TEXT("The copy stands across"), Copy.Position.Equals(FVector2D(5000.0, 2000.0), Close));
	TestTrue(TEXT("It shines as in a mirror"), FMath::IsNearlyEqual(Copy.Yaw, 150.f, 0.1f));
	TestTrue(TEXT("Undo has the lights from before"), Edit.LampsBefore.IsSet() && Edit.LampsBefore.GetValue() == Laid);
	FWorldBuilderEdit Again;
	WorldBuilderMirror::MirrorContent(Options, GetMiddle, *Document, Again);
	TestFalse(TEXT("Mirroring twice changes nothing"), Again.LampsAfter.IsSet());

	// Brighter while mirroring is on: the twin follows.
	const TArray<FWorldBuilderLamp> Before = Document->Lamps;
	Document->Lamps[0].Look.Brightness = 1.f;
	FWorldBuilderEdit Change;
	Change.LampsBefore = Before;
	Change.LampsAfter = Document->Lamps;
	FWorldBuilderEdit Follow;
	WorldBuilderAutoMirror::CopyContent(Options, GetMiddle, Change, *Document, Follow);
	const int32 Changed = Document->Lamps.FilterByPredicate([](const FWorldBuilderLamp& Lamp) { return Lamp.Look.Brightness == 1.f; }).Num();
	TestTrue(TEXT("The twin gets the same brightness"), Document->Lamps.Num() == Before.Num() && Changed == 2);
	TestTrue(TEXT("The change of the twin can be undone"), Follow.LampsAfter.IsSet());

	Document->Lamps = Laid;
	Options.bLamps = false;
	FWorldBuilderEdit Off;
	WorldBuilderMirror::MirrorContent(Options, GetMiddle, *Document, Off);
	TestTrue(TEXT("Without the option the lights stay"), Document->Lamps == Laid && not Off.LampsAfter.IsSet());

	Document->Lamps.Reset();
	for (int32 Index = 0; Index < WorldBuilderLampLimits::MaxLamps; ++Index)
	{
		Document->Lamps.Add(MakeLamp(*Document, FVector2D(-5000.0, Index * 100.0), 0.f, EWorldBuilderLampKind::CampFire));
	}
	Options.bLamps = true;
	TestFalse(TEXT("Too many lights are refused"), WorldBuilderMirror::FindProblem(*Document, Options, GetMiddle).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderLightFunctionFileTest, "RTS.WorldBuilder.LightFunction",
	WorldBuilderLampTestsPrivate::Flags)

bool FWorldBuilderLightFunctionFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderLampTestsPrivate;
	using namespace WorldBuilderLightFunctions;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
	TestTrue(TEXT("A new map has the clouds of its landscape"), Document->LightFunction.Kind == EWorldBuilderLightFunction::Landscape);
	FText Error;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderLightFunction::Count); ++Index)
	{
		Document->LightFunction = Make(static_cast<EWorldBuilderLightFunction>(Index));
		FWorldBuilderLightFunction Limited = Document->LightFunction;
		KeepInLimits(Limited);
		TestTrue(TEXT("The usual settings are inside the limits"), Limited == Document->LightFunction);
		const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
		TestTrue(TEXT("It comes back as it was"), Loaded.IsValid() && Loaded->LightFunction == Document->LightFunction);
	}

	FWorldBuilderLightFunction& Function = Document->LightFunction;
	Function = Make(EWorldBuilderLightFunction::Masks);
	ToggleMask(Function, EWorldBuilderCloudMask::Broad);
	TestEqual(TEXT("The last mask stays"), Function.Layers.Num(), 1);
	ToggleMask(Function, EWorldBuilderCloudMask::Smoky);
	ToggleMask(Function, EWorldBuilderCloudMask::Puffy);
	ToggleMask(Function, EWorldBuilderCloudMask::Veined);
	TestEqual(TEXT("No more masks than fit"), Function.Layers.Num(), WorldBuilderCloudLimits::MaxMasks);
	const TSharedPtr<FWorldBuilderDocument> Several = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	TestTrue(TEXT("Several masks come back"), Several.IsValid() && Several->LightFunction == Function);
	ToggleMask(Function, EWorldBuilderCloudMask::Broad);
	TestTrue(TEXT("A mask can be taken away"), Function.Layers.Num() == 2 && not Function.FindLayer(EWorldBuilderCloudMask::Broad));

	Function.Set(EWorldBuilderCloudSetting::Strength, std::numeric_limits<float>::infinity());
	Function.Set(EWorldBuilderCloudSetting::DetailSize, 77.f);
	Function.Layers[0].SizeCm = -5.f;
	Function.Layers[1].DriftCm = std::numeric_limits<float>::quiet_NaN();
	const TSharedPtr<FWorldBuilderDocument> Odd = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (not TestTrue(TEXT("Odd numbers load"), Odd.IsValid() && Odd->LightFunction.Layers.Num() == 2))
	{
		return false;
	}
	FWorldBuilderLightFunction Limited = Odd->LightFunction;
	KeepInLimits(Limited);
	TestTrue(TEXT("They are back in their limits"), Limited == Odd->LightFunction);
	TestEqual(TEXT("A setting that it does not have is taken out"), Odd->LightFunction.Get(EWorldBuilderCloudSetting::DetailSize), 0.f);

	FWorldBuilderEdit Edit;
	Edit.LightFunctionBefore = FWorldBuilderLightFunction();
	Edit.LightFunctionAfter = Function;
	TestFalse(TEXT("A change of the clouds is an edit"), Edit.GetIsEmpty());
	FWorldBuilderHistory History;
	History.Add(MoveTemp(Edit));
	History.Undo(*Document, Document->Terrain);
	TestTrue(TEXT("Undo brings the clouds of the landscape back"), Function == FWorldBuilderLightFunction());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderCloudShadowsTest, "RTS.WorldBuilder.CloudShadows", WorldBuilderLampTestsPrivate::Flags)

bool FWorldBuilderCloudShadowsTest::RunTest(const FString&)
{
	using namespace WorldBuilderLightFunctions;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderCloudMask::Count); ++Index)
	{
		TestNotNull(TEXT("Every mask has a picture"), WorldBuilderCloudShadows::LoadMask(static_cast<EWorldBuilderCloudMask>(Index)));
	}
	UDirectionalLightComponent* const Sun = NewObject<UDirectionalLightComponent>();
	const FWorldBuilderDefaultClouds Defaults = WorldBuilderCloudShadows::ReadDefaults(*Sun);
	for (int32 Index = static_cast<int32>(EWorldBuilderLightFunction::Masks); Index < static_cast<int32>(EWorldBuilderLightFunction::Count); ++Index)
	{
		const FWorldBuilderLightFunction Function = Make(static_cast<EWorldBuilderLightFunction>(Index));
		WorldBuilderCloudShadows::Apply(*Sun, Defaults, Function);
		const UMaterialInstanceDynamic* const Look = Cast<UMaterialInstanceDynamic>(Sun->LightFunctionMaterial);
		if (not TestNotNull(TEXT("Every light function has a material"), Look))
		{
			continue;
		}
		WorldBuilderCloudShadows::Apply(*Sun, Defaults, Function);
		TestTrue(TEXT("The same light function keeps its material"), Sun->LightFunctionMaterial == Look);
		float Strength = 0.f;
		TestTrue(TEXT("The material has the setting"), Look->Parent->GetScalarParameterValue(FName(TEXT("Strength")), Strength));
		TestEqual(TEXT("The usual strength is that of the material"), Strength, Function.Get(EWorldBuilderCloudSetting::Strength), 0.01f);
	}
	WorldBuilderCloudShadows::Apply(*Sun, Defaults, Make(EWorldBuilderLightFunction::None));
	TestNull(TEXT("None takes the clouds away"), Sun->LightFunctionMaterial.Get());
	WorldBuilderCloudShadows::Apply(*Sun, Defaults, FWorldBuilderLightFunction());
	TestEqual(TEXT("The landscape brings its own fade back"), Sun->LightFunctionFadeDistance, Defaults.FadeDistanceCm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderShownLightTest, "RTS.WorldBuilder.ShownLight", WorldBuilderLampTestsPrivate::Flags)

bool FWorldBuilderShownLightTest::RunTest(const FString&)
{
	FWorldBuilderLighting Own;
	Own.bIsCustom = true;
	Own.SunYaw = 12.f;
	const FWorldBuilderDefaultLight NoSun;
	TestTrue(TEXT("The own light of a map is shown as it is"), WorldBuilderLight::GetShown(NoSun, Own) == Own);
	TestFalse(TEXT("A new map has no light of its own in its file"), FWorldBuilderLighting().bIsCustom);
	return true;
}

#endif
