#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderInbox.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrder.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrderNet.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "UObject/StrongObjectPtr.h"

#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergeOrdersTestAccess.h"

namespace
{
	using K = ERTSUnitOrderKind;
	using R = ERTSOrderReason;
	using C = FRTSOrderCodec;

	constexpr uint32 WireSquadId = 12;
	constexpr uint32 BoundGeneration = 17;
	constexpr int32 OfferOffset = 18 + 2 * 20;

	FRTSOrderAddress Key(const uint64 Id)
	{
		return {{Id, ERTSNetAddressKind::Pawn}, 11, 13, 17};
	}

	FRTSOrderIntent Gift()
	{
		FRTSOrderIntent Intent;
		Intent.Type = ERTSPlayerCommandType::UnitOrder;
		Intent.Kind = K::PDGift;
		Intent.Subtype = PDMerge::Crawler;
		Intent.Sources.Add(Key(2));
		Intent.Point = FVector(-101, 203, 7);
		return Intent;
	}

	FRTSOrderIntent Merge()
	{
		FRTSOrderIntent Intent;
		Intent.Type = ERTSPlayerCommandType::UnitOrder;
		Intent.Kind = K::PDMerge;
		Intent.Sources.Add(Key(2));
		Intent.Target = Key(3);
		auto Offer = MakeShared<FRTSPDMergeOrderOffer>();
		Offer->SquadId = WireSquadId;
		Offer->Limit = 2;
		Offer->Members = {{3, BoundGeneration}, {1, BoundGeneration}};
		Intent.PDMergeOffer = MoveTemp(Offer);
		return Intent;
	}

	bool Send(FRTSOrderInbox& Inbox, const uint32 Id, const TArray<uint8>& Bytes, FRTSOrderReceipt& Answer)
	{
		auto Parts = C::Parts(Id, Bytes);
		if (Parts.IsEmpty())
		{
			return false;
		}
		for (auto& Part : Parts)
		{
			if (not Inbox.Receive(MoveTemp(Part), double(Id), Answer))
			{
				return false;
			}
		}
		return true;
	}

	/** @brief Records real queue advancement without depending on an AI controller or game assets. */
	class FQueueUnit final : public ICommands
	{
	public:
		explicit FQueueUnit(AActor& Owner) : M_Owner(&Owner)
		{
			Data().InitCommandData(this);
			Data().SetPlayerResourceManger(M_Resources.Get());
			Data().SetAbilities({FAbilityHelpers::CreateAbilityEntryFromId(EAbilityID::IdMove),
				FAbilityHelpers::CreateAbilityEntryFromId(EAbilityID::IdPDMerge)});
		}

		UCommandData& Data() const { return *M_Data.Get(); }
		FVector Destination = FVector::ZeroVector;

		FVector GetOwnerLocation() const override { return FVector::ZeroVector; }
		AActor* GetOwnerActor() override { return M_Owner.Get(); }
		FString GetOwnerName() const override { return TEXT("PDMergeWireQueue"); }
		UCommandData* GetIsValidCommandData() override { return M_Data.Get(); }

	protected:
		void ExecuteMoveCommand(const FVector Point) override { Destination = Point; }
		void ExecuteStopCommand() override {}
		void TerminateMoveCommand() override {}
		void SetUnitToIdleSpecificLogic() override {}
		void StopBehaviourTree() override {}
		void StopMovement() override {}

	private:
		TWeakObjectPtr<AActor> M_Owner;
		TStrongObjectPtr<UPlayerResourceManager> M_Resources{NewObject<UPlayerResourceManager>()};
		TStrongObjectPtr<UCommandData> M_Data{NewObject<UCommandData>()};
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrderWireFormat, "RTS.PDMerge.Net.OrderWire.Format",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrderWireFormat::RunTest(const FString&)
{
	FRTSOrderIntent Move;
	Move.Sources.Add(Key(2));
	Move.Flags = RTSPlayerCommandFlags::ResetQueue | RTSPlayerCommandFlags::AttackMove | RTSPlayerCommandFlags::ForceFinalRotation;
	Move.Point = FVector(-101, 203, 7);
	Move.Yaw = 90.;
	Move.Anchors.Add(FVector(8, 9, -10));
	TArray<uint8> Bytes;
	if (not TestTrue(TEXT("Encode ordinary Move"), C::Encode(Move, Bytes)))
	{
		return false;
	}
	TestEqual(TEXT("Legacy Move header, address, point, yaw and anchor are the entire packet"),
		BytesToHex(Bytes.GetData(), Bytes.Num()),
		FString(TEXT("00000700000000000000000000000100010008000000000000000B0000000D000000110000009BFFFFFFCB0000000700000000400800000009000000F6FFFFFF")));
	FRTSOrderIntent Read;
	TestTrue(TEXT("Decode ordinary Move without presence byte"), C::Decode(Bytes, Read));
	TestFalse(TEXT("No Merge payload on ordinary Move"), Read.PDMergeOffer.IsValid());
	Bytes.Add(0);
	TestFalse(TEXT("An extra byte is rejected on Move"), C::Decode(Bytes, Read));

	const auto Offer = Merge();
	for (const uint16 Flags : {uint16(0), RTSPlayerCommandFlags::ResetQueue})
	{
		auto Intent = Offer;
		Intent.Flags = Flags;
		if (not TestTrue(TEXT("Encode Merge"), C::Encode(Intent, Bytes))
			|| not TestTrue(TEXT("Decode Merge"), C::Decode(Bytes, Read)) || not Read.PDMergeOffer)
		{
			return false;
		}
		TArray<uint8> Tail;
		PDMerge::Net::WriteOffer(*Offer.PDMergeOffer, Tail);
		TestTrue(TEXT("Offer begins after the existing actor target, with no tag or padding"),
			Bytes.Num() == OfferOffset + Tail.Num() && FMemory::Memcmp(Bytes.GetData() + OfferOffset, Tail.GetData(), Tail.Num()) == 0);
		TestEqual(TEXT("Shift and replacement retain their flags"), Read.Flags, Flags);
		TestTrue(TEXT("Offer keeps the user's order, limit and generations"), Read.PDMergeOffer->Limit == 2
			&& Read.PDMergeOffer->Members[0].Slot == 3 && Read.PDMergeOffer->Members[1].Slot == 1
			&& Read.PDMergeOffer->Members[0].Generation == BoundGeneration);
		TestFalse(TEXT("Decoded offer has no local actor handle"), Read.PDMergeOffer->HostOriginals.IsValid());
	}
	for (int32 Size = 0; Size < Bytes.Num(); ++Size)
	{
		TArray<uint8> Truncated(Bytes.GetData(), Size);
		TestFalse(TEXT("Truncated Merge"), C::Decode(Truncated, Read));
	}
	auto Invalid = Bytes;
	Invalid.Add(0);
	TestFalse(TEXT("Trailing Merge byte"), C::Decode(Invalid, Read));
	Invalid = Bytes;
	Invalid[OfferOffset + 4] = 3;
	TestFalse(TEXT("Limit past count"), C::Decode(Invalid, Read));
	Invalid = Bytes;
	Invalid[OfferOffset + 5] = MAX_uint8;
	TestFalse(TEXT("Unbounded member count"), C::Decode(Invalid, Read));
	Invalid = Bytes;
	Invalid[OfferOffset + 11] = Invalid[OfferOffset + 6];
	TestFalse(TEXT("Duplicate slot"), C::Decode(Invalid, Read));
	Invalid = Bytes;
	FMemory::Memzero(Invalid.GetData() + OfferOffset + 7, sizeof(uint32));
	TestFalse(TEXT("Unbound generation"), C::Decode(Invalid, Read));
	Invalid = Bytes;
	Invalid[4] = uint8(EAbilityID::IdPDGift);
	TestFalse(TEXT("Wrong ability discriminator"), C::Decode(Invalid, Read));

	auto Intent = Gift();
	if (not TestTrue(TEXT("Encode Gift"), C::Encode(Intent, Bytes)) || not TestTrue(TEXT("Decode Gift"), C::Decode(Bytes, Read)))
	{
		return false;
	}
	TestEqual(TEXT("Gift has exactly the existing point layout"), Bytes.Num(), 52);
	TestEqual(TEXT("The Gift point survives exactly"), Read.Point, Intent.Point);
	TestEqual(TEXT("Gift subtype stays Crawler"), Read.Subtype, uint16(4));
	Invalid = Bytes;
	Invalid[2] = uint8(RTSPlayerCommandFlags::ResetQueue);
	TestFalse(TEXT("Incoming Gift cannot reset the host queue"), C::Decode(Invalid, Read));
	Invalid = Bytes;
	Invalid[5] = 3;
	TestFalse(TEXT("Incoming Gift must use subtype 4"), C::Decode(Invalid, Read));
	Intent.Target = Key(3);
	TestFalse(TEXT("Gift cannot carry a target"), C::Encode(Intent, Bytes));
	Intent.Target = {};
	Intent.PDMergeOffer = Offer.PDMergeOffer;
	TestFalse(TEXT("Gift cannot carry an offer"), C::Encode(Intent, Bytes));

	FRTSPlayerCommand Command;
	Command.Type = Intent.Type;
	Command.UnitOrderKind = K::PDGift;
	Command.AbilityId = EAbilityID::IdPDGift;
	Command.CustomType = 4;
	Command.Location = Intent.Point;
	Command.Units.AddDefaulted();
	FRTSPlayerCommand Single;
	Single.Type = Command.Type;
	Single.UnitOrderKind = Command.UnitOrderKind;
	Single.CustomType = Command.CustomType;
	Single.Units.Add(Command.Units[0]);
	PDMergeOrders::CopyResolvedPayload(Command, Single);
	FVector Point;
	TestTrue(TEXT("Router reads the resolved command point with an empty per-unit point"),
		PDMergeOrders::ReadGiftPoint(Single, Point) && Point == Command.Location);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrderWireReceipts, "RTS.PDMerge.Net.OrderWire.ReceiptsAndAdmission",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrderWireReceipts::RunTest(const FString&)
{
	FRTSMatchSlots Slots;
	constexpr uint8 Owner = FRTSMatchSlots::Guest;
	constexpr uint8 Driver = FRTSMatchSlots::Host;
	if (not TestTrue(TEXT("Configure co-op seats"), Slots.ConfigureSmoke(Driver, false)))
	{
		return false;
	}
	auto* const DriverSeat = Slots.Binding(Driver);
	auto* const OwnerSeat = Slots.Binding(Owner);
	if (not DriverSeat || not OwnerSeat || not DriverSeat->Bind(1) || not DriverSeat->Activate()
		|| not OwnerSeat->Bind(1) || not OwnerSeat->Activate() || not OwnerSeat->Suspend(1) || not OwnerSeat->Delegate())
	{
		AddError(TEXT("Cannot set up delegated seat fixture"));
		return false;
	}

	TArray<uint8> Bytes;
	if (not TestTrue(TEXT("Encode delegated Merge"), C::Encode(Merge(), Bytes)))
	{
		return false;
	}
	FRTSOrderInbox Inbox;
	FRTSOrderReceipt Last;
	int32 Executions = 0;
	uint32 CountOfReceipts = 0;
	PDMerge::Net::FRosterGate Roster;
	Roster.SquadId = WireSquadId;
	Roster.ConnectionGeneration = 1;
	Roster.Generation = BoundGeneration;
	Roster.LastResetGeneration = BoundGeneration;
	Roster.OriginalMask = (1u << 3) | (1u << 1);
	Roster.GenerationBySlot[3] = Roster.GenerationBySlot[1] = BoundGeneration;
	const auto Drain = [&]()
	{
		Inbox.Drain([&](FRTSOrderWork& Work)
		{
			++Executions;
			const bool bControl = PDMergeOrders::HasOrderControl(&Slots, Driver, Owner);
			Work.Result.Reason = PDMerge::Net::CheckAdmission(Work.Intent,
				{Key(2), Owner, bControl, true, true}, {Key(3), Owner, bControl, true, true}, Roster);
			Work.Result.Accepted = Work.Result.Reason == R::None;
			Work.Result.Tick = 8;
		}, [&](const FRTSOrderReceipt& Result)
		{
			Last = Result;
			++CountOfReceipts;
		});
	};
	FRTSOrderReceipt Answer;
	TestTrue(TEXT("First delivery"), Send(Inbox, 1, Bytes, Answer));
	TestTrue(TEXT("Redelivery before execution has no second pending request"), Send(Inbox, 1, Bytes, Answer) && Answer.Id == 0);
	Drain();
	TestTrue(TEXT("Delegated owner accepts once"), Last.Id == 1 && Last.Accepted == 1 && Executions == 1);
	TestTrue(TEXT("Redelivery returns original receipt"), Send(Inbox, 1, Bytes, Answer) && Answer.Id == 1
		&& Answer.Tick == 8 && Answer.Accepted == 1 && Answer.Reason == R::None);
	FRTSStartWire ReceiptWire;
	Answer.Write(ReceiptWire);
	FRTSOrderReceipt ReadBack;
	TestTrue(TEXT("Cached accepted receipt survives the real wire reader"), ReadBack.Read(ReceiptWire) && ReadBack.Id == 1);

	++Roster.Generation;
	++Roster.LastResetGeneration;
	Roster.GenerationBySlot[3] = Roster.GenerationBySlot[1] = Roster.Generation;
	TestTrue(TEXT("Request against reused roster slots is received"), Send(Inbox, 2, Bytes, Answer));
	Drain();
	TestTrue(TEXT("Stale generation refuses the request"), Last.Id == 2 && Last.Accepted == 0 && Last.Reason == R::Stale);
	TestTrue(TEXT("Stale refusal is also replayed"), Send(Inbox, 2, Bytes, Answer) && Answer.Id == 2 && Answer.Reason == R::Stale);

	--Roster.Generation;
	--Roster.LastResetGeneration;
	Roster.GenerationBySlot[3] = Roster.GenerationBySlot[1] = Roster.Generation;
	TestTrue(TEXT("Receive another request while delegation is valid"), Send(Inbox, 3, Bytes, Answer));
	TestTrue(TEXT("Return guest control with the same owner"), OwnerSeat->Bind(2) && OwnerSeat->Activate());
	Drain();
	TestTrue(TEXT("Execution rechecks the submitting driver's rights"), Last.Id == 3 && Last.Accepted == 0 && Last.Reason == R::Foreign);
	TestFalse(TEXT("The old driver cannot start or continue a grant on that owner"),
		PDMergeOrders::HasOrderControl(&Slots, Driver, Owner));
	TestTrue(TEXT("The returning driver can issue a fresh order for the same owner"),
		PDMergeOrders::HasOrderControl(&Slots, Owner, Owner));
	TestEqual(TEXT("One execution and receipt per sequence, none for redeliveries"), Executions, 3);
	TestEqual(TEXT("Three terminal deliveries"), CountOfReceipts, 3u);

	AddExpectedMessage(TEXT("RTS_ORDER malformed"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	auto Malformed = Bytes;
	Malformed.Add(0);
	TestTrue(TEXT("Malformed delivery gets a normal terminal refusal"),
		Send(Inbox, 4, Malformed, Answer) && Answer.Id == 4 && Answer.Reason == R::Invalid);
	Drain();
	TestEqual(TEXT("Malformed bytes never dispatch"), Executions, 3);

	TArray<uint8> GiftBytes;
	if (not TestTrue(TEXT("Encode Gift for the inbox"), C::Encode(Gift(), GiftBytes)))
	{
		return false;
	}
	TestTrue(TEXT("Gift enters the same inbox"), Send(Inbox, 5, GiftBytes, Answer) && Answer.Id == 0);
	Inbox.Drain([&](FRTSOrderWork& Work)
	{
		Work.Result.Reason = PDMerge::Net::CheckAdmission(Work.Intent,
			{Key(2), Owner, PDMergeOrders::HasOrderControl(&Slots, Owner, Owner), true, true}, {}, {});
		Work.Result.Accepted = Work.Result.Reason == R::None;
	}, [&](const FRTSOrderReceipt& Result)
	{
		Last = Result;
	});
	TestTrue(TEXT("Gift needs no offer or target to reach an accepted receipt"), Last.Id == 5 && Last.Accepted == 1);
	TestTrue(TEXT("Gift replay also returns one recorded result"),
		Send(Inbox, 5, GiftBytes, Answer) && Answer.Id == 5 && Answer.Accepted == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrderWireQueue, "RTS.PDMerge.Net.OrderWire.QueueAndRetainedConsent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrderWireQueue::RunTest(const FString&)
{
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	AActor* const Source = World->SpawnActor<AActor>();
	AActor* const Host = World->SpawnActor<AActor>();
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASquadUnit* const First = World->SpawnActor<ASquadUnit>(Spawn);
	ASquadUnit* const Second = World->SpawnActor<ASquadUnit>(Spawn);
	ASquadUnit* const Replacement = World->SpawnActor<ASquadUnit>(Spawn);
	if (not Source || not Host || not First || not Second || not Replacement)
	{
		AddError(TEXT("Cannot spawn queue fixture actors"));
		return false;
	}

	FPDMergeOffer Consent;
	Consent.Limit = 2;
	Consent.Members = {First, Second, Replacement};
	Consent.Grant = MakeShared<FPDMergeOrderGrant>();
	FPDMergeOffer Current;
	Current.Limit = 2;
	Current.Members = {Replacement, Second};
	const FPDMergeOffer Accepted = PDMergeOrders::RestrictOffer(Consent, Current);
	TestTrue(TEXT("Clipping cannot substitute a replacement outside the consented prefix or drop the grant"),
		Accepted.Limit == 1 && Accepted.Members.Num() == 1 && Accepted.Members[0].Get() == Second && Accepted.Grant == Consent.Grant);
	FRTSPlayerCommand Command;
	Command.AbilityId = EAbilityID::IdPDMerge;
	Command.MergeOffer = MakeShared<FPDMergeOffer>(Accepted);
	FRTSPlayerCommand Single;
	PDMergeOrders::CopyResolvedPayload(Command, Single);
	TestTrue(TEXT("Single-unit dispatch preserves the exact immutable offer"), Single.MergeOffer == Command.MergeOffer);

	FQueueUnit Unit(*Source);
	UCommandData& Queue = Unit.Data();
	const TStrongObjectPtr<UObject> Hold(NewObject<UDataTable>());
	Queue.BeginCommandExecutionHold(Hold.Get());
	const int32 OfferId = FPDMergeOrdersTestAccess::QueueMerge(Queue, *Host, Accepted);
	if (not TestTrue(TEXT("Real queue holds the Merge payload"), OfferId != INDEX_NONE))
	{
		return false;
	}
	const FVector Tail(400., 0., 0.);
	Unit.MoveToLocation(Tail, false, FRotator::ZeroRotator);
	TArray<FQueueCommand> Orders;
	Queue.CopyPDMergeOrders(Orders);
	TestTrue(TEXT("The held front retains its own offer ID and target"),
		Orders.Num() == 1 && Orders[0].CustomType == OfferId && Orders[0].TargetActor.Get() == Host);
	Unit.SetUnitToIdle();
	TestFalse(TEXT("Reset drops the consent payload"), PDMergeOrders::HasOffer(Queue, OfferId));
	Queue.EndCommandExecutionHold(Hold.Get());
	TestTrue(TEXT("New ordinary movement still executes"), Unit.MoveToLocation(Tail, false, FRotator::ZeroRotator)
		== ECommandQueueError::NoError && Unit.Destination == Tail);
	Unit.StopCommand();
	return true;
}

#endif
