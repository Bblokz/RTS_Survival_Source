#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"
#include "UObject/StrongObjectPtr.h"

namespace PDMergeOrders
{
	bool SyncGuestCardGrants(UCommandData& Data, bool bHasShownOriginal,
		bool bHasPermittedHostState, const FPDMergeSnapshot& HostState);
}

namespace PDMergeGuestCards
{
	// These actors build UCommandData at runtime from the game state, not from a serialized ability array.
	TArray<FUnitAbilityEntry> DefaultEntries(const AActor& Defaults)
	{
		const ACPPGameState* Tables = GetDefault<ACPPGameState>();
		if (Defaults.IsA<APDCrawlerSquad>())
		{
			return Tables->GetSquadDataOfPlayer(1, ESquadSubtype::Squad_PD_Crawlers).Abilities;
		}
		if (Defaults.IsA<APDRam>())
		{
			return Tables->GetTankDataOfPlayer(1, ETankSubtype::Tank_PD_Ram).Abilities;
		}
		if (Defaults.IsA<APDQuillWalker>())
		{
			return Tables->GetTankDataOfPlayer(1, ETankSubtype::Tank_PD_QuillWalker).Abilities;
		}
		return {};
	}

	TArray<FUnitAbilityEntry> Filled(TArray<FUnitAbilityEntry> Entries)
	{
		for (FUnitAbilityEntry& Entry : Entries)
		{
			if (Entry.AbilityId == EAbilityID::IdNoAbility)
			{
				Entry = FAbilityHelpers::CreateAbilityEntryFromId(EAbilityID::IdMove);
			}
		}
		return Entries;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeDefaultCards, "RTS.PDMerge.Orders.GuestCards.BlueprintDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeDefaultCards::RunTest(const FString&)
{
	struct FSubject
	{
		const TCHAR* Path;
		UClass* Parent;
	};
	const FSubject Subjects[] = {
		{TEXT("Crawler/Squad_PD_Crawlers.Squad_PD_Crawlers_C"), APDCrawlerSquad::StaticClass()},
		{TEXT("Ram/BP_PD_Ram.BP_PD_Ram_C"), APDRam::StaticClass()},
		{TEXT("QuillWalker/BP_PD_QuillWalker.BP_PD_QuillWalker_C"), APDQuillWalker::StaticClass()}};
	for (const FSubject& Subject : Subjects)
	{
		const FString Path = FString(TEXT("/Game/RTS_Survival/Units/PurpleDeath/")) + Subject.Path;
		UClass* Class = LoadClass<AActor>(nullptr, *Path);
		const AActor* Defaults = Class ? Class->GetDefaultObject<AActor>() : nullptr;
		if (not TestTrue(Path + TEXT(" has the expected default actor"), IsValid(Defaults) && Defaults->IsA(Subject.Parent)))
		{
			continue;
		}
		const auto Entries = PDMergeGuestCards::DefaultEntries(*Defaults);
		if (not TestEqual(Path + TEXT(" default card size"), Entries.Num(), DeveloperSettings::GamePlay::ActionUI::MaxAbilitiesForActionUI))
		{
			continue;
		}
		const TStrongObjectPtr<UCommandData> Card(NewObject<UCommandData>());
		Card->SetAbilities(Entries);
		int32 First = INDEX_NONE;
		for (int32 Index = 0; Index < Entries.Num(); ++Index)
		{
			if (Card->GetIsCardSlotAvailableForGenericAbility(Index))
			{
				First = Index;
				break;
			}
		}
		if (not TestTrue(Path + TEXT(" leaves a free generic slot"), First != INDEX_NONE))
		{
			continue;
		}
		const bool bPack = Defaults->IsA<APDCrawlerSquad>();
		FPDMergeSnapshot Paid;
		Paid.Paid = 1;
		const bool bGranted = PDMergeOrders::SyncGuestCardGrants(*Card, bPack, not bPack, Paid);
		const EAbilityID Expected = bPack ? EAbilityID::IdPDMerge : EAbilityID::IdPDGift;
		TestTrue(Path + TEXT(" grants in its first open slot"), bGranted && Card->GetAbilities()[First].AbilityId == Expected);
		AddInfo(FString::Printf(TEXT("%s default slots=%d first_generic=%d granted=%d"), *Path, Entries.Num(), First, bGranted));
	}
	return not HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGuestSourceCard, "RTS.PDMerge.Orders.GuestCards.SourcePermission",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeGuestSourceCard::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	const TStrongObjectPtr<UCommandData> Card(NewObject<UCommandData>());
	const auto Defaults = PDMergeGuestCards::DefaultEntries(*GetDefault<APDCrawlerSquad>());
	Card->SetAbilities(PDMergeGuestCards::Filled(Defaults));
	constexpr uint32 Epoch = 7;
	constexpr uint32 ConnectionGeneration = 3;
	constexpr uint32 RosterGeneration = 11;
	constexpr uint32 SquadId = 12;
	FSourceState View;
	View.Header.Epoch = Epoch;
	View.Header.Revision = 1;
	View.ConnectionGeneration = ConnectionGeneration;
	View.EligibilitySquadId = SquadId;
	View.EligibilityFence = RosterGeneration;
	FRosterGate Roster;
	Roster.SquadId = SquadId;
	Roster.ConnectionGeneration = ConnectionGeneration;
	Roster.Generation = RosterGeneration;
	Roster.LastResetGeneration = RosterGeneration;
	Roster.GenerationBySlot[0] = RosterGeneration;
	const auto HasMerge = [&Card]()
	{
		return Card->GetHasAbilityGrant(EAbilityID::IdPDMerge, FQueueCommand::DefaultCustomType);
	};
	const auto Refresh = [&](const bool bControlsSource)
	{
		const auto Shown = ResolveOriginals(View, Epoch, Roster, bControlsSource);
		return PDMergeOrders::SyncGuestCardGrants(*Card, Shown.Get(0u) != 0u, false, {});
	};

	TestTrue(TEXT("A permitted pack can have a present but empty eligibility mask"),
		ResolveOriginals(View, Epoch, Roster, true).IsSet());
	TestFalse(TEXT("An empty mask grants no Merge"), Refresh(true) || HasMerge());
	View.EligibleMask = 1u;
	TestFalse(TEXT("A full card cannot grant Merge over Move"), Refresh(true) || HasMerge());
	Card->SetAbilities(Defaults);
	TestTrue(TEXT("A currently shown original grants Merge"), Refresh(true) && HasMerge());
	TestFalse(TEXT("A stable refresh makes no card change"), Refresh(true));
	TestTrue(TEXT("Revoked control withdraws Merge with the roster unchanged"), Refresh(false) && not HasMerge());
	TestTrue(TEXT("A restored permitted view grants Merge again"), Refresh(true) && HasMerge());
	Roster.GenerationBySlot[0] = 0;
	TestTrue(TEXT("Losing the last shown original withdraws Merge while the pack is still bound"),
		Refresh(true) && not HasMerge());
	Roster.GenerationBySlot[0] = RosterGeneration;
	TestTrue(TEXT("Restoring a shown original grants Merge again"), Refresh(true) && HasMerge());
	View = {};
	TestTrue(TEXT("A cleared source view withdraws the existing grant"), Refresh(true) && not HasMerge());
	const auto& Entries = Card->GetAbilities();
	TestTrue(TEXT("Move stays in its native slot"), Entries.IsValidIndex(1) && Entries[1].AbilityId == EAbilityID::IdMove);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGuestHostCard, "RTS.PDMerge.Orders.GuestCards.HostPermission",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeGuestHostCard::RunTest(const FString&)
{
	const TStrongObjectPtr<UCommandData> Card(NewObject<UCommandData>());
	const auto Defaults = PDMergeGuestCards::DefaultEntries(*GetDefault<APDRam>());
	Card->SetAbilities(PDMergeGuestCards::Filled(Defaults));
	const auto HasGift = [&Card]()
	{
		return Card->GetHasAbilityGrant(EAbilityID::IdPDGift, PDMerge::Crawler);
	};

	FPDMergeSnapshot State;
	TestFalse(TEXT("A permitted host without payment or feeding has no Gift"),
		PDMergeOrders::SyncGuestCardGrants(*Card, false, true, State) || HasGift());
	State.FeedEndSeconds = 2.0;
	TestFalse(TEXT("A full card cannot grant Gift over Stop"),
		PDMergeOrders::SyncGuestCardGrants(*Card, false, true, State) || HasGift());
	Card->SetAbilities(Defaults);
	TestTrue(TEXT("A permitted feeding host gets the usual Gift grant"),
		PDMergeOrders::SyncGuestCardGrants(*Card, false, true, State) && HasGift());
	State.FeedEndSeconds = 0.0;
	TestTrue(TEXT("An unpaid host loses Gift when feeding ends"),
		PDMergeOrders::SyncGuestCardGrants(*Card, false, true, State) && not HasGift());
	State.Paid = 12;
	State.Ripe = 12.f;
	TestTrue(TEXT("A permitted completed host gets Gift without an active feed"),
		PDMergeOrders::SyncGuestCardGrants(*Card, false, true, State) && HasGift());
	TestTrue(TEXT("A hidden or revoked host loses Gift even while the public snapshot is still paid"),
		PDMergeOrders::SyncGuestCardGrants(*Card, false, false, State) && not HasGift());
	TestTrue(TEXT("Restored permission restores Gift for the same completed host"),
		PDMergeOrders::SyncGuestCardGrants(*Card, false, true, State) && HasGift());
	TestTrue(TEXT("Clearing the host projection withdraws its stale Gift grant"),
		PDMergeOrders::SyncGuestCardGrants(*Card, false, true, {}) && not HasGift());
	const auto& Entries = Card->GetAbilities();
	TestTrue(TEXT("Stop stays in its native slot"), Entries.IsValidIndex(2) && Entries[2].AbilityId == EAbilityID::IdStop);
	return true;
}

#endif
