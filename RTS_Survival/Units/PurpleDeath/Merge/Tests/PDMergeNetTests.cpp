#include "Misc/AutomationTest.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeReplication.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSquads.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace PDMerge::Net::Tests
{
	using K = ERTSUnitOrderKind;
	using R = ERTSOrderReason;
	using C = FRTSOrderCodec;
	using A = EAbilityID;

	FRTSOrderAddress Key(const uint64 Id)
	{
		return {{Id, ERTSNetAddressKind::Pawn}, 1, 1, 1};
	}

	FRTSOrderIntent Order(const K Kind)
	{
		FRTSOrderIntent Intent;
		Intent.Type = ERTSPlayerCommandType::UnitOrder;
		Intent.Kind = Kind;
		Intent.Sources.Add(Key(2));
		return Intent;
	}

	FPDMergeSettings WireSettings()
	{
		FPDMergeSettings Settings;
		Settings.Capacity = 12;
		Settings.TrialFraction = 0.5f;
		Settings.Shape = EPDGiftShape::Wire;
		return Settings;
	}

	FHostState Armed()
	{
		FHostState State;
		State.Header = {7, 9, 1000};
		State.Pick = Crawler;
		State.Paid = 6;
		State.RipeMilliPoints = 6000;
		State.bTrialSpent = true;
		State.bPermanentHost = true;
		State.ReadyMs = 5000;
		State.FeedStartMs = 900;
		State.FeedDueMs = 1400;
		State.Shape = EPDGiftShape::Wire;
		State.CastSerial = 1;
		State.CastStartMs = 950;
		State.CastEndMs = 7000;
		State.Origin = FVector(-1, 2, 3);
		State.Aim = FVector(4, 5, 6);
		State.ConnectionGeneration = 4;
		State.bRoom = true;
		State.Reserved = 2;
		return State;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftGroundFog, "RTS.PDMerge.Net.GiftGroundFog",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeGiftGroundFog::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	for (const EPDGiftShape Shape : {EPDGiftShape::Fan, EPDGiftShape::Wire})
	{
		auto Catalog = PDMerge::Net::Tests::WireSettings();
		Catalog.Shape = Shape;
		FHostState CastState = PDMerge::Net::Tests::Armed();
		CastState.Shape = Shape;
		TArray<uint8> ClearView;
		TestTrue(TEXT("Live cast encodes"), WriteHost(CastState, Catalog, ClearView));
		for (const bool bAlly : {false, true})
		{
			for (const bool bVisible : {false, true})
			{
				FHostState View = CastState;
				PDMerge::Net::Private::FilterGiftForViewer(View, bAlly, bVisible);
				TArray<uint8> Bytes;
				FHostState Received;
				if (not TestTrue(TEXT("Per-viewer state round trip"), WriteHost(View, Catalog, Bytes)
					&& ReadHost(Bytes, Catalog, Received)))
				{
					return false;
				}
				if (bAlly || bVisible)
				{
					TestTrue(TEXT("Allied or visible placement is preserved"), Bytes == ClearView);
					continue;
				}
				TestTrue(TEXT("Enemy sees the graft but no hidden geometry or clocks"),
					Received.Paid == 6 && Received.Shape == EPDGiftShape::None && not Received.CastSerial
					&& not Received.CastStartMs && not Received.CastEndMs && not Received.ReadyMs
					&& Received.Origin.IsZero() && Received.Aim.IsZero());
				PDMerge::Net::Private::FGuestCueHistory History;
				History.Observe(CastState, 1000, true, false, false);
				TestFalse(TEXT("Losing ground visibility is not a fan release"),
					History.Observe(Received, 1010, true, false, false).bAnimate);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeNetLegacyOrders, "RTS.PDMerge.Net.LegacyOrders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeNetLegacyOrders::RunTest(const FString&)
{
	using namespace PDMerge::Net::Tests;
	const A LegacyAbilities[] =
	{
		A::IdNoAbility, A::IdStop, A::IdDigIn, A::IdReinforceSquad, A::IdFireRockets, A::IdCancelRocketFire,
		A::IdReturnToBase, A::IdExitCargo, A::IdDetachTow, A::IdActivateShield, A::IdBreakCover,
		A::IdEnterCoverAndHold, A::IdCancelThrowGrenade, A::IdCancelAimAbility, A::IdSwapTurret,
		A::IdApplyBehaviour, A::IdActivateMode, A::IdDisableMode, A::IdReturnCargo, A::IdSwitchWeapon,
		A::IdCrewRepair, A::IdHeal, A::IdResearchTechnology, A::IdConvertToVehicle, A::IdPickUpBridge, A::IdRetreat,
		A::IdAttackGround, A::IdReverseMove, A::IdPatrol, A::IdMarch, A::IdGrapple, A::IdThrowGrenade,
		A::IdAimAbility, A::IdAttachedWeapon, A::IdRotateTowards, A::IdAttack, A::IdRepair, A::IdHeal,
		A::IdHarvestResource, A::IdScavenge, A::IdPickupItem, A::IdCapture, A::IdEnterCargo,
		A::IdManAbandonedTeamWeapon, A::IdTowActor, A::IdReturnCargo, A::IdReturnToBase, A::IdFieldConstruction,
		A::IdCreateBuilding
	};
	const FString PointKinds(TEXT("0000000000000000000000000111111111100000000000011"));
	const FString TargetKinds(TEXT("0000000000000000000000000000000000011111111111100"));
	const FString SubtypeKinds(TEXT("0000000000001111110010100000000111000000000010010"));
	static_assert(UE_ARRAY_COUNT(LegacyAbilities) == 49);
	static_assert(uint8(K::CreateBuildingAtLocation) == 48 && uint8(K::PDMerge) == 49 && uint8(K::PDGift) == 50);
	for (int32 Ordinal = 1; Ordinal < int32(UE_ARRAY_COUNT(LegacyAbilities)); ++Ordinal)
	{
		auto Intent = Order(K(Ordinal));
		const bool bPoint = PointKinds[Ordinal] == TEXT('1');
		const bool bTarget = TargetKinds[Ordinal] == TEXT('1');
		const bool bSubtype = SubtypeKinds[Ordinal] == TEXT('1');
		const FString Label = FString::Printf(TEXT("legacy kind %d"), Ordinal);
		TestEqual(Label + TEXT(" ability"), uint8(C::Ability(Intent.Kind)), uint8(LegacyAbilities[Ordinal]));
		TestEqual(Label + TEXT(" point"), C::HasPoint(Intent), bPoint);
		TestEqual(Label + TEXT(" target"), C::ActorTarget(Intent.Kind), bTarget);
		TestEqual(Label + TEXT(" subtype"), C::HasSubtype(Intent.Kind), bSubtype);
		Intent.Subtype = bSubtype ? 1 : 0;
		if (bTarget)
		{
			Intent.Target = Key(3);
		}
		TArray<uint8> Bytes;
		FRTSOrderIntent Read;
		TestTrue(Label + TEXT(" encoded"), C::Encode(Intent, Bytes));
		FRTSStartWire Expected;
		Expected.Put(2, 1); // UnitOrder.
		Expected.Put(Ordinal, 1);
		Expected.Put(0, 2);
		Expected.Put(uint8(LegacyAbilities[Ordinal]), 1);
		Expected.Put(Intent.Subtype, 1);
		Expected.Put(0, 2);
		Expected.Put(0, 2);
		Expected.Put(0);
		Expected.Put(1, 2);
		Expected.Put(0, 2);
		Expected.Put(8, 8);
		Expected.Put(1);
		Expected.Put(1);
		Expected.Put(1);
		if (bTarget)
		{
			Expected.Put(12, 8);
			Expected.Put(1);
			Expected.Put(1);
			Expected.Put(1);
		}
		if (bPoint)
		{
			Expected.Data.AddZeroed(14);
		}
		TestTrue(Label + TEXT(" exact legacy bytes"), Bytes == Expected.Data);
		TestTrue(Label + TEXT(" decoded"), C::Decode(Bytes, Read));
		TestFalse(Label + TEXT(" has no Merge payload"), Read.PDMergeOffer.IsValid());
	}
	auto Stop = Order(K::StopCommand);
	TArray<uint8> Bytes;
	if (not TestTrue(TEXT("Encode Stop golden vector"), C::Encode(Stop, Bytes)))
	{
		return false;
	}
	TestEqual(TEXT("Stop golden bytes"), BytesToHex(Bytes.GetData(), Bytes.Num()),
		FString(TEXT("0201000009000000000000000000010000000800000000000000010000000100000001000000")));
	for (const K Kind : {K::PDMerge, K::PDGift, K(255)})
	{
		Stop.Kind = Kind;
		auto Invalid = Bytes;
		Invalid[1] = uint8(Kind);
		Invalid[4] = uint8(C::Ability(Kind));
		FRTSOrderIntent Read;
		TestFalse(TEXT("Reject a legacy-shaped order claiming a Merge or future kind"), C::Encode(Stop, Bytes));
		TestFalse(TEXT("Reject the corresponding incoming malformed order"), C::Decode(Invalid, Read));
	}
	TestTrue(TEXT("Merge carries a target without a subtype or point"),
		C::ActorTarget(K::PDMerge) && not C::HasSubtype(K::PDMerge) && not C::HasPoint(Order(K::PDMerge)));
	TestTrue(TEXT("Gift carries a subtype and point without a target"),
		not C::ActorTarget(K::PDGift) && C::HasSubtype(K::PDGift) && C::HasPoint(Order(K::PDGift)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeNetConsent, "RTS.PDMerge.Net.Consent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeNetConsent::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	using namespace PDMerge::Net::Tests;
	const TArray<uint8> Vector{3, 0, 0, 0, 1, 2, 2, 8, 0, 0, 0, 31, 9, 0, 0, 0};
	FRTSPDMergeOrderOffer Offer;
	TestTrue(TEXT("Offer tail decodes"), ReadOffer(Vector, Offer));
	TArray<uint8> Encoded;
	TestTrue(TEXT("Offer tail encodes"), WriteOffer(Offer, Encoded));
	TestTrue(TEXT("Offer preserves consent order and exact bytes"), Encoded == Vector);

	for (int32 Length = 0; Length < Vector.Num(); ++Length)
	{
		TArray<uint8> Truncated = Vector;
		Truncated.SetNum(Length);
		TestFalse(TEXT("Reject every offer truncation"), ReadOffer(Truncated, Offer));
	}
	TArray<uint8> Invalid = Vector;
	Invalid.Add(0);
	TestFalse(TEXT("Reject trailing byte"), ReadOffer(Invalid, Offer));
	const struct { int32 Offset; uint8 Value; } Corruptions[] = {{4, 0}, {4, 3}, {5, 33}, {11, 2}, {11, 32}, {12, 0}};
	for (const auto& Change : Corruptions)
	{
		Invalid = Vector;
		Invalid[Change.Offset] = Change.Value;
		TestFalse(TEXT("Reject invalid ceiling, count, duplicate, slot or generation"), ReadOffer(Invalid, Offer));
	}
	if (not TestTrue(TEXT("Invalid reads leave the previous offer intact"), Offer.Members.Num() == 2))
	{
		return false;
	}
	TestEqual(TEXT("Previous generation retained"), Offer.Members[1].Generation, uint32(9));
	FRTSPDMergeOrderOffer FullOffer;
	FullOffer.SquadId = FRTSNetSquadSlotId::LargestSquadId;
	FullOffer.Limit = FRTSNetSquadSlotId::MaxSlots;
	for (uint8 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots; ++Slot)
	{
		FullOffer.Members.Add({Slot, MAX_uint32});
	}
	FRTSPDMergeOrderOffer MaxRead;
	TestTrue(TEXT("Full 32-slot offer fits the bound"), WriteOffer(FullOffer, Encoded)
		&& Encoded.Num() == MaxOfferBytes && ReadOffer(Encoded, MaxRead) && MaxRead.Members.Num() == 32);
	FullOffer.Members.Add({0, 1});
	TestFalse(TEXT("Reject writers over the slot bound"), WriteOffer(FullOffer, Encoded));

	auto Intent = Order(K::PDMerge);
	Intent.Flags = RTSPlayerCommandFlags::ResetQueue;
	Intent.Target = Key(3);
	Intent.PDMergeOffer = MakeShared<FRTSPDMergeOrderOffer>(Offer);
	FActorGate Source{Key(2), 1, true, true, true};
	FActorGate Target{Key(3), 1, true, true, true};
	FRosterGate Roster;
	Roster.SquadId = 3;
	Roster.ConnectionGeneration = 4;
	Roster.Generation = 10;
	Roster.OriginalMask = (1u << 2) | (1u << 31);
	Roster.GenerationBySlot[2] = 8;
	Roster.GenerationBySlot[31] = 9;
	FRTSPDMergeOrderOffer NewRoster = Offer;
	NewRoster.Limit = 2;
	NewRoster.Members = {{1, 2}, {31, 10}, {2, 8}};
	const auto Restricted = RestrictOffer(Offer, NewRoster);
	TestTrue(TEXT("Recheck keeps only an original identity; neither roster reuse nor a new member expands consent"),
		Restricted.Limit == 1 && Restricted.Members.Num() == 1 && Restricted.Members[0].Slot == 2);
	const auto Check = [&](const R Expected)
	{
		TestEqual(TEXT("Admission"), uint8(CheckAdmission(Intent, Source, Target, Roster)), uint8(Expected));
	};
	Check(R::None);
	Roster.GenerationBySlot[31] = 10;
	Check(R::Stale);
	Roster.OriginalMask = 1u << 2;
	auto ReplacementOffer = MakeShared<FRTSPDMergeOrderOffer>(Offer);
	ReplacementOffer->Members[1].Generation = 10;
	Intent.PDMergeOffer = ReplacementOffer;
	Check(R::Stale);
	Intent.PDMergeOffer = MakeShared<FRTSPDMergeOrderOffer>(Offer);
	Roster.OriginalMask |= 1u << 31;
	Roster.GenerationBySlot[31] = 9;
	++Target.Current.Incarnation;
	Check(R::Stale);
	Target.Current = Key(3);
	++Source.Current.Ownership;
	Check(R::Stale);
	Source.Current = Key(2);
	Target.Owner = 2;
	Check(R::Foreign);
	Target.Owner = 1;
	Source.bControlled = false;
	Check(R::Foreign);
	Source.bControlled = true;
	Target.bVisible = false;
	Check(R::Unavailable);
	Target.bVisible = true;
	Intent.Point.X = 1;
	Check(R::Invalid);
	Intent.Point.X = 0;
	Intent.Target = Key(2);
	Check(R::Invalid);

	Intent = Order(K::PDGift);
	Intent.Subtype = PDMerge::Crawler;
	Intent.Point = FVector(-1, 2, 3);
	Check(R::None);
	Intent.Target = Key(3);
	Check(R::Invalid);
	Intent.Target = {};
	Intent.Flags = RTSPlayerCommandFlags::ResetQueue;
	Check(R::Invalid);
	Intent.Flags = 0;
	Intent.Subtype = 5;
	Check(R::Invalid);
	Intent.Subtype = PDMerge::Crawler;
	Intent.Point.X = double(MAX_int32) + 1.0;
	Check(R::Invalid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeNetReplacement, "RTS.PDMerge.Net.Replacement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeNetReplacement::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	using namespace PDMerge::Net::Tests;
	const auto Settings = WireSettings();
	const FHostState State = Armed();
	TArray<uint8> Bytes;
	if (not TestTrue(TEXT("Armed state encodes"), WriteHost(State, Settings, Bytes)))
	{
		return false;
	}
	TestEqual(TEXT("Armed state golden bytes"), BytesToHex(Bytes.GetData(), Bytes.Num()), FString(TEXT(
		"030700000009000000E8030000040670170000078813000084030000780500000201000000B6030000581B0000FFFFFFFF02000000030000000400000005000000060000000400000002")));
	FHostState Read;
	TestTrue(TEXT("Decode armed field and spent trial"), ReadHost(Bytes, Settings, Read));
	TestTrue(TEXT("Trial, ready, feed and cast survive"), Read.bTrialSpent && Read.bPermanentHost && Read.ReadyMs == 5000
		&& Read.FeedDueMs == 1400 && Read.CastEndMs == 7000 && Read.RipeMilliPoints == 6000
		&& Read.ConnectionGeneration == 4 && Read.bRoom && Read.Reserved == 2);
	TArray<uint8> Invalid = Bytes;
	Invalid[19] = 8;
	TestFalse(TEXT("Unknown host flags"), ReadHost(Invalid, Settings, Read));
	Invalid = Bytes;
	Invalid[0] = 2;
	TestFalse(TEXT("Old host schema without permanence"), ReadHost(Invalid, Settings, Read));
	Invalid = Bytes;
	Invalid.Pop();
	TestFalse(TEXT("Short host state"), ReadHost(Invalid, Settings, Read));

	FHostReplacement Buffer;
	FHostState Baseline;
	Baseline.Header.Epoch = 7;
	Baseline.ConnectionGeneration = 4;
	Baseline.bPermanentHost = true;
	TestTrue(TEXT("A permanent empty host remains distinguishable"),
		WriteHost(Baseline, Settings, Bytes) && ReadHost(Bytes, Settings, Read) && Read.bPermanentHost && Read.Paid == 0);
	const FHostState RedactedHost = HostForViewer(State, false);
	TestTrue(TEXT("A visible host retains its cast when its intake is hidden"),
		WriteHost(RedactedHost, Settings, Bytes) && ReadHost(Bytes, Settings, Read)
		&& Read.FeedStartMs == 0 && Read.FeedDueMs == 0 && Read.CastSerial == State.CastSerial
		&& not Read.bRoom && Read.Reserved == 0);
	TestEqual(TEXT("Hidden intake does not change the authority value"), State.FeedDueMs, uint32(1400));
	FHostState Spring = State;
	Spring.SpringSerial = 1;
	Spring.SpringMs = 990;
	Spring.SpringPoint = FVector(7, 8, 9);
	TestTrue(TEXT("Spring extends only the Merge host body"),
		WriteHost(Spring, Settings, Bytes) && Bytes.Num() == HostBytes + SpringBytes
		&& ReadHost(Bytes, Settings, Read) && Read.SpringPoint == Spring.SpringPoint && Read.SpringSerial == 1);
	Bytes[HostBytes] = 0;
	TestFalse(TEXT("Reject a spring suffix without a serial"), ReadHost(Bytes, Settings, Read));
	FHostState OverReserved = State;
	OverReserved.Reserved = 7;
	TestFalse(TEXT("A private reservation cannot overfill the host"), WriteHost(OverReserved, Settings, Bytes));
	OverReserved.Reserved = 1;
	OverReserved.bRoom = false;
	TestFalse(TEXT("A public host cannot contain private room"), WriteHost(OverReserved, Settings, Bytes));
	TestTrue(TEXT("Initial empty baseline can carry revision zero"), Buffer.Stage(Baseline, Settings, 7));
	TestTrue(TEXT("Initial empty baseline applies"), Buffer.Consume(7, Read));
	TestTrue(TEXT("Stage before actor arrives"), Buffer.Stage(State, Settings, 7));
	TestFalse(TEXT("Wrong puppet epoch"), Buffer.Consume(8, Read));
	TestFalse(TEXT("Duplicate"), Buffer.Stage(State, Settings, 7));
	FHostState InvalidTrial = State;
	InvalidTrial.Header.Revision = 10;
	--InvalidTrial.RipeMilliPoints;
	TestFalse(TEXT("Reject a spent trial below the ripening threshold"), Buffer.Stage(InvalidTrial, Settings, 7));
	FHostState Empty;
	Empty.Header = {7, 10, 1001};
	Empty.ConnectionGeneration = 4;
	TestTrue(TEXT("Explicit empty host supersedes the armed state"), Buffer.Stage(Empty, Settings, 7));
	TestFalse(TEXT("Late older revision"), Buffer.Stage(State, Settings, 7));
	TestTrue(TEXT("Deliver only newest on bind"), Buffer.Consume(7, Read));
	TestTrue(TEXT("Replacement clears all active state"), Read.Paid == 0 && Read.ReadyMs == 0
		&& Read.Shape == EPDGiftShape::None && Read.FeedDueMs == 0 && not Read.bTrialSpent);
	TestFalse(TEXT("Never deliver a revision again"), Buffer.Consume(7, Read));
	Empty.Header.Revision = 11;
	Empty.RipeMilliPoints = 1;
	TestFalse(TEXT("Unpaid ripe rejected"), Buffer.Stage(Empty, Settings, 7));
	Empty.RipeMilliPoints = 0;
	Buffer.Tombstone();
	TestFalse(TEXT("Tombstone rejects further late state"), Buffer.Stage(Empty, Settings, 7));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeNetSourceProjection, "RTS.PDMerge.Net.SourceProjection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeNetSourceProjection::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	FSourceView View;
	View.Header = {7, 9, 1000};
	View.ConnectionGeneration = 4;
	View.Host = {3, ERTSNetAddressKind::Runtime};
	View.HostEpoch = 9;
	View.Member = {2, 2};
	View.bSourceVisible = View.bHostVisible = View.bMemberVisible = View.bCanControlSource = true;
	FRosterGate Roster;
	Roster.SquadId = 2;
	Roster.ConnectionGeneration = 4;
	Roster.Generation = 10;
	Roster.LastResetGeneration = 7;
	Roster.OriginalMask = (1u << 2) | (1u << 5); // Slot five is hidden; slot three is a shown free replacement.
	Roster.GenerationBySlot[2] = 8;
	Roster.GenerationBySlot[3] = 9;
	FPDMergeSourceSnapshot Snapshot;
	Snapshot.Phase = EPDMergePhase::Feeding;
	Snapshot.ExecutionSerial = 0xFEDCBA9876543210ull;
	Snapshot.PhaseStartSeconds = 0.9;
	Snapshot.PhaseDueSeconds = 1.4;
	Snapshot.ClosedMembers = 2;
	FSourceState Link;
	TArray<uint8> Bytes;
	if (not TestTrue(TEXT("Controller feeding projection encodes"),
		ProjectSource(Snapshot, View, Roster, Link) && WriteSource(Link, Bytes)))
	{
		return false;
	}
	TestEqual(TEXT("Controller feeding golden bytes"), BytesToHex(Bytes.GetData(), Bytes.Num()), FString(TEXT(
		"020700000009000000E803000004000000020484030000780500000E00000000000000090000004200000008000000020000000A00000004000000")));
	FSourceState Read;
	TestTrue(TEXT("Decode timed window and shown member"), ReadSource(Bytes, Read) && Read.MemberGeneration == 8
		&& Read.Phase == EPDMergePhase::Feeding && Read.PhaseStartMs == 900 && Read.PhaseDueMs == 1400);
	const auto Eligible = ResolveOriginals(Read, 7, Roster, true);
	TestTrue(TEXT("No hidden original or shown free replacement in the controlling mask"),
		Eligible.IsSet() && Eligible.GetValue() == (1u << 2));
	TestFalse(TEXT("Read-side control revocation suppresses the mask"), ResolveOriginals(Link, 7, Roster, false).IsSet());
	TestFalse(TEXT("A capture invalidates old eligibility"), ResolveOriginals(Link, 8, Roster, true).IsSet());

	TArray<uint8> Copy;
	FSourceState SameProjection;
	++Snapshot.ExecutionSerial;
	TestTrue(TEXT("Execution serial never enters bytes"),
		ProjectSource(Snapshot, View, Roster, SameProjection) && WriteSource(SameProjection, Copy) && Copy == Bytes);

	const struct { int32 Offset; uint8 Value; } Corruptions[] = {
		{0, 1}, {13, 0}, {17, 33}, {18, 5}, {19, 255}, {35, 0}, {39, 1}, {43, 0}, {47, 0}, {47, 3}, {51, 0}, {51, 7}
	};
	for (const auto& Change : Corruptions)
	{
		Copy = Bytes;
		Copy[Change.Offset] = Change.Value;
		TestFalse(TEXT("Refuse malformed source field"), ReadSource(Copy, Read));
	}
	Copy = Bytes;
	Copy.Pop();
	TestFalse(TEXT("Refuse truncated window"), ReadSource(Copy, Read));
	Copy = Bytes;
	Copy.Add(0);
	TestFalse(TEXT("Refuse trailing field"), ReadSource(Copy, Read));
	FSourceState Malformed = Link;
	Malformed.PhaseDueMs = Malformed.PhaseStartMs;
	TestFalse(TEXT("Writer refuses empty timed window"), WriteSource(Malformed, Copy));

	for (const EPDMergePhase Phase : {EPDMergePhase::Waiting, EPDMergePhase::Approaching, EPDMergePhase::Settling})
	{
		FPDMergeSourceSnapshot Step;
		Step.Phase = Phase;
		Step.ExecutionSerial = 1;
		if (Phase == EPDMergePhase::Settling)
		{
			Step.PhaseStartSeconds = 0.9;
			Step.PhaseDueSeconds = 1.2;
		}
		FSourceState Projected;
		TestTrue(TEXT("Intermediate phase has a link and only settling has a window"),
			ProjectSource(Step, View, Roster, Projected) && WriteSource(Projected, Copy) && ReadSource(Copy, Read)
			&& Read.Host.Key() == View.Host.Key() && Read.Phase == Phase && Read.MemberGeneration == 0
			&& Read.PhaseDueMs == (Phase == EPDMergePhase::Settling ? 1200u : 0u));
	}

	View.bCanControlSource = false;
	TestTrue(TEXT("Visible enemy can see the visible intake, with no private fields"),
		ProjectSource(Snapshot, View, Roster, Read) && Read.Host.Id == 3 && Read.ClosedMembers == 0
		&& Read.EligibilityFence == 0 && Read.EligibleMask == 0);
	FPDMergeSourceSnapshot PrivateApproach;
	PrivateApproach.ExecutionSerial = 1;
	PrivateApproach.Phase = EPDMergePhase::Approaching;
	TestTrue(TEXT("A visible enemy gets no waiting or movement intent"),
		ProjectSource(PrivateApproach, View, Roster, Read) && Read.Phase == EPDMergePhase::None && Read.Host.Id == 0);
	View.bHostVisible = false;
	FSourceState Redacted;
	TestTrue(TEXT("Hidden host clears the link and its complete timed phase"),
		ProjectSource(Snapshot, View, Roster, Redacted) && WriteSource(Redacted, Copy));
	TestEqual(TEXT("Redacted enemy golden bytes"), BytesToHex(Copy.GetData(), Copy.Num()), FString(TEXT(
		"020700000009000000E803000004000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000")));
	View.bHostVisible = true;
	View.bMemberVisible = false;
	TestTrue(TEXT("Hidden feeding body cannot leave a partial feeding tell"),
		ProjectSource(Snapshot, View, Roster, Read) && Read.Phase == EPDMergePhase::None && Read.PhaseDueMs == 0 && Read.Host.Id == 0);
	View.bSourceVisible = false;
	TestFalse(TEXT("Hidden source yields no body"), ProjectSource(Snapshot, View, Roster, Read));

	View.bSourceVisible = View.bCanControlSource = true;
	FPDMergeSourceSnapshot Idle;
	Idle.ClosedMembers = 2;
	TestTrue(TEXT("Idle pack retains closed count and private preview"),
		ProjectSource(Idle, View, Roster, Read) && WriteSource(Read, Copy));
	TestEqual(TEXT("Controller idle golden bytes"), BytesToHex(Copy.GetData(), Copy.Num()), FString(TEXT(
		"020700000009000000E803000004000000020000000000000000000000000000000000000000000000000000000000020000000A00000004000000")));
	Idle.ClosedMembers = 0;
	Roster.OriginalMask = 0;
	TestTrue(TEXT("Empty pack carries an explicit empty grant"), ProjectSource(Idle, View, Roster, Read)
		&& Read.ClosedMembers == 0 && Read.EligibilityFence != 0 && Read.EligibleMask == 0);

	TOptional<FSourceState> Current;
	TestTrue(TEXT("Accept fresh source replacement"), ReplaceSource(Link, 7, 4, Current));
	++Redacted.Header.Revision;
	TestTrue(TEXT("Accept visibility clearance"), ReplaceSource(Redacted, 7, 4, Current));
	TestFalse(TEXT("Delayed old record cannot restore a hidden link"), ReplaceSource(Link, 7, 4, Current));
	TestFalse(TEXT("Old connection cannot restore the link"), ReplaceSource(Link, 7, 5, Current));
	TestFalse(TEXT("Old host incarnation cannot resolve a member"), CanResolveMember(Link, View.Host, 10, 7, Roster));
	TestTrue(TEXT("The current shown member can bind"), CanResolveMember(Link, View.Host, 9, 7, Roster));
	TestFalse(TEXT("A captured source cannot restore its previous link"), CanResolveMember(Link, View.Host, 9, 8, Roster));
	Roster.Generation = 11;
	const auto StillOriginal = ResolveOriginals(Link, 7, Roster, true);
	TestTrue(TEXT("Unrelated later roster message preserves identical slot binding"),
		StillOriginal.IsSet() && StillOriginal.GetValue() == (1u << 2));
	Roster.GenerationBySlot[2] = 11;
	const auto ReusedMask = ResolveOriginals(Link, 7, Roster, true);
	TestTrue(TEXT("Same-class reuse cannot inherit the original mask"), ReusedMask.IsSet() && ReusedMask.GetValue() == 0);
	TestFalse(TEXT("Same-class reuse cannot restore an older feeding link"), CanResolveMember(Link, View.Host, 9, 7, Roster));
	Roster.LastResetGeneration = 11;
	TestFalse(TEXT("Old eligibility predates the reset"), ResolveOriginals(Link, 7, Roster, true).IsSet());
	Roster.LastResetGeneration = 0;
	Roster.GenerationBySlot[2] = 8;
	TestFalse(TEXT("A pending roster repair cannot resolve a link"), CanResolveMember(Link, View.Host, 9, 7, Roster));
	Roster.LastResetGeneration = 7;
	Roster.ConnectionGeneration = 5;
	TestFalse(TEXT("Reconnect rejects old eligibility even with reused roster numbers"),
		ResolveOriginals(Link, 7, Roster, true).IsSet());
	TestFalse(TEXT("Reconnect rejects old feeding link"), CanResolveMember(Link, View.Host, 9, 7, Roster));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeNetRosterGeneration, "RTS.PDMerge.Net.RosterGeneration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeNetRosterGeneration::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	using namespace PDMerge::Net::Tests;
	FRTSNetHostRoster Host;
	FRTSNetClientSquads Client;
	const FString Class(TEXT("/Game/TestCrawler.TestCrawler_C"));
	FRTSNetRosterSquadKey SquadKey;
	SquadKey.NetId = 12;
	const uint32 SquadId = Host.AddSquad(SquadKey, 1, 0.0, true);
	TArray<uint8> Bytes;
	const auto Deliver = [&](const double Now)
	{
		return Host.BuildMessage(Bytes, Now) && Client.ReadRosterMessage(Bytes.GetData(), Bytes.Num());
	};
	uint8 Slot = 0;
	for (int32 Index = 0; Index < FRTSNetSquadSlotId::MaxSlots; ++Index)
	{
		if (not TestTrue(TEXT("Fill before reuse"), Host.TryAddSoldier(SquadId, Class, 0.0, Slot)))
		{
			return false;
		}
	}
	const FRTSNetSquadSlotId Member{SquadId, 0};
	TestEqual(TEXT("An unsent Crawler row has no host anchor"), Host.GetLastMergeResetGeneration(), 0u);
	TestFalse(TEXT("A fresh guest has not received a roster"), Client.HasMergeRosterAnchor());
	if (not TestTrue(TEXT("First reliable roster reaches the guest"), Deliver(0.0)))
	{
		return false;
	}
	TestTrue(TEXT("The first reliable roster message anchors both sides without a reset"),
		Client.HasMergeRosterAnchor() && Client.GetRoster().GetStats().Resets == 0
		&& Host.GetStats().FullResends == 0 && Host.GetLastMergeResetGeneration() == Client.GetMergeAnchorGeneration()
		&& Host.GetMergeSquadGeneration(SquadId) == Client.GetRosterGeneration());
	const uint32 Original = Host.GetMergeSlotGeneration(Member);
	TestTrue(TEXT("Host-stamped generation equals the client's reliable reveal"),
		Original != 0 && Original == Client.GetMergeSlotGeneration(Member));

	FRTSPDMergeOrderOffer Offer;
	Offer.SquadId = SquadId;
	Offer.Limit = 1;
	Offer.Members.Add({0, Original});
	auto Intent = Order(K::PDMerge);
	Intent.Target = Key(3);
	Intent.PDMergeOffer = MakeShared<FRTSPDMergeOrderOffer>(Offer);
	const FActorGate Source{Key(2), 1, true, true, true};
	const FActorGate Target{Key(3), 1, true, true, true};
	FRosterGate Current;
	Current.SquadId = SquadId;
	Current.ConnectionGeneration = 4;
	Current.Generation = Host.GetGeneration();
	Current.LastResetGeneration = Client.GetMergeAnchorGeneration();
	Current.OriginalMask = 1;
	Current.GenerationBySlot[0] = Original;
	FSourceState Link;
	Link.Header = {7, 9, 1000};
	Link.ConnectionGeneration = 4;
	Link.Phase = EPDMergePhase::Feeding;
	Link.PhaseStartMs = 900;
	Link.PhaseDueMs = 1400;
	Link.Host = Target.Current.Address;
	Link.HostEpoch = 5;
	Link.FeedingMember = Member;
	Link.MemberGeneration = Original;
	TestTrue(TEXT("Original offer and link resolve"),
		CheckAdmission(Intent, Source, Target, Current) == R::None && CanResolveMember(Link, Link.Host, 5, 7, Current));

	Host.RemoveSoldier(SquadId, 0, 2.0);
	const double Reuse = 3.0 + FRTSNetRosterSlots::ReuseWaitSeconds;
	TestFalse(TEXT("Elapsed reuse delay cannot bypass the published removal"),
		Host.TryAddSoldier(SquadId, Class, Reuse, Slot));
	TestTrue(TEXT("Removal reaches the client"), Deliver(2.0));
	TestEqual(TEXT("Absent slot gives no generation"), Client.GetMergeSlotGeneration(Member), uint32(0));
	TestTrue(TEXT("Identical class reuses the actual slot"),
		Host.TryAddSoldier(SquadId, Class, Reuse, Slot) && Slot == 0);
	TestEqual(TEXT("Replacement cannot be offered before its roster record"), Host.GetMergeSlotGeneration(Member), uint32(0));
	TestTrue(TEXT("Replacement reaches the client"), Deliver(Reuse));
	const uint32 Replacement = Host.GetMergeSlotGeneration(Member);
	TestTrue(TEXT("Same-class reuse changes the agreed generation"),
		Replacement > Original && Replacement == Client.GetMergeSlotGeneration(Member));
	Current.GenerationBySlot[0] = Replacement;
	Current.Generation = Host.GetGeneration();
	Current.OriginalMask = 0;
	TestEqual(TEXT("Delayed old offer is stale"), uint8(CheckAdmission(Intent, Source, Target, Current)), uint8(R::Stale));
	TestFalse(TEXT("Delayed old link cannot bind the replacement"), CanResolveMember(Link, Link.Host, 5, 7, Current));
	auto Renewed = MakeShared<FRTSPDMergeOrderOffer>(Offer);
	Renewed->Members[0].Generation = Replacement;
	Intent.PDMergeOffer = Renewed;
	TestEqual(TEXT("A correct replacement generation alone gives no eligibility"),
		uint8(CheckAdmission(Intent, Source, Target, Current)), uint8(R::Stale));

	SquadKey.NetId = 13;
	const uint32 Ordinary = Host.AddSquad(SquadKey, 1, Reuse);
	uint8 OrdinarySlot = 0;
	TestTrue(TEXT("Ordinary squad still reaches the client without opt-in tracking"),
		Host.TryAddSoldier(Ordinary, Class, Reuse, OrdinarySlot) && Deliver(Reuse));
	TestEqual(TEXT("Ordinary squad has no allocated Merge generation"),
		Host.GetMergeSlotGeneration({Ordinary, OrdinarySlot}), uint32(0));
	TestEqual(TEXT("An unrelated reliable record does not change the Merge slot token"),
		Client.GetMergeSlotGeneration(Member), Replacement);
	TestEqual(TEXT("An unrelated roster record does not rewrite the eligibility fence"),
		Host.GetMergeSquadGeneration(SquadId), Replacement);

	Host.SetSoldierHidden(SquadId, 0, true);
	TestEqual(TEXT("Hidden slot fails immediately on host"), Host.GetMergeSlotGeneration(Member), uint32(0));
	TestTrue(TEXT("Hide reaches the client"), Deliver(Reuse + 1.0));
	TestEqual(TEXT("Hidden slot fails on client"), Client.GetMergeSlotGeneration(Member), uint32(0));
	Host.SetSoldierHidden(SquadId, 0, false);
	TestTrue(TEXT("Reveal reaches the client"), Deliver(Reuse + 2.0));
	const uint32 Revealed = Host.GetMergeSlotGeneration(Member);
	TestTrue(TEXT("Reveal reanchors a visible binding"), Revealed > Replacement && Revealed == Client.GetMergeSlotGeneration(Member));

	const TArray<uint8> InvalidMessage{0xff};
	TestFalse(TEXT("Malformed roster refuses"), Client.ReadRosterMessage(InvalidMessage.GetData(), InvalidMessage.Num()));
	TestEqual(TEXT("Repair pending fails closed"), Client.GetMergeSlotGeneration(Member), uint32(0));
	TestFalse(TEXT("Repair also revokes the grant for an empty pack"), Client.HasMergeRosterAnchor());
	Host.SetSoldierHidden(Ordinary, OrdinarySlot, true);
	TestTrue(TEXT("Another valid row can arrive before repair"), Deliver(Reuse + 3.0));
	TestEqual(TEXT("A valid delta cannot clear repair"), Client.GetMergeAnchorGeneration(), 0u);

	Host.RequestFullResend();
	TestEqual(TEXT("The host withdraws its anchor pending reset"), Host.GetLastMergeResetGeneration(), 0u);
	FRTSNetRosterWire::Begin(Bytes);
	if (not TestTrue(TEXT("Measure a budget that fits only the reset"),
		FRTSNetRosterWire::TryAppendReset(Bytes, Host.GetGeneration() + 1)))
	{
		return false;
	}
	const int32 ResetBudget = Bytes.Num();
	const double RepairTime = Reuse + 4.0;
	FRTSNetClientSquads Returning;
	if (not TestTrue(TEXT("A single reset record reaches both clients"),
		Host.BuildMessage(Bytes, RepairTime, ResetBudget)
		&& Client.ReadRosterMessage(Bytes.GetData(), Bytes.Num())
		&& Returning.ReadRosterMessage(Bytes.GetData(), Bytes.Num())))
	{
		return false;
	}
	const uint32 ResetGeneration = Host.GetGeneration();
	TestTrue(TEXT("The reset establishes the same lower bound on both receiving paths"),
		Host.GetLastMergeResetGeneration() == ResetGeneration && Client.GetMergeAnchorGeneration() == ResetGeneration
		&& Returning.GetMergeAnchorGeneration() == ResetGeneration && Returning.GetRosterGeneration() == ResetGeneration);
	TestEqual(TEXT("A split reset does not republish the previous squad fence"), Host.GetMergeSquadGeneration(SquadId), 0u);
	TestEqual(TEXT("Previous client slot is absent until its repair row"), Client.GetMergeSlotGeneration(Member), 0u);
	if (not TestTrue(TEXT("The following repair rows reach both clients"),
		Deliver(RepairTime) && Returning.ReadRosterMessage(Bytes.GetData(), Bytes.Num())))
	{
		return false;
	}
	const uint32 Repaired = Host.GetMergeSlotGeneration(Member);
	TestTrue(TEXT("Repair changes the existing body's token on both clients"),
		Repaired > Revealed && Repaired == Client.GetMergeSlotGeneration(Member)
		&& Repaired == Returning.GetMergeSlotGeneration(Member));
	Current.ConnectionGeneration = 5;
	Current.Generation = Returning.GetRosterGeneration();
	Current.LastResetGeneration = Returning.GetMergeAnchorGeneration();
	Current.GenerationBySlot[0] = Repaired;
	Current.OriginalMask = 1;
	Offer.Members[0].Generation = Revealed;
	Intent.PDMergeOffer = MakeShared<FRTSPDMergeOrderOffer>(Offer);
	TestEqual(TEXT("An offer dated before the repair cannot use the reinstalled slot"),
		uint8(CheckAdmission(Intent, Source, Target, Current)), uint8(R::Stale));
	Link.MemberGeneration = Repaired;
	TestFalse(TEXT("An old connection cannot use even the repaired slot generation"), CanResolveMember(Link, Link.Host, 5, 7, Current));
	Link.ConnectionGeneration = Current.ConnectionGeneration;
	TestFalse(TEXT("An old actor epoch cannot use even the repaired slot generation"), CanResolveMember(Link, Link.Host, 5, 8, Current));
	TestTrue(TEXT("The repaired slot resolves for the current connection and matching actor epoch"),
		CanResolveMember(Link, Link.Host, 5, 7, Current));
	return true;
}

#endif
