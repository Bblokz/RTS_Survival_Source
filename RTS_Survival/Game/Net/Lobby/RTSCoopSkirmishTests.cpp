// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTSCoopMatchSetup.h"
#include "RTSCoopSkirmish.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace RTSCoopSkirmishTests
{
	constexpr int32 FourStarts = 4;
	constexpr int32 ThirdPlayer = FRTSCoopSkirmish::FirstAI;
	constexpr int32 FourthPlayer = ThirdPlayer + 1;

	FRTSCoopMatchSetup MakeSetup(const FRTSCoopSkirmish& Skirmish)
	{
		constexpr int32 DigestLetters = 64;
		FRTSCoopMatchSetup Setup;
		Setup.Shared.Map = ERTSCoopMap::Custom;
		Setup.Shared.Custom.Id = FGuid::NewGuid();
		Setup.Shared.Custom.Digest = FString::ChrN(DigestLetters, TEXT('a'));
		Setup.Shared.Custom.StartCount = FourStarts;
		Setup.Shared.Custom.bIsSkirmish = true;
		Setup.Shared.Skirmish = Skirmish;
		return Setup;
	}

	void ActivateHumans(FRTSMatchSlots& Slots)
	{
		constexpr uint32 Generation = 1;
		for (const int32 Player : {1, 2})
		{
			FRTSSeatBinding* const Seat = Slots.Binding(Player);
			if (Seat && Seat->Bind(Generation))
			{
				Seat->Activate();
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSCoopSkirmishRulesTest, "RTS.Net.Lobby.SkirmishRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSCoopSkirmishRulesTest::RunTest(const FString&)
{
	using namespace RTSCoopSkirmishTests;
	constexpr int32 TwoStarts = 2;
	const FRTSCoopSkirmish Duel = FRTSCoopSkirmish::MakeFor(TwoStarts);
	TestTrue(TEXT("Two starts: the humans fight each other"), Duel.Legal(TwoStarts) && Duel.Sides().Teams[1] != Duel.Sides().Teams[2]);
	FRTSCoopSkirmish Four = FRTSCoopSkirmish::MakeFor(FourStarts);
	TestTrue(TEXT("More starts: both humans against one AI"), Four.Legal(FourStarts) && Four.GetPlayerCount() == ThirdPlayer
		&& Four.Sides().GetAreAllied(1, 2) && not Four.Sides().GetAreAllied(1, ThirdPlayer));
	TestFalse(TEXT("More players than starts"), Four.Legal(TwoStarts));

	Four.AddAI(FourthPlayer, ESkirmishAIFaction::StrikeDivision, FourthPlayer);
	TestEqual(TEXT("Four players"), Four.GetPlayerCount(), FourStarts);
	TestTrue(TEXT("Four players fit four starts"), Four.Legal(FourStarts));
	Four.SetStart(1, 3);
	TestTrue(TEXT("A taken start is swapped"), Four.Legal(FourStarts) && Four.At(FourthPlayer).Start == 0);

	FRTSCoopSkirmish OneTeam = Four;
	OneTeam.SetTeam(ThirdPlayer, 1);
	OneTeam.SetTeam(FourthPlayer, 1);
	TestFalse(TEXT("One team has nobody to fight"), OneTeam.Legal(FourStarts));
	FRTSCoopSkirmish WrongTeam = Four;
	WrongTeam.SetTeam(1, 5);
	TestFalse(TEXT("Unknown team"), WrongTeam.Legal(FourStarts));

	Four.RemoveAI(ThirdPlayer);
	TestTrue(TEXT("The other AI moves up"), Four.Legal(FourStarts) && Four.At(ThirdPlayer).bPlays
		&& Four.At(ThirdPlayer).Faction == ESkirmishAIFaction::StrikeDivision && not Four.At(FourthPlayer).bPlays);
	Four.RemoveAI(1);
	TestTrue(TEXT("A human stays"), Four.At(1).bPlays);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSCoopSkirmishSetupTest, "RTS.Net.Lobby.SkirmishSetup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSCoopSkirmishSetupTest::RunTest(const FString&)
{
	using namespace RTSCoopSkirmishTests;
	FRTSCoopSkirmish Skirmish = FRTSCoopSkirmish::MakeFor(FourStarts);
	Skirmish.AddAI(FourthPlayer, ESkirmishAIFaction::Soviet, FourthPlayer);
	FRTSCoopMatchSetup Setup = MakeSetup(Skirmish);
	TestTrue(TEXT("Setup is legal"), Setup.Shared.Legal() && Setup.LegalColours());
	const FString Hash = Setup.Hash();
	Setup.Shared.Skirmish.SetTeam(2, 2);
	TestNotEqual(TEXT("The hash covers the teams"), Setup.Hash(), Hash);
	Setup.Shared.Skirmish.SetPalette(FourthPlayer, Setup.Host.Choices.Palette);
	TestFalse(TEXT("An AI cannot have the colour of a human"), Setup.LegalColours());
	Setup.Shared.Skirmish.SetPalette(FourthPlayer, 0);
	TestFalse(TEXT("Two AI players cannot both keep their camo"), Setup.LegalColours());

	FRTSLobbyView Sent;
	Sent.Setup = MakeSetup(Skirmish);
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	bool bIsGood = false;
	Sent.NetSerialize(Writer, nullptr, bIsGood);
	FRTSLobbyView Received;
	FMemoryReader Reader(Bytes);
	Received.NetSerialize(Reader, nullptr, bIsGood);
	TestTrue(TEXT("The guest reads what the host sent"), bIsGood && Received == Sent);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSCoopSkirmishSlotsTest, "RTS.Net.Lobby.SkirmishSlots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSCoopSkirmishSlotsTest::RunTest(const FString&)
{
	using namespace RTSCoopSkirmishTests;
	FRTSCoopSkirmish Skirmish = FRTSCoopSkirmish::MakeFor(FourStarts);
	Skirmish.AddAI(FourthPlayer, ESkirmishAIFaction::Soviet, FourthPlayer);
	Skirmish.SetTeam(1, 1);
	Skirmish.SetTeam(2, 2);
	Skirmish.SetTeam(ThirdPlayer, 1);
	Skirmish.SetTeam(FourthPlayer, 2);
	const FRTSMatchSides Sides = Skirmish.Sides();
	constexpr uint8 AllFour = 0x0F;
	TestEqual(TEXT("All four play"), Sides.GetRoles().Active, AllFour);
	FRTSMatchSlots Slots;
	const FRTSSeatChoice First{1, ERTSFaction::GerBreakthroughDoctrine, 1, 1};
	const FRTSSeatChoice Second{2, ERTSFaction::GerStrikeDivision, 2, 2};
	TestTrue(TEXT("Four rows"), Slots.ConfigureRows(1, First, Second, 0, 1, Sides, FourthPlayer));
	TestTrue(TEXT("The humans are rivals"), Slots.HumansAreRivals());
	TestTrue(TEXT("Player 4 has a row"), Slots.Find(FourthPlayer) != nullptr);
	ActivateHumans(Slots);
	TestFalse(TEXT("A rival's army cannot be inspected"), Slots.CanInspect(1, 2));

	Skirmish.SetTeam(2, 1);
	FRTSMatchSlots Allies;
	TestTrue(TEXT("Rows of allies"), Allies.ConfigureRows(1, First, Second, 0, 1, Skirmish.Sides(), FourthPlayer));
	ActivateHumans(Allies);
	TestTrue(TEXT("An ally's army can be inspected"), Allies.CanInspect(1, 2));
	return true;
}

#endif
