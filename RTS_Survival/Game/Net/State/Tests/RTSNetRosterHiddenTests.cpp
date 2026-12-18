// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetRosterResync.h"
#include "RTS_Survival/Game/Net/State/RTSNetSquadRoster.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace RTSNetRosterHiddenTestsPrivate
{
	const TCHAR* const RiflemanPath = TEXT("/Game/Units/Rifleman.Rifleman_C");
	constexpr int32 NumSoldiers = 6;
	constexpr uint32 SixSlotsMask = 0x3F;

	FRTSNetRosterSquadKey MakeNetKey(const uint64 NetId)
	{
		FRTSNetRosterSquadKey Key;
		Key.NetId = NetId;
		return Key;
	}

	/** Sends everything the host owes; returns how many messages that took, INDEX_NONE when one was refused. */
	int32 SendAll(FRTSNetHostRoster& Host, FRTSNetClientRoster& Client, TArray<FRTSNetRosterChange>& OutChanges,
	              const double NowSeconds)
	{
		constexpr int32 MaxMessages = 100;
		int32 NumMessages = 0;
		TArray<uint8> Message;
		while (NumMessages < MaxMessages && Host.BuildMessage(Message, NowSeconds))
		{
			if (not Client.ApplyMessage(Message.GetData(), Message.Num(), OutChanges))
			{
				return INDEX_NONE;
			}
			++NumMessages;
		}
		return NumMessages;
	}

	int32 CountChanges(const TArray<FRTSNetRosterChange>& Changes, const FRTSNetRosterChange::EKind Kind)
	{
		int32 Count = 0;
		for (const FRTSNetRosterChange& Change : Changes)
		{
			Count += Change.Kind == Kind ? 1 : 0;
		}
		return Count;
	}

	/** A host roster with one squad of six that the client was told of. */
	uint32 AddSquadOfSix(FRTSNetHostRoster& Host, FRTSNetClientRoster& Client)
	{
		const uint32 SquadId = Host.AddSquad(MakeNetKey(77), 1, 0.0);
		uint8 Slot = 0;
		for (int32 SoldierIndex = 0; SoldierIndex < NumSoldiers; ++SoldierIndex)
		{
			Host.TryAddSoldier(SquadId, RiflemanPath, 0.0, Slot);
		}
		TArray<FRTSNetRosterChange> Changes;
		SendAll(Host, Client, Changes, 0.0);
		return SquadId;
	}

	void SetAllHidden(FRTSNetHostRoster& Host, const uint32 SquadId, const bool bIsHidden)
	{
		for (uint8 Slot = 0; Slot < NumSoldiers; ++Slot)
		{
			Host.SetSoldierHidden(SquadId, Slot, bIsHidden);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRosterHiddenSlotsTest, "RTS.Net.State.Roster.HiddenSlots",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRosterHiddenSlotsTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterHiddenTestsPrivate;
	FRTSNetHostRoster Host;
	FRTSNetClientRoster Client;
	TArray<FRTSNetRosterChange> Changes;
	const uint32 SquadId = AddSquadOfSix(Host, Client);
	TestTrue(TEXT("a shown soldier the client knows may be sent"), Host.GetIsSlotSentShown(SquadId, 0));

	// The squad enters a vehicle and leaves it, eight times, half a second each way: more often than the
	// 32 slots of a squad would last if a hidden soldier gave its slot up (python squad_roster_model.py --cycles).
	constexpr int32 NumCycles = 8;
	constexpr double HalfCycleSeconds = 0.5;
	double NowSeconds = 1.0;
	for (int32 Cycle = 0; Cycle < NumCycles; ++Cycle)
	{
		SetAllHidden(Host, SquadId, true);
		TestFalse(TEXT("a hidden soldier's movement stops at once"), Host.GetIsSlotSentShown(SquadId, 0));
		Changes.Reset();
		TestEqual(TEXT("hiding a squad takes one message"), SendAll(Host, Client, Changes, NowSeconds), 1);
		TestTrue(TEXT("the client hides six soldiers and removes none"),
		         CountChanges(Changes, FRTSNetRosterChange::EKind::SlotHidden) == NumSoldiers && Changes.Num() == NumSoldiers
		         && Client.GetIsSlotHidden(SquadId, 5) && Client.GetHasSlot(SquadId, 5));
		NowSeconds += HalfCycleSeconds;
		SetAllHidden(Host, SquadId, false);
		TestFalse(TEXT("a soldier that is shown again waits for its message"), Host.GetIsSlotSentShown(SquadId, 0));
		Changes.Reset();
		TestEqual(TEXT("showing it again takes one message"), SendAll(Host, Client, Changes, NowSeconds), 1);
		TestTrue(TEXT("the client shows six soldiers and adds none"),
		         CountChanges(Changes, FRTSNetRosterChange::EKind::SlotShown) == NumSoldiers && Changes.Num() == NumSoldiers
		         && not Client.GetIsSlotHidden(SquadId, 5));
		TestTrue(TEXT("and its movement may be sent again"), Host.GetIsSlotSentShown(SquadId, 0));
		NowSeconds += HalfCycleSeconds;
	}
	TestEqual(TEXT("the squad still holds its first six slots"), Host.GetLiveMask(SquadId), SixSlotsMask);
	TestTrue(TEXT("no slot was reused and no soldier refused"),
	         Host.GetStats().SlotsReused == 0 && Host.GetStats().SoldiersRefused == 0);
	uint8 Slot = 0;
	TestTrue(TEXT("a reinforcement gets the seventh slot"),
	         Host.TryAddSoldier(SquadId, RiflemanPath, NowSeconds, Slot) && Slot == NumSoldiers);

	// A soldier that joins hidden (trained inside a building): added, then hidden.
	Host.SetSoldierHidden(SquadId, Slot, true);
	Changes.Reset();
	SendAll(Host, Client, Changes, NowSeconds);
	TestTrue(TEXT("a slot that is added hidden is first added, then hidden"), Changes.Num() == 2
	         && Changes[0].Kind == FRTSNetRosterChange::EKind::SlotAdded && Changes[0].Slot == Slot
	         && Changes[1].Kind == FRTSNetRosterChange::EKind::SlotHidden && Changes[1].Slot == Slot);
	TestFalse(TEXT("its movement is not sent"), Host.GetIsSlotSentShown(SquadId, Slot));
	TestTrue(TEXT("but the slot is sent"), Host.GetIsSlotSent(SquadId, Slot));
	// A hidden soldier dies: the slot goes, and nothing stays hidden in it for the next soldier.
	Host.RemoveSoldier(SquadId, Slot, NowSeconds);
	Changes.Reset();
	SendAll(Host, Client, Changes, NowSeconds);
	TestTrue(TEXT("a hidden soldier's death removes its slot"), not Client.GetHasSlot(SquadId, Slot)
	         && not Client.GetIsSlotHidden(SquadId, Slot)
	         && CountChanges(Changes, FRTSNetRosterChange::EKind::SlotRemoved) == 1);
	Host.SetSoldierHidden(SquadId, 31, true);
	Host.SetSoldierHidden(99, 0, true);
	TestFalse(TEXT("hiding a slot or squad the roster does not hold owes nothing"), Host.GetHasUnsent());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRosterResendTest, "RTS.Net.State.Roster.ResetAndMapSquadRemoved",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRosterResendTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetRosterHiddenTestsPrivate;
	FRTSNetHostRoster Host;
	FRTSNetClientRoster Client;
	TArray<FRTSNetRosterChange> Changes;
	const uint32 SquadId = AddSquadOfSix(Host, Client);
	Host.SetSoldierHidden(SquadId, 2, true);
	Host.AddRemovedMapSquad(TEXT("Squad_Wache_3"));
	Host.AddRemovedMapSquad(TEXT("Squad_Wache_3"));
	TestEqual(TEXT("the removed squad of the map and the hidden soldier go out"), SendAll(Host, Client, Changes, 1.0), 1);
	const FRTSNetRosterChange* const MapSquadRemoved = Changes.FindByPredicate(
		[](const FRTSNetRosterChange& Change) { return Change.Kind == FRTSNetRosterChange::EKind::MapSquadRemoved; });
	TestTrue(TEXT("the client is told the name once"), CountChanges(Changes, FRTSNetRosterChange::EKind::MapSquadRemoved) == 1
	         && MapSquadRemoved != nullptr && MapSquadRemoved->MapName == TEXT("Squad_Wache_3"));
	TestFalse(TEXT("nothing is owed after it"), Host.GetHasUnsent());

	// The client lost track: the host sends everything again behind a reset.
	Host.RequestFullResend();
	TestTrue(TEXT("a full resend is owed"), Host.GetHasUnsent());
	TestFalse(TEXT("no soldier's movement is sent before its slot went out again"),
	          Host.GetIsSlotSentShown(SquadId, 0) || Host.GetIsSlotSent(SquadId, 0));
	Changes.Reset();
	TestEqual(TEXT("the whole roster fits one message here"), SendAll(Host, Client, Changes, 2.0), 1);
	TestEqual(TEXT("the client reset once"), Client.GetStats().Resets, 1ll);
	// First what the client held goes, then all of it comes again.
	TestTrue(TEXT("the client drops its six slots and its squad"),
	         CountChanges(Changes, FRTSNetRosterChange::EKind::SlotRemoved) == NumSoldiers
	         && CountChanges(Changes, FRTSNetRosterChange::EKind::SquadRemoved) == 1);
	TestTrue(TEXT("and is told of the squad, its six slots, the hidden one and the removed squad of the map again"),
	         CountChanges(Changes, FRTSNetRosterChange::EKind::SquadAdded) == 1
	         && CountChanges(Changes, FRTSNetRosterChange::EKind::SlotAdded) == NumSoldiers
	         && CountChanges(Changes, FRTSNetRosterChange::EKind::SlotHidden) == 1
	         && CountChanges(Changes, FRTSNetRosterChange::EKind::MapSquadRemoved) == 1);
	const int32 FirstAdded = Changes.IndexOfByPredicate(
		[](const FRTSNetRosterChange& Change) { return Change.Kind == FRTSNetRosterChange::EKind::SquadAdded; });
	const int32 LastRemoved = Changes.FindLastByPredicate(
		[](const FRTSNetRosterChange& Change) { return Change.Kind == FRTSNetRosterChange::EKind::SquadRemoved; });
	TestTrue(TEXT("the removals come before the additions"), LastRemoved != INDEX_NONE && LastRemoved < FirstAdded);
	TestTrue(TEXT("the client's roster is the host's again"), Client.GetHasSlot(SquadId, 5) && Client.GetIsSlotHidden(SquadId, 2)
	         && not Client.GetIsSlotHidden(SquadId, 1) && Client.FindClassPath(0) != nullptr);
	TestTrue(TEXT("and the shown soldiers' movement may be sent again"),
	         Host.GetIsSlotSentShown(SquadId, 0) && not Host.GetIsSlotSentShown(SquadId, 2));
	TestTrue(TEXT("nothing is owed and one resend is counted"), not Host.GetHasUnsent() && Host.GetStats().FullResends == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRosterResyncRuleTest, "RTS.Net.State.Roster.ResyncRule",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRosterResyncRuleTest::RunTest(const FString& Parameters)
{
	using FRule = FRTSNetRosterResyncRule;
	constexpr double BatchIntervalSeconds = 0.1;
	FRule::FClientState State;
	TestFalse(TEXT("a client that lost nothing asks for nothing"), FRule::TryTakeRequest(State, 0.0));

	// A roster message that is still under way: unknown slots for a moment, then none.
	for (double NowSeconds = 10.0; NowSeconds < 10.0 + FRule::UnknownSlotSeconds - BatchIntervalSeconds; NowSeconds += BatchIntervalSeconds)
	{
		FRule::NoteUnknownSlot(State, 7, NowSeconds);
	}
	TestFalse(TEXT("unknown slots for a short while are no reason to ask"), FRule::TryTakeRequest(State, 13.0));
	// Much later again: a new stretch, counted from its own start.
	FRule::NoteUnknownSlot(State, 7, 30.0);
	TestFalse(TEXT("two short stretches do not add up"), FRule::TryTakeRequest(State, 30.0));
	double NowSeconds = 30.0;
	while (NowSeconds < 30.0 + FRule::UnknownSlotSeconds + BatchIntervalSeconds)
	{
		NowSeconds += BatchIntervalSeconds;
		FRule::NoteUnknownSlot(State, 7, NowSeconds);
	}
	TestTrue(TEXT("unknown slots that keep coming make the client ask"), FRule::TryTakeRequest(State, NowSeconds));
	TestFalse(TEXT("but not again at once"), FRule::TryTakeRequest(State, NowSeconds + 1.0));
	TestTrue(TEXT("again when no answer came"), FRule::TryTakeRequest(State, NowSeconds + FRule::MinRequestIntervalSeconds));
	FRule::NoteReset(State);
	TestFalse(TEXT("the host's reset ends the asking"),
	          FRule::TryTakeRequest(State, NowSeconds + 3.0 * FRule::MinRequestIntervalSeconds));

	// Movement for one squad that ended and for another that began: 2 s each, back to back, is no 3 s stretch.
	FRule::FClientState TwoSquads;
	constexpr double EachSquadSeconds = 2.0;
	for (double Seconds = 0.0; Seconds < 2.0 * EachSquadSeconds; Seconds += BatchIntervalSeconds)
	{
		FRule::NoteUnknownSlot(TwoSquads, Seconds < EachSquadSeconds ? 3 : 4, 50.0 + Seconds);
	}
	TestFalse(TEXT("unknown slots of two squads one after the other do not add up"),
	          FRule::TryTakeRequest(TwoSquads, 50.0 + 2.0 * EachSquadSeconds));

	FRule::FClientState Refused;
	FRule::NoteRefusedMessage(Refused);
	TestTrue(TEXT("a message that could not be read makes the client ask at once"), FRule::TryTakeRequest(Refused, 0.0));

	TestTrue(TEXT("the host answers the first request"), FRule::GetIsAnswerDue(false, 0.0));
	TestFalse(TEXT("and none shortly after"), FRule::GetIsAnswerDue(true, FRule::MinAnswerIntervalSeconds - 0.1));
	TestTrue(TEXT("and the next after its wait"), FRule::GetIsAnswerDue(true, FRule::MinAnswerIntervalSeconds));
	TestTrue(TEXT("the client asks no more often than the host answers"),
	         FRule::MinRequestIntervalSeconds >= FRule::MinAnswerIntervalSeconds);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
