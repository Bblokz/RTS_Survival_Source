// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on marks on the minimap at places that only the match knows, in a mission for one player. A small empty world with a minimap: no
// level. Loads the icons of the minimap.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconDataAsset.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/RTSMinimapDeveloperSettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMissionSubsystem.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerEffects.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerWorld.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "UObject/UnrealType.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack5MarksPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 FirstMark = 0;
	constexpr int32 SecondMark = 1;
	constexpr int32 TakeAway = 2;
	// The triggers of the map: another one first, because a wrong number of an action can name the trigger before.
	constexpr int32 Tested = 1;
	constexpr int32 TriggerCount = 2;

	/** Keeps the messages about what a real level has and this one has not out of the way: they would stop the test. */
	struct FQuietLog
	{
		ELogVerbosity::Type Before;

		FQuietLog()
			: Before(LogRTS.GetVerbosity())
		{
			RTSFunctionLibrary::PushModalDialogSuppression();
			LogRTS.SetVerbosity(ELogVerbosity::NoLogging);
		}

		~FQuietLog()
		{
			LogRTS.SetVerbosity(Before);
			RTSFunctionLibrary::PopModalDialogSuppression();
		}

		FQuietLog(const FQuietLog&) = delete;
		FQuietLog& operator=(const FQuietLog&) = delete;
	};

	/** A mission for one player whose triggers mark two places and take the marks away. */
	struct FMarkedMatch
	{
		UWorld* World = nullptr;
		AFowManager* Minimap = nullptr;
		UWorldBuilderTerrain* Terrain = nullptr;
		TSharedRef<FWorldBuilderDocument> Map;
		// Goes before the world does.
		TUniquePtr<FWorldBuilderTriggerWorld> Triggers;

		FMarkedMatch()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			constexpr bool bInformEngine = false;
			World = UWorld::CreateWorld(EWorldType::Game, bInformEngine);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			FillMap();
			Terrain = NewObject<UWorldBuilderTerrain>();
			Terrain->GetMutableData().Initialise(FIntPoint(4, 4), {TEXT("Ground")});
			UWorldBuilderMissionSubsystem* const Mission = World->GetSubsystem<UWorldBuilderMissionSubsystem>();
			Minimap = World->SpawnActor<AFowManager>();
			if (IsValid(Mission) && IsValid(Minimap))
			{
				GiveIcons();
				Mission->StartMission(Map, *Terrain);
				Triggers = MakeUnique<FWorldBuilderTriggerWorld>(*Mission);
			}
		}

		~FMarkedMatch()
		{
			constexpr bool bInformEngine = false;
			Triggers.Reset();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(bInformEngine);
		}

		FMarkedMatch(const FMarkedMatch&) = delete;
		FMarkedMatch& operator=(const FMarkedMatch&) = delete;

		void FillMap() const
		{
			Map->Header.Type = EWorldBuilderMapType::Mission;
			Map->Header.Starts.AddDefaulted();
			for (const double X : {5000.0, -5000.0})
			{
				FWorldBuilderPoint& Point = Map->Mission.Points.AddDefaulted_GetRef();
				Point.Key = Map->TakeKey();
				Point.Position = FVector2D(X, 0.0);
			}
			for (int32 Trigger = 0; Trigger < TriggerCount; ++Trigger)
			{
				// Each line names a place of the match, as "where the units that set this off are" does.
				Map->Mission.Triggers.Add(MakeTrigger(Trigger + 1, {}, {MakeStatement(EKind::MarkPlace, WorldBuilderFields::Cause),
					MakeStatement(EKind::MarkPlace, WorldBuilderFields::Cause), MakeStatement(EKind::UnmarkPlace, WorldBuilderFields::Cause)}));
			}
		}

		/** The minimap gets its icons when the level begins, which this one never does. */
		void GiveIcons() const
		{
			const FObjectProperty* const Icons = FindFProperty<FObjectProperty>(AFowManager::StaticClass(), TEXT("M_MinimapIconDataAsset"));
			if (Icons)
			{
				UObject* const Asset = GetDefault<URTSMinimapDeveloperSettings>()->M_MinimapIconDataAsset.LoadSynchronous();
				Icons->SetObjectPropertyValue_InContainer(Minimap, Asset);
			}
		}

		/** @return How many icons are on the minimap, or INDEX_NONE when this test cannot see them. */
		int32 CountIcons() const
		{
			const FMapProperty* const Icons = FindFProperty<FMapProperty>(AFowManager::StaticClass(), TEXT("M_CustomMiniMapIcons"));
			if (not Icons)
			{
				return INDEX_NONE;
			}
			const FScriptMapHelper Helper(Icons, Icons->ContainerPtrToValuePtr<void>(Minimap));
			return Helper.Num();
		}

		/** @return The number that the match gives to a place which is no point of the map any more, like the place of a unit. */
		int32 HoldPlace(const int32 Point) const
		{
			return Triggers->Execute(Tested, FirstMark, MakeStatement(EKind::SetPointVariable, Map->Mission.Points[Point].Key));
		}

		/** What a line does when its event or variable stands for this place. */
		void Run(const int32 Action, const int32 Place) const
		{
			FWorldBuilderStatement Statement = Map->Mission.Triggers[Tested].Actions[Action];
			Statement.PointKey = Place;
			(void)Triggers->Execute(Tested, Action, Statement);
		}

		/** The same as UWorldBuilderCoopDirector does on both PCs of a co-op match. */
		void RunInCoop(const int32 Action, const int32 Place) const
		{
			FWorldBuilderShownAction Shown;
			Shown.Trigger = Tested;
			Shown.Action = Action;
			const FVector2D& Position = Map->Mission.Points[Place].Position;
			Shown.Numbers = {FMath::RoundToInt32(Position.X), FMath::RoundToInt32(Position.Y)};
			WorldBuilderTriggerEffects::Show(*World, *Terrain, Map->Mission, Map->Mission.Triggers[Tested].Actions[Action], Shown);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5MarksAloneTest, "RTS.WorldBuilder.Attack5.MarksOfAMissionForOne",
	WorldBuilderAttack5MarksPrivate::Flags)

/** Two lines of one trigger mark two places, and a third takes the marks of the trigger away. In co-op this works. */
bool FWorldBuilderAttack5MarksAloneTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5MarksPrivate;
	const FQuietLog Quiet;
	const FMarkedMatch Match;
	if (not TestTrue(TEXT("The small world has a mission, a minimap and triggers"), Match.Triggers.IsValid()))
	{
		return false;
	}
	Match.RunInCoop(FirstMark, 0);
	Match.RunInCoop(SecondMark, 1);
	const int32 CoopMarks = Match.CountIcons();
	Match.RunInCoop(TakeAway, 0);
	const bool bCanCount = TestEqual(TEXT("Icons in co-op after two marks"), CoopMarks, 2);
	if (not TestEqual(TEXT("Icons in co-op after they were taken away"), Match.CountIcons(), 0) || not bCanCount)
	{
		return false;
	}
	const int32 FirstPlace = Match.HoldPlace(0);
	const int32 SecondPlace = Match.HoldPlace(1);
	TestTrue(FString::Printf(TEXT("The match remembers two places: %d and %d"), FirstPlace, SecondPlace),
	         FirstPlace < INDEX_NONE && SecondPlace < INDEX_NONE && FirstPlace != SecondPlace);
	Match.Run(FirstMark, FirstPlace);
	Match.Run(SecondMark, SecondPlace);
	TestEqual(TEXT("Icons in a mission for one player after two lines have marked two places"), Match.CountIcons(), 2);
	Match.Run(TakeAway, FirstPlace);
	TestEqual(TEXT("Icons in a mission for one player after the trigger has taken its marks away"), Match.CountIcons(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5EveryIconTest, "RTS.WorldBuilder.Attack5.EveryIconOfAMarkShows",
	WorldBuilderAttack5MarksPrivate::Flags)

/** The minimap refuses an icon without a picture, and then the mark is nowhere. */
bool FWorldBuilderAttack5EveryIconTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5MarksPrivate;
	const FQuietLog Quiet;
	const FMarkedMatch Match;
	if (not TestTrue(TEXT("The small world has a mission, a minimap and triggers"), Match.Triggers.IsValid()))
	{
		return false;
	}
	for (int32 Icon = 0; Icon < static_cast<int32>(EWorldBuilderMarkIcon::Count); ++Icon)
	{
		Match.Map->Mission.Triggers[Tested].Actions[FirstMark].Icon = static_cast<EWorldBuilderMarkIcon>(Icon);
		Match.RunInCoop(FirstMark, 0);
		TestEqual(FString::Printf(TEXT("Marks on the minimap with icon %d"), Icon), Match.CountIcons(), 1);
		Match.RunInCoop(TakeAway, 0);
		TestEqual(FString::Printf(TEXT("Marks after icon %d is taken away"), Icon), Match.CountIcons(), 0);
	}
	return true;
}

#endif
