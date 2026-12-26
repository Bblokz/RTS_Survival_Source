// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the light tool: fog and lights at the edge of the map, and what happens to the last one while the next is placed.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLamp.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFogEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderLampEditor.h"

namespace WorldBuilderAttack7LightsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr bool bPlacesMore = true;
	constexpr bool bIsFinal = true;
	constexpr double CloseCm = 1.0;

	/** The light tool on a flat map, seen from straight above. */
	struct FBench
	{
		FBench()
		{
			Document.Header.Type = EWorldBuilderMapType::Mission;
			Document.Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
			const auto Keep = [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); };
			Fog.Begin(Document, Keep, [] {});
			Lamps.Begin(Document, [](const FVector2D&) { return 0.0; }, Keep, [] {});
		}

		static FWorldBuilderLampMouse LookAt(const FVector2D& Place)
		{
			constexpr double EyeCm = 5000.0;
			return {FVector(Place, EyeCm), FVector::DownVector, Place};
		}

		void ClickLamp(const FVector2D& Place, const bool bMore)
		{
			Lamps.Press(LookAt(Place), bMore);
			Lamps.Release();
		}

		void ClickFog(const FVector2D& Place, const bool bMore)
		{
			Fog.Press(Place, bMore);
			Fog.Release();
		}

		FWorldBuilderDocument Document;
		FWorldBuilderHistory History;
		FWorldBuilderFogEditor Fog;
		FWorldBuilderLampEditor Lamps;
	};

	FVector2D FindPlace(FRandomStream& Random, const double HalfCm)
	{
		constexpr double Share = 1.1;
		const float Reach = static_cast<float>(HalfCm * Share);
		return FVector2D(Random.FRandRange(-Reach, Reach), Random.FRandRange(-Reach, Reach));
	}

	/** One thing that a player does with the fog. */
	void WorkOnFog(FRandomStream& Random, FBench& Bench, const FVector2D& Place, const FVector2D& Other)
	{
		FWorldBuilderFogEditor& Fog = Bench.Fog;
		constexpr int32 Actions = 8;
		switch (Random.RandRange(0, Actions - 1))
		{
		case 0:
			Fog.SetIsPlacing(true);
			break;
		case 1:
			Fog.DuplicateSelected();
			break;
		case 2:
			Fog.RotateSelected(Random.FRandRange(-180.f, 180.f));
			break;
		case 3:
			Fog.ChangeSelected([&Random](FWorldBuilderFog& Square) { Square.SizeCm.X = Random.FRandRange(0.f, 30000.f); }, bIsFinal);
			break;
		case 4:
			Fog.DeleteSelected();
			break;
		default:
			Fog.Press(Place, Random.RandRange(0, 1) == 0);
			Fog.Hold(Other);
			Fog.Release();
			break;
		}
	}

	/** One thing that a player does with the lights. */
	void WorkOnLamps(FRandomStream& Random, FBench& Bench, const FVector2D& Place, const FVector2D& Other)
	{
		FWorldBuilderLampEditor& Lamps = Bench.Lamps;
		constexpr int32 Actions = 8;
		constexpr int32 LastKind = static_cast<int32>(EWorldBuilderLampKind::Count) - 1;
		switch (Random.RandRange(0, Actions - 1))
		{
		case 0:
			Lamps.StartPlacing(static_cast<EWorldBuilderLampKind>(Random.RandRange(0, LastKind)));
			break;
		case 1:
			Lamps.DuplicateSelected();
			break;
		case 2:
			Lamps.RotateSelected(Random.FRandRange(-180.f, 180.f));
			break;
		case 3:
			Lamps.ChangeShown([&Random](FWorldBuilderLamp& Lamp) { Lamp.Look.HeightCm = Random.FRandRange(-100.f, 5000.f); }, bIsFinal);
			break;
		case 4:
			Lamps.DeleteSelected();
			break;
		default:
			Lamps.Press(FBench::LookAt(Place), Random.RandRange(0, 1) == 0);
			Lamps.Hold(Other);
			Lamps.Release();
			break;
		}
	}

	/** @return How many of the things have a wrong number, a place outside the map or the key of another one. */
	template <typename ElementType>
	int32 CountFaults(const TArray<ElementType>& Things, const double HalfCm, TSet<int32>& Keys,
	                  const TFunctionRef<void(ElementType&)> KeepInLimits)
	{
		int32 Faults = 0;
		for (const ElementType& Thing : Things)
		{
			ElementType Limited = Thing;
			KeepInLimits(Limited);
			bool bIsTaken = false;
			Keys.Add(Thing.Key, &bIsTaken);
			const bool bIsOnMap = Thing.Position.GetAbsMax() <= HalfCm;
			Faults += bIsTaken || not bIsOnMap || not (Limited == Thing) ? 1 : 0;
		}
		return Faults;
	}

	/** @return What is wrong with the lights and the fog, or nothing. */
	FString FindFault(const FWorldBuilderDocument& Document)
	{
		TSet<int32> Keys;
		const double HalfCm = Document.Header.GetHalfExtentCm();
		const int32 Fog = CountFaults<FWorldBuilderFog>(Document.Fog, HalfCm, Keys, &WorldBuilderFogs::KeepInLimits);
		const int32 Lamps = CountFaults<FWorldBuilderLamp>(Document.Lamps, HalfCm, Keys, &WorldBuilderLamps::KeepInLimits);
		const bool bIsTooMany = Document.Fog.Num() > WorldBuilderFogLimits::MaxSquares
			|| Document.Lamps.Num() > WorldBuilderLampLimits::MaxLamps;
		return Fog + Lamps == 0 && not bIsTooMany
			       ? FString()
			       : FString::Printf(TEXT("%d of %d squares and %d of %d lights are wrong"), Fog, Document.Fog.Num(), Lamps,
			                         Document.Lamps.Num());
	}
}

// A square of fog lies with its middle near the edge of the map. The player pulls its inner side towards the edge. What lies across from
// the pulled side must stay, but the middle is pushed back onto the map afterwards, so the whole square slides and the other side moves.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7FogAtEdgeTest, "RTS.WorldBuilder.Attack7.FogPulledAtTheMapEdge",
	WorldBuilderAttack7LightsPrivate::Flags)

bool FWorldBuilderAttack7FogAtEdgeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7LightsPrivate;
	constexpr double SideCm = 4000.0;
	constexpr double PullCm = 2000.0;
	constexpr double FromEdgeCm = 100.0;
	FBench Bench;
	FWorldBuilderFog Square;
	Square.Key = Bench.Document.TakeKey();
	Square.SizeCm = FVector2D(SideCm, SideCm);
	Square.Position = FVector2D(Bench.Document.Header.GetHalfExtentCm() - FromEdgeCm, 0.0);
	Bench.Document.Fog.Add(Square);
	Bench.Fog.Select(Square.Key);
	const FVector2D InnerSide = Square.Position - FVector2D(SideCm * 0.5, 0.0);
	Bench.Fog.Press(InnerSide, not bPlacesMore);
	Bench.Fog.Hold(InnerSide + FVector2D(PullCm, 0.0));
	Bench.Fog.Release();
	const FWorldBuilderFog& Pulled = Bench.Document.Fog[0];
	if (not TestTrue(FString::Printf(TEXT("The side was pulled, so the square is smaller than %.0f: %.0f"), SideCm, Pulled.SizeCm.X),
	                 Pulled.SizeCm.X < SideCm))
	{
		return false;
	}
	TestEqual(TEXT("The side across from the pulled one stays where it was"), Pulled.Position.X + Pulled.SizeCm.X * 0.5,
	          Square.Position.X + SideCm * 0.5, CloseCm);
	return true;
}

// The player places searchlights with Shift + click and presses R to turn the next one. That turns the light that already stands on the
// map, which the player had aimed. With fog, R turns only the next square.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7TurnNextTest, "RTS.WorldBuilder.Attack7.TurnTheNextLight",
	WorldBuilderAttack7LightsPrivate::Flags)

bool FWorldBuilderAttack7TurnNextTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7LightsPrivate;
	constexpr float Turn = 45.f;
	constexpr float CloseDegrees = 0.1f;
	const FVector2D Second(3000.0, 0.0);
	FBench Bench;
	const TArray<FWorldBuilderLamp>& Lamps = Bench.Document.Lamps;
	Bench.Lamps.StartPlacing(EWorldBuilderLampKind::Searchlight);
	Bench.ClickLamp(FVector2D::ZeroVector, bPlacesMore);
	if (not TestTrue(TEXT("One light stands and the next one waits for a click"), Lamps.Num() == 1 && Bench.Lamps.GetIsPlacing()))
	{
		return false;
	}
	const float Yaw = Lamps[0].Yaw;
	Bench.Lamps.RotateSelected(Turn);
	TestEqual(TEXT("The direction of the light that stands"), Lamps[0].Yaw, Yaw, CloseDegrees);
	Bench.ClickLamp(Second, bPlacesMore);
	if (TestEqual(TEXT("The second light is placed"), Lamps.Num(), 2))
	{
		TestEqual(TEXT("The direction of the next light"), Lamps[1].Yaw, Yaw + Turn, CloseDegrees);
	}
	return true;
}

// The player places lights with Shift + click and clicks above the horizon by mistake, then moves down with the button still held.
// Nothing was clicked, but the light that was placed last is held and slides over the map.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7SkyClickTest, "RTS.WorldBuilder.Attack7.ClickInTheSkyWhilePlacing",
	WorldBuilderAttack7LightsPrivate::Flags)

bool FWorldBuilderAttack7SkyClickTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7LightsPrivate;
	const FVector2D Stands(-6000.0, 2000.0);
	FBench Bench;
	const TArray<FWorldBuilderLamp>& Lamps = Bench.Document.Lamps;
	Bench.Lamps.StartPlacing(EWorldBuilderLampKind::StreetLamp);
	Bench.ClickLamp(Stands, bPlacesMore);
	if (not TestTrue(TEXT("One light stands and the next one waits for a click"), Lamps.Num() == 1 && Bench.Lamps.GetIsPlacing()))
	{
		return false;
	}
	FWorldBuilderLampMouse Sky;
	Sky.RayStart = FVector(0.0, 0.0, 5000.0);
	Sky.RayDirection = FVector::UpVector;
	Bench.Lamps.Press(Sky, bPlacesMore);
	Bench.Lamps.Hold(FVector2D(9000.0, 0.0));
	Bench.Lamps.Hold(FVector2D(4000.0, 0.0));
	Bench.Lamps.Release();
	TestEqual(TEXT("No light is added"), Lamps.Num(), 1);
	TestTrue(FString::Printf(TEXT("The light stays at %s and is at %s"), *Stands.ToString(), *Lamps[0].Position.ToString()),
	         Lamps[0].Position.Equals(Stands, CloseCm));
	return true;
}

// The player drags the ring of a flat searchlight to the side and back to where it was. Then everything must be as before. But the ring
// lies where the light ends, not where its middle meets the ground, and the tilt is worked out as if it did: the light dips.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7AimAndBackTest, "RTS.WorldBuilder.Attack7.AimThereAndBack",
	WorldBuilderAttack7LightsPrivate::Flags)

bool FWorldBuilderAttack7AimAndBackTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7LightsPrivate;
	constexpr double AsideCm = 1000.0;
	constexpr float CloseDegrees = 0.5f;
	FBench Bench;
	FWorldBuilderLamp Lamp;
	Lamp.Key = Bench.Document.TakeKey();
	Lamp.Look = WorldBuilderLamps::MakeLook(EWorldBuilderLampKind::Searchlight);
	Lamp.Look.Tilt = WorldBuilderLampLimits::MinTilt;
	Bench.Document.Lamps.Add(Lamp);
	Bench.Lamps.Select(Lamp.Key);
	const FWorldBuilderLamp& Now = Bench.Document.Lamps[0];
	const FVector2D Ring = WorldBuilderLamps::GetAim(Lamp);
	Bench.Lamps.Press(FBench::LookAt(Ring), not bPlacesMore);
	Bench.Lamps.Hold(Ring + FVector2D(0.0, AsideCm));
	const bool bIsAiming = FMath::Abs(Now.Yaw - Lamp.Yaw) > CloseDegrees && Now.Position == Lamp.Position;
	Bench.Lamps.Hold(Ring);
	Bench.Lamps.Release();
	if (not TestTrue(TEXT("The ring is held and turns the light"), bIsAiming))
	{
		return false;
	}
	TestEqual(TEXT("The direction after going there and back"), Now.Yaw, Lamp.Yaw, CloseDegrees);
	TestEqual(TEXT("The tilt after going there and back"), Now.Look.Tilt, Lamp.Look.Tilt, CloseDegrees);
	return true;
}

// The player places lights and fog with Shift + click and sets the one that stands to be off, or hidden, at the start, for a trigger.
// The panel says "Selected light", but every one that is placed after it is off too, and in the match they are missing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7OffAtStartTest, "RTS.WorldBuilder.Attack7.OffAtTheStartIsForOne",
	WorldBuilderAttack7LightsPrivate::Flags)

bool FWorldBuilderAttack7OffAtStartTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7LightsPrivate;
	const FVector2D First(-9000.0, 0.0);
	const FVector2D Second(9000.0, 0.0);
	FBench Bench;
	const TArray<FWorldBuilderLamp>& Lamps = Bench.Document.Lamps;
	Bench.Lamps.StartPlacing(EWorldBuilderLampKind::StreetLamp);
	Bench.ClickLamp(First, bPlacesMore);
	Bench.Lamps.ChangeShown([](FWorldBuilderLamp& Lamp) { Lamp.bIsOffAtStart = true; }, bIsFinal);
	Bench.ClickLamp(Second, bPlacesMore);
	if (TestEqual(TEXT("Two lights are placed"), Lamps.Num(), 2))
	{
		TestFalse(TEXT("The second light is off at the start"), Lamps[1].bIsOffAtStart);
	}
	const TArray<FWorldBuilderFog>& Fog = Bench.Document.Fog;
	Bench.Fog.SetIsPlacing(true);
	Bench.ClickFog(First, bPlacesMore);
	Bench.Fog.ChangeSelected([](FWorldBuilderFog& Square) { Square.bIsHiddenAtStart = true; }, bIsFinal);
	Bench.ClickFog(Second, bPlacesMore);
	if (TestTrue(TEXT("Two squares of fog are placed and the first is hidden"), Fog.Num() == 2 && Fog[0].bIsHiddenAtStart))
	{
		TestFalse(TEXT("The second square of fog is hidden at the start"), Fog[1].bIsHiddenAtStart);
	}
	return true;
}

// The player works on the lights and the fog for a while, also at the edge and with full lists, and takes everything back. Nothing may
// leave the map, pass its limits or share its key, because a trigger finds a light by its key.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7RandomLightsTest, "RTS.WorldBuilder.Attack7.RandomLightWork",
	WorldBuilderAttack7LightsPrivate::Flags)

bool FWorldBuilderAttack7RandomLightsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7LightsPrivate;
	constexpr int32 Seeds = 8;
	// Fewer than the steps that undo keeps.
	constexpr int32 Actions = 150;
	constexpr int32 Free = 3;
	for (int32 Seed = 1; Seed <= Seeds; ++Seed)
	{
		FRandomStream Random(Seed);
		FBench Bench;
		FWorldBuilderDocument& Document = Bench.Document;
		const double HalfCm = Document.Header.GetHalfExtentCm();
		for (int32 Index = 0; Index < WorldBuilderLampLimits::MaxLamps - Free; ++Index)
		{
			Document.Lamps.AddDefaulted_GetRef().Key = Document.TakeKey();
		}
		for (int32 Index = 0; Index < WorldBuilderFogLimits::MaxSquares - Free; ++Index)
		{
			Document.Fog.AddDefaulted_GetRef().Key = Document.TakeKey();
		}
		const TArray<FWorldBuilderLamp> FirstLamps = Document.Lamps;
		const TArray<FWorldBuilderFog> FirstFog = Document.Fog;
		for (int32 Index = 0; Index < Actions; ++Index)
		{
			const FVector2D Place = FindPlace(Random, HalfCm);
			const FVector2D Other = FindPlace(Random, HalfCm);
			(Random.RandRange(0, 1) == 0 ? WorkOnFog : WorkOnLamps)(Random, Bench, Place, Other);
			const FString Fault = FindFault(Document);
			if (not TestTrue(FString::Printf(TEXT("Seed %d, action %d: %s"), Seed, Index, *Fault), Fault.IsEmpty()))
			{
				return false;
			}
		}
		const TArray<FWorldBuilderLamp> LastLamps = Document.Lamps;
		const TArray<FWorldBuilderFog> LastFog = Document.Fog;
		while (Bench.History.Undo(Document, Document.Terrain)) {}
		TestTrue(FString::Printf(TEXT("Seed %d: undo gives the first map"), Seed), Document.Lamps == FirstLamps && Document.Fog == FirstFog);
		while (Bench.History.Redo(Document, Document.Terrain)) {}
		TestTrue(FString::Printf(TEXT("Seed %d: redo gives the last map"), Seed), Document.Lamps == LastLamps && Document.Fog == LastFog);
	}
	return true;
}

#endif
