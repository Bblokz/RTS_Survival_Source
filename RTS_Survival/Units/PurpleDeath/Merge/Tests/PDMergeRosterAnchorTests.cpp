// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "IpConnection.h"
#include "IpNetDriver.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSoldierTable.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSquads.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostSquads.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveSender.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawler.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PDMergeRosterAnchorTests
{
	const TCHAR* const PackPath =
		TEXT("/Game/RTS_Survival/Units/PurpleDeath/Crawler/Squad_PD_Crawlers.Squad_PD_Crawlers_C");
	const TCHAR* const BodyPath =
		TEXT("/Game/RTS_Survival/Units/PurpleDeath/Crawler/BP_PD_Crawler.BP_PD_Crawler_C");

	/** Use the native puppet constructor to give the host adapter one real, already-sent body to track. */
	ASquadUnit* AddSenderWitness(UWorld& World, ASquadController& Squad, UClass& BodyClass)
	{
		auto* const Driver = NewObject<UIpNetDriver>();
		Driver->ServerConnection = NewObject<UIpConnection>(Driver);
		World.SetNetDriver(Driver);
		TGuardValue<int32> NetworkWorld(FRTSPlayerStates::NetworkWorlds, FRTSPlayerStates::NetworkWorlds + 1);
		ON_SCOPE_EXIT
		{
			World.SetNetDriver(nullptr);
			Driver->ServerConnection = nullptr;
		};
		return Squad.SpawnHostDrivenSoldierPuppet(&BodyClass, FVector::ZeroVector, 1);
	}

	struct FShownSlot
	{
		FRTSNetSquadSlotId Id;
		uint32 Generation;
		uint16 ClassIndex;
	};

	/** @return True while the client still holds the same presentation rows for every baseline body. */
	bool RetainsBaseline(const FRTSNetClientSoldierTable& Table, TConstArrayView<FShownSlot> Baseline)
	{
		if (Table.Num() < Baseline.Num())
		{
			return false;
		}
		for (const FShownSlot& Previous : Baseline)
		{
			const int32 Index = Table.FindIndex(Previous.Id);
			if (Index == INDEX_NONE)
			{
				return false;
			}
			const FRTSNetClientSoldier& Current = Table.GetSoldier(Index);
			if (Current.bIsHidden || Current.SinceGeneration != Previous.Generation || Current.ClassIndex != Previous.ClassIndex)
			{
				return false;
			}
		}
		return true;
	}

	bool AddOrdinaryRows(FRTSNetHostRoster& Roster, const FString& BodyClass, const double Now)
	{
		constexpr int32 OrdinarySquads = 4;
		for (int32 SquadIndex = 0; SquadIndex < OrdinarySquads; ++SquadIndex)
		{
			FRTSNetRosterSquadKey Key;
			Key.NetId = 100 + SquadIndex;
			const uint32 SquadId = Roster.AddSquad(Key, 1, Now);
			for (int32 SlotIndex = 0; SlotIndex < FRTSNetSquadSlotId::MaxSlots; ++SlotIndex)
			{
				uint8 Slot = 0;
				if (not Roster.TryAddSoldier(SquadId, BodyClass, Now, Slot) || Slot != SlotIndex)
				{
					return false;
				}
			}
		}
		return true;
	}

	struct FStream
	{
		FRTSNetHostSquads Host;
		FRTSNetClientSquads Guest;
		FRTSNetMoveSender Sender;
		UIpConnection* Connection = NewObject<UIpConnection>();
		TArray<uint8> Bytes;
		TArray<FShownSlot> Baseline;
		FRTSNetSquadSlotId Witness;
		uint8 WitnessEpoch = 0;

		bool Deliver(const double Now, const int32 Budget)
		{
			return Host.GetRoster().BuildMessage(Bytes, Now, Budget) && Guest.ReadRosterMessage(Bytes.GetData(), Bytes.Num());
		}

		bool EstablishBaseline(FAutomationTestBase& Test, APDCrawlerSquad& Ordinary, ASquadUnit& Body)
		{
			auto& Roster = Host.GetRoster();
			constexpr double InitialTime = 1.0;
			constexpr double BaselineTime = 2.0;
			Host.AddActor(&Ordinary);
			Host.Update(*Connection, Sender, InitialTime, 1.0, 0.0);
			if (not Test.TestTrue(TEXT("Add 128 shown ordinary soldiers to the real host roster"),
				AddOrdinaryRows(Roster, Body.GetClass()->GetPathName(), InitialTime)))
			{
				return false;
			}
			while (Roster.GetHasUnsent())
			{
				if (not Test.TestTrue(TEXT("Deliver the initial reliable stream"), Deliver(InitialTime, FRTSNetRosterWire::MaxMessageBytes)))
				{
					return false;
				}
			}
			Host.Update(*Connection, Sender, BaselineTime, 1.0, 0.0);
			bool bWitnessSent = false;
			if (not Test.TestTrue(TEXT("The existing body is in the host sender"),
				Host.FindSlotOfSoldier(&Body, Witness, bWitnessSent) && bWitnessSent && Sender.FindRecord(Witness.ToUnitId())))
			{
				return false;
			}
			WitnessEpoch = Sender.GetEpochAfter(Witness.ToUnitId());
			const auto& Table = Guest.GetTable();
			for (int32 Index = 0; Index < Table.Num(); ++Index)
			{
				const auto& Soldier = Table.GetSoldier(Index);
				if (not Soldier.bIsHidden)
				{
					Baseline.Add({Soldier.SlotId, Soldier.SinceGeneration, Soldier.ClassIndex});
				}
			}
			Test.TestEqual(TEXT("Ordinary rows alone create no Merge anchor on the host"), Roster.GetLastMergeResetGeneration(), 0u);
			return Test.TestEqual(TEXT("All 129 ordinary presentation slots are shown before Crawler registration"), Baseline.Num(), 129);
		}

		bool DeliverFirstCrawler(FAutomationTestBase& Test, APDCrawlerSquad& Crawler)
		{
			constexpr double ArrivalTime = 3.0;
			auto& Roster = Host.GetRoster();
			const auto& Table = Guest.GetTable();
			// Enter through the actual host naming/update path that used to flush the movement sender.
			Host.AddActor(&Crawler);
			Host.Update(*Connection, Sender, ArrivalTime, 1.0, 0.0);
			const uint32 CrawlerId = Host.FindSquadId(&Crawler);
			Test.TestTrue(TEXT("Crawler registration preserves the already-sent movement record and its epoch"),
				Sender.FindRecord(Witness.ToUnitId()) && Sender.GetEpochAfter(Witness.ToUnitId()) == WitnessEpoch
				&& Roster.GetIsSlotSentShown(Witness.SquadId, Witness.Slot));
			Test.TestEqual(TEXT("The first Crawler requests no resend"), Roster.GetStats().FullResends, int64{0});
			Test.TestTrue(TEXT("The existing guest slots are intact before delivery"), RetainsBaseline(Table, Baseline));

			// A second soldier class forces a class-only message before the first Crawler row.
			const FString CrawlerBody = APDCrawler::StaticClass()->GetPathName();
			FRTSNetRosterWire::Begin(Bytes);
			if (not Test.TestTrue(TEXT("Measure a budget that fits only the new class"),
				FRTSNetRosterWire::TryAppendClass(Bytes, static_cast<uint32>(Roster.GetNumClasses()), CrawlerBody)))
			{
				return false;
			}
			const int32 ClassOnlyBudget = Bytes.Num();
			uint8 CrawlerSlot = 0;
			if (not Test.TestTrue(TEXT("Register the first Crawler slot behind its class"),
				CrawlerId != 0 && Roster.TryAddSoldier(CrawlerId, CrawlerBody, ArrivalTime, CrawlerSlot))
				|| not Test.TestTrue(TEXT("Deliver the class-only budget slice"), Deliver(ArrivalTime, ClassOnlyBudget)))
			{
				return false;
			}
			Test.TestTrue(TEXT("The guest never loses ordinary slots after the class message"), RetainsBaseline(Table, Baseline));
			Test.TestEqual(TEXT("The class message publishes no host anchor"), Roster.GetLastMergeResetGeneration(), 0u);
			Test.TestEqual(TEXT("The class message publishes no Crawler row fence"), Roster.GetMergeSquadGeneration(CrawlerId), 0u);
			Test.TestNull(TEXT("The class message has no Crawler row"), Guest.GetRoster().FindSquad(CrawlerId));

			if (not Test.TestTrue(TEXT("Deliver the Crawler row"), Deliver(ArrivalTime, FRTSNetRosterWire::MaxMessageBytes)))
			{
				return false;
			}
			const FRTSNetSquadSlotId FirstCrawler{CrawlerId, CrawlerSlot};
			const int32 FirstIndex = Table.FindIndex(FirstCrawler);
			const auto* const CrawlerRow = Guest.GetRoster().FindSquad(CrawlerId);
			Test.TestTrue(TEXT("The first Crawler keeps its actual map identity and a current shown slot"),
				CrawlerRow && CrawlerRow->Key.bIsMapName && CrawlerRow->Key.MapName == Crawler.GetName()
				&& FirstIndex != INDEX_NONE && not Table.GetSoldier(FirstIndex).bIsHidden
				&& Roster.GetGeneration() != 0 && Guest.GetMergeSlotGeneration(FirstCrawler) == Roster.GetGeneration()
				&& Roster.GetMergeSlotGeneration(FirstCrawler) == Guest.GetMergeSlotGeneration(FirstCrawler));
			Test.TestTrue(TEXT("The host anchors at the Crawler row and the guest's earlier stream covers it"),
				Roster.GetLastMergeResetGeneration() == Roster.GetGeneration()
				&& Guest.HasMergeRosterAnchor() && Guest.GetMergeAnchorGeneration() < Roster.GetLastMergeResetGeneration()
				&& Guest.GetRosterGeneration() == Roster.GetGeneration());
			Test.TestTrue(TEXT("After the last message the ordinary slots still match"), RetainsBaseline(Table, Baseline));
			Test.TestEqual(TEXT("A single Crawler adds exactly one shown presentation slot"), Table.Num(), Baseline.Num() + 1);
			Test.TestEqual(TEXT("No reset record was built"), Roster.GetStats().ResetRecords, int64{0});
			Test.TestEqual(TEXT("No guest slot was hidden"), Guest.GetRoster().GetStats().SlotsHidden, int64{0});
			Test.TestEqual(TEXT("No guest slot was removed"), Guest.GetRoster().GetStats().SlotsRemoved, int64{0});
			Test.TestFalse(TEXT("No further roster records are owed"), Roster.GetHasUnsent());
			return true;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeNetFirstCrawlerRoster, "RTS.PDMerge.Net.FirstCrawlerRoster",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeNetFirstCrawlerRoster::RunTest(const FString&)
{
	using namespace PDMergeRosterAnchorTests;
	if (not TestNotNull(TEXT("Roster fixture engine"), GEngine))
	{
		return false;
	}
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Roster fixture world"), World))
	{
		return false;
	}
	GEngine->CreateNewWorldContext(EWorldType::EditorPreview).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	if (not TestNotNull(TEXT("Roster fixture world context"), GEngine->GetWorldContextFromWorld(World)))
	{
		return false;
	}
	UClass* const PackClass = LoadClass<APDCrawlerSquad>(nullptr, PackPath);
	UClass* const BodyClass = LoadClass<ASquadUnit>(nullptr, BodyPath);
	if (not TestNotNull(TEXT("Crawler pack class"), PackClass) || not TestNotNull(TEXT("Crawler body class"), BodyClass))
	{
		return false;
	}

	World->InitializeActorsForPlay(FURL());
	auto* const Ordinary = World->SpawnActor<APDCrawlerSquad>(PackClass);
	auto* const Crawler = World->SpawnActor<APDCrawlerSquad>(PackClass);
	auto* const OrdinaryRTS = Ordinary ? Ordinary->FindComponentByClass<URTSComponent>() : nullptr;
	auto* const CrawlerRTS = Crawler ? Crawler->FindComponentByClass<URTSComponent>() : nullptr;
	if (not TestNotNull(TEXT("Ordinary witness controller component"), OrdinaryRTS)
		|| not TestNotNull(TEXT("First Crawler controller component"), CrawlerRTS))
	{
		return false;
	}
	OrdinaryRTS->SetUnitType(EAllUnitType::UNType_Squad);
	OrdinaryRTS->SetUnitSubtype(ENomadicSubtype::Nomadic_None, ETankSubtype::Tank_None, ESquadSubtype::Squad_Ger_Scavengers);
	CrawlerRTS->SetUnitType(EAllUnitType::UNType_Squad);
	CrawlerRTS->SetUnitSubtype(ENomadicSubtype::Nomadic_None, ETankSubtype::Tank_None, ESquadSubtype::Squad_PD_Crawlers);
	if (not TestTrue(TEXT("Only the second squad opts into Crawler tracking"),
		PDMerge::Core::Pick(*Ordinary) == 0 && PDMerge::Core::Pick(*Crawler) == PDMerge::Crawler))
	{
		return false;
	}
	Ordinary->bNetStartup = true;
	Crawler->bNetStartup = true;
	ASquadUnit* const Body = AddSenderWitness(*World, *Ordinary, *BodyClass);
	if (not TestNotNull(TEXT("Real body for the existing sender row"), Body))
	{
		return false;
	}

	FStream Stream;
	return Stream.EstablishBaseline(*this, *Ordinary, *Body) && Stream.DeliverFirstCrawler(*this, *Crawler);
}

#endif
