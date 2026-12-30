// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Skirmish/SkirmishLobbyRules.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"

namespace SkirmishLobbyRulesTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static USkirmishMapDefinition* MakeMap(const int32 Starts)
	{
		auto* const Map = NewObject<USkirmishMapDefinition>();
		Map->StartPositions.SetNum(Starts);
		return Map;
	}

	/** @return Whether the setup can start; Players receives who plays. */
	static bool Resolves(const FSkirmishMatchSetup& Setup, const USkirmishMapDefinition& Map, TArray<FSkirmishResolvedPlayer>& Players)
	{
		FText Error;
		return Setup.Resolve(Map.GetMaxPlayers(), Players, Error);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishLobbyStartsTest, "RTS.Skirmish.Lobby.Starts", SkirmishLobbyRulesTests::Flags)

bool FSkirmishLobbyStartsTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishLobbyRulesTests;
	const USkirmishMapDefinition* const Map = MakeMap(4);
	FSkirmishMatchSetup Setup = Map->MakeDefaultSetup();
	SkirmishLobbyRules::SetStart(Setup, 0, 2, *Map);
	TestEqual(TEXT("The player takes the start"), Setup.Slots[0].StartPosition, 2);
	TestEqual(TEXT("The one who had it gets the old start"), Setup.Slots[2].StartPosition, 0);
	SkirmishLobbyRules::SetStart(Setup, 0, INDEX_NONE, *Map);
	TestEqual(TEXT("A random start"), Setup.Slots[0].StartPosition, int32(INDEX_NONE));
	TestEqual(TEXT("Nobody stands on the start that was given back"), SkirmishLobbyRules::FindSlotOnStart(Setup, 2), int32(INDEX_NONE));
	SkirmishLobbyRules::SetStart(Setup, 0, 4, *Map);
	TestEqual(TEXT("A start outside the map changes nothing"), Setup.Slots[0].StartPosition, int32(INDEX_NONE));
	TArray<FSkirmishResolvedPlayer> Players;
	TestTrue(TEXT("The match can start"), Resolves(Setup, *Map, Players) && Players.Num() == 4 && Players[0].StartPosition == 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishLobbyPlayersTest, "RTS.Skirmish.Lobby.Players", SkirmishLobbyRulesTests::Flags)

bool FSkirmishLobbyPlayersTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishLobbyRulesTests;
	const USkirmishMapDefinition* const Map = MakeMap(4);
	FSkirmishMatchSetup Setup = Map->MakeDefaultSetup();
	SkirmishLobbyRules::SetAI(Setup, 0, SkirmishLobbyRules::NoAI);
	TestEqual(TEXT("The player cannot be closed"), Setup.GetHumanSlotIndex(), 0);
	SkirmishLobbyRules::SetAI(Setup, 3, SkirmishLobbyRules::NoAI);
	TestFalse(TEXT("A closed slot is empty"), Setup.Slots[3].GetIsOccupied());
	TestEqual(TEXT("A closed slot holds no start"), SkirmishLobbyRules::FindSlotOnStart(Setup, 3), int32(INDEX_NONE));
	SkirmishLobbyRules::SetAI(Setup, 3, int32(ESkirmishAIFaction::Random));
	TestTrue(TEXT("It opens again with the picked army"),
		Setup.Slots[3].GetIsOccupied() && Setup.Slots[3].AIFaction == ESkirmishAIFaction::Random);
	SkirmishLobbyRules::SetAI(Setup, 3, int32(ESkirmishAIFaction::Random) + 1);
	TestTrue(TEXT("An unknown army changes nothing"), Setup.Slots[3].AIFaction == ESkirmishAIFaction::Random);
	for (int32 Slot = 0; Slot < 4; ++Slot)
	{
		SkirmishLobbyRules::SetTeam(Setup, Slot, 1, *Map);
	}
	TArray<FSkirmishResolvedPlayer> Players;
	TestFalse(TEXT("One team has nobody to fight"), Resolves(Setup, *Map, Players));
	SkirmishLobbyRules::SetTeam(Setup, 3, 9, *Map);
	TestEqual(TEXT("A team stays within the map"), Setup.Slots[3].Team, 4);
	TestTrue(TEXT("Three against one"), Resolves(Setup, *Map, Players));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishLobbyMapTest, "RTS.Skirmish.Lobby.ChangeMap", SkirmishLobbyRulesTests::Flags)

bool FSkirmishLobbyMapTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishLobbyRulesTests;
	const USkirmishMapDefinition* const Duel = MakeMap(2);
	const USkirmishMapDefinition* const Three = MakeMap(3);
	const USkirmishMapDefinition* const Four = MakeMap(4);
	FSkirmishMatchSetup Setup = Four->MakeDefaultSetup();
	Setup.Slots[0].bHumanUsesShieldRails = true;
	Setup.Slots[1].Personality = ESkirmishPersonality::Aggressive;
	Setup.Slots[1].BuildFocus = ESkirmishBuildFocus::Turtle;
	SkirmishLobbyRules::SetTeam(Setup, 1, 4, *Four);
	SkirmishLobbyRules::SetTeam(Setup, 2, 2, *Four);

	const FSkirmishMatchSetup OnThree = SkirmishLobbyRules::ChangeMap(Setup, *Three);
	TestEqual(TEXT("One slot per start"), OnThree.Slots.Num(), 3);
	TestEqual(TEXT("A team the map does not have is dropped"), OnThree.Slots[1].Team, 0);
	TestEqual(TEXT("A team the map has stays"), OnThree.Slots[2].Team, 2);

	const FSkirmishMatchSetup OnDuel = SkirmishLobbyRules::ChangeMap(Setup, *Duel);
	TArray<FSkirmishResolvedPlayer> Players;
	TestTrue(TEXT("The duel can start"), Resolves(OnDuel, *Duel, Players) && Players.Num() == 2);
	TestTrue(TEXT("The army of the player stays"), OnDuel.Slots[0].bHumanUsesShieldRails);
	TestTrue(TEXT("The choices for the AI stay"), OnDuel.Slots[1].Personality == ESkirmishPersonality::Aggressive
		&& OnDuel.Slots[1].BuildFocus == ESkirmishBuildFocus::Turtle);

	FSkirmishMatchSetup Closed = Four->MakeDefaultSetup();
	SkirmishLobbyRules::SetAI(Closed, 1, SkirmishLobbyRules::NoAI);
	const FSkirmishMatchSetup Back = SkirmishLobbyRules::ChangeMap(Closed, *Four);
	TestTrue(TEXT("A closed slot stays closed without a start"),
		not Back.Slots[1].GetIsOccupied() && Back.Slots[1].StartPosition == INDEX_NONE);
	return true;
}

#endif
