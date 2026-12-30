#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSquads.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "Engine/DataTable.h"
#include "UObject/StrongObjectPtr.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeReplication.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"

namespace PDMergeOrders
{
	bool SyncGuestCardGrants(UCommandData& Data, bool bHasShownOriginal,
	                         bool bHasPermittedHostState, const FPDMergeSnapshot& HostState);
}

namespace PDMerge::Net::ReplicationTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	FString Hex(const TArray<uint8>& Bytes)
	{
		return BytesToHex(Bytes.GetData(), Bytes.Num());
	}

	FRTSNetWorldRecord Facet(const ERTSNetFacet Kind, const uint16 Version, TArray<uint8> Body)
	{
		FRTSNetWorldRecord Row;
		Row.Kind = ERTSNetWorldRecordKind::ObjectState;
		Row.Facet = uint8(Kind);
		Row.Address = FRTSNetAddress{99, ERTSNetAddressKind::Map}.Key();
		Row.Version = Version;
		Row.Body = MoveTemp(Body);
		return Row;
	}

	FPDMergeSettings ReplicationSettings()
	{
		FPDMergeSettings Out;
		Out.Shape = EPDGiftShape::Wire;
		Out.Capacity = 12;
		Out.TrialFraction = 0.5f;
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeLegacyRosterSnapshot, "RTS.PDMerge.Net.LegacyRosterSnapshot",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeLegacyRosterSnapshot::RunTest(const FString&)
{
	using namespace PDMerge::Net::ReplicationTests;
	FRTSNetHostRoster Roster;
	FRTSNetRosterSquadKey Key;
	Key.NetId = 42;
	const uint32 SquadId = Roster.AddSquad(Key, 2, 0.0);
	uint8 Slot = 0xff;
	TestTrue(TEXT("Ordinary squad gets a soldier without enabling Merge"),
		SquadId == 1 && Roster.TryAddSoldier(SquadId, TEXT("/Game/R.R_C"), 0.0, Slot) && Slot == 0
		&& Roster.GetLastMergeResetGeneration() == 0);
	TArray<uint8> Bytes;
	TestTrue(TEXT("Build ordinary roster"), Roster.BuildMessage(Bytes, 0.0));
	TestEqual(TEXT("Ordinary roster bytes"), Hex(Bytes), FString(TEXT("0301000B2F47616D652F522E525F43020101022A010000")));
	TestEqual(TEXT("Ordinary slot has no host Merge stamp"), Roster.GetMergeSlotGeneration({SquadId, Slot}), 0u);
	TestEqual(TEXT("Ordinary squad has no Merge row stamp"), Roster.GetMergeSquadGeneration(SquadId), 0u);
	TestEqual(TEXT("Ordinary rows don't open a Merge anchor"), Roster.GetLastMergeResetGeneration(), 0u);
	TestFalse(TEXT("Ordinary roster needs no periodic sends"), Roster.BuildMessage(Bytes, 1.0));
	FRTSNetHostWorldRecords Snapshot;
	Snapshot.AddObjectState(Facet(ERTSNetFacet(2), 0x1234, {7, 8}));
	TestTrue(TEXT("Build ordinary snapshot"), Snapshot.BuildMessage(Bytes));
	TestEqual(TEXT("Ordinary snapshot bytes"), Hex(Bytes), FString(TEXT("07058F03023412020708")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeNoReplicationWithoutPurple, "RTS.PDMerge.Net.NoMergeRecords",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeNoReplicationWithoutPurple::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Fixture world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Channel = World->SpawnActor<ARTSNetStateChannel>();
	if (not TestNotNull(TEXT("State channel fixture"), Channel))
	{
		return false;
	}
	FRTSNetHostWorldRecords Records;
	TArray<uint8> Bytes;
	FeedReplication(*Channel, Records, false);
	FeedReplication(*Channel, Records, true);
	ReconcileReplication(*Channel, true);
	ReconcileReplication(*Channel, false);
	TestTrue(TEXT("Untracked world does not prepare a Merge fog cut"), PrepareReplicationCut(*Channel, 1000));
	TestFalse(TEXT("Empty world produces no live or paused row"), Records.BuildMessage(Bytes));
	auto* Ordinary = World->SpawnActor<AActor>();
	if (not TestNotNull(TEXT("Ordinary actor"), Ordinary))
	{
		return false;
	}
	PDMerge::Publish(*Ordinary, FPDMergeSnapshot());
	FeedReplication(*Channel, Records, false);
	FeedReplication(*Channel, Records, true);
	ReconcileReplication(*Channel, true);
	ReconcileReplication(*Channel, false);
	TestTrue(TEXT("Untracked world does not prepare a Merge fog cut"), PrepareReplicationCut(*Channel, 1000));
	TestFalse(TEXT("An ordinary actor produces no live or paused row"), Records.BuildMessage(Bytes));
	TestTrue(TEXT("No header was emitted"), Bytes.IsEmpty());
	TestEqual(TEXT("No authority or replica cache was opened"), Private::CountReplicationForTest(*World), FIntVector::ZeroValue);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeConcealAndRevoke, "RTS.PDMerge.Net.ConcealAndRevoke",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeConcealAndRevoke::RunTest(const FString&)
{
	using namespace PDMerge;
	using namespace PDMerge::Net;
	FPDMergeSourceSnapshot Snapshot;
	Snapshot.ExecutionSerial = 0xabcdef;
	Snapshot.Phase = EPDMergePhase::Feeding;
	Snapshot.PhaseStartSeconds = 1.0;
	Snapshot.PhaseDueSeconds = 3.0;
	Snapshot.ClosedMembers = 2;
	FSourceView View;
	View.Header = {9, 15, 1500};
	View.ConnectionGeneration = 4;
	View.Host = {8, ERTSNetAddressKind::Pawn};
	View.HostEpoch = 5;
	View.Member = {1, 0};
	View.bSourceVisible = View.bHostVisible = View.bMemberVisible = View.bCanControlSource = true;
	FRosterGate Roster;
	Roster.SquadId = 1;
	Roster.Generation = 7;
	Roster.LastResetGeneration = 5;
	Roster.ConnectionGeneration = 4;
	Roster.GenerationBySlot[0] = 6;
	Roster.GenerationBySlot[1] = 7;
	Roster.OriginalMask = 3;
	FSourceState Controlled;
	TestTrue(TEXT("Controlling viewer sees eligible exact members"),
		ProjectSource(Snapshot, View, Roster, Controlled)
		&& ResolveOriginals(Controlled, 9, Roster, true).Get(0) == 3 && Controlled.ClosedMembers == 2);
	View.bCanControlSource = false;
	FSourceState Public;
	TestTrue(TEXT("Same gameplay revision redacts grant loss to the live tell"),
		ProjectSource(Snapshot, View, Roster, Public) && Public.Header.Revision == Controlled.Header.Revision
		&& Public.Phase == EPDMergePhase::Feeding && Public.EligibleMask == 0
		&& Public.EligibilityFence == 0 && Public.ClosedMembers == 0
		&& not ResolveOriginals(Controlled, 9, Roster, false).IsSet());
	Roster.Generation = 8;
	Roster.GenerationBySlot[0] = 8;
	TestFalse(TEXT("Same-class reuse cannot satisfy an earlier link"),
		CanResolveMember(Controlled, View.Host, 5, 9, Roster));
	TestEqual(TEXT("Replacement cannot inherit the original mask"), ResolveOriginals(Controlled, 9, Roster, true).Get(0), 2u);
	View.bMemberVisible = false;
	TestTrue(TEXT("Concealed member removes the public tell including all clocks"),
		ProjectSource(Snapshot, View, Roster, Public) && Public.Phase == EPDMergePhase::None
		&& Public.Host.Id == 0 && Public.MemberGeneration == 0 && Public.PhaseDueMs == 0);
	View.bSourceVisible = false;
	TestFalse(TEXT("Concealed source is withheld completely"), ProjectSource(Snapshot, View, Roster, Public));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeDeathRosterOrdering, "RTS.PDMerge.Net.DeathRosterOrdering",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeDeathRosterOrdering::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	using namespace PDMerge::Net::Private;
	using namespace PDMerge::Net::ReplicationTests;
	FRTSNetHostRoster Roster;
	FRTSNetClientSquads Guest;
	FRTSNetRosterSquadKey SquadKey;
	SquadKey.NetId = 12;
	const uint32 SquadId = Roster.AddSquad(SquadKey, 1, 0., true);
	const FString CrawlerClass(TEXT("/Game/TestCrawler.TestCrawler_C"));
	uint8 Slot = 0;
	for (int32 Index = 0; Index < FRTSNetSquadSlotId::MaxSlots; ++Index)
	{
		if (not TestTrue(TEXT("Fill before same-slot reuse"), Roster.TryAddSoldier(SquadId, CrawlerClass, 0., Slot)))
		{
			return false;
		}
	}
	const FRTSNetSquadSlotId Donor{SquadId, 0};
	TArray<uint8> Bytes;
	const auto Deliver = [&](const double Now)
	{
		return Roster.BuildMessage(Bytes, Now) && Guest.ReadRosterMessage(Bytes.GetData(), Bytes.Num());
	};
	Roster.RequestFullResend();
	if (not TestTrue(TEXT("Initial roster anchor"), Deliver(1.) && Guest.HasMergeRosterAnchor()))
	{
		return false;
	}
	const uint32 OldGeneration = LiveSlotGeneration(Guest, Donor);
	TestTrue(TEXT("Original donor visible"), OldGeneration != 0);

	const auto Catalog = ReplicationSettings();
	FHostState State;
	State.Header = {5, 12, 1500};
	State.ConnectionGeneration = 3;
	State.bPermanentHost = true;
	State.FeedStartMs = 1000;
	State.FeedDueMs = 2000;
	if (not TestTrue(TEXT("Encode old host"), WriteHost(State, Catalog, Bytes)))
	{
		return false;
	}
	const auto Old = Facet(ERTSNetFacet::PDMerge, 12, Bytes);
	FRTSNetHostWorldRecords Records;
	Records.AddObjectState(Old);
	TestFalse(TEXT("Budget holds old host"), Records.BuildMessage(Bytes, 8));
	const FRTSNetAddress Dying{Donor.ToUnitId().Value, ERTSNetAddressKind::Soldier};
	Records.ExpectDeath(Dying.Key());
	State.Header = {5, 13, 2500};
	State.FeedStartMs = 2400;
	State.FeedDueMs = 3400;
	if (not TestTrue(TEXT("Encode newer contact"), WriteHost(State, Catalog, Bytes)))
	{
		return false;
	}
	const auto New = Facet(ERTSNetFacet::PDMerge, 13, Bytes);
	Records.AddObjectState(New);
	Records.AddObjectState(Old);
	TestTrue(TEXT("Death still holds roster and only one host is owed"),
		Records.HasPendingSoldierDeaths() && Records.GetNumUnsent() == 2);
	TArray<FRTSNetWorldRecord> Rows;
	if (not TestTrue(TEXT("Newer host cannot take the old place ahead of DeathExpected"),
		Records.BuildMessage(Bytes) && FRTSNetWorldRecordWire::TryRead(Bytes.GetData(), Bytes.Num(), Rows)
		&& Rows.Num() == 2 && Rows[0].Kind == ERTSNetWorldRecordKind::DeathExpected && Rows[0].Address == Dying.Key()
		&& Rows[1].Kind == ERTSNetWorldRecordKind::ObjectState && Rows[1].Version == 13 && Rows[1].Body == New.Body
		&& not Records.HasPendingSoldierDeaths()))
	{
		return false;
	}

	// Hold both roster messages. Give the guest the newer host first even though the sender now orders the death first.
	Roster.RemoveSoldier(SquadId, 0, 2.);
	TArray<uint8> Removal;
	TArray<uint8> Reset;
	const double Reuse = 3. + FRTSNetRosterSlots::ReuseWaitSeconds;
	if (not TestTrue(TEXT("Hold removal and reuse the exact soldier address"),
		Roster.BuildMessage(Removal, 2.) && Roster.TryAddSoldier(SquadId, CrawlerClass, Reuse, Slot) && Slot == 0))
	{
		return false;
	}
	Roster.RequestFullResend();
	if (not TestTrue(TEXT("Hold reset with fresh incarnation of the slot"), Roster.BuildMessage(Reset, Reuse + 1.)))
	{
		return false;
	}
	FHostState Pending;
	if (not TestTrue(TEXT("Keep the new host across the delay"),
		ReadHost(Rows[1].Body, Catalog, Pending) && AcceptProjection(3, 5, Pending.Header.Revision, 3, 5, 12)))
	{
		return false;
	}
	FSourceState Link;
	Link.Header = {7, 14, 2500};
	Link.ConnectionGeneration = 3;
	Link.Phase = EPDMergePhase::Feeding;
	Link.PhaseStartMs = State.FeedStartMs;
	Link.PhaseDueMs = State.FeedDueMs;
	Link.Host = {99, ERTSNetAddressKind::Map};
	Link.HostEpoch = 5;
	Link.FeedingMember = Donor;
	Link.MemberGeneration = Roster.GetMergeSlotGeneration(Donor);
	TestTrue(TEXT("New contact has a fresh generation"), Link.MemberGeneration > OldGeneration);
	uint32 Applied = 12;
	const auto Ready = [&]()
	{
		FRosterGate Gate;
		Gate.SquadId = SquadId;
		Gate.ConnectionGeneration = 3;
		Gate.Generation = Guest.GetRosterGeneration();
		Gate.LastResetGeneration = Guest.GetMergeAnchorGeneration();
		Gate.GenerationBySlot[0] = LiveSlotGeneration(Guest, Donor);
		return MatchesFeedWindow(Link, Pending) && CanResolveMember(Link, Link.Host, 5, 7, Gate);
	};
	TestTrue(TEXT("A live old puppet cannot satisfy the new contact"), not TryAdvanceHost(Pending, 2500, Ready(), Applied) && Applied == 12);
	Guest.ExpectDeath(Rows[0].Address >> 2);
	TestEqual(TEXT("DeathExpected withdraws that donor before roster removal"), LiveSlotGeneration(Guest, Donor), 0u);
	TestTrue(TEXT("Death alone does not satisfy the replacement"), not TryAdvanceHost(Pending, 2600, Ready(), Applied) && Applied == 12);
	TestTrue(TEXT("Removal reaches guest"), Guest.ReadRosterMessage(Removal.GetData(), Removal.Num()));
	TestTrue(TEXT("Still waiting after removal"), not TryAdvanceHost(Pending, 2700, Ready(), Applied) && Applied == 12);
	TestTrue(TEXT("Repair reset reaches guest"), Guest.ReadRosterMessage(Reset.GetData(), Reset.Num()));
	TestTrue(TEXT("Same retained revision is now presentable with the new donor"),
		Pending.Header.Revision == 13 && Ready() && TryAdvanceHost(Pending, 2800, Ready(), Applied) && Applied == 13);
	TestFalse(TEXT("Old retry cannot regress the installed host"), NewerMergeFacet(Old, Rows[1]));
	TestFalse(TEXT("Same revision cannot install twice"), TryAdvanceHost(Pending, 2900, Ready(), Applied));
	Link.MemberGeneration = OldGeneration;
	TestFalse(TEXT("Old link cannot take over the replacement"), Ready());
	Pending.Header.Revision = 12;
	TestFalse(TEXT("Stale applied revision cannot regress the host"), TryAdvanceHost(Pending, 3100, true, Applied));
	Pending.Header.Revision = 14;
	TestTrue(TEXT("Expiry releases durable state without a dead donor"),
		Applied == 13 && TryAdvanceHost(Pending, 3400, false, Applied) && Applied == 14);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergePausedReplacementWire, "RTS.PDMerge.Net.PausedReadbackAndRetry",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergePausedReplacementWire::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	using namespace PDMerge::Net::ReplicationTests;
	const auto Catalog = ReplicationSettings();
	FHostState Host;
	Host.Header = {5, 12, 1500};
	Host.ConnectionGeneration = 3;
	Host.bPermanentHost = true;
	Host.bRoom = true;
	Host.Reserved = 3;
	FRTSNetHostWorldRecords Results;
	TArray<uint8> HostBytesAtCut;
	if (not TestTrue(TEXT("Encode a room-only cut"), WriteHost(Host, Catalog, HostBytesAtCut)))
	{
		return false;
	}
	Results.AddObjectState(Facet(ERTSNetFacet::PDMerge, 12, HostBytesAtCut));
	TArray<uint8> Bytes;
	TestFalse(TEXT("Budget refusal preserves the owed record"), Results.BuildMessage(Bytes, 8));
	Host.Header.Revision = 13;
	Host.bRoom = false;
	Host.Reserved = 0;
	WriteHost(Host, Catalog, HostBytesAtCut);
	Results.AddObjectState(Facet(ERTSNetFacet::PDMerge, 13, HostBytesAtCut));
	TestEqual(TEXT("Only the filtered replacement is owed"), Results.GetNumUnsent(), 1);
	TArray<FRTSNetWorldRecord> Rows;
	if (not TestTrue(TEXT("Retry reads the paused Results replacement"), Results.BuildMessage(Bytes)
		&& FRTSNetWorldRecordWire::TryRead(Bytes.GetData(), Bytes.Num(), Rows) && Rows.Num() == 1))
	{
		return false;
	}
	FHostState Installed;
	TArray<uint8> Readback;
	TestTrue(TEXT("Canonical Results readback comes from decoded state"),
		Rows[0].Version == 13 && ReadHost(Rows[0].Body, Catalog, Installed) && not Installed.bRoom
		&& WriteHost(Installed, Catalog, Readback) && Readback == HostBytesAtCut);
	TestFalse(TEXT("Reliable retry is not a newer projection"), AcceptProjection(3, 5, 13, 3, 5, 13));
	TArray<uint8> ClearBody;
	WriteClear({3, 5, 14}, ClearBody);
	const auto Clear = Facet(ERTSNetFacet::PDMerge, 14, ClearBody);
	TestTrue(TEXT("A clear supersedes the pending paid state"), NewerMergeFacet(Clear, Rows[0]));
	TestFalse(TEXT("A retry cannot displace a pending clear"), NewerMergeFacet(Rows[0], Clear));
	Host.ConnectionGeneration = 4;
	Host.Header.Revision = 1;
	WriteHost(Host, Catalog, HostBytesAtCut);
	const auto Returning = Facet(ERTSNetFacet::PDMerge, 1, HostBytesAtCut);
	TestTrue(TEXT("New connection supersedes a pending old clear"), NewerMergeFacet(Returning, Clear));
	TestFalse(TEXT("A stale clear cannot displace the return"), NewerMergeFacet(Clear, Returning));
	TestEqual(TEXT("Frozen cut maps the same remaining interval on a different game clock"), ProjectSeconds(2000, 1500, 20.0), 20.5);
	TestFalse(TEXT("Paused return does not play an in-window spring"), CanPlayTransient(true, true, 1490, 1500));
	TestFalse(TEXT("Revealing a host does not play a past cast"), CanPlayTransient(false, false, 1490, 1500));
	TestFalse(TEXT("Live replay outside the short cue window is suppressed"), CanPlayTransient(true, false, 1190, 1500));
	TestTrue(TEXT("A newly observed live cue can play once"), CanPlayTransient(true, false, 1490, 1500));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeStaleProjectionEpoch, "RTS.PDMerge.Net.StaleProjectionEpoch",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeStaleProjectionEpoch::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	TArray<uint8> Bytes;
	FClearState Tombstone;
	TestTrue(TEXT("Clear is a complete address-epoch tombstone without private fields"),
		WriteClear({3, 5, 14}, Bytes) && ReadClear(Bytes, Tombstone)
		&& Tombstone.ConnectionGeneration == 3 && Tombstone.Epoch == 5 && Tombstone.Revision == 14);
	TestFalse(TEXT("Pre-clear replacement cannot restore an older source or host"),
		AcceptProjection(3, 5, 13, 3, 5, Tombstone.Revision));
	TestFalse(TEXT("Old connection cannot enter a fresh paused return"), AcceptProjection(3, 5, 15, 4, 5, 0));
	TestFalse(TEXT("Previous owner cannot overwrite new ownership"), AcceptProjection(4, 5, 15, 4, 6, 0));
	TestTrue(TEXT("A new epoch can install a new baseline"), AcceptProjection(4, 6, 1, 4, 6, 0));
	Bytes.Add(0);
	TestFalse(TEXT("Clear with trailing bytes is malformed"), ReadClear(Bytes, Tombstone));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeReconcileCards, "RTS.PDMerge.Net.ReconcileCards",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeReconcileCards::RunTest(const FString&)
{
	using namespace PDMerge::Net::Private;
	const TStrongObjectPtr<UCommandData> Source(NewObject<UCommandData>());
	const TStrongObjectPtr<UCommandData> Host(NewObject<UCommandData>());
	const ACPPGameState* Tables = GetDefault<ACPPGameState>();
	Source->SetAbilities(Tables->GetSquadDataOfPlayer(1, ESquadSubtype::Squad_PD_Crawlers).Abilities);
	Host->SetAbilities(Tables->GetTankDataOfPlayer(1, ETankSubtype::Tank_PD_QuillWalker).Abilities);
	FGuestCardState SourceObservation;
	FGuestCardState HostObservation;
	FPDMergeSnapshot Paid;
	Paid.Paid = 12;
	Paid.Revision = 8;
	int32 SourceUpdates = 0;
	int32 HostUpdates = 0;
	const auto SourceFrame = [&](const TOptional<uint32> Visible, const uint32 Fence, const bool bBlocked)
	{
		const auto Permitted = bBlocked ? TOptional<uint32>() : Visible;
		if (SourceObservation.Update(FObjectKey(Source.Get()), Permitted, Permitted.IsSet() ? Fence : 0, false))
		{
			++SourceUpdates;
			PDMergeOrders::SyncGuestCardGrants(*Source, Permitted.Get(0u) != 0, false, {});
		}
		return Source->GetHasAbilityGrant(EAbilityID::IdPDMerge, FQueueCommand::DefaultCustomType);
	};
	const auto HostFrame = [&](const bool bPermitted, const bool bBlocked)
	{
		const bool bRoom = bPermitted && not bBlocked;
		if (HostObservation.Update(FObjectKey(Host.Get()), {}, 0, bRoom))
		{
			++HostUpdates;
			PDMergeOrders::SyncGuestCardGrants(*Host, false, bRoom, Paid);
		}
		return Host->GetHasAbilityGrant(EAbilityID::IdPDGift, PDMerge::Crawler);
	};

	TestFalse(TEXT("Return starts with a denied Crawler card"), SourceFrame(1u, 5, true));
	TestTrue(TEXT("Unblocking restores a bound visible original without a new row"), SourceFrame(1u, 5, false));
	TestTrue(TEXT("The unchanged frame retains Merge"), SourceFrame(1u, 5, false));
	TestEqual(TEXT("The unchanged frame skips the allocator"), SourceUpdates, 2);
	TestTrue(TEXT("A refreshed roster fence still validates its original"), SourceFrame(1u, 6, false));
	TestEqual(TEXT("A refreshed fence is observed once"), SourceUpdates, 3);
	TestFalse(TEXT("Hiding the last original withdraws the card"), SourceFrame(0u, 6, false));
	TestTrue(TEXT("Only a shown eligible original restores Merge"), SourceFrame(1u, 6, false));
	TestFalse(TEXT("An invalidated or cleared binding withdraws before refresh"), SourceFrame({}, 0, false));

	TestTrue(TEXT("The paid permitted host gets Gift"), HostFrame(true, false));
	TestFalse(TEXT("Control loss withdraws Gift with the same revision and donor"), HostFrame(false, false));
	TestTrue(TEXT("Control restoration grants Gift with the same revision and donor"), HostFrame(true, false));
	TestTrue(TEXT("A stable host frame does not refresh Gift"), HostFrame(true, false));
	TestEqual(TEXT("Exactly three host permission changes reached the allocator"), HostUpdates, 3);
	TestFalse(TEXT("Return blocks Gift before the new seat is ready"), HostFrame(true, true));
	TestTrue(TEXT("Unblocking restores a still-permitted paid host"), HostFrame(true, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeReconcileContact, "RTS.PDMerge.Net.ReconcileContact",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeReconcileContact::RunTest(const FString&)
{
	using namespace PDMerge;
	using namespace PDMerge::Net;
	using namespace PDMerge::Net::Private;
	FSourceState Source;
	Source.Phase = EPDMergePhase::Feeding;
	Source.PhaseStartMs = 1000;
	Source.PhaseDueMs = 2000;
	Source.HostEpoch = 5;
	Source.ConnectionGeneration = 3;
	FHostState Host;
	Host.Header = {5, 12, 1100};
	Host.ConnectionGeneration = 3;
	Host.FeedStartMs = 1000;
	Host.FeedDueMs = 2000;
	TestTrue(TEXT("The feed has matching host and source halves"), MatchesFeedWindow(Source, Host));
	++Source.PhaseDueMs;
	TestFalse(TEXT("A replacement half with another due time cannot bind"), MatchesFeedWindow(Source, Host));
	--Source.PhaseDueMs;
	++Source.ConnectionGeneration;
	TestFalse(TEXT("Identical times in another connection cannot bind"), MatchesFeedWindow(Source, Host));
	--Source.ConnectionGeneration;
	++Source.HostEpoch;
	TestFalse(TEXT("The same address after capture needs its new host epoch"), MatchesFeedWindow(Source, Host));

	const FGuestFeedKey First{320, 7, 42, 3};
	TestFalse(TEXT("A same-slot replacement is a different contact"), First == FGuestFeedKey{320, 7, 42, 4});
	TestFalse(TEXT("The same soldier under another source epoch is a different contact"), First == FGuestFeedKey{320, 8, 42, 3});
	FGuestWindow Window;
	Window.Bind(1000, 2000, 1250, 20.25, false);
	TestEqual(TEXT("The active contact's start is reconstructed once"), Window.Start, 20.0);
	TestEqual(TEXT("The active contact has its remaining interval"), Window.Due, 21.0);
	Window.Bind(1000, 2000, 1400, 20.5, false);
	TestEqual(TEXT("A later live revision with new clock samples keeps the start"), Window.Start, 20.0);
	TestEqual(TEXT("Both views can use the same local due time"), Window.Due, 21.0);
	Window.Bind(1000, 2000, 1500, 30.0, true);
	TestEqual(TEXT("A returned contact is silently rebased to its remaining interval"), Window.Due, 30.5);
	TestEqual(TEXT("A repeated cast start or feed start in the resumed clock is stable"), Window.Start, 29.5);
	TestEqual(TEXT("A reused actor can rebase without presenting a stale Core revision"), PresentationRevision(2, 12, true), 13u);
	TestEqual(TEXT("The same wire revision binds a late donor without a new Core revision"), PresentationRevision(2, 13, false), 13u);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeReconcileCues, "RTS.PDMerge.Net.ReconcileCues",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeReconcileCues::RunTest(const FString&)
{
	using namespace PDMerge;
	using namespace PDMerge::Net;
	using namespace PDMerge::Net::Private;
	FHostState Host;
	Host.FeedStartMs = 1000;
	Host.FeedDueMs = 2200;
	Host.Shape = EPDGiftShape::Wire;
	Host.CastSerial = 16;
	Host.CastStartMs = 1000;
	Host.CastEndMs = 7000;
	FGuestCueHistory History;
	TestTrue(TEXT("A fresh live cast or contact can animate"), History.Observe(Host, 1100, true, false, true).bAnimate);
	TestFalse(TEXT("Another live revision at the same timestamps cannot restart it"), History.Observe(Host, 1110, true, false, true).bAnimate);
	Host.SpringSerial = 16;
	Host.SpringMs = 1120;
	TestTrue(TEXT("A spring on the previously shown live cast plays once"), History.Observe(Host, 1130, true, false, true).bSpring);
	TestFalse(TEXT("Retried spring bytes cannot play again"), History.Observe(Host, 1135, true, false, true).bSpring);
	FHostState Obscured = Host;
	Obscured.FeedStartMs = Obscured.FeedDueMs = Obscured.CastSerial = Obscured.SpringSerial = 0;
	Obscured.Shape = EPDGiftShape::None;
	History.Observe(Obscured, 1137, false, true, false);
	const auto SameWindow = History.Observe(Host, 1138, true, false, true);
	TestFalse(TEXT("Withholding contact while the host remained visible cannot restart it"), SameWindow.bAnimate || SameWindow.bSpring);

	FGuestCueHistory Hidden;
	Hidden.Observe(Host, 1130, false, false, false);
	const auto Revealed = Hidden.Observe(Host, 1140, true, false, true);
	TestFalse(TEXT("Rebinding a concealed donor does not replay the lunge or trigger"), Revealed.bAnimate || Revealed.bSpring);
	FGuestCueHistory Returned;
	Returned.Observe(Host, 1130, true, true, true);
	const auto Released = Returned.Observe(Host, 1140, true, false, true);
	TestFalse(TEXT("Unblocking an armed or feeding return does not replay either cue"), Released.bAnimate || Released.bSpring);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeCastExpirySample, "RTS.PDMerge.Net.CastExpirySample",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeCastExpirySample::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	using namespace PDMerge::Net::Private;
	FHostState Sample;
	Sample.Shape = EPDGiftShape::Fan;
	Sample.CastSerial = 1;
	Sample.Header.StampMs = Sample.CastStartMs = 20000;
	Sample.CastEndMs = 20400;
	FGuestCueHistory Visible;
	FGuestCueHistory Hidden;
	FGuestCueHistory Baseline;
	Visible.Observe(Sample, 20020, true, false, false);
	Hidden.Observe(Sample, 20020, true, false, false);
	Baseline.Observe(Sample, 20020, true, false, false);
	FHostState Clear;
	Clear.Header.StampMs = Sample.Header.StampMs;
	TestFalse(TEXT("Occlusion does not change the growth clock"), NeedsExpirySample(20000, 20400, 20399));
	TestFalse(TEXT("Concealment cannot trigger the impact"), Hidden.Observe(Clear, 20399, true, false, false).bAnimate);
	if (NeedsExpirySample(Clear.Header.StampMs, Sample.CastEndMs, 20400))
	{
		Clear.Header.StampMs = 20400;
	}
	TestTrue(TEXT("Natural clear plays the Fan impact"), Visible.Observe(Clear, 20419, true, false, false).bAnimate);
	TestFalse(TEXT("Retry stays quiet"), Visible.Observe(Clear, 20420, true, false, false).bAnimate);
	TestFalse(TEXT("Paused readback stays quiet"), Baseline.Observe(Clear, 20420, true, true, false).bAnimate);
	TestTrue(TEXT("Wire expiry between samples"), NeedsExpirySample(19273, 25873, 25874));
	TestFalse(TEXT("No second sample after EndCast"), NeedsExpirySample(25874, 25873, 25875));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergePaidClearWire, "RTS.PDMerge.Net.PaidClearWire",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergePaidClearWire::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	using namespace PDMerge::Net::ReplicationTests;
	const FClearState State{3, 5, 14};
	const FRTSOrderAddress Source{{99, ERTSNetAddressKind::Map}, 2, 5, 8};
	const FRTSOrderAddress Host{{80, ERTSNetAddressKind::Pawn}, 3, 9, 4};
	const FPaidRetirement Proof{27, Source, Host};

	TArray<uint8> Ordinary, Paid;
	if (not TestTrue(TEXT("Encode ordinary and terminal clear"), WriteClear(State, Ordinary) && WritePaidClear(State, Proof, Paid)))
	{
		return false;
	}
	TestEqual(TEXT("The ordinary fog clear stays byte-identical"), Hex(Ordinary), FString(TEXT("0103000000050000000E000000")));
	TestEqual(TEXT("Terminal golden uses the same prefix and both original order identities"), Hex(Paid),
		FString(TEXT("0103000000050000000E0000001B0000008F010000000000000200000005000000080000004001000000000000030000000900000004000000")));

	FClearState Fence;
	FPaidRetirement Parsed;
	TArray<uint8> Canonical;
	TestTrue(TEXT("Canonical return readback preserves the complete proof bytes"),
		ReadPaidClear(Paid, Fence, Parsed) && Parsed.Request == 27 && Parsed.Source.Matches(Source) && Parsed.Host.Matches(Host)
		&& WritePaidClear(Fence, Parsed, Canonical) && Canonical == Paid);
	TestTrue(TEXT("Reliable source fence reads the terminal form"), ReadProjectionFence(Paid, false, Fence) && Fence.Revision == 14);
	TestFalse(TEXT("The host facet and plain fog clear reject the terminal form"),
		ReadProjectionFence(Paid, true, Fence) || ReadClear(Paid, Fence));
	TestFalse(TEXT("The ordinary fog clear has no final-payment notice"), ReadPaidClear(Ordinary, Fence, Parsed));

	const auto Terminal = Facet(ERTSNetFacet::PDMergeSource, 14, Paid);
	TestTrue(TEXT("The world envelope installs an exact terminal source"), ValidMergeFacet(Terminal));
	auto WrongActor = Terminal;
	WrongActor.Address = Host.Address.Key();
	TestFalse(TEXT("The world envelope must name the admitted source"), ValidMergeFacet(WrongActor));
	auto WrongVersion = Terminal;
	++WrongVersion.Version;
	TestFalse(TEXT("The world envelope must name the full fence's low revision"), ValidMergeFacet(WrongVersion));
	for (const int32 Offset : {1, 5, 13, PaidClearBytes - 4})
	{
		auto Broken = Paid;
		FMemory::Memzero(Broken.GetData() + Offset, 4);
		TestFalse(TEXT("Reject a missing generation, source epoch, request or host capability"), ReadPaidClear(Broken, Fence, Parsed));
	}
	auto Broken = Paid;
	Broken.Add(0);
	TestFalse(TEXT("Reject a trailing byte"), ReadPaidClear(Broken, Fence, Parsed));
	Broken = Paid;
	Broken.Pop();
	TestFalse(TEXT("Reject a truncated host binding"), ReadPaidClear(Broken, Fence, Parsed));

	TArray<uint8> Repeated;
	WriteClear({3, 5, 15}, Repeated);
	const auto PendingFog = Facet(ERTSNetFacet::PDMergeSource, 15, Repeated);
	TestFalse(TEXT("Ordinary clear coalescing preserves a pending paid proof"), NewerMergeFacet(PendingFog, Terminal));
	TestFalse(TEXT("A duplicate terminal clear is not newer"), NewerMergeFacet(Terminal, Terminal));
	WriteClear({4, 5, 1}, Repeated);
	TestTrue(TEXT("New connection supersedes a pending old proof"),
		NewerMergeFacet(Facet(ERTSNetFacet::PDMergeSource, 1, Repeated), Terminal));

	FRTSNetHostWorldRecords Records;
	WriteClear({3, 5, 13}, Repeated);
	Records.AddObjectState(Facet(ERTSNetFacet::PDMergeSource, 13, Repeated));
	Records.AddObjectState(Terminal);
	TArray<uint8> Batch;
	TArray<FRTSNetWorldRecord> Rows;
	TestTrue(TEXT("The reliable queue coalesces the older record into the terminal form"),
		Records.GetNumUnsent() == 1 && Records.BuildMessage(Batch)
		&& FRTSNetWorldRecordWire::TryRead(Batch.GetData(), Batch.Num(), Rows)
		&& Rows.Num() == 1 && Rows[0].Body == Paid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergePaidRetirementPermission, "RTS.PDMerge.Net.PaidRetirementPermission",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergePaidRetirementPermission::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	const FRTSOrderAddress Source{{99, ERTSNetAddressKind::Map}, 2, 5, 8};
	const FRTSOrderAddress Host{{80, ERTSNetAddressKind::Pawn}, 3, 9, 4};
	const FClearState Fence{3, 5, 14};
	const FPaidRetirement Proof{27, Source, Host};
	const TStrongObjectPtr<UObject> Original(NewObject<UDataTable>());
	const TStrongObjectPtr<UObject> Replacement(NewObject<UDataTable>());
	const FPaidSourceBinding Entitled{Source, FObjectKey(Original.Get()), 2};
	const auto CanNotify = [&](const FPaidSourceBinding& Known, const FPaidSourceBinding* Current,
	                           const FRTSOrderAddress& CurrentHost, const uint32 LastRevision, const bool bEntitled,
	                           const bool bBaseline, const uint32 Connection = 3)
	{
		return CanNotifyPaidRetirement(Fence, Proof, Connection, Known, Current, CurrentHost, LastRevision, bEntitled, bBaseline);
	};

	const bool bProof = CanNotify(Entitled, nullptr, Host, 12, true, false);
	TestTrue(TEXT("A remembered entitlement verifies a terminal proof after the source actor is gone"), bProof);
	TestFalse(TEXT("Another pack paying the same host cannot complete this request"),
		CanNotify({{{100, ERTSNetAddressKind::Map}, 2, 5, 8}, Entitled.Identity, 2}, nullptr, Host, 12, true, false));
	const FPaidSourceBinding Reused{{Source.Address, 3, 6, 9}, FObjectKey(Replacement.Get()), 2};
	TestFalse(TEXT("The same address after source replacement cannot complete the old request"),
		CanNotify(Entitled, &Reused, Host, 12, true, false));
	const FPaidSourceBinding ConflictingActor{Source, FObjectKey(Replacement.Get()), 2};
	TestFalse(TEXT("A conflicting resolved actor is refused even with the same keys"),
		CanNotify(Entitled, &ConflictingActor, Host, 12, true, false));
	const FPaidSourceBinding Captured{{Source.Address, 2, 6, 9}, Entitled.Identity, 1};
	TestFalse(TEXT("An actual owner change is refused even at the same incarnation"),
		CanNotify(Entitled, &Captured, Host, 12, true, false));
	TestFalse(TEXT("An older host owner cannot receive the handoff"),
		CanNotify(Entitled, nullptr, {Host.Address, 3, 10, 4}, 12, true, false));
	TestFalse(TEXT("Even a host capability-only change does not match the admitted host"),
		CanNotify(Entitled, nullptr, {Host.Address, 3, 9, 5}, 12, true, false));
	TestFalse(TEXT("Late copy after the terminal revision cannot notify again"),
		CanNotify(Entitled, nullptr, Host, 14, true, false));
	TestFalse(TEXT("A live hidden source cannot notify"),
		CanNotify(Entitled, nullptr, Host, 12, CanKeepRetirementEntitlement(true, true, false), false));
	TestFalse(TEXT("Loss of control still blocks a proof after the source has disappeared"),
		CanNotify(Entitled, nullptr, Host, 12, CanKeepRetirementEntitlement(false, false, false), false));
	TestTrue(TEXT("A destroyed source need not be visible if the same seat still controls its owner"),
		CanNotify(Entitled, nullptr, Host, 12, CanKeepRetirementEntitlement(true, false, false), false));
	TestFalse(TEXT("Previous generation cannot notify on return"),
		CanNotify(Entitled, nullptr, Host, 12, true, false, 4));
	TestFalse(TEXT("Baseline cannot replay the notice"),
		CanNotify(Entitled, nullptr, Host, 12, true, true));
	TestTrue(TEXT("The valid clear can still withdraw its projection without selection rights"),
		AcceptProjection(Fence.ConnectionGeneration, Fence.Epoch, Fence.Revision, 3, Source.Ownership, 12));

	FRTSOrderIntent Intent;
	Intent.Type = ERTSPlayerCommandType::UnitOrder;
	Intent.Kind = ERTSUnitOrderKind::PDMerge;
	Intent.Sources.Add(Source);
	Intent.Target = Host;
	auto Offer = MakeShared<FRTSPDMergeOrderOffer>();
	Offer->SquadId = 12;
	Offer->Limit = 1;
	Offer->Members.Add({0, 7});
	Intent.PDMergeOffer = Offer;
	FRTSOrderReceipt Receipt;
	Receipt.Id = Proof.Request;
	Receipt.Accepted = 1;
	const bool bReceipt = PDMergeUI::IsGuestReceiptFor(Proof.Request, Intent, Intent, Receipt);
	const bool bMatchingProof = bProof && PDMergeUI::IsGuestRetirementFor(Intent, Proof.Source, Proof.Host);
	TestTrue(TEXT("The panel recognizes the authenticated request and exact order endpoints"), bReceipt && bMatchingProof);
	TestFalse(TEXT("Death and proof before receipt must wait"),
		PDMergeUI::CanApplyGuestHandoff(false, bMatchingProof, 7, 7, true, 0, true));
	TestFalse(TEXT("Receipt and proof before death must wait"),
		PDMergeUI::CanApplyGuestHandoff(bReceipt, bMatchingProof, 7, 7, false, 0, true));
	TestFalse(TEXT("Death and receipt without paid proof never select the recipient"),
		PDMergeUI::CanApplyGuestHandoff(bReceipt, false, 7, 7, true, 0, true));
	TestTrue(TEXT("The verified pair can select after receipt and removal in either order"),
		PDMergeUI::CanApplyGuestHandoff(bReceipt, bMatchingProof, 7, 7, true, 0, true));
	TestFalse(TEXT("A later selection still wins"),
		PDMergeUI::CanApplyGuestHandoff(bReceipt, bMatchingProof, 7, 8, true, 0, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergePaidRosterRevisions, "RTS.PDMerge.Net.PaidRosterRevisions",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergePaidRosterRevisions::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	const TStrongObjectPtr<UObject> Original(NewObject<UDataTable>());
	const FRTSOrderAddress Source{{99, ERTSNetAddressKind::Map}, 2, 40, 40};
	const FRTSOrderAddress Host{{80, ERTSNetAddressKind::Pawn}, 3, 9, 9};
	const FPaidRetirement Proof{27, Source, Host};
	FPaidSourceBinding Installed{Source, FObjectKey(Original.Get()), 2};
	FPaidSourceBinding Latest = Installed;
	uint32 LastRevision = 0;
	TArray<uint8> Bytes;
	for (uint8 Paid = 1; Paid <= 6; ++Paid)
	{
		// Each preceding debit changed the roster signature before this member commits.
		Latest.Address.Ownership = Latest.Address.Capability = Source.Ownership + Paid - 1;
		FSourceState State;
		State.Header = {Latest.Address.Ownership, uint32(80 + Paid), 1000u * Paid};
		State.ConnectionGeneration = 3;
		State.ClosedMembers = Paid - 1;
		State.EligibilitySquadId = 12;
		State.EligibilityFence = uint32(50 + Paid);
		State.EligibleMask = (1u << (7 - Paid)) - 1;
		FSourceState Read;
		TestTrue(TEXT("Same actor and owner can advance both resolver stamps"),
			SourceNotReplaced(Installed, &Latest) && SameRetirementSource(Proof.Source, Latest.Address));
		TestTrue(TEXT("Each paid step has its current projected epoch"),
			WriteSource(State, Bytes) && ReadSource(Bytes, Read) && Read.ClosedMembers == Paid - 1
			&& AcceptProjection(3, Read.Header.Epoch, Read.Header.Revision, 3, Latest.Address.Ownership, LastRevision));
		FClearState Unused;
		FPaidRetirement NoProof;
		TestFalse(TEXT("An ordinary partially paid source row is not a terminal clear"), ReadPaidClear(Bytes, Unused, NoProof));
		if (Paid < 6)
		{
			Installed = Latest;
			LastRevision = State.Header.Revision;
		}
	}
	FRTSOrderIntent StaleOrder;
	StaleOrder.Type = ERTSPlayerCommandType::UnitOrder;
	StaleOrder.Kind = ERTSUnitOrderKind::PDMerge;
	StaleOrder.Sources.Add(Source);
	StaleOrder.Target = Host;
	auto Offer = MakeShared<FRTSPDMergeOrderOffer>();
	Offer->SquadId = 12;
	Offer->Limit = 1;
	Offer->Members.Add({0, 7});
	StaleOrder.PDMergeOffer = Offer;
	TestTrue(TEXT("Admission still rejects the original order key under changed resolver stamps"),
		CheckAdmission(StaleOrder, {Latest.Address, 2, true, true, true}, {Host, 2, true, true, true}, {})
			== ERTSOrderReason::Stale);
	const FClearState Terminal{3, Latest.Address.Ownership, 87};
	FClearState Decoded;
	FPaidRetirement Accepted;
	if (not TestTrue(TEXT("Final clear keeps the newer fence and the original receipt keys in 57 bytes"),
		WritePaidClear(Terminal, Proof, Bytes) && Bytes.Num() == PaidClearBytes && ReadPaidClear(Bytes, Decoded, Accepted)
		&& Decoded.Epoch == Latest.Address.Ownership && Accepted.Source.Matches(Source) && Accepted.Host.Matches(Host)))
	{
		return false;
	}
	TestTrue(TEXT("The current resolver validates the latest fence even if the last positive row was coalesced"),
		CanNotifyPaidRetirement(Decoded, Accepted, 3, Installed, &Latest, Host, LastRevision, true, false));
	const FPaidSourceBinding Unresolved{Latest.Address, FObjectKey(), Latest.Owner};
	TestTrue(TEXT("A current resolver row can verify the fence after its source pointer expires"),
		CanNotifyPaidRetirement(Decoded, Accepted, 3, Installed, &Unresolved, Host, LastRevision, true, false));
	TestFalse(TEXT("An older conflicting resolver row cannot substitute for the latest observed source"),
		CanNotifyPaidRetirement(Decoded, Accepted, 3, Latest, &Installed, Host, LastRevision, true, false));
	TestFalse(TEXT("A live newer binding refuses a terminal with the earlier epoch"),
		CanNotifyPaidRetirement({3, Installed.Address.Ownership, 87}, Accepted, 3, Installed, &Latest, Host, LastRevision, true, false));
	TestFalse(TEXT("An unobserved final fence cannot select with the resolver already absent"),
		CanNotifyPaidRetirement(Decoded, Accepted, 3, Installed, nullptr, Host, LastRevision, true, false));
	TestTrue(TEXT("The latest previously entitled identity can support handoff after binding removal"),
		CanNotifyPaidRetirement(Decoded, Accepted, 3, Latest, nullptr, Host, LastRevision, true, false));
	TestFalse(TEXT("The remembered latest fence still refuses an earlier epoch after removal"),
		CanNotifyPaidRetirement({3, Installed.Address.Ownership, 87}, Accepted, 3, Latest, nullptr, Host, LastRevision, true, false));
	TestFalse(TEXT("A lost view cannot use the remembered binding after destruction"),
		CanNotifyPaidRetirement(Decoded, Accepted, 3, Latest, nullptr, Host, LastRevision, false, false));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeMapSourceOwner, "RTS.PDMerge.Net.MapSourceOwner",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeMapSourceOwner::RunTest(const FString&)
{
	using namespace PDMerge::Net::Private;
	FRTSNetHostRoster Host;
	FRTSNetRosterSquadKey Key;
	Key.bIsMapName = true;
	Key.MapName = TEXT("CrawlerMapPack");
	const uint32 Id = Host.AddSquad(Key, 2, 0.0, true);
	TArray<uint8> Bytes;
	FRTSNetClientSquads Guest;
	if (not TestTrue(TEXT("A real reliable map roster identity carries its owner"),
		Id && Host.BuildMessage(Bytes, 0.0) && Guest.ReadRosterMessage(Bytes.GetData(), Bytes.Num())))
	{
		return false;
	}
	TestTrue(TEXT("The first map row supplies both anchors without a reset"), Guest.GetMergeAnchorGeneration() == 1
		&& Host.GetLastMergeResetGeneration() == 1 && Host.GetStats().ResetRecords == 0);
	const auto* Row = Guest.GetRoster().FindSquad(Id);
	TestEqual(TEXT("An exact map mapping uses the reliable owner when the order layout omits it"),
		VerifiedSourceOwner(true, true, 2, INDEX_NONE, Row), 2);
	TestEqual(TEXT("A same-name actor outside the exact mapping cannot qualify"),
		VerifiedSourceOwner(true, false, 2, INDEX_NONE, Row), INDEX_NONE);
	TestEqual(TEXT("A locally live actor without a verified row cannot use an assumed owner"),
		VerifiedSourceOwner(true, true, 2, INDEX_NONE, nullptr), INDEX_NONE);
	TestEqual(TEXT("A conflicting order owner refuses the roster owner"),
		VerifiedSourceOwner(true, true, 2, 1, Row), INDEX_NONE);
	TestEqual(TEXT("A changed actor owner refuses the old roster owner"),
		VerifiedSourceOwner(true, true, 1, INDEX_NONE, Row), INDEX_NONE);
	TestEqual(TEXT("A pawn owner still requires its current order binding"),
		VerifiedSourceOwner(false, true, 2, INDEX_NONE, Row), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeQueueFairness, "RTS.PDMerge.Net.NoStarvationDuringDeaths",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeQueueFairness::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	using namespace PDMerge::Net::ReplicationTests;
	FRTSNetHostWorldRecords Records;
	TArray<uint8> Bytes;
	const auto Replace = [&Records, &Bytes](const uint16 Revision)
	{
		WriteClear({3, 5, Revision}, Bytes);
		Records.AddObjectState(Facet(ERTSNetFacet::PDMerge, Revision, Bytes));
	};
	Replace(1);
	for (uint16 Send = 0; Send < 3; ++Send)
	{
		const FRTSNetSquadSlotId Member{uint32(Send) + 1, 0};
		const FRTSNetAddress Dead{Member.ToUnitId().Value, ERTSNetAddressKind::Soldier};
		Records.ExpectDeath(Dead.Key());
		Replace(Send + 2);
		TArray<FRTSNetWorldRecord> Rows;
		if (not TestTrue(TEXT("Each send advances despite another death"),
			Records.BuildMessage(Bytes, Send ? 128 : 8) && FRTSNetWorldRecordWire::TryRead(Bytes.GetData(), Bytes.Num(), Rows)
			&& not Rows.IsEmpty()))
		{
			return false;
		}
		if (Send == 1)
		{
			TestTrue(TEXT("One deferral only, updated body precedes the second death"),
				Rows.Num() == 2 && Rows[0].Version == 3 && Rows[0].Generation == 0
				&& Rows[1].Kind == ERTSNetWorldRecordKind::DeathExpected);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeFinitePending, "RTS.PDMerge.Net.FinitePending",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeFinitePending::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	using namespace PDMerge::Net::Private;
	using namespace PDMerge::Net::ReplicationTests;
	FMergeWait Wait;
	TArray<uint8> Bytes;
	WriteClear({3, 5, 12}, Bytes);
	auto Pending = Facet(ERTSNetFacet::PDMerge, 12, Bytes);
	TestFalse(TEXT("Duplicate pending record cannot supersede the same revision"), NewerMergeFacet(Pending, Pending));
	for (uint16 Revision = 13; Revision < 19; ++Revision)
	{
		WriteClear({3, 5, Revision}, Bytes);
		const auto Next = Facet(ERTSNetFacet::PDMerge, Revision, Bytes);
		if (NewerMergeFacet(Next, Pending))
		{
			Pending = Next;
		}
	}
	TestEqual(TEXT("Replacement can advance the queued body"), Pending.Version, uint16(18));
	TestFalse(TEXT("Eight seconds before ReadyWorld consume no budget"), Wait.Miss(false, 1, 8.) || Wait.Elapsed != 0.);
	TestTrue(TEXT("ReadyWorld attempts the retained row"), Wait.Retry(true, false));
	TestFalse(TEXT("A six-second live hitch counts at most a tenth"), Wait.Miss(true, 2, 6.) || Wait.Elapsed > 0.1);
	TestTrue(TEXT("Hitch cannot expire a valid install"), Wait.Retry(false, false));
	int32 Warnings = 0;
	for (uint64 Frame = 3; Frame < 603; ++Frame)
	{
		Warnings += Wait.Miss(true, Frame, 0.01);
		Warnings += Wait.Miss(true, Frame, 0.01);
	}
	TestEqual(TEXT("Six seconds of normal misses log once"), Warnings, 1);
	TestFalse(TEXT("Dormant row does not retry each draw"), Wait.Retry(false, false));
	TestTrue(TEXT("A binding change or a return wakes the same revision"), Wait.Retry(false, true) && Wait.Retry(true, false));
	const auto Catalog = ReplicationSettings();
	FHostState Retained;
	Retained.Header = {5, 18, 1500};
	Retained.ConnectionGeneration = 3;
	Retained.bPermanentHost = true;
	TArray<uint8> Encoded;
	if (not TestTrue(TEXT("One valid durable host row"), WriteHost(Retained, Catalog, Encoded)))
	{
		return false;
	}
	for (const bool bPaused : {true, false})
	{
		FMergeWait Delay;
		for (uint64 Frame = 1; Frame <= (bPaused ? 800u : 600u); ++Frame)
		{
			Delay.Miss(not bPaused, Frame, .01);
		}
		FHostState Decoded;
		uint32 Presented = 17;
		TArray<uint8> Echo;
		TestTrue(bPaused ? TEXT("Eight seconds before ReadyWorld still installs and reads back")
			: TEXT("Six live seconds before binding still installs the retained version"),
			Delay.Sleeping() != bPaused && Delay.Retry(bPaused, not bPaused)
			&& ReadHost(Encoded, Catalog, Decoded) && TryAdvanceHost(Decoded, 1500, false, Presented)
			&& Presented == 18 && WriteHost(Decoded, Catalog, Echo) && Echo == Encoded);
	}
	FClearState Expected;
	TestTrue(TEXT("Read the matching record's complete fence"),
		ReadProjectionFence(Pending.Body, true, Expected) && MatchesCanonicalFence(Expected, 3, 5, 18));
	TestFalse(TEXT("Readback cannot use an old state with the same low version"),
		MatchesCanonicalFence(Expected, 3, 5, 18 + 65536));
	TestFalse(TEXT("Readback cannot substitute another ownership epoch"),
		MatchesCanonicalFence(Expected, 3, 6, 18));

	FHostState Host;
	Host.Header.Revision = 42;
	Host.FeedDueMs = 3000;
	uint32 Applied = 41;
	TestFalse(TEXT("A ready-looking replacement cannot present room while its new donor is missing"),
		TryAdvanceHost(Host, 2000, false, Applied) || HasPresentedHost(true, Applied, Host.Header.Revision));
	TestTrue(TEXT("Binding the current donor makes the new revision eligible for room"),
		TryAdvanceHost(Host, 2000, true, Applied) && HasPresentedHost(true, Applied, Host.Header.Revision));
	TestFalse(TEXT("Hiding the presented host removes that room gate"),
		HasPresentedHost(false, Applied, Host.Header.Revision));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeVerifiedReveal, "RTS.PDMerge.Net.VerifiedReveal",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeVerifiedReveal::RunTest(const FString&)
{
	using namespace PDMerge;
	using namespace PDMerge::Net;
	using namespace PDMerge::Net::Private;
	TestFalse(TEXT("A late hidden frame suppresses the current accepted revision"), CanPresentFacet(false, true, false, false, false));
	TestFalse(TEXT("A nominally visible but unverified return does not lift occlusion"), CanPresentFacet(false, true, true, true, false));
	TestFalse(TEXT("An old binding cannot resume in the current picture"), CanPresentFacet(false, false, true, true, true));
	TestFalse(TEXT("An explicitly withdrawn revision stays dead"), CanPresentFacet(true, true, true, true, true));
	TestTrue(TEXT("A verified reveal can present the same still-current revision"), CanPresentFacet(false, true, true, true, true));

	FHostState Host;
	Host.FeedStartMs = 1000;
	Host.FeedDueMs = 2200;
	Host.Shape = EPDGiftShape::Wire;
	Host.CastSerial = 16;
	Host.CastStartMs = 1000;
	Host.CastEndMs = 7000;
	FGuestCueHistory History;
	History.Observe(Host, 1100, true, false, true);
	Host.SpringSerial = 16;
	Host.SpringMs = 1120;
	const auto Reveal = History.Observe(Host, 1130, false, true, true);
	TestFalse(TEXT("Re-presenting the cached feed or cast on reveal cannot play a cue"), Reveal.bAnimate || Reveal.bSpring);
	const auto Stable = History.Observe(Host, 1140, true, false, true);
	TestFalse(TEXT("The revealed row cannot replay a trigger on the following draw"), Stable.bAnimate || Stable.bSpring);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeWorldCleanup, "RTS.PDMerge.Net.WorldCleanup",
	PDMerge::Net::ReplicationTests::Flags)

bool FPDMergeWorldCleanup::RunTest(const FString&)
{
	using namespace PDMerge::Net;
	using namespace PDMerge::Net::Private;
	UWorld* First = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	UWorld* Second = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	ON_SCOPE_EXIT
	{
		if (First)
		{
			CleanupReplication(*First);
			First->DestroyWorld(false);
		}
		if (Second)
		{
			CleanupReplication(*Second);
			Second->DestroyWorld(false);
		}
	};
	if (not TestTrue(TEXT("Two fixture worlds"), First && Second))
	{
		return false;
	}
	auto* Old = First->SpawnActor<ARTSNetStateChannel>();
	auto* Current = First->SpawnActor<ARTSNetStateChannel>();
	auto* Other = Second->SpawnActor<ARTSNetStateChannel>();
	if (not TestTrue(TEXT("Independent channels"), Old && Current && Other))
	{
		return false;
	}
	SeedReplicationForTest(*Old);
	SeedReplicationForTest(*Current);
	SeedReplicationForTest(*Other);
	Old->Destroy();
	TestEqual(TEXT("Both cached channels still belong to the first world"), CountReplicationForTest(*First), FIntVector(1, 2, 2));
	CleanupReplication(*First);
	TestEqual(TEXT("Cleanup removes authority and guest data including the departed channel"), CountReplicationForTest(*First), FIntVector::ZeroValue);
	TestEqual(TEXT("Cleanup preserves both caches in the other world"), CountReplicationForTest(*Second), FIntVector(1, 1, 1));
	return true;
}
#endif
