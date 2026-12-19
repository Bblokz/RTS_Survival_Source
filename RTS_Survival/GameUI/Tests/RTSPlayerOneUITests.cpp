// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/FactionSystem/FactionFlags/FRTS_FactionFlags.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/GameUI/RTSPlayerOneUI.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSPlayerOneUITest, "RTS.Net.PlayerOne.UI.RelationsAndFlags",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSPlayerOneUITest::RunTest(const FString&)
{
	using namespace RTSPlayerOneUI;
	if (FRTSPlayers::HasMatchRoles() || FRTSPlayerStates::NetworkWorlds != 0)
	{
		AddError(TEXT("Run outside a live match"));
		return false;
	}
	const uint8 PreviousActive = FRTSPlayers::GetActivePlayersMask();
	int32 PreviousTeams[RTSPlayers::PlayerArraySize];
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		PreviousTeams[Player] = FRTSPlayers::GetPlayerTeam(Player);
	}

	constexpr auto Italian = ERTSFaction::GerItalianFaction;
	constexpr auto Strike = ERTSFaction::GerStrikeDivision;
	const auto Flag = &FRTS_FactionFlags::GetPrimitiveDataFlagIndexForFaction;
	const int32 SovietFlag = Flag(Italian, 2);
	const int32 ItalianFlag = Flag(Italian, 1);
	TestTrue(TEXT("Solo AI uses Soviet flag"), SovietFlag != ItalianFlag);
	TestTrue(TEXT("Solo snapshot P1"), (FRTSPlayers::CaptureRoles().Human & FRTSPlayers::GetPlayerBit(1)) != 0);
	TestFalse(TEXT("Solo snapshot AI"), (FRTSPlayers::CaptureRoles().Human & FRTSPlayers::GetPlayerBit(2)) != 0);
	TestTrue(TEXT("Solo own command"), AlliedCommandTarget(nullptr, 1));
	FRTSPlayers::SetPlayerTeam(2, FRTSPlayers::GetPlayerTeam(1));
	TestFalse(TEXT("Allied skirmish AI keeps legacy interaction"), AlliedCommandTarget(nullptr, 2));
	TestFalse(TEXT("Solo idle button excludes AI"), FRTSPlayerStates::CanLocalControl(nullptr, 2));

	FRTSPlayers::InstallMatchRoles(FRTSMatchSlots::Roles);
	TestTrue(TEXT("Allied guest command"), AlliedCommandTarget(nullptr, 2));
	TestTrue(TEXT("Own command"), AlliedCommandTarget(nullptr, 1));
	TestFalse(TEXT("Enemy command"), AlliedCommandTarget(nullptr, 3));
	TestFalse(TEXT("Neutral separate"), AlliedCommandTarget(nullptr, 0));
	for (int32 Viewer = FRTSMatchSlots::Host; Viewer <= FRTSMatchSlots::Guest; ++Viewer)
	{
		TestTrue(TEXT("Human snapshot"), (FRTSPlayers::CaptureRoles().Human & FRTSPlayers::GetPlayerBit(Viewer)) != 0);
		TestTrue(TEXT("Host target"), FRTSPlayers::AreAllied(Viewer, 1));
		TestTrue(TEXT("Guest target"), FRTSPlayers::AreAllied(Viewer, 2));
		TestFalse(TEXT("Neutral target"), FRTSPlayers::AreAllied(Viewer, 0));
		TestFalse(TEXT("Soviet target"), FRTSPlayers::AreAllied(Viewer, 3));
		TestFalse(TEXT("Unset target"), FRTSPlayers::AreAllied(Viewer, 222));
		TestEqual(TEXT("Italian owner"), Flag(Italian, Viewer), ItalianFlag);
		TestTrue(TEXT("Distinct human artwork"), Flag(Strike, Viewer) != ItalianFlag);
	}
	TestEqual(TEXT("Soviet remains Soviet"), Flag(Strike, 3), SovietFlag);
	FRTSPlayers::ClearMatchRoles();
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		FRTSPlayers::SetPlayerTeam(Player, PreviousTeams[Player]);
		if (FRTSPlayers::IsPlayerInMask(Player, PreviousActive))
		{
			FRTSPlayers::MarkPlayerActive(Player);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSPlayerOneHUDTest, "RTS.Net.PlayerOne.UI.HUDAndGarrison",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSPlayerOneHUDTest::RunTest(const FString&)
{
	using namespace RTSPlayerOneUI;
	constexpr uint8 Host = FRTSMatchSlots::Host;
	constexpr uint8 Guest = FRTSMatchSlots::Guest;
	constexpr uint8 Both = FRTSMatchSlots::Roles.Human;
	TestEqual(TEXT("Solo enemy tooltip keeps P1 table"), ResistanceOwner(false, Guest), Host);
	TestEqual(TEXT("Guest tooltip"), ResistanceOwner(true, Guest), Guest);
	TestEqual(TEXT("Host tooltip"), ResistanceOwner(true, Host), Host);
	TestEqual(TEXT("Enemy tooltip"), ResistanceOwner(true, FRTSMatchSlots::Soviet), FRTSMatchSlots::Soviet);
	TestEqual(TEXT("Empty"), int32(GarrisonOwner(0, Guest)), RTSPlayers::NeutralOwner);
	TestEqual(TEXT("Solo proxy"), GarrisonOwner(RTSPlayers::HumanPlayerBit, Host), Host);
	TestEqual(TEXT("Guest alone"), GarrisonOwner(FRTSPlayers::GetPlayerBit(Guest), Host), Guest);
	TestEqual(TEXT("Mixed host view"), GarrisonOwner(Both, Host), Host);
	TestEqual(TEXT("Mixed guest view"), GarrisonOwner(Both, Guest), Guest);
	TestEqual(TEXT("Host fire"), TargetLabel(Host, true), FString(TEXT("Targeted by P1")));
	TestEqual(TEXT("Guest fire"), TargetLabel(Guest, true), FString(TEXT("Targeted by P2")));
	TestEqual(TEXT("Skirmish AI fire"), TargetLabel(Guest, false), FString(TEXT("Targeted By Enemy")));

	FRTSMatchSlots Slots;
	if (not TestTrue(TEXT("Guest viewer"), Slots.ConfigureSmoke(Guest, false)))
	{
		return false;
	}
	auto* const GuestSeat = Slots.Binding(Guest);
	auto* const HostSeat = Slots.Binding(Host);
	if (not GuestSeat || not HostSeat || not GuestSeat->Bind(1) || not GuestSeat->Activate()
		|| not HostSeat->Bind(1) || not HostSeat->Activate())
	{
		AddError(TEXT("Missing active seats"));
		return false;
	}
	TestTrue(TEXT("Guest may select own"), Slots.Controls(Slots.Viewer(), Guest));
	TestFalse(TEXT("Ally excluded"), Slots.Controls(Slots.Viewer(), Host));
	TestFalse(TEXT("Host cannot evacuate guest"), Slots.Controls(Host, Guest));
	TestTrue(TEXT("Takeover"), GuestSeat->Suspend(1) && GuestSeat->Delegate() && Slots.Controls(Host, Guest));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSPlayerOneAudioTest, "RTS.Net.PlayerOne.Audio.MissionRecipients",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSPlayerOneAudioTest::RunTest(const FString&)
{
	using namespace RTSPlayerOneUI;
	constexpr FRTSPlayerRoles Solo =
	{
		RTSPlayers::HumanPlayerBit, RTSPlayers::AllPlayersMask
	};
	constexpr FRTSPlayerRoles Match = FRTSMatchSlots::Roles;
	const auto Visits = [](const FRTSPlayerRoles Roles)
	{
		FString Seats;
		RTSPlayerOneUI::ForEachHuman(Roles, [&Seats](const uint8 Player)
		{
			Seats += FString::FromInt(Player);
		});
		return Seats;
	};
	TestEqual(TEXT("Solo refresh once"), Visits(Solo), FString(TEXT("1")));
	TestEqual(TEXT("Refresh both humans once"), Visits(Match), FString(TEXT("12")));
	TestTrue(TEXT("Solo local only"), Visits(RemoteAnnouncerRecipients(Solo, 1)).IsEmpty());
	TestEqual(TEXT("Host sends once to guest"), Visits(RemoteAnnouncerRecipients(Match, 1)), FString(TEXT("2")));
	TestEqual(TEXT("Exclude local guest"), Visits(RemoteAnnouncerRecipients(Match, 2)), FString(TEXT("1")));
	return true;
}

#endif
