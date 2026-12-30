#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderExecutor.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeSession.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRules.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrderNet.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "UObject/StrongObjectPtr.h"

namespace PDMergeGuestGrantTests
{
	constexpr uint32 Connection = 9;
	constexpr uint64 ExecutionSerial = 41;
	constexpr uint8 GuestSeat = FRTSMatchSlots::Guest;
	constexpr uint8 HostSeat = FRTSMatchSlots::Host;

	struct FFixture
	{
		ASquadController* Source = nullptr;
		AActor* Host = nullptr;
		ASquadUnit* Original = nullptr;
		ASquadUnit* Surplus = nullptr;
		FRTSOrderResolver Resolver;
		FRTSOrderWork Work;

		bool Spawn(UWorld& World)
		{
			Source = World.SpawnActor<APDCrawlerSquad>();
			Host = World.SpawnActor<AActor>();
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Original = World.SpawnActor<ASquadUnit>(SpawnParams);
			Surplus = World.SpawnActor<ASquadUnit>(SpawnParams);
			if (not Source || not Host || not Original || not Surplus)
			{
				return false;
			}
			Work.Id = 73;
			Work.Intent.Type = ERTSPlayerCommandType::UnitOrder;
			Work.Intent.Kind = ERTSUnitOrderKind::PDMerge;
			Work.Intent.Sources.Add(Bind(*Source, 2));
			Work.Intent.Target = Bind(*Host, 3);
			return true;
		}

		FRTSPlayerCommand Resolved(const uint8 Driver) const
		{
			auto Grant = MakeShared<FPDMergeOrderGrant>();
			Grant->Source = Source;
			Grant->Host = Host;
			Grant->Owner = GuestSeat;
			Grant->Driver = Driver;
			auto Offer = MakeShared<FPDMergeOffer>();
			Offer->Grant = MoveTemp(Grant);
			Offer->Limit = 1;
			Offer->Members = {Original, Surplus};
			FRTSPlayerCommand Command;
			Command.MergeOffer = MoveTemp(Offer);
			return Command;
		}

		void RebuildBindings()
		{
			Resolver = FRTSOrderResolver();
			Bind(*Source, 12, 21);
			Bind(*Host, 13, 22);
		}

		bool AddSixOriginals(UWorld& World, FRTSOrderExecutor& Executor) const
		{
			auto Offer = MakeShared<FPDMergeOffer>(*Executor.Command.MergeOffer);
			constexpr int32 FullPack = 6;
			Offer->Limit = FullPack;
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			for (int32 Index = Offer->Members.Num(); Index < FullPack; ++Index)
			{
				auto* const Member = World.SpawnActor<ASquadUnit>(Params);
				if (not Member)
				{
					return false;
				}
				Offer->Members.Add(Member);
			}
			Executor.Command.MergeOffer = MoveTemp(Offer);
			return true;
		}

	private:
		FRTSOrderAddress Bind(AActor& Actor, const uint64 Address, const uint32 Incarnation = 11)
		{
			const FRTSOrderAddress Key{{Address, ERTSNetAddressKind::Pawn}, Incarnation, 13, 17};
			auto& Binding = Resolver.Bindings.FindOrAdd(Key.Address.Key());
			Binding.Key = Key;
			Binding.Actor = &Actor;
			Binding.Owner = GuestSeat;
			Resolver.Reverse.Add(&Actor, Key.Address.Key());
			return Key;
		}
	};

	/** @brief Drive the native pause and seat transitions without opening a connection. */
	struct FReturnFixture
	{
		FRTSResumeSession Session;
		FRTSMatchSlots Slots;

		bool Configure()
		{
			Session.Seat = MakeShared<FRTSReturnSeat>();
			Session.Seat->Reservation = FGuid(13, 17, 19, 23);
			Session.Host.Generation = Connection;
			return Slots.ConfigureSmoke(HostSeat, false) && Activate(HostSeat) && Activate(GuestSeat);
		}

		bool Freeze()
		{
			return Session.Host.Loss(Connection, RTSStart::Second)
				&& Slots.Binding(GuestSeat)->Suspend(Connection) && Session.Host.Boundary({});
		}

		bool AdmitReturn()
		{
			const int64 Now = 2 * RTSStart::Second;
			const bool bAdmitted = Session.Host.Challenge(Now) && Session.Host.Admit(Now);
			Session.bReturning = bAdmitted;
			return bAdmitted && Slots.Binding(GuestSeat)->Bind(Session.Host.Generation);
		}

		bool ReleaseReturn()
		{
			const int64 Now = 2 * RTSStart::Second;
			const int64 Release = 3 * RTSStart::Second;
			if (not Session.Host.Loaded(Now) || not Session.Host.Applied(Now) || not Session.Host.Acknowledged(Now, Release)
				|| not Session.Host.Decide(*Slots.Binding(GuestSeat), Release, false))
			{
				return false;
			}
			Session.bReturning = false;
			return true;
		}

		bool Delegate()
		{
			return Session.Host.Decide(*Slots.Binding(GuestSeat), 2 * RTSStart::Second, true);
		}

	private:
		bool Activate(const uint8 Seat)
		{
			auto* const Binding = Slots.Binding(Seat);
			return Binding && Binding->Bind(Connection) && Binding->Activate();
		}
	};

	/** @brief Keep the authority ledger and its game clock in the same fixture across the pause. */
	struct FReturnLedger
	{
		PDMerge::Core::FIntake Intake;
		FPDMergeSettings Settings;
		double Clock = 1.0;
		TArray<TStrongObjectPtr<UObject>> WarmupActors;

		FReturnLedger()
		{
			Settings.Capacity = 12;
			Settings.Weight = 1;
			Settings.MaxSources = 2;
			Settings.StepSeconds = 0.25;
			Settings.SettleSeconds = 0.25;
			Settings.FeedSeconds = 1.0;
			Settings.RipenSecondsPerPoint = 1.0;
		}

		bool PayWarmup()
		{
			const auto Add = [this]()
			{
				return FObjectKey(WarmupActors.Emplace_GetRef(NewObject<UDataTable>()).Get());
			};
			PDMerge::Core::FLease Lease{Add(), ExecutionSerial - 1, GuestSeat, {}};
			for (int32 Index = 0; Index < 6; ++Index)
			{
				Lease.Members.Add(Add());
			}
			if (not Intake.Reserve(Lease, Settings))
			{
				return false;
			}
			for (const FObjectKey Member : Lease.Members)
			{
				if (not Pay(Lease, Member))
				{
					return false;
				}
			}
			return true;
		}

		bool SampleUntil(const FObjectKey Member, const PDMerge::Core::EContact Expected)
		{
			const double Deadline = Clock + Settings.SettleSeconds + Settings.FeedSeconds + Settings.StepSeconds;
			while (Clock < Deadline)
			{
				Clock += Settings.StepSeconds;
				if (Intake.Contact(Member, true, true, false, Clock, Settings) == Expected)
				{
					return true;
				}
			}
			return false;
		}

		bool Pay(const PDMerge::Core::FLease& Lease, const FObjectKey Member)
		{
			return SampleUntil(Member, PDMerge::Core::EContact::Due)
				&& Intake.Commit(Lease.Source, Lease.Serial, Member, true, Clock, Settings);
		}
	};

	void CheckResumedLedger(FAutomationTestBase& Test, const FFixture& Fixture, FReturnLedger& Ledger,
		const PDMerge::Core::FLease& Lease, const FPDMergeOffer& Offer, const FPDMergeOrderDriver Driving,
		const FPDMergeSnapshot& Frozen)
	{
		auto& Intake = Ledger.Intake;
		const auto Thawed = Intake.Read(Ledger.Clock, Ledger.Settings);
		const auto Leases = Intake.CopyLeases();
		Test.TestTrue(TEXT("Return retained the three original bodies, order serial and game-time feed deadline"),
			Thawed.Paid == 9 && Thawed.FeedEndSeconds == Frozen.FeedEndSeconds && Thawed.FeedStartSeconds == Frozen.FeedStartSeconds
			&& Thawed.FeedingMember == Frozen.FeedingMember && Leases.Num() == 1 && Leases[0].Serial == ExecutionSerial
			&& Leases[0].Members.Num() == 3 && Leases[0].Members[0] == Lease.Members[3]
			&& Leases[0].Members[1] == Lease.Members[4] && Leases[0].Members[2] == Lease.Members[5]);
		FPDMergeSourceSnapshot State;
		Test.TestTrue(TEXT("Read the same live feeding phase"),
			Intake.ReadSource(Lease.Source, ExecutionSerial, GuestSeat, GuestSeat, Ledger.Settings, State));
		State.Host = Fixture.Host;
		Test.TestTrue(TEXT("The current original can pay but cannot publish its old receipt on the return connection"),
			PDMergeOrders::GuestGrantForPayment(Offer, State, *Fixture.Host, ExecutionSerial) == Offer.Grant
			&& not Offer.Grant->CanPublishGuestProof(Driving));
		for (int32 Index = 3; Index < Lease.Members.Num(); ++Index)
		{
			const FObjectKey Member = Lease.Members[Index];
			if (not Test.TestTrue(TEXT("Debit the next original exactly once on the pre-pause execution"), Ledger.Pay(Lease, Member)))
			{
				return;
			}
			if (Index == 3)
			{
				Test.TestEqual(TEXT("The interrupted body pays at its original game-time deadline"), Ledger.Clock, Frozen.FeedEndSeconds);
			}
			Test.TestFalse(TEXT("Redelivering a consumed body cannot debit it again"),
				Intake.Commit(Lease.Source, ExecutionSerial, Member, true, Ledger.Clock, Ledger.Settings));
		}
		Test.TestEqual(TEXT("Exactly three credits after return"), Intake.Read(Ledger.Clock, Ledger.Settings).Paid, 12);
		Test.TestFalse(TEXT("No lease remains after the twelfth payment"), Intake.HasLease(Lease.Source, ExecutionSerial));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGuestGrantRequest, "RTS.PDMerge.Orders.GuestRetirement.RequestAndExecution",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeGuestGrantRequest::RunTest(const FString&)
{
	using namespace PDMergeGuestGrantTests;
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	FFixture Fixture;
	if (not TestTrue(TEXT("Spawn grant fixture"), Fixture.Spawn(*World)))
	{
		return false;
	}
	const FRTSOrderWork& Work = Fixture.Work;
	FRTSOrderExecutor Guest{*World, Fixture.Resolver, Work.Intent, GuestSeat, GuestSeat, Fixture.Resolved(GuestSeat)};
	const auto UnstampedOffer = Guest.Command.MergeOffer;
	TestFalse(TEXT("A zero request cannot authenticate a guest grant"), PDMergeOrders::BindGuestMergeRequest(Guest, Connection, 0));
	if (not TestTrue(TEXT("Bind the executor's exact request"), PDMergeOrders::BindGuestMergeRequest(Guest, Connection, Work.Id)))
	{
		return false;
	}
	const auto& Offer = *Guest.Command.MergeOffer;
	TestTrue(TEXT("Only the resolved copy gets request, connection and both complete original addresses"),
		UnstampedOffer->Grant->Request == 0 && UnstampedOffer->Members == Offer.Members
		&& Offer.Grant->Request == Work.Id && Offer.Grant->Connection == Connection
		&& Offer.Grant->SourceAddress.Matches(Work.Intent.Sources[0]) && Offer.Grant->HostAddress.Matches(Work.Intent.Target));
	TestFalse(TEXT("A stamped offer cannot be issued again under a different request"),
		PDMergeOrders::BindGuestMergeRequest(Guest, Connection, Work.Id + 1));

	FPDMergeSourceSnapshot State;
	State.Host = Fixture.Host;
	State.ExecutionSerial = ExecutionSerial;
	State.Phase = EPDMergePhase::Feeding;
	State.FeedingMember = Fixture.Original;
	TestTrue(TEXT("The exact feeding member and execution retain the stamped grant"),
		PDMergeOrders::GuestGrantForPayment(Offer, State, *Fixture.Host, ExecutionSerial) == Offer.Grant);
	TestFalse(TEXT("A stale execution cannot use the grant"),
		PDMergeOrders::GuestGrantForPayment(Offer, State, *Fixture.Host, ExecutionSerial + 1).IsValid());
	FRTSOrderExecutor Local{*World, Fixture.Resolver, Work.Intent, GuestSeat, HostSeat, Fixture.Resolved(HostSeat)};
	TestFalse(TEXT("Host-local takeover cannot be stamped or produce guest proof"),
		PDMergeOrders::BindGuestMergeRequest(Local, Connection, Work.Id)
		|| PDMergeOrders::GuestGrantForPayment(*Local.Command.MergeOffer, State, *Fixture.Host, ExecutionSerial).IsValid());
	State.FeedingMember = Fixture.Surplus;
	TestFalse(TEXT("A body beyond the consented prefix cannot use the grant"),
		PDMergeOrders::GuestGrantForPayment(Offer, State, *Fixture.Host, ExecutionSerial).IsValid());
	TSharedPtr<const FPDMergeOrderGrant> Out = Offer.Grant;
	TestFalse(TEXT("No live queue execution also clears a previous output grant"),
		PDMerge::Net::CanContinueMerge(*Fixture.Source, *Fixture.Host, ExecutionSerial, Out) || Out.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGuestGrantSeat, "RTS.PDMerge.Orders.GuestRetirement.SeatAndBinding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeGuestGrantSeat::RunTest(const FString&)
{
	using namespace PDMergeGuestGrantTests;
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	FFixture Fixture;
	FRTSMatchSlots Slots;
	if (not TestTrue(TEXT("Create seat and actor fixtures"), Fixture.Spawn(*World) && Slots.ConfigureSmoke(HostSeat, false)))
	{
		return false;
	}
	FRTSSeatBinding* const GuestBinding = Slots.Binding(GuestSeat);
	if (not TestTrue(TEXT("Activate the guest's original seat"),
		GuestBinding && GuestBinding->Bind(Connection) && GuestBinding->Activate()))
	{
		return false;
	}
	const FRTSOrderWork& Work = Fixture.Work;
	FRTSOrderExecutor Executor{*World, Fixture.Resolver, Work.Intent, GuestSeat, GuestSeat, Fixture.Resolved(GuestSeat)};
	if (not TestTrue(TEXT("Stamp the admitted guest"), PDMergeOrders::BindGuestMergeRequest(Executor, Connection, Work.Id)))
	{
		return false;
	}
	const auto& Grant = *Executor.Command.MergeOffer->Grant;
	TestTrue(TEXT("The live guest keeps control"), Grant.AllowsCurrentGuest(Slots, Fixture.Resolver, Connection));
	auto& Source = Fixture.Resolver.Bindings.FindChecked(Grant.SourceAddress.Address.Key());
	auto& Host = Fixture.Resolver.Bindings.FindChecked(Grant.HostAddress.Address.Key());
	++Source.Key.Ownership;
	++Source.Key.Capability;
	TestTrue(TEXT("A roster revision preserves the consented source incarnation"),
		Grant.AllowsCurrentGuest(Slots, Fixture.Resolver, Connection));
	++Source.Key.Incarnation;
	TestFalse(TEXT("Source address reuse invalidates the grant"), Grant.AllowsCurrentGuest(Slots, Fixture.Resolver, Connection));
	--Source.Key.Incarnation;
	++Host.Key.Incarnation;
	TestFalse(TEXT("Host address reuse invalidates the grant"), Grant.AllowsCurrentGuest(Slots, Fixture.Resolver, Connection));
	--Host.Key.Incarnation;
	Host.Owner = HostSeat;
	TestFalse(TEXT("Changed host ownership invalidates the grant"), Grant.AllowsCurrentGuest(Slots, Fixture.Resolver, Connection));
	Host.Owner = GuestSeat;
	TestTrue(TEXT("Suspend the seat without changing either actor's owner"), GuestBinding->Suspend(Connection));
	TestFalse(TEXT("Lost control invalidates the grant in the same generation"), Grant.AllowsCurrentGuest(Slots, Fixture.Resolver, Connection));
	TestTrue(TEXT("The guest returns on a new seat generation"), GuestBinding->Bind(Connection + 1) && GuestBinding->Activate());
	TestFalse(TEXT("A new seat cannot use the old grant under the old match generation"),
		Grant.AllowsCurrentGuest(Slots, Fixture.Resolver, Connection));
	TestFalse(TEXT("A new match generation cannot use the old grant"),
		Grant.AllowsCurrentGuest(Slots, Fixture.Resolver, Connection + 1));
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGuestAuthenticatedReturn, "RTS.PDMerge.Orders.GuestRetirement.AuthenticatedReturn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeGuestAuthenticatedReturn::RunTest(const FString&)
{
	using namespace PDMergeGuestGrantTests;
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	FFixture Fixture;
	FReturnFixture Return;
	if (not TestTrue(TEXT("Create original bindings and reserved guest seat"), Fixture.Spawn(*World) && Return.Configure()))
	{
		return false;
	}
	FRTSOrderExecutor Executor{*World, Fixture.Resolver, Fixture.Work.Intent, GuestSeat, GuestSeat, Fixture.Resolved(GuestSeat)};
	if (not TestTrue(TEXT("Accept the original inbox request"), PDMergeOrders::BindGuestMergeRequest(
		Executor, Connection, Fixture.Work.Id, &Return.Session)))
	{
		return false;
	}
	const auto& Grant = *Executor.Command.MergeOffer->Grant;
	TestTrue(TEXT("The original connection can receive proof"), Grant.CanPublishGuestProof(
		Grant.AcceptedDriver(Return.Slots, Fixture.Resolver, Connection, &Return.Session, true)));
	TestEqual(TEXT("An active original seat without a link or resume may no longer pay"),
		Grant.AcceptedDriver(Return.Slots, Fixture.Resolver, Connection, nullptr, false).Seat, uint8(0));
	TestTrue(TEXT("The old guest loses control before the world freezes"), Return.Freeze());
	TestEqual(TEXT("No driver can step the accepted grant while paused"),
		Grant.AcceptedDriver(Return.Slots, Fixture.Resolver, Connection, &Return.Session, false).Seat, uint8(0));
	TestTrue(TEXT("Native return admits a replacement endpoint"), Return.AdmitReturn());
	Fixture.RebuildBindings();
	const uint32 Current = Return.Session.Host.Generation;
	TestEqual(TEXT("Admission alone grants no drive rights"),
		Grant.AcceptedDriver(Return.Slots, Fixture.Resolver, Current, &Return.Session, true).Seat, uint8(0));
	TestTrue(TEXT("Commit and release the bound seat"), Return.ReleaseReturn());
	const FPDMergeOrderDriver Driving = Grant.AcceptedDriver(Return.Slots, Fixture.Resolver, Current, &Return.Session, true);
	TestEqual(TEXT("The same reserved guest can drive its accepted offer after release"), Driving.Seat, GuestSeat);
	TestEqual(TEXT("Driving uses the authenticated replacement connection"), Driving.Connection, Current);
	TestFalse(TEXT("The replacement connection gets no receipt proof for the prior request"), Grant.CanPublishGuestProof(Driving));
	TestFalse(TEXT("Strict admission never reuses prior connection keys"),
		Grant.AllowsCurrentGuest(Return.Slots, Fixture.Resolver, Current));
	FRTSOrderExecutor Replay{*World, Fixture.Resolver, Fixture.Work.Intent, GuestSeat, GuestSeat, Fixture.Resolved(GuestSeat)};
	TestFalse(TEXT("Replayed work cannot be admitted under its previous connection"),
		PDMergeOrders::BindGuestMergeRequest(Replay, Connection, Fixture.Work.Id, &Return.Session));
	TestTrue(TEXT("Return does not rewrite the prior receipt or the original source address"),
		Grant.Request == Fixture.Work.Id && Grant.Connection == Connection && Grant.SourceAddress.Matches(Fixture.Work.Intent.Sources[0]));
	TestEqual(TEXT("The old match generation cannot drive even with the replacement seat active"),
		Grant.AcceptedDriver(Return.Slots, Fixture.Resolver, Connection, &Return.Session, true).Seat, uint8(0));
	TestEqual(TEXT("Lost endpoint fails closed"),
		Grant.AcceptedDriver(Return.Slots, Fixture.Resolver, Current, &Return.Session, false).Seat, uint8(0));
	auto& Source = Fixture.Resolver.Bindings.FindChecked(Fixture.Resolver.Reverse.FindRef(Fixture.Source));
	Source.Actor = Fixture.Surplus;
	TestEqual(TEXT("A reused address that resolves to another actor is refused"),
		Grant.AcceptedDriver(Return.Slots, Fixture.Resolver, Current, &Return.Session, true).Seat, uint8(0));
	Source.Actor = Fixture.Source;
	Source.Owner = HostSeat;
	TestEqual(TEXT("A returned source with a different owner is refused"),
		Grant.AcceptedDriver(Return.Slots, Fixture.Resolver, Current, &Return.Session, true).Seat, uint8(0));
	Source.Owner = GuestSeat;
	Return.Session.Seat->Reservation = FGuid(29, 31, 37, 41);
	TestEqual(TEXT("A different reservation cannot adopt an accepted offer"),
		Grant.AcceptedDriver(Return.Slots, Fixture.Resolver, Current, &Return.Session, true).Seat, uint8(0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGuestTakeover, "RTS.PDMerge.Orders.GuestRetirement.TakeoverAndRevocation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeGuestTakeover::RunTest(const FString&)
{
	using namespace PDMergeGuestGrantTests;
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	FFixture Fixture;
	FReturnFixture Return;
	if (not TestTrue(TEXT("Create original bindings and reserved guest seat"), Fixture.Spawn(*World) && Return.Configure()))
	{
		return false;
	}
	FRTSOrderExecutor Guest{*World, Fixture.Resolver, Fixture.Work.Intent, GuestSeat, GuestSeat, Fixture.Resolved(GuestSeat)};
	FRTSOrderExecutor Local{*World, Fixture.Resolver, Fixture.Work.Intent, GuestSeat, HostSeat, Fixture.Resolved(HostSeat)};
	if (not TestTrue(TEXT("Bind the guest order before loss"), PDMergeOrders::BindGuestMergeRequest(
		Guest, Connection, Fixture.Work.Id, &Return.Session) && Return.Freeze() && Return.Delegate()))
	{
		return false;
	}
	Fixture.Resolver = FRTSOrderResolver();
	const auto& Grant = *Guest.Command.MergeOffer->Grant;
	const auto& HostGrant = *Local.Command.MergeOffer->Grant;
	const FPDMergeOrderDriver Takeover = Grant.AcceptedDriver(Return.Slots, Fixture.Resolver, Connection, &Return.Session, false);
	TestEqual(TEXT("Only the authorized host drives the retained guest offer in the delegated interval"), Takeover.Seat, HostSeat);
	TestFalse(TEXT("A host debit on the retained offer emits no guest proof"), Grant.CanPublishGuestProof(Takeover));
	TestEqual(TEXT("Host-local Merge uses the same native delegation rights"),
		HostGrant.AcceptedDriver(Return.Slots, Fixture.Resolver, Connection, &Return.Session, false).Seat, HostSeat);
	TestFalse(TEXT("A host-local offer cannot publish a guest receipt"), HostGrant.CanPublishGuestProof(Takeover));
	Return.Session.Host.Grant.bRivals = true;
	TestEqual(TEXT("Revoked coordinator control stops host takeover before continuation"),
		Grant.AcceptedDriver(Return.Slots, Fixture.Resolver, Connection, &Return.Session, false).Seat, uint8(0));
	Return.Session.Host.Grant.bRivals = false;

	TestTrue(TEXT("Open the paused return from takeover"),
		Return.Session.Host.Open(RTSStart::Second) && Return.Session.Host.Boundary({}));
	TestTrue(TEXT("Admit and release the reserved guest"), Return.AdmitReturn() && Return.ReleaseReturn());
	Fixture.RebuildBindings();
	const uint32 Current = Return.Session.Host.Generation;
	TestEqual(TEXT("The original guest offer returns to guest control"),
		Grant.AcceptedDriver(Return.Slots, Fixture.Resolver, Current, &Return.Session, true).Seat, GuestSeat);
	TestEqual(TEXT("The host-local takeover order loses control on return"),
		HostGrant.AcceptedDriver(Return.Slots, Fixture.Resolver, Current, &Return.Session, true).Seat, uint8(0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGuestReturnAtNine, "RTS.PDMerge.Orders.GuestRetirement.ReturnAtNine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeGuestReturnAtNine::RunTest(const FString&)
{
	using namespace PDMergeGuestGrantTests;
	using PDMerge::Core::EContact;
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	FFixture Fixture;
	FReturnFixture Return;
	if (not TestTrue(TEXT("Create the reserved guest and its source"), Fixture.Spawn(*World) && Return.Configure()))
	{
		return false;
	}
	FReturnLedger Ledger;
	FRTSOrderExecutor Executor{*World, Fixture.Resolver, Fixture.Work.Intent, GuestSeat, GuestSeat, Fixture.Resolved(GuestSeat)};
	if (not TestTrue(TEXT("Pay the first six and admit a six-original offer"),
		Ledger.PayWarmup() && Fixture.AddSixOriginals(*World, Executor)
		&& PDMergeOrders::BindGuestMergeRequest(Executor, Connection, Fixture.Work.Id, &Return.Session)))
	{
		return false;
	}
	const auto& Offer = *Executor.Command.MergeOffer;
	PDMerge::Core::FLease Lease{FObjectKey(Fixture.Source), ExecutionSerial, GuestSeat, {}};
	for (const auto& Original : Offer.Members)
	{
		Lease.Members.Emplace(Original.Get());
	}
	if (not TestTrue(TEXT("Reach nine on the same six-member execution"),
		Ledger.Intake.Reserve(Lease, Ledger.Settings) && Ledger.Pay(Lease, Lease.Members[0])
		&& Ledger.Pay(Lease, Lease.Members[1]) && Ledger.Pay(Lease, Lease.Members[2])
		&& Ledger.SampleUntil(Lease.Members[3], EContact::Feeding)))
	{
		return false;
	}
	// Fork the live intake at nine. No return service means losing the endpoint must end the lease.
	auto Dropped = Ledger.Intake;
	const auto Missing = Offer.Grant->AcceptedDriver(Return.Slots, Fixture.Resolver, Connection, nullptr, false);
	TestTrue(TEXT("No-resume disconnect releases the last three and preserves nine paid"),
		not Missing.Seat && Dropped.Release(Lease.Source, ExecutionSerial) && not Dropped.HasIntake()
		&& Dropped.Read(Ledger.Clock, Ledger.Settings).Paid == 9 && Dropped.Room(Ledger.Settings) == 3);
	const double FrozenAt = Ledger.Clock;
	const auto Frozen = Ledger.Intake.Read(FrozenAt, Ledger.Settings);
	if (not TestTrue(TEXT("Freeze at nine and return without re-issuing the offer"),
		Frozen.Paid == 9 && Return.Freeze() && Return.AdmitReturn() && Return.ReleaseReturn()))
	{
		return false;
	}
	Fixture.RebuildBindings();
	const auto Driving = Offer.Grant->AcceptedDriver(Return.Slots, Fixture.Resolver, Return.Session.Host.Generation, &Return.Session, true);
	if (not TestEqual(TEXT("The returned guest keeps the existing execution"), Driving.Seat, GuestSeat))
	{
		return false;
	}
	CheckResumedLedger(*this, Fixture, Ledger, Lease, Offer, Driving, Frozen);
	return true;
}

#endif
