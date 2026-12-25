// Copyright (C) Bas Blokzijl - All rights reserved.

// A unit made for one player may not change the owner of another unit that is made at the same moment.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

namespace RTSUnitOwnerSpawningTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr uint8 Human = RTSPlayers::HumanPlayer;
	constexpr uint8 Enemy = RTSPlayers::FirstAIPlayer;
	const TCHAR* const GermanSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/JagerTrupp/"
		"Squad_Ger_JagerTrupp.Squad_Ger_JagerTrupp_C");
	const TCHAR* const SovietSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");

	struct FOwnerWorld
	{
		UWorld* World = nullptr;

		FOwnerWorld()
		{
			constexpr bool bInformEngine = false;
			World = UWorld::CreateWorld(EWorldType::Game, bInformEngine);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		}

		~FOwnerWorld()
		{
			constexpr bool bInformEngine = false;
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(bInformEngine);
		}

		/** @return The owner of a unit that keeps the owner of its Blueprint. */
		int32 SpawnPlain(UClass* const UnitClass) const
		{
			FActorSpawnParameters Parameters;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return GetOwner(World->SpawnActor<AActor>(UnitClass, FTransform::Identity, Parameters));
		}

		static int32 GetOwner(const AActor* const Unit)
		{
			const URTSComponent* const Component = IsValid(Unit) ? Unit->FindComponentByClass<URTSComponent>() : nullptr;
			return Component ? Component->GetOwningPlayer() : INDEX_NONE;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSUnitOwnerAtOnceTest, "RTS.Players.UnitOwners.MadeAtOnce", RTSUnitOwnerSpawningTestsPrivate::Flags)

bool FRTSUnitOwnerAtOnceTest::RunTest(const FString&)
{
	using namespace RTSUnitOwnerSpawningTestsPrivate;
	UClass* const German = LoadClass<AActor>(nullptr, GermanSquad);
	UClass* const Soviet = LoadClass<AActor>(nullptr, SovietSquad);
	if (not TestNotNull(TEXT("The German squad"), German) || not TestNotNull(TEXT("The Soviet squad"), Soviet))
	{
		return false;
	}
	const FOwnerWorld Match;
	TestEqual(TEXT("A German squad is of the player by itself"), Match.SpawnPlain(German), static_cast<int32>(Human));
	for (UClass* const Made : {German, Soviet})
	{
		int32 Within = INDEX_NONE;
		const AActor* const Unit = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*Match.World, Made, FTransform::Identity, Enemy,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [&Match, &Within, German](AActor&) { Within = Match.SpawnPlain(German); });
		TestEqual(FString::Printf(TEXT("%s is of the enemy"), *Made->GetName()), FOwnerWorld::GetOwner(Unit), static_cast<int32>(Enemy));
		TestEqual(FString::Printf(TEXT("A squad made while %s is made is of the player"), *Made->GetName()), Within, static_cast<int32>(Human));
		TestEqual(FString::Printf(TEXT("A squad made after %s is of the player"), *Made->GetName()), Match.SpawnPlain(German), static_cast<int32>(Human));
	}
	return true;
}

#endif
