// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/Skirmish/SkirmishLanSetup.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/Skirmish/SkirmishLobbyRules.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopMaps.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderShippedMaps.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

namespace SkirmishLanSetupTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr uint8 HostPalette = 3;

	static USkirmishMapDefinition* MakeMap(const int32 Starts)
	{
		auto* const Map = NewObject<USkirmishMapDefinition>();
		Map->StartPositions.SetNum(Starts);
		return Map;
	}

	static bool TryMakePlayers(const FSkirmishMatchSetup& Setup, const USkirmishMapDefinition& Map, FRTSCoopSkirmish& Out)
	{
		TArray<FSkirmishResolvedPlayer> Players;
		FText Error;
		if (not Setup.Resolve(Map.GetMaxPlayers(), Players, Error))
		{
			return false;
		}
		Out = SkirmishLanSetup::MakePlayers(Setup, Players, Map.GetMaxPlayers(), HostPalette);
		return Out.Legal(Map.GetMaxPlayers());
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishLanDuelTest, "RTS.Skirmish.Lan.Duel", SkirmishLanSetupTests::Flags)

bool FSkirmishLanDuelTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishLanSetupTests;
	const USkirmishMapDefinition* const Map = MakeMap(2);
	FSkirmishMatchSetup Setup = Map->MakeDefaultSetup();
	SkirmishLobbyRules::SetStart(Setup, 0, 1, *Map);
	FRTSCoopSkirmish Duel;
	TestTrue(TEXT("A duel can be opened"), TryMakePlayers(Setup, *Map, Duel));
	TestEqual(TEXT("The guest takes the place of the AI player"), Duel.GetPlayerCount(), 2);
	TestTrue(TEXT("The two are rivals"), Duel.At(1).Team != Duel.At(2).Team);
	TestTrue(TEXT("The host keeps the picked start"), Duel.At(1).Start == 1 && Duel.At(2).Start == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishLanGroupTest, "RTS.Skirmish.Lan.MorePlayers", SkirmishLanSetupTests::Flags)

bool FSkirmishLanGroupTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishLanSetupTests;
	const USkirmishMapDefinition* const Map = MakeMap(4);
	FSkirmishMatchSetup Setup = Map->MakeDefaultSetup();
	Setup.Slots[1].AIFaction = ESkirmishAIFaction::StrikeDivision;
	Setup.Slots[1].Personality = ESkirmishPersonality::Aggressive;
	FRTSCoopSkirmish Full;
	TestTrue(TEXT("Everybody for themselves"), TryMakePlayers(Setup, *Map, Full));
	TestEqual(TEXT("All four places are taken"), Full.GetPlayerCount(), 4);
	TestEqual(TEXT("Four teams"), TSet<uint8>({Full.At(1).Team, Full.At(2).Team, Full.At(3).Team, Full.At(4).Team}).Num(), 4);
	TestTrue(TEXT("The choices for the AI stay"), Full.At(3).Faction == ESkirmishAIFaction::StrikeDivision
		&& Full.At(3).Personality == ESkirmishPersonality::Aggressive);
	TestEqual(TEXT("Every colour is free"), TSet<uint8>({1, 2, HostPalette, Full.At(3).Palette, Full.At(4).Palette}).Num(), 5);

	SkirmishLobbyRules::SetAI(Setup, 1, SkirmishLobbyRules::NoAI);
	SkirmishLobbyRules::SetTeam(Setup, 0, 2, *Map);
	FRTSCoopSkirmish Allies;
	TestTrue(TEXT("With a free place"), TryMakePlayers(Setup, *Map, Allies));
	TestTrue(TEXT("The guest joins the team of the host"), Allies.At(1).Team == 2 && Allies.At(2).Team == 2);
	TestTrue(TEXT("The AI players stay on other teams"), Allies.At(3).Team != 2 && Allies.At(4).Team != 2
		&& Allies.At(3).Team != Allies.At(4).Team);
	TestEqual(TEXT("On the start that was free"), int32(Allies.At(2).Start), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishLanShippedMapsTest, "RTS.Skirmish.Lan.ShippedMaps", SkirmishLanSetupTests::Flags)

bool FSkirmishLanShippedMapsTest::RunTest(const FString& Parameters)
{
	// The game does this when it starts; the editor alone has not.
	WorldBuilderCoopMaps::Register();
	const TArray<USkirmishMapDefinition*> Maps = USkirmishLauncher::GetShippedMaps();
	TestTrue(TEXT("The game has skirmish maps"), Maps.Num() > 0);
	for (const USkirmishMapDefinition* const Map : Maps)
	{
		const FString Name = GetNameSafe(Map);
		FRTSCoopCustomMap Described;
		// Fails for a new map until its level is added to the end of the list in RTSCoopCustomMap.cpp.
		TestTrue(Name + TEXT(" can be played by two"), WorldBuilderShippedMaps::TryDescribe(*Map, Described));
		TestTrue(Name + TEXT(" is found again"), WorldBuilderShippedMaps::Find(Described) == Map);
		TestTrue(Name + TEXT(" is installed"), Described.GetIsInstalled());
		FRTSCoopCustomMap Other = Described;
		Other.Digest = FString::ChrN(64, TEXT('0'));
		TestFalse(Name + TEXT(" of another version is refused"), Other.GetIsInstalled());
		TestEqual(Name + TEXT(" has its starts"), WorldBuilderShippedMaps::MakeDocument(*Map)->Header.Starts.Num(),
			Map->GetMaxPlayers());
		TestEqual(Name + TEXT(" shows its starts"), FRTSCoopCustomMapSource::Get().ListStarts(Described).Num(),
			Map->GetMaxPlayers());
	}
	return true;
}

#endif
