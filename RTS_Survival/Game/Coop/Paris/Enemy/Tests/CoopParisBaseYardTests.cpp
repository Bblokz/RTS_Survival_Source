// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisBaseYard.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Internationalization/Regex.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"

namespace CoopParisBaseYardTestsPrivate
{
	using EBxp = EBuildingExpansionType;
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const TArray<EBxp> Order = {EBxp::BTX_RusBarracks, EBxp::BTX_RusBarracks, EBxp::BTX_RusFactory, EBxp::BTX_RusIndustrialRefinery,
	                            EBxp::BTX_RusFuelDepot, EBxp::BTX_Rus53KPit, EBxp::BTX_RusResearchCenter};

	/** @brief A base that the test changes by hand and shows to the watch once a second. */
	class FBase
	{
	public:
		FBase()
		{
			Watch.Start(Order, {{EBxp::BTX_RusIndustrialRefinery, 15}, {EBxp::BTX_RusFuelDepot, 15}, {EBxp::BTX_RusResearchCenter, 25}});
			Seen.Counts = {{EBxp::BTX_RusBarracks, 2}, {EBxp::BTX_RusFactory, 1}};
			Wait(1);
		}

		void Begin(const EBxp Type)
		{
			++Seen.Counts.FindOrAdd(Type);
			Seen.Started = {Type};
			Wait(1);
			Seen.Started.Reset();
		}

		void Wait(const int32 Seconds)
		{
			for (int32 Second = 0; Second < Seconds; ++Second)
			{
				Seen.Now += 1.0;
				Watch.Look(Seen);
			}
		}

		bool GetIsRefused(const EBxp Type) const { return Watch.GetIsRefused(Type); }

		FCoopParisYardSeen Seen;
		FCoopParisYardWatch Watch;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisYardWatchTest, "RTS.Coop.Paris.Enemy.YardWatch", CoopParisBaseYardTestsPrivate::Flags)
bool FCoopParisYardWatchTest::RunTest(const FString&)
{
	using namespace CoopParisBaseYardTestsPrivate;
	constexpr int32 LongWait = 60;
	{
		FBase Base;
		Base.Wait(LongWait);
		TestFalse(TEXT("without points the planner only saves"), Base.GetIsRefused(EBxp::BTX_RusIndustrialRefinery));
		Base.Begin(EBxp::BTX_RusIndustrialRefinery);
		Base.Begin(EBxp::BTX_RusFuelDepot);
		TestFalse(TEXT("a building in its turn refuses nothing"), Base.GetIsRefused(EBxp::BTX_RusResearchCenter));
	}
	{
		FBase Base;
		Base.Begin(EBxp::BTX_Rus53KPit);
		TestTrue(TEXT("a later building was begun: no room for the refinery"), Base.GetIsRefused(EBxp::BTX_RusIndustrialRefinery));
		TestTrue(TEXT("nor for the fuel depot"), Base.GetIsRefused(EBxp::BTX_RusFuelDepot));
		TestFalse(TEXT("the research centre was not tried yet"), Base.GetIsRefused(EBxp::BTX_RusResearchCenter));
		Base.Begin(EBxp::BTX_RusIndustrialRefinery);
		TestFalse(TEXT("it stands: no longer refused"), Base.GetIsRefused(EBxp::BTX_RusIndustrialRefinery));
		Base.Seen.Counts.Remove(EBxp::BTX_RusIndustrialRefinery);
		Base.Wait(1);
		TestFalse(TEXT("lost: the planner tries first"), Base.GetIsRefused(EBxp::BTX_RusIndustrialRefinery));
		Base.Begin(EBxp::BTX_RusResearchCenter);
		TestTrue(TEXT("lost, and the planner went on without it"), Base.GetIsRefused(EBxp::BTX_RusIndustrialRefinery));
	}
	{
		FBase Base;
		Base.Begin(EBxp::BTX_RusRepairPost);
		TestFalse(TEXT("a building outside the order says nothing"), Base.GetIsRefused(EBxp::BTX_RusIndustrialRefinery));
		// Enough for the refinery and the fuel depot; the gun position between them and the research centre may cost up to 40.
		Base.Seen.Points = 30;
		Base.Wait(20);
		TestFalse(TEXT("the planner still has its next tries"), Base.GetIsRefused(EBxp::BTX_RusIndustrialRefinery));
		Base.Seen.bIsPlannerBuilding = true;
		Base.Wait(LongWait);
		TestFalse(TEXT("the planner is busy"), Base.GetIsRefused(EBxp::BTX_RusIndustrialRefinery));
		Base.Seen.bIsPlannerBuilding = false;
		Base.Wait(30);
		TestTrue(TEXT("points, and still nothing begun"), Base.GetIsRefused(EBxp::BTX_RusIndustrialRefinery));
		TestFalse(TEXT("the planner may be saving for the gun position"), Base.GetIsRefused(EBxp::BTX_RusResearchCenter));
		Base.Seen.Points = 40;
		Base.Wait(30);
		TestTrue(TEXT("enough for everything, and nothing begun"), Base.GetIsRefused(EBxp::BTX_RusResearchCenter));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisYardPlacesTest, "RTS.Coop.Paris.Enemy.YardPlaces", CoopParisBaseYardTestsPrivate::Flags)
bool FCoopParisYardPlacesTest::RunTest(const FString&)
{
	using namespace CoopParisBaseYardTestsPrivate;
	const FString File = FPaths::ProjectDir() / TEXT("Source/RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.cpp");
	FString Planner;
	if (not TestTrue(TEXT("the source of the planner is there"), FFileHelper::LoadFileToString(Planner, *File)))
	{
		return false;
	}
	const TArray<EBxp> BuildOrder = SkirmishConstruction::MakeBuildOrder(ESkirmishBuildFocus::Normal, ESkirmishPersonality::Balanced);
	int32 LastInOrder = INDEX_NONE;
	for (const FCoopParisYardPlace& Place : FCoopParisBaseYard::GetPlaces())
	{
		const UClass* const Class = FCoopParisBaseYard::LoadBuilding(Place);
		const FString Name = FPaths::GetCleanFilename(Place.Asset);
		if (not TestNotNull(Name + TEXT(" loads"), Class))
		{
			continue;
		}
		const int32 InOrder = BuildOrder.Find(Place.Type);
		TestTrue(Name + TEXT(": the planner wants it, in this order"), InOrder > LastInOrder);
		LastInOrder = InOrder;
		FRegexMatcher Recipe(FRegexPattern(FString::Printf(TEXT("EBxp::(\\w+),\\s*TEXT\\(\"%s\"\\),\\s*(\\d+),\\s*([\\d.]+)f"), Place.Asset)), Planner);
		if (TestTrue(Name + TEXT(": the planner has a recipe"), Recipe.FindNext()))
		{
			// The Blueprint sets its type only in BeginPlay, so the recipe is asked.
			TestEqual(Name + TEXT(": type of the planner"), StaticEnum<EBxp>()->GetNameStringByValue(static_cast<int64>(Place.Type)),
			          Recipe.GetCaptureGroup(1));
			TestEqual(Name + TEXT(": price of the planner"), Place.Cost, FCString::Atoi(*Recipe.GetCaptureGroup(2)));
			TestEqual(Name + TEXT(": time of the planner"), Place.Seconds, FCString::Atof(*Recipe.GetCaptureGroup(3)));
		}
	}
	return true;
}

#endif
