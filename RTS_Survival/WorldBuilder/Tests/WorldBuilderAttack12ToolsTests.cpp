// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on undo and redo with the tools for roads and lights, which make components as soon as they are shown: they run here without the
// rest of the editor, with a history of their own.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLamp.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRoad.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderLampEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderRoadEditor.h"

namespace WorldBuilderAttack12ToolsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr bool bIsFinal = true;
	constexpr bool bStartsNew = true;
	constexpr bool bPlacesMore = true;

	struct FBench
	{
		FBench()
		{
			Document.Header.Type = EWorldBuilderMapType::Mission;
			Document.Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
			const auto Keep = [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); };
			Roads.Begin(Document, Keep, [] {});
			Lamps.Begin(Document, [](const FVector2D&) { return 0.0; }, Keep, [] {});
		}

		void PullRoad(const TArray<FVector2D>& Places, const bool bIsNew)
		{
			Roads.Press(Places[0], bIsNew);
			for (const FVector2D& Place : Places)
			{
				Roads.Hold(Place);
			}
			Roads.Release();
		}

		void PullLamp(const TArray<FVector2D>& Places)
		{
			constexpr double EyeCm = 5000.0;
			(void)Lamps.Press({FVector(Places[0], EyeCm), FVector::DownVector, Places[0]}, not bPlacesMore);
			for (const FVector2D& Place : Places)
			{
				Lamps.Hold(Place);
			}
			Lamps.Release();
		}

		/** As the editor does it: what still moves becomes a step first. */
		void Step(const bool bIsUndo)
		{
			Roads.FinishEdit();
			Lamps.FinishEdit();
			(void)(bIsUndo ? History.Undo(Document, Document.Terrain) : History.Redo(Document, Document.Terrain));
			Roads.CheckSelection();
			Lamps.CheckSelection();
		}

		FWorldBuilderDocument Document;
		FWorldBuilderHistory History;
		FWorldBuilderRoadEditor Roads;
		FWorldBuilderLampEditor Lamps;
	};

	struct FCommand
	{
		const TCHAR* Name;
		TFunction<void(FBench&)> Do;
	};

	void SelectFirstRoad(FBench& Bench)
	{
		Bench.Roads.SelectRoad(Bench.Document.Roads.IsEmpty() ? INDEX_NONE : Bench.Document.Roads[0].Key);
	}

	void SelectLastLamp(FBench& Bench)
	{
		Bench.Lamps.Select(Bench.Document.Lamps.IsEmpty() ? INDEX_NONE : Bench.Document.Lamps.Last().Key);
	}

	const FVector2D RoadFrom(-9000.0, 0.0);
	const FVector2D RoadTo(9000.0, 0.0);
	const FVector2D RoadEnd(9000.0, -9000.0);

	TArray<FCommand> GetCommands()
	{
		return {
			{TEXT("pull a point of the road"), [](FBench& B)
				{ SelectFirstRoad(B); B.PullRoad({RoadTo, RoadTo + FVector2D(0.0, 1500.0), RoadTo + FVector2D(500.0, 4000.0)}, not bStartsNew); }},
			{TEXT("other kind of road"), [](FBench& B) { SelectFirstRoad(B); B.Roads.SetKind(EWorldBuilderRoadKind::Cobbles); }},
			{TEXT("pull the slider for the width"), [](FBench& B)
				{
					SelectFirstRoad(B);
					for (const float WidthCm : {500.f, 620.f, 700.f})
					{
						B.Roads.SetWidth(WidthCm, not bIsFinal);
					}
					B.Roads.SetWidth(740.f, bIsFinal);
				}},
			{TEXT("delete a point"), [](FBench& B)
				{ SelectFirstRoad(B); B.PullRoad({RoadFrom}, not bStartsNew); B.Roads.DeleteSelected(); }},
			{TEXT("place a light and pull it"), [](FBench& B)
				{
					B.Lamps.StartPlacing(EWorldBuilderLampKind::Searchlight);
					B.PullLamp({FVector2D(2000.0, 6000.0), FVector2D(3000.0, 7000.0), FVector2D(4500.0, 7500.0)});
				}},
			{TEXT("pull the slider for the height"), [](FBench& B)
				{
					SelectLastLamp(B);
					for (const float HeightCm : {300.f, 420.f, 500.f})
					{
						B.Lamps.ChangeShown([HeightCm](FWorldBuilderLamp& Lamp) { Lamp.Look.HeightCm = HeightCm; }, not bIsFinal);
					}
					B.Lamps.ChangeShown([](FWorldBuilderLamp& Lamp) { Lamp.Look.HeightCm = 560.f; }, bIsFinal);
				}},
			{TEXT("turn a light"), [](FBench& B) { SelectLastLamp(B); B.Lamps.RotateSelected(45.f); }},
			{TEXT("duplicate a light"), [](FBench& B) { SelectLastLamp(B); B.Lamps.DuplicateSelected(); }},
			{TEXT("paste a light"), [](FBench& B)
				{
					const FWorldBuilderLamp Copied = B.Document.Lamps.IsEmpty() ? FWorldBuilderLamp() : B.Document.Lamps[0];
					(void)B.Lamps.Paste(Copied, FVector2D(-4000.0, -4000.0));
				}},
			{TEXT("delete a light"), [](FBench& B) { SelectLastLamp(B); B.Lamps.DeleteSelected(); }},
			{TEXT("delete the road"), [](FBench& B) { SelectFirstRoad(B); B.Roads.DeleteRoad(); }}
		};
	}
}

// The player changes a road and the lights with the mouse, the sliders and the buttons. Each is one step, also a slider that passes many
// values and a light that is placed and pulled in one go, and Ctrl + Z and Ctrl + Y give exactly the map from before and after.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack12RoadsAndLampsTest, "RTS.WorldBuilder.Attack12.EveryRoadAndLightCommandIsOneStep",
	WorldBuilderAttack12ToolsPrivate::Flags)

bool FWorldBuilderAttack12RoadsAndLampsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack12ToolsPrivate;
	constexpr bool bIsUndo = true;
	FBench Bench;
	Bench.PullRoad({RoadFrom}, bStartsNew);
	Bench.PullRoad({RoadTo}, not bStartsNew);
	Bench.PullRoad({RoadEnd}, not bStartsNew);
	TestEqual(TEXT("Roads after three clicks"), Bench.Document.Roads.Num(), 1);
	for (const FCommand& Command : GetCommands())
	{
		const TArray<uint8> Before = Bench.Document.ToBytes();
		const int32 StepsBefore = Bench.History.GetUndoCount();
		Command.Do(Bench);
		const TArray<uint8> After = Bench.Document.ToBytes();
		TestTrue(FString::Printf(TEXT("'%s' changes the map"), Command.Name), Before != After);
		TestEqual(FString::Printf(TEXT("Steps of undo for '%s'"), Command.Name), Bench.History.GetUndoCount() - StepsBefore, 1);
		Bench.Step(bIsUndo);
		TestTrue(FString::Printf(TEXT("Undo of '%s' gives the same file as before; now %d roads and %d lights"), Command.Name,
		                         Bench.Document.Roads.Num(), Bench.Document.Lamps.Num()), Bench.Document.ToBytes() == Before);
		Bench.Step(not bIsUndo);
		TestTrue(FString::Printf(TEXT("Redo of '%s' gives the same file as after it; now %d roads and %d lights"), Command.Name,
		                         Bench.Document.Roads.Num(), Bench.Document.Lamps.Num()), Bench.Document.ToBytes() == After);
	}
	return true;
}

#endif
