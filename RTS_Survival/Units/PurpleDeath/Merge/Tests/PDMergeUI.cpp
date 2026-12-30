#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderCodec.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSquads.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommand.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrder.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeUIOfferTest, "RTS.PDMerge.UI.OfferCeilingAndShift",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeUIOfferTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Fixture world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ASquadController* First = World->SpawnActor<ASquadController>();
	ASquadController* Second = World->SpawnActor<ASquadController>();
	AActor* Host = World->SpawnActor<AActor>();
	ASquadUnit* Member = World->SpawnActor<ASquadUnit>();
	ASquadUnit* Other = World->SpawnActor<ASquadUnit>();
	if (not TestNotNull(TEXT("First pack"), First) || not TestNotNull(TEXT("Second pack"), Second)
		|| not TestNotNull(TEXT("Host"), Host) || not TestNotNull(TEXT("Member"), Member)
		|| not TestNotNull(TEXT("Other member"), Other))
	{
		return false;
	}
	FPDMergeOffer Quote;
	Quote.Members = {Member, Other};
	Quote.Limit = 2;
	int32 Room = 1;
	const FPDMergeOffer FirstShare = PDMergeUI::TakePreviewShare(Quote, Room);
	const FPDMergeOffer SecondShare = PDMergeUI::TakePreviewShare(Quote, Room);
	TestEqual(TEXT("Only the consented prefix is retained in the preview"), FirstShare.Members.Num(), 1);
	FPDMergeOffer Untrimmed = Quote;
	Untrimmed.Limit = FirstShare.Limit;
	FRTSPlayerCommand Command;
	TestFalse(TEXT("Skip a source with no preview share"),
		PDMergeUI::MakeMergeCommand(Second, Host, SecondShare, true, Command));
	TestFalse(TEXT("A selected source cannot be its own target"),
		PDMergeUI::MakeMergeCommand(First, First, FirstShare, true, Command));
	if (not TestTrue(TEXT("Issue a bounded order for the first source"),
			PDMergeUI::MakeMergeCommand(First, Host, Untrimmed, false, Command)))
	{
		return false;
	}
	TestTrue(TEXT("Merge type and card are explicit"), Command.UnitOrderKind == ERTSUnitOrderKind::PDMerge
		&& Command.AbilityId == EAbilityID::IdPDMerge);
	TestTrue(TEXT("Exactly one command source and a separate host"), Command.Units.Num() == 1
		&& Command.Units[0].Unit.Resolve() == First && Command.Target.Resolve() == Host);
	TestTrue(TEXT("Shift appends"), not Command.HasFlag(RTSPlayerCommandFlags::ResetQueue));
	if (TestTrue(TEXT("Submit contains the immutable offer"), Command.MergeOffer.IsValid()))
	{
		Untrimmed.Members.Reset();
		TestEqual(TEXT("One body ceiling"), Command.MergeOffer->Limit, 1);
		const TWeakObjectPtr<ASquadUnit> Consented(Member);
		TestTrue(TEXT("The command contains the original first body only"), Command.MergeOffer->Members.Num() == 1
			&& Command.MergeOffer->Members[0] == Consented);
		Member->Destroy();
		TestEqual(TEXT("Member loss cannot raise the ceiling"), Command.MergeOffer->Limit, 1);
		TestTrue(TEXT("The loss preserves the wire-facing list length and the original identity"),
			Command.MergeOffer->Members.Num() == 1 && Command.MergeOffer->Members[0].HasSameIndexAndSerialNumber(Consented));
		FPDMergeOffer NewQuote;
		NewQuote.Limit = 1;
		NewQuote.Members.Add(Other);
		const FPDMergeOffer Restricted = PDMergeOrders::RestrictOffer(*Command.MergeOffer, NewQuote);
		TestTrue(TEXT("Orders cannot backfill a lost consented body"), Restricted.Limit == 0 && Restricted.Members.IsEmpty());
	}
	TestTrue(TEXT("Non-Shift requests replacement for the source only"),
		PDMergeUI::MakeMergeCommand(First, Host, FirstShare, true, Command)
		&& Command.HasFlag(RTSPlayerCommandFlags::ResetQueue) && Command.Units.Num() == 1
		&& Command.Units[0].Unit.Resolve() == First);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeUIGiftOrderTest, "RTS.PDMerge.UI.PrimaryGiftGuestTransport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeUIGiftOrderTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Fixture world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Primary = World->SpawnActor<AActor>();
	FRTSPlayerCommand Command;
	const FVector Point(320., 60., 0.);
	TestFalse(TEXT("Reject a stale subtype"), PDMergeUI::MakeGiftCommand(Primary, Point, 0, Command));
	TestFalse(TEXT("Reject lost primary"), PDMergeUI::MakeGiftCommand(nullptr, Point, PDMergeUI::GiftSubtype, Command));
	if (not TestTrue(TEXT("Gift from the primary"), PDMergeUI::MakeGiftCommand(Primary, Point, 4, Command)))
	{
		return false;
	}
	TestTrue(TEXT("One primary host and no target actor"),
		Command.Units.Num() == 1 && Command.Units[0].Unit.Resolve() == Primary && not Command.Target.Resolve());
	TestTrue(TEXT("The actual ground point is the command point"), Command.Location.Equals(Point)
		&& Command.Units[0].Location.IsZero());
	FVector RouterPoint;
	TestTrue(TEXT("The Orders router reads the exact command-level point"),
		PDMergeOrders::ReadGiftPoint(Command, RouterPoint) && RouterPoint.Equals(Point));
	TestTrue(TEXT("Explicit immediate gift, subtype Crawler, no reset"),
		Command.UnitOrderKind == ERTSUnitOrderKind::PDGift && Command.AbilityId == EAbilityID::IdPDGift
		&& Command.CustomType == 4 && Command.Flags == 0 && not Command.MergeOffer);

	FRTSOrderIntent Intent;
	Intent.Type = ERTSPlayerCommandType::UnitOrder;
	Intent.Kind = ERTSUnitOrderKind::StopCommand;
	FRTSOrderAddress Source;
	Source.Address = {5, ERTSNetAddressKind::Pawn};
	Source.Incarnation = 1;
	Source.Ownership = 1;
	Source.Capability = 1;
	Intent.Sources.Add(Source);
	TArray<uint8> Encoded;
	TestTrue(TEXT("Control order reaches the current codec"), FRTSOrderCodec::Encode(Intent, Encoded));
	Intent.Kind = Command.UnitOrderKind;
	Intent.Subtype = Command.CustomType;
	Intent.Point = Command.Location;
	FRTSOrderIntent Decoded;
	TestTrue(TEXT("The intended guest Gift survives the normal order codec"), FRTSOrderCodec::Encode(Intent, Encoded)
		&& FRTSOrderCodec::Decode(Encoded, Decoded) && Decoded.Kind == ERTSUnitOrderKind::PDGift
		&& Decoded.Subtype == PDMergeUI::GiftSubtype && Decoded.Point.Equals(Point) && Decoded.Flags == 0);
	FRTSOrderReceipt Receipt;
	Receipt.Id = 5;
	Receipt.Tick = 8;
	Receipt.Accepted = 1;
	TestTrue(TEXT("The primary and ground point match the terminal guest Gift receipt"),
		PDMergeUI::IsGuestReceiptFor(5, Intent, Decoded, Receipt));
	Decoded.Point.X += 1.f;
	TestFalse(TEXT("A stale Gift point cannot acknowledge a different cast"), PDMergeUI::IsGuestReceiptFor(5, Intent, Decoded, Receipt));
	Intent.Kind = ERTSUnitOrderKind::PDMerge;
	Intent.Subtype = 0;
	Intent.Point = FVector::ZeroVector;
	Intent.Target = Source;
	Intent.Target.Address = {6, ERTSNetAddressKind::Pawn};
	TestFalse(TEXT("A guest Merge cannot reach the codec without bounded originals"), FRTSOrderCodec::Encode(Intent, Encoded));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeUIGuestReceiptTest, "RTS.PDMerge.UI.GuestReceiptAndRetirement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeUIGuestReceiptTest::RunTest(const FString&)
{
	FRTSOrderIntent Sent;
	Sent.Type = ERTSPlayerCommandType::UnitOrder;
	Sent.Kind = ERTSUnitOrderKind::PDMerge;
	const FRTSOrderAddress Source{{11, ERTSNetAddressKind::Runtime}, 3, 5, 6};
	const FRTSOrderAddress Host{{12, ERTSNetAddressKind::Runtime}, 8, 9, 10};
	Sent.Sources.Add(Source);
	Sent.Target = Host;
	auto Offer = MakeShared<FRTSPDMergeOrderOffer>();
	Offer->SquadId = 12;
	Offer->Limit = 2;
	Offer->Members = {{1, 21}, {2, 22}};
	Sent.PDMergeOffer = Offer;
	TArray<uint8> Encoded;
	FRTSOrderIntent Decoded;
	if (not TestTrue(TEXT("A Shift offer carries its bounded originals through the normal codec"),
		FRTSOrderCodec::Encode(Sent, Encoded) && FRTSOrderCodec::Decode(Encoded, Decoded) && Decoded.Flags == 0))
	{
		return false;
	}
	PDMerge::Net::FActorGate DonorGate{Source, 2, true, true, true};
	PDMerge::Net::FActorGate HostGate{Host, 2, true, true, true};
	PDMerge::Net::FRosterGate Roster;
	Roster.SquadId = Offer->SquadId;
	Roster.ConnectionGeneration = 3;
	Roster.Generation = 22;
	Roster.LastResetGeneration = 18;
	Roster.OriginalMask = (1u << 1) | (1u << 2);
	Roster.GenerationBySlot[1] = 21;
	Roster.GenerationBySlot[2] = 22;
	TestTrue(TEXT("The real authority gate admits the visible controlled Shift offer"),
		PDMerge::Net::CheckAdmission(Decoded, DonorGate, HostGate, Roster) == ERTSOrderReason::None);
	HostGate.bVisible = false;
	TestTrue(TEXT("The real authority gate rejects a hidden host"),
		PDMerge::Net::CheckAdmission(Decoded, DonorGate, HostGate, Roster) == ERTSOrderReason::Unavailable);
	HostGate.bVisible = true;
	DonorGate.bControlled = false;
	TestTrue(TEXT("The real authority gate rejects revoked donor control"),
		PDMerge::Net::CheckAdmission(Decoded, DonorGate, HostGate, Roster) == ERTSOrderReason::Foreign);
	FRTSOrderReceipt Receipt;
	Receipt.Id = 17;
	TestFalse(TEXT("The immediate pending notice does not acknowledge the order"),
		PDMergeUI::IsGuestReceiptFor(17, Sent, Decoded, Receipt));
	Receipt.Tick = 15;
	Receipt.Accepted = 1;
	TestTrue(TEXT("One terminal receipt matches the original Shift request"), PDMergeUI::IsGuestReceiptFor(17, Sent, Decoded, Receipt));
	TestFalse(TEXT("A receipt for the prior request cannot acknowledge a reissue"), PDMergeUI::IsGuestReceiptFor(18, Sent, Decoded, Receipt));
	Decoded.Flags = RTSPlayerCommandFlags::ResetQueue;
	TestFalse(TEXT("Shift and replacement receipts are distinct"), PDMergeUI::IsGuestReceiptFor(17, Sent, Decoded, Receipt));
	Decoded.Flags = 0;
	auto Changed = MakeShared<FRTSPDMergeOrderOffer>(*Offer);
	++Changed->Members[0].Generation;
	Decoded.PDMergeOffer = Changed;
	TestFalse(TEXT("A reused donor slot cannot acknowledge the original order"), PDMergeUI::IsGuestReceiptFor(17, Sent, Decoded, Receipt));
	TestTrue(TEXT("Only the authenticated source and recipient identify a final debit"), PDMergeUI::IsGuestRetirementFor(Sent, Source, Host));
	FRTSOrderAddress ChangedHost = Host;
	++ChangedHost.Ownership;
	TestFalse(TEXT("A new owner cannot consume an older handoff notice"), PDMergeUI::IsGuestRetirementFor(Sent, Source, ChangedHost));
	FRTSOrderAddress ChangedSource = Source;
	++ChangedSource.Incarnation;
	TestFalse(TEXT("Replica replacement cannot consume the old source notice"), PDMergeUI::IsGuestRetirementFor(Sent, ChangedSource, Host));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeUIGuestSelectionTest, "RTS.PDMerge.UI.GuestProjectionAndConfirmedSelection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeUIGuestSelectionTest::RunTest(const FString&)
{
	TestTrue(TEXT("A shown, controlled and bound projection is usable"), PDMergeUI::CanUseGuestProjection(true, true, true));
	TestFalse(TEXT("Hidden"), PDMergeUI::CanUseGuestProjection(false, true, true));
	TestFalse(TEXT("Control revoked"), PDMergeUI::CanUseGuestProjection(true, false, true));
	TestFalse(TEXT("Projection missing"), PDMergeUI::CanUseGuestProjection(true, true, false));
	TestTrue(TEXT("An accepted request with final payment and confirmed removal may transfer selection"),
		PDMergeUI::CanApplyGuestHandoff(true, true, 7, 7, true, 0, true));
	TestFalse(TEXT("Source loss and an accepted order alone prove no payment"),
		PDMergeUI::CanApplyGuestHandoff(true, false, 7, 7, true, 0, true));
	TestFalse(TEXT("A rejected or pending request cannot take selection"),
		PDMergeUI::CanApplyGuestHandoff(false, true, 7, 7, true, 0, true));
	TestFalse(TEXT("A paid source still present has no final handoff"),
		PDMergeUI::CanApplyGuestHandoff(true, true, 7, 7, false, 0, true));
	TestFalse(TEXT("Manual selection wins even when it leaves no selection"),
		PDMergeUI::CanApplyGuestHandoff(true, true, 7, 8, true, 0, true));
	TestFalse(TEXT("Other selected actors retain focus"), PDMergeUI::CanApplyGuestHandoff(true, true, 7, 7, true, 1, true));
	TestFalse(TEXT("A hidden or revoked host does not receive focus"),
		PDMergeUI::CanApplyGuestHandoff(true, true, 7, 7, true, 0, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeUIGuestRosterRevisionTest, "RTS.PDMerge.UI.GuestSixPaidRosterRevisions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeUIGuestRosterRevisionTest::RunTest(const FString&)
{
	using EPresence = PDMergeUI::EGuestSourcePresence;
	const FRTSOrderAddress Source{{41, ERTSNetAddressKind::Pawn}, 2, 10, 10};
	const FRTSOrderAddress Host{{42, ERTSNetAddressKind::Pawn}, 3, 11, 11};
	FRTSOrderIntent Sent;
	Sent.Type = ERTSPlayerCommandType::UnitOrder;
	Sent.Kind = ERTSUnitOrderKind::PDMerge;
	Sent.Sources.Add(Source);
	Sent.Target = Host;
	auto Offer = MakeShared<FRTSPDMergeOrderOffer>();
	Offer->SquadId = 12;
	Offer->Limit = 6;
	Offer->Members = {{0, 21}, {1, 21}, {2, 21}, {3, 21}, {4, 21}, {5, 21}};
	Sent.PDMergeOffer = Offer;
	FRTSOrderReceipt Receipt;
	Receipt.Id = 19;
	Receipt.Tick = 8;
	Receipt.Accepted = 1;
	if (not TestTrue(TEXT("The exact admitted receipt qualifies"), PDMergeUI::IsGuestReceiptFor(19, Sent, Sent, Receipt)))
	{
		return false;
	}
	PDMergeUI::FGuestRetirementProgress Progress;
	TestTrue(TEXT("The accepted outcome is recorded once"), Progress.AcceptReceipt(Receipt));
	TestFalse(TEXT("Replayed accepted receipt cannot acknowledge twice"), Progress.AcceptReceipt(Receipt));
	FRTSOrderAddress Binding = Source;
	for (uint32 Payment = 1; Payment <= Offer->Limit; ++Payment)
	{
		Binding.Ownership = Binding.Capability = Source.Capability + Payment;
		const auto Presence = PDMergeUI::GuestMergeSourcePresence(Source, &Binding, true, true, true, true);
		const double Now = 10.0 * Payment;
		TestTrue(*FString::Printf(TEXT("Same admitted original after payment %u"), Payment),
			Presence == EPresence::Bound && Progress.ObserveSource(Presence, Now));
		TestFalse(TEXT("A binding update never causes handoff"), Progress.CanTransfer(Presence, Now, 7, 7, 0, true));
	}
	TestFalse(TEXT("A newer resolver binding is still a different immutable order key"), Source.Matches(Binding));
	TestFalse(TEXT("The live resolver key cannot substitute for the receipt source"), PDMergeUI::IsGuestRetirementFor(Sent, Binding, Host));
	FRTSOrderIntent Changed = Sent;
	Changed.Sources[0] = Binding;
	TestFalse(TEXT("A retargeted receipt cannot borrow the newer binding"), PDMergeUI::IsGuestReceiptFor(19, Sent, Changed, Receipt));
	TestTrue(TEXT("The proof retains the old exact keys despite six resolver revisions"), PDMergeUI::IsGuestRetirementFor(Sent, Source, Host));
	const auto Gap = PDMergeUI::GuestMergeSourcePresence(Source, nullptr, true, true, true, true);
	TestTrue(TEXT("Unbind can arrive while the original puppet is live"), Gap == EPresence::BindingGap && Progress.ObserveSource(Gap, 61.0));
	TestFalse(TEXT("An unbound puppet without final proof stays unselected"), Progress.CanTransfer(Gap, 61.0, 7, 7, 0, true));
	Progress.NoteFinalPayment(62.0);
	TestFalse(TEXT("Even a paid, accepted order still waits for the puppet to leave"), Progress.CanTransfer(Gap, 62.0, 7, 7, 0, true));
	const auto Removed = PDMergeUI::GuestMergeSourcePresence(Source, nullptr, false, true, true, true);
	TestTrue(TEXT("Final proof, receipt and confirmed removal transfer the unchanged selection"),
		Removed == EPresence::Removed && Progress.ObserveSource(Removed, 63.0)
		&& Progress.CanTransfer(Removed, 63.0, 7, 7, 0, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeUIGuestRetirementGuardTest, "RTS.PDMerge.UI.GuestRetirementOrderingAndInvalidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeUIGuestRetirementGuardTest::RunTest(const FString&)
{
	using EPresence = PDMergeUI::EGuestSourcePresence;
	const FRTSOrderAddress Source{{41, ERTSNetAddressKind::Pawn}, 2, 10, 10};
	FRTSOrderAddress Reused = Source;
	++Reused.Incarnation;
	FRTSOrderAddress Renamed = Source;
	++Renamed.Address.Id;
	FRTSOrderAddress Older = Source;
	--Older.Ownership;
	--Older.Capability;
	TestTrue(TEXT("A replacement incarnation is a conflict even after the old puppet is gone"),
		PDMergeUI::GuestMergeSourcePresence(Source, &Reused, false, false, true, true) == EPresence::Invalid);
	TestTrue(TEXT("Another incarnation also fails with an empty cached actor"),
		PDMergeUI::GuestMergeSourcePresence(Source, &Reused, false, true, true, true) == EPresence::Invalid);
	TestTrue(TEXT("A different address is a conflict"),
		PDMergeUI::GuestMergeSourcePresence(Source, &Renamed, true, true, true, true) == EPresence::Invalid);
	TestTrue(TEXT("An older live resolver binding is stale"),
		PDMergeUI::GuestMergeSourcePresence(Source, &Older, true, true, true, true) == EPresence::Invalid);
	TestTrue(TEXT("A reused roster actor is a conflict during the resolver gap"),
		PDMergeUI::GuestMergeSourcePresence(Source, nullptr, true, false, true, true) == EPresence::Invalid);
	TestTrue(TEXT("An owner mismatch is a conflict despite matching actor keys"),
		PDMergeUI::GuestMergeSourcePresence(Source, &Source, true, true, false, true) == EPresence::Invalid);
	TestTrue(TEXT("A missing binding cannot excuse live fog or concealment"),
		PDMergeUI::GuestMergeSourcePresence(Source, nullptr, true, true, true, false) == EPresence::Invalid);
	TestTrue(TEXT("A current binding cannot excuse live fog"),
		PDMergeUI::GuestMergeSourcePresence(Source, &Source, true, true, true, false) == EPresence::Invalid);
	TestTrue(TEXT("The current live session may track the original selection"),
		PDMergeUI::IsGuestOrderContextCurrent(3, 3, false, true, 7, 7));
	TestFalse(TEXT("Baseline rejects a previous selection claim"), PDMergeUI::IsGuestOrderContextCurrent(3, 3, true, true, 7, 7));
	TestFalse(TEXT("Replacement generation rejects a previous claim"), PDMergeUI::IsGuestOrderContextCurrent(3, 4, false, true, 7, 7));
	TestFalse(TEXT("Revoked control rejects a claim even after removal"), PDMergeUI::IsGuestOrderContextCurrent(3, 3, false, false, 7, 7));
	TestFalse(TEXT("Manual deselection rejects the original revision"), PDMergeUI::IsGuestOrderContextCurrent(3, 3, false, true, 7, 8));

	PDMergeUI::FGuestRetirementProgress Progress;
	FRTSOrderReceipt Accepted;
	Accepted.Id = 19;
	Accepted.Tick = 8;
	Accepted.Accepted = 1;
	FRTSOrderReceipt Rejected = Accepted;
	Rejected.Accepted = 0;
	Rejected.Reason = ERTSOrderReason::Foreign;
	TestTrue(TEXT("Puppet removal may arrive before the receipt and proof"), Progress.ObserveSource(EPresence::Removed, 20.0));
	Progress.NoteFinalPayment(21.0);
	TestFalse(TEXT("An authoritative refusal cannot acknowledge the order"), Progress.AcceptReceipt(Rejected));
	TestFalse(TEXT("Verified payment plus removal still needs accepted receipt"), Progress.CanTransfer(EPresence::Removed, 21.0, 7, 7, 0, true));
	TestTrue(TEXT("A terminal acceptance qualifies in the reverse-arrival fixture"), Progress.AcceptReceipt(Accepted));
	TestTrue(TEXT("Acceptance can finish a handoff after both other signals"), Progress.CanTransfer(EPresence::Removed, 22.0, 7, 7, 0, true));
	TestFalse(TEXT("Current host fog or control loss prevents transfer"), Progress.CanTransfer(EPresence::Removed, 22.0, 7, 7, 0, false));
	TestFalse(TEXT("A manual replacement selection always wins"), Progress.CanTransfer(EPresence::Removed, 22.0, 7, 8, 1, true));

	PDMergeUI::FGuestRetirementProgress Expired;
	TestTrue(TEXT("A separate accepted request can wait for removal"), Expired.AcceptReceipt(Accepted));
	TestTrue(TEXT("A live source may wait briefly after losing its binding"), Expired.ObserveSource(EPresence::BindingGap, 30.0));
	Expired.NoteFinalPayment(31.0);
	Expired.NoteFinalPayment(37.0);
	TestFalse(TEXT("Repeated proof cannot extend the original window"), Expired.ObserveSource(EPresence::Removed, 38.0));
	TestFalse(TEXT("A late actual removal cannot revive the claim"), Expired.CanTransfer(EPresence::Removed, 38.0, 7, 7, 0, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeUIGuestMapSourceTest, "RTS.PDMerge.UI.GuestMapSourceSixPayments",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeUIGuestMapSourceTest::RunTest(const FString&)
{
	using EPresence = PDMergeUI::EGuestSourcePresence;
	constexpr int32 GuestOwner = 2;
	const FRTSOrderAddress Source{{41, ERTSNetAddressKind::Map}, 2, 10, 10};
	const TOptional<int32> MapBindingOwner(INDEX_NONE);
	const TOptional<int32> VisibleActorOwner(GuestOwner);
	const TOptional<int32> Unset;
	const auto OwnerAgrees = [&Source](const TOptional<int32> BindingOwner, const TOptional<int32> LiveOwner,
	                                  const int32 VerifiedOwner)
	{
		return PDMergeUI::IsGuestMergeSourceOwnerCurrent(Source, BindingOwner, LiveOwner, VerifiedOwner, GuestOwner);
	};
	const auto ReadLive = [&](const FRTSOrderAddress* Binding, const TOptional<int32> BindingOwner,
	                          const int32 VerifiedOwner, const bool bSameActor)
	{
		return PDMergeUI::GuestMergeSourcePresence(Source, Binding, true, bSameActor,
			OwnerAgrees(BindingOwner, VisibleActorOwner, VerifiedOwner), true);
	};
	FRTSOrderReceipt Receipt;
	Receipt.Id = 19;
	Receipt.Tick = 8;
	Receipt.Accepted = 1;
	PDMergeUI::FGuestRetirementProgress Progress;
	TestTrue(TEXT("The terminal acceptance is recorded"), Progress.AcceptReceipt(Receipt));
	FRTSOrderAddress Binding = Source;
	for (uint32 Payment = 1; Payment <= 6; ++Payment)
	{
		const uint32 Revision = Source.Ownership + Payment;
		Binding.Ownership = Binding.Capability = Revision;
		const auto Presence = ReadLive(&Binding, MapBindingOwner, GuestOwner, true);
		TestTrue(*FString::Printf(TEXT("A verified map source stays bound after payment %u"), Payment),
			Presence == EPresence::Bound && Progress.ObserveSource(Presence, 10.0 * Payment));
	}
	TestTrue(TEXT("A raw ownerless binding cannot admit an unresolved live map source"),
		ReadLive(&Binding, MapBindingOwner, INDEX_NONE, true) == EPresence::Invalid);
	TestTrue(TEXT("The admitted owner alone cannot stand in for the live roster"),
		ReadLive(nullptr, Unset, INDEX_NONE, true) == EPresence::Invalid);
	TestTrue(TEXT("A verified different roster owner fails closed"),
		ReadLive(&Binding, MapBindingOwner, 1, true) == EPresence::Invalid);
	TestFalse(TEXT("A conflicting owner supplied by the binding fails closed"),
		OwnerAgrees(TOptional<int32>(1), VisibleActorOwner, GuestOwner));
	TestFalse(TEXT("A changed actor owner still fails with an old matching roster owner"),
		OwnerAgrees(MapBindingOwner, TOptional<int32>(1), GuestOwner));
	TestTrue(TEXT("The same roster ID pointing to another live actor fails"),
		ReadLive(&Binding, MapBindingOwner, GuestOwner, false) == EPresence::Invalid);

	const auto Gap = ReadLive(nullptr, Unset, GuestOwner, true);
	TestTrue(TEXT("Unbind before puppet removal keeps an independently verified map source waiting"),
		Gap == EPresence::BindingGap && Progress.ObserveSource(Gap, 61.0));
	const auto RosterGap = PDMergeUI::GuestMergeSourcePresence(Source, &Binding, true, true,
		OwnerAgrees(MapBindingOwner, Unset, INDEX_NONE), true, true);
	TestTrue(TEXT("A removed map row leaves only a timed gap while its exact old puppet survives"),
		RosterGap == EPresence::BindingGap && Progress.ObserveSource(RosterGap, 61.5));
	TestFalse(TEXT("The roster gap cannot transfer selection while the puppet remains"),
		Progress.CanTransfer(RosterGap, 61.5, 7, 7, 0, true));
	const auto Removed = PDMergeUI::GuestMergeSourcePresence(Source, &Binding, false, true,
		OwnerAgrees(MapBindingOwner, Unset, INDEX_NONE), true);
	TestTrue(TEXT("An ownerless terminal binding does not discard confirmed puppet removal"),
		Removed == EPresence::Removed && Progress.ObserveSource(Removed, 62.0));
	TestFalse(TEXT("Removal still needs paid proof"), Progress.CanTransfer(Removed, 62.0, 7, 7, 0, true));
	Progress.NoteFinalPayment(63.0);
	TestTrue(TEXT("Verified payment completes handoff in the same selection"), Progress.CanTransfer(Removed, 63.0, 7, 7, 0, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeUIGuestFirstRosterAnchorTest, "RTS.PDMerge.UI.GuestFirstRosterAnchor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeUIGuestFirstRosterAnchorTest::RunTest(const FString&)
{
	FRTSNetHostRoster Host;
	FRTSNetClientSquads Client;
	FRTSNetRosterSquadKey OrdinaryKey;
	OrdinaryKey.NetId = 12;
	const uint32 Ordinary = Host.AddSquad(OrdinaryKey, 1, 0.0);
	const FString Class(TEXT("/Game/TestCrawler.TestCrawler_C"));
	uint8 OrdinarySlot = 0;
	TArray<uint8> Bytes;
	if (not TestTrue(TEXT("An ordinary reliable roster is installed before the first Crawler"),
		Ordinary && Host.TryAddSoldier(Ordinary, Class, 0.0, OrdinarySlot) && Host.BuildMessage(Bytes, 0.0)
		&& Client.ReadRosterMessage(Bytes.GetData(), Bytes.Num())))
	{
		return false;
	}
	const uint32 Before = Client.GetMergeSlotGeneration({Ordinary, OrdinarySlot});
	const uint32 BeforeAnchor = Client.GetMergeAnchorGeneration();
	FRTSNetRosterSquadKey MapKey;
	MapKey.bIsMapName = true;
	MapKey.MapName = TEXT("Fixture_Crawler_Pack");
	const uint32 Crawlers = Host.AddSquad(MapKey, 2, 1.0, true);
	uint8 CrawlerSlot = 0;
	TArray<FRTSNetRosterRecord> Records;
	if (not TestTrue(TEXT("The first map Crawler arrives as a reliable squad row"),
		Crawlers && Host.TryAddSoldier(Crawlers, Class, 1.0, CrawlerSlot) && Host.BuildMessage(Bytes, 1.0)
		&& FRTSNetRosterWire::TryRead(Bytes.GetData(), Bytes.Num(), Records)
		&& Client.ReadRosterMessage(Bytes.GetData(), Bytes.Num())))
	{
		return false;
	}
	TestFalse(TEXT("The first Crawler row carries no reset"), Records.ContainsByPredicate(
		[](const FRTSNetRosterRecord& Row) { return Row.Kind == ERTSNetRosterRecordKind::Reset; }));
	const uint32 Issued = Client.GetMergeAnchorGeneration();
	TestTrue(TEXT("The panel can track a source after its first reliable row, without a reset"),
		Client.GetMergeSlotGeneration({Crawlers, CrawlerSlot}) != 0 && PDMergeUI::IsGuestMergeAnchorCurrent(Issued, Issued));
	TestTrue(TEXT("The ordinary slot remains at its original reliable generation"),
		Before != 0 && Before == Client.GetMergeSlotGeneration({Ordinary, OrdinarySlot}));
	TestTrue(TEXT("The first Crawler does not change the existing guest anchor"), PDMergeUI::IsGuestMergeAnchorCurrent(BeforeAnchor, Issued));
	TestFalse(TEXT("The panel drops the old claim while an anchor is unavailable"), PDMergeUI::IsGuestMergeAnchorCurrent(Issued, 0));

	Host.RequestFullResend();
	if (not TestTrue(TEXT("A genuine repair reset is still installed"),
		Host.BuildMessage(Bytes, 2.0) && FRTSNetRosterWire::TryRead(Bytes.GetData(), Bytes.Num(), Records)
		&& Records.ContainsByPredicate([](const FRTSNetRosterRecord& Row) { return Row.Kind == ERTSNetRosterRecordKind::Reset; })
		&& Client.ReadRosterMessage(Bytes.GetData(), Bytes.Num())))
	{
		return false;
	}
	const uint32 Repaired = Client.GetMergeAnchorGeneration();
	TestTrue(TEXT("Repair supplies a fresh usable anchor"), PDMergeUI::IsGuestMergeAnchorCurrent(Repaired, Repaired));
	TestFalse(TEXT("A real repair cannot preserve an old selection claim"), PDMergeUI::IsGuestMergeAnchorCurrent(Issued, Repaired));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeUIProgressTest, "RTS.PDMerge.UI.ProgressRefusalsAndBaseline",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeUIProgressTest::RunTest(const FString&)
{
	FPDMergeSettings Settings;
	Settings.Capacity = 12;
	Settings.Shape = EPDGiftShape::Fan;
	Settings.Weight = 1;
	Settings.TrialFraction = 0.5f;
	Settings.CooldownSeconds = 20.f;
	FPDMergeSnapshot State;
	const int32 PaidValues[]{0, 3, 6, 9, 10, 12};
	const int32 Percentages[]{0, 25, 50, 75, 83, 100};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(PaidValues); ++Index)
	{
		State.Paid = PaidValues[Index];
		State.Ripe = static_cast<float>(State.Paid);
		const FString Label = PDMergeUI::ProgressText(Settings, State,
			State.Paid < 6 ? EPDMergeResult::Growing : EPDMergeResult::Allowed, 0.);
		TestTrue(TEXT("Paid and floor percent are visible"),
			Label.Contains(FString::Printf(TEXT("%d fed / 12"), State.Paid))
			&& Label.Contains(FString::Printf(TEXT("%d%%"), Percentages[Index])));
	}
	State.Ripe = 11.9999f;
	TestTrue(TEXT("Nearly ripe never displays complete"),
		PDMergeUI::ProgressText(Settings, State, EPDMergeResult::Spent, 0.).Contains(TEXT("99%")));
	State.Ripe = 6.f;
	State.Paid = 6;
	TestTrue(TEXT("The available trial receives its own notch"),
		PDMergeUI::GiftIconMark(Settings, State) == PDMergeUI::EIconMark::Trial);
	State.bTrialSpent = true;
	TestTrue(TEXT("A spent trial receives the hollow icon"),
		PDMergeUI::GiftIconMark(Settings, State) == PDMergeUI::EIconMark::Spent);
	State.ReadySeconds = 30.;
	State.FeedStartSeconds = 19.5;
	State.FeedEndSeconds = 20.5;
	TestTrue(TEXT("Baseline exposes spent trial and exact shared recovery"),
		PDMergeUI::ProgressText(Settings, State, EPDMergeResult::Spent, 20.).Contains(TEXT("Trial spent  ·  10.0s")));
	TestTrue(TEXT("The current feeding phase is read from the snapshot clock"),
		PDMergeUI::ProgressText(Settings, State, EPDMergeResult::Spent, 20.).Contains(TEXT("Feeding  ·  0.5s")));
	State.FeedEndSeconds = 0.;
	TestFalse(TEXT("Inactive feed cannot leave its timer on the card"),
		PDMergeUI::ProgressText(Settings, State, EPDMergeResult::Spent, 20.).Contains(TEXT("Feeding")));
	TestEqual(TEXT("Half of recovery left"), PDMergeUI::CooldownFraction(Settings, State, 20.), 0.5f);
	TestEqual(TEXT("Recovery expires exactly"), PDMergeUI::CooldownFraction(Settings, State, 30.), 0.f);
	State.Ripe = Settings.Capacity;
	TestTrue(TEXT("Full gift restores the ordinary icon and keeps the sweep"),
		PDMergeUI::GiftIconMark(Settings, State) == PDMergeUI::EIconMark::Ordinary
		&& PDMergeUI::CooldownFraction(Settings, State, 20.) == 0.5f);
	TestFalse(TEXT("Between display samples there is no tooltip update"),
		PDMergeUI::IsGiftDescriptionSampleDue(20.05, 0.01f));
	TestTrue(TEXT("A display sample can refresh an open tooltip"),
		PDMergeUI::IsGiftDescriptionSampleDue(20.11, 0.02f));
	PDMergeUI::FMergePreview Preview;
	Preview.Settings = Settings;
	Preview.State.Paid = 10;
	Preview.Result = EPDMergeResult::Allowed;
	Preview.Consumes = 2;
	Preview.Living = 6;
	Preview.Wounded = 1;
	const FString Text = PDMergeUI::PreviewText(Preview);
	TestTrue(TEXT("Preview states the permanent cost and both survivors and wounds"),
		Text.Contains(TEXT("10/12 → 12/12")) && Text.Contains(TEXT("Consumes 2 of 6  ·  4 stay"))
		&& Text.Contains(TEXT("1 wounded")));
	const EPDMergeResult Refusals[]{EPDMergeResult::Unavailable, EPDMergeResult::WrongOwner, EPDMergeResult::WrongPair,
		EPDMergeResult::Busy, EPDMergeResult::Full, EPDMergeResult::Wounded, EPDMergeResult::NoRoom,
		EPDMergeResult::OutOfRange, EPDMergeResult::Growing, EPDMergeResult::Spent, EPDMergeResult::Cooling};
	TSet<FString> Labels;
	for (const EPDMergeResult Result : Refusals)
	{
		Preview.Result = Result;
		const FString Refusal = PDMergeUI::PreviewText(Preview);
		TestFalse(TEXT("Every refusal has a concise, distinct label"), Refusal.IsEmpty() || Labels.Contains(Refusal));
		TestFalse(TEXT("Refusal never promises a loss"), Refusal.Contains(TEXT("Consumes")));
		Labels.Add(Refusal);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeUIHandoffTest, "RTS.PDMerge.UI.ConfirmedRemovalAndSelectionRevision",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeUIHandoffTest::RunTest(const FString&)
{
	constexpr uint64 Issued = 5;
	TestFalse(TEXT("A pre-removal callback cannot hand off"), PDMergeUI::CanHandOff(Issued, Issued, false, 0, true));
	TestFalse(TEXT("Keep the remaining pack selected"), PDMergeUI::CanHandOff(Issued, Issued, true, 1, true));
	TestFalse(TEXT("A click during payment invalidates the order selection"),
		PDMergeUI::CanHandOff(Issued, Issued + 1, true, 0, true));
	TestFalse(TEXT("Host loss or control loss blocks handoff"),
		PDMergeUI::CanHandOff(Issued, Issued, true, 0, false));
	TestFalse(TEXT("A stale receipt cannot restore a previous selection"),
		PDMergeUI::IsSelectionCurrent(Issued, Issued + 1));
	TestTrue(TEXT("The final confirmed retirement hands off once"),
		PDMergeUI::CanHandOff(Issued, Issued, true, 0, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeUIQueueIdentityTest, "RTS.PDMerge.UI.QueueReplacementAndFinalRemoval",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeUIQueueIdentityTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Fixture world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Host = World->SpawnActor<AActor>();
	AActor* OtherHost = World->SpawnActor<AActor>();
	if (not TestNotNull(TEXT("Target"), Host) || not TestNotNull(TEXT("Other target"), OtherHost))
	{
		return false;
	}
	const TWeakObjectPtr<AActor> Target(Host);
	FQueueCommand Old;
	Old.CommandType = EAbilityID::IdPDMerge;
	Old.TargetActor = Host;
	Old.CustomType = 27;
	FQueueCommand New = Old;
	New.CustomType = 28;
	const TArray<FQueueCommand> Before{Old};
	const TArray<FQueueCommand> Waiting{Old, New};
	TArray<FQueueCommand> Replaced{New};
	TestEqual(TEXT("An appended receipt binds the newly issued offer to the same host"),
		PDMergeUI::FindAcceptedOffer(Before, Waiting, Target), New.CustomType);
	TestEqual(TEXT("Reissue after replacement also binds the new offer"),
		PDMergeUI::FindAcceptedOffer(Before, Replaced, Target), New.CustomType);
	TestFalse(TEXT("The old local receipt cannot survive replacement to the same actor"),
		PDMergeUI::HasLiveOffer(Replaced, Old.CustomType, Target));
	TestFalse(TEXT("An offer ID on another actor cannot match"),
		PDMergeUI::HasLiveOffer(Replaced, New.CustomType, TWeakObjectPtr<AActor>(OtherHost)));
	constexpr uint64 Issued = 13;
	TestFalse(TEXT("A waiting same-host order cannot take credit for the front retirement"),
		PDMergeUI::CaptureRetirementSelection(Waiting, New.CustomType, Target, Issued).IsSet());
	const TOptional<uint64> AtRemoval = PDMergeUI::CaptureRetirementSelection(Replaced, New.CustomType, Target, Issued);
	Replaced.Reset();
	TestFalse(TEXT("The finished entry is gone from the live queue"),
		PDMergeUI::HasLiveOffer(Replaced, New.CustomType, Target));
	if (TestTrue(TEXT("Pre-removal capture retained the offer's selection revision"), AtRemoval.IsSet()))
	{
		TestTrue(TEXT("Final confirmed removal still hands off after the queue is cleared"),
			PDMergeUI::CanHandOff(AtRemoval.GetValue(), Issued, true, 0, true));
		TestFalse(TEXT("A same-frame manual deselection invalidates that handoff"),
			PDMergeUI::CanHandOff(AtRemoval.GetValue(), Issued + 1, true, 0, true));
	}
	return true;
}

#endif
