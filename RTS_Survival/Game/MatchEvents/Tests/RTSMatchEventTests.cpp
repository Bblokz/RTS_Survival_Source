// Copyright (C) Bas Blokzijl - All rights reserved.

// What listeners hear of a match, in a small empty world: no level, no units of the game and no pictures.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/MatchEvents/RTSMatchEventSubsystem.h"

namespace RTSMatchEventTestsPrivate
{
	using EStage = ERTSMatchEventStage;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FMatchEventWorld
	{
		UWorld* World = nullptr;
		URTSMatchEventSubsystem* Events = nullptr;
		int32 Heard = 0;
		FDelegateHandle Handle;

		FMatchEventWorld()
		{
			constexpr bool bInformEngine = false;
			World = UWorld::CreateWorld(EWorldType::Game, bInformEngine);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			Events = World->GetSubsystem<URTSMatchEventSubsystem>();
		}

		~FMatchEventWorld()
		{
			constexpr bool bInformEngine = false;
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(bInformEngine);
		}

		void Listen()
		{
			Handle = Events->OnMatchEvent.AddLambda([this](const FRTSMatchEvent&) { ++Heard; });
		}

		/** @return How often listeners were told since the last time. */
		int32 Take()
		{
			const int32 Times = Heard;
			Heard = 0;
			return Times;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMatchEventBuildingTest, "RTS.WorldBuilder.MatchEvents.Buildings", RTSMatchEventTestsPrivate::Flags)

bool FRTSMatchEventBuildingTest::RunTest(const FString&)
{
	using namespace RTSMatchEventTestsPrivate;
	FMatchEventWorld Match;
	if (not TestNotNull(TEXT("The match has the events"), Match.Events))
	{
		return false;
	}
	AActor& Building = *Match.World->SpawnActor<AActor>();
	AActor& Other = *Match.World->SpawnActor<AActor>();
	Match.Listen();
	const auto TestStage = [&](const TCHAR* const What, AActor& Which, const EStage Stage, const int32 Times)
	{
		URTSMatchEventSubsystem::ReportBuilding(Which, Stage);
		TestEqual(What, Match.Take(), Times);
	};
	TestStage(TEXT("Nothing is finished that did not start"), Building, EStage::Finished, 0);
	TestStage(TEXT("Nothing is cancelled that did not start"), Building, EStage::Cancelled, 0);
	TestStage(TEXT("It starts"), Building, EStage::Started, 1);
	TestStage(TEXT("It starts only once"), Building, EStage::Started, 0);
	TestStage(TEXT("It is cancelled"), Building, EStage::Cancelled, 1);
	TestStage(TEXT("It starts again"), Building, EStage::Started, 1);
	TestStage(TEXT("Another one starts"), Other, EStage::Started, 1);
	TestStage(TEXT("It is finished"), Building, EStage::Finished, 1);
	TestStage(TEXT("Packed up and unfolded again"), Building, EStage::Started, 0);
	TestStage(TEXT("And that does not finish it again"), Building, EStage::Finished, 0);
	TestStage(TEXT("The other one is not in the way"), Other, EStage::Finished, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMatchEventHitTest, "RTS.WorldBuilder.MatchEvents.Hits", RTSMatchEventTestsPrivate::Flags)

bool FRTSMatchEventHitTest::RunTest(const FString&)
{
	using namespace RTSMatchEventTestsPrivate;
	FMatchEventWorld Match;
	if (not TestNotNull(TEXT("The match has the events"), Match.Events))
	{
		return false;
	}
	AActor& Unit = *Match.World->SpawnActor<AActor>();
	AActor& Other = *Match.World->SpawnActor<AActor>();
	const auto TestHit = [&](const TCHAR* const What, AActor& Which, const double Seconds, const int32 Times)
	{
		Match.World->TimeSeconds = Seconds;
		URTSMatchEventSubsystem::ReportHit(Which);
		TestEqual(What, Match.Take(), Times);
	};
	TestHit(TEXT("Nobody listens"), Unit, 1.0, 0);
	Match.Listen();
	TestHit(TEXT("The first hit"), Unit, 1.0, 1);
	TestHit(TEXT("The next hits of the same fight"), Unit, 5.5, 0);
	TestHit(TEXT("Another unit has its own time"), Other, 5.5, 1);
	TestHit(TEXT("A while later"), Unit, 6.5, 1);
	TestHit(TEXT("The time starts again"), Unit, 11.0, 0);
	for (int32 Loss = 0; Loss < 2; ++Loss)
	{
		URTSMatchEventSubsystem::ReportLost(Unit, FVector::ZeroVector);
		TestEqual(TEXT("Every loss counts"), Match.Take(), 1);
	}
	Match.Events->OnMatchEvent.Remove(Match.Handle);
	TestHit(TEXT("Nobody listens any more"), Unit, 100.0, 0);
	return true;
}

#endif
