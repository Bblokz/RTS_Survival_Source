// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "WorldBuilderTriggerTestParts.h"


namespace WorldBuilderAttack30PlayersPrivate
{
	using EMap = EWorldBuilderMapType;
	using EShape = EWorldBuilderRegionShape;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double StartDistanceCm = 16000.0;
	constexpr double MaxActionSeconds = 0.12;
	const FVector2D South(-StartDistanceCm, 0.0);
	const FVector2D North(StartDistanceCm, 0.0);

	TSharedRef<FWorldBuilderDocument> MakeMap(const EMap Type)
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Attack 30 Players"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = Type;
		Map->Header.Starts = {{South}, {North}};
		return Map;
	}

	int32 AddCircle(FWorldBuilderDocument& Map, const TCHAR* const DisplayName, const FVector2D& Position)
	{
		FWorldBuilderPoint& Region = Map.Mission.Points.AddDefaulted_GetRef();
		Region.Key = Map.TakeKey();
		Region.Name = DisplayName;
		Region.Position = Position;
		Region.Shape = EShape::Circle;
		Region.HalfSize = FVector2D(WorldBuilderMissionLimits::NewRegionCm);
		return Region.Key;
	}

	void FillTriggers(FWorldBuilderMission& Mission)
	{
		constexpr int32 MessageLength = 60;
		const FString Words = FString::ChrN(MessageLength, TEXT('A'));
		TArray<FWorldBuilderStatement> Messages;
		Messages.Init(WorldBuilderTriggerTestParts::MakeMessage(*Words), WorldBuilderTriggerLimits::MaxActions);
		Mission.Triggers.Reserve(WorldBuilderTriggerLimits::MaxTriggers);
		for (int32 Id = 1; Id <= WorldBuilderTriggerLimits::MaxTriggers; ++Id)
		{
			Mission.Triggers.Add(WorldBuilderTriggerTestParts::MakeTrigger(Id, {}, Messages));
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30PlayersPointDragOnScriptedMapTest,
	"RTS.WorldBuilder.Attack30.PlayersPointDragOnScriptedMap", WorldBuilderAttack30PlayersPrivate::Flags)

bool FWorldBuilderAttack30PlayersPointDragOnScriptedMapTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30PlayersPrivate;
	const FVector2D Moved(0.0, 2400.0);
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap(EMap::Mission);
	const int32 PointKey = AddCircle(*Map, TEXT("Bridge"), FVector2D::ZeroVector);
	FillTriggers(Map->Mission);
	const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Map, *Catalog, [](FWorldBuilderEdit&&) {});
	Editor.PressPoint(FVector2D::ZeroVector);
	const double StartedAt = FPlatformTime::Seconds();
	Editor.HoldPoint(Moved);
	const double Seconds = FPlatformTime::Seconds() - StartedAt;
	Editor.ReleasePoint();
	const FWorldBuilderPoint* const Region = Map->Mission.FindRegion(PointKey);
	TestTrue(TEXT("The grabbed region moves to the cursor"), Region && Region->Position == Moved);
	TestTrue(FString::Printf(TEXT("Dragging one region stays responsive with %d full triggers (took %.3f s)"), Map->Mission.Triggers.Num(), Seconds),
	         Seconds < MaxActionSeconds);
	return true;
}

#endif
