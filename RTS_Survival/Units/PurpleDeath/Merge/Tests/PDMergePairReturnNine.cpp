#include "PDMergePair.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRules.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeReplication.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PDMergePairReturnNine
{
	constexpr int32 GuestLane = FRTSMatchSlots::Guest - FRTSMatchSlots::Host;
	constexpr int32 PackSize = 6;
	constexpr int32 DropPaid = 9;
	constexpr int32 FinalPaid = 12;
	constexpr int32 LeftAtCut = FinalPaid - DropPaid;
	// Reserve time for writing both verdicts, observing process exit and entering the native freeze.
	constexpr double KillLead = 0.50;
	constexpr double ClockTolerance = 0.002;

	bool Requested()
	{
		static const bool bRequested = []
		{
			FString Pass, Checkpoint, Mode;
			return FParse::Value(FCommandLine::Get(), TEXT("PDMergePass="), Pass) && Pass.Equals(TEXT("Return"), ESearchCase::CaseSensitive)
				&& FParse::Value(FCommandLine::Get(), TEXT("PDMergeReturn="), Checkpoint) && Checkpoint.Equals(TEXT("Nine"), ESearchCase::CaseSensitive)
				&& FParse::Value(FCommandLine::Get(), TEXT("M3Case="), Mode) && Mode.Equals(TEXT("ResumeProcess"), ESearchCase::CaseSensitive);
		}();
		return bRequested;
	}

	bool ReturningGuest(const FRTSMatchStart& Start)
	{
		return not Start.bHost && Start.Resume && Start.Resume->Host.Generation > 1
			&& Start.Resume->Host.Generation == Start.Slots.Generation
			&& not FParse::Param(FCommandLine::Get(), TEXT("NetSmokeFirstGuest"));
	}

	bool GuestUnit(const AActor* Actor, const uint8 Pick)
	{
		return IsValid(Actor) && not Actor->IsActorBeingDestroyed() && PDMerge::Core::Pick(*Actor) == Pick
			&& PDMerge::Core::Owner(*Actor) == FRTSMatchSlots::Guest;
	}

	// The replacement world's zero may fall inside a contact already in progress.
	bool SameWindow(const FPDMergeSnapshot& Intake, const FPDMergeSourceSnapshot& Link)
	{
		return FMath::IsFinite(Link.PhaseStartSeconds)
			&& FMath::IsFinite(Link.PhaseDueSeconds)
			&& FMath::IsNearlyEqual(Link.PhaseStartSeconds, Intake.FeedStartSeconds, ClockTolerance)
			&& FMath::IsNearlyEqual(Link.PhaseDueSeconds, Intake.FeedEndSeconds, ClockTolerance)
			&& Link.PhaseDueSeconds > Link.PhaseStartSeconds;
	}

	bool SameContact(const FPDMergeSnapshot& Intake, const FPDMergeSourceSnapshot& Link, const AActor& Host)
	{
		return Link.Host.Get() == &Host && Link.Phase == EPDMergePhase::Feeding && Link.FeedingMember.IsValid()
			&& Link.FeedingMember == Intake.FeedingMember && SameWindow(Intake, Link);
	}

	uint64 Ms(const double Seconds)
	{
		return uint64(FMath::RoundToInt64(Seconds * 1000.0));
	}

	template<typename TBody>
	FString SlotText(const TBody& Body)
	{
		return FString::Printf(TEXT("%u:%u"), Body.Slot, Body.Generation);
	}

	template<typename TBody>
	FString SlotsText(const TArray<TBody>& Bodies)
	{
		TArray<FString> Slots;
		for (const TBody& Body : Bodies)
		{
			Slots.Add(SlotText(Body));
		}
		Slots.Sort();
		return FString::Join(Slots, TEXT(","));
	}

	bool LookupPair(const FRTSMatchStart& Start, AActor& Host, ASquadController& Source, uint64& HostKey, uint64& SourceKey)
	{
		auto* Channel = Start.Channel.Get();
		FRTSOrderAddress HostAddress, SourceAddress;
		if (not Channel || not Start.Orders || not Start.Orders->Resolver.Lookup(*Channel, &Host, HostAddress)
			|| not Start.Orders->Resolver.Lookup(*Channel, &Source, SourceAddress))
		{
			return false;
		}
		HostKey = HostAddress.Address.Key();
		SourceKey = SourceAddress.Address.Key();
		return HostKey != SourceKey && HostKey && SourceKey;
	}
	bool ReadInstalledContact(const FRTSMatchStart& Start, const AActor& Host, const uint64 HostKey,
	                          const FPDMergeSnapshot& Intake, PDMerge::Net::FHostState& Out)
	{
		const auto* Channel = Start.Channel.Get();
		FRTSNetWorldRecord Record;
		Record.Address = HostKey;
		Record.Facet = static_cast<uint8>(ERTSNetFacet::PDMerge);
		Record.Version = static_cast<uint16>(Intake.Revision);
		FPDMergeSettings Settings;
		return Channel && PDMerge::GetSettings(Host, Settings) && PDMerge::Net::ReadInstalledMergeFacet(*Channel, Record)
			&& PDMerge::Net::ReadHost(Record.Body, Settings, Out) && Out.ConnectionGeneration == Start.Slots.Generation
			&& Out.Paid == Intake.Paid && Out.bRoom && Out.Reserved == LeftAtCut && Out.FeedStartMs < Out.FeedDueMs;
	}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeReturnLocalWindow, "RTS.PDMerge.Pair.ReturnLocalWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeReturnLocalWindow::RunTest(const FString& Parameters)
{
	PDMerge::Net::Private::FGuestWindow Projected;
	Projected.Bind(47506, 48706, 48039, 0., true);
	TestTrue(TEXT("Contact spans replacement world zero"), FMath::IsNearlyEqual(Projected.Start, -0.533, 0.0001)
		&& FMath::IsNearlyEqual(Projected.Due, 0.667, 0.0001));
	FPDMergeSnapshot Intake;
	FPDMergeSourceSnapshot Link;
	Link.PhaseStartSeconds = Intake.FeedStartSeconds = Projected.Start;
	Link.PhaseDueSeconds = Intake.FeedEndSeconds = Projected.Due;
	TestTrue(TEXT("Same contact can start before local zero"), PDMergePairReturnNine::SameWindow(Intake, Link));
	Link.PhaseDueSeconds += 0.010;
	TestFalse(TEXT("Different deadlines fail"), PDMergePairReturnNine::SameWindow(Intake, Link));
	Link.PhaseDueSeconds = Intake.FeedEndSeconds = Projected.Start;
	TestFalse(TEXT("Zero duration fails"), PDMergePairReturnNine::SameWindow(Intake, Link));
	return true;
}
#endif

void UPDMergePair::LogReturnNine(const TCHAR* Event, const uint32 Generation, const FString& Fields)
{
	Log(Event, FString::Printf(TEXT("checkpoint=Nine connection=%u %s"), Generation, *Fields));
}

bool UPDMergePair::ReturnNineCanDrop() const
{
	using namespace PDMergePairReturnNine;
	if (not bM_Host || bM_Finished || M_ReturnNine.Paid != DropPaid || M_ReturnNine.bCut)
	{
		return false;
	}
	const FRTSMatchStart* Start = FRTSMatchStart::Find(GetWorld());
	const auto& Run = M_ReturnNine;
	const AActor* Host = Run.Host.Get();
	const ASquadController* Source = Run.Source.Get();
	FPDMergeSnapshot Intake;
	FPDMergeSourceSnapshot Link;
	return Start && Start->Resume && Start->Owner && Start->Slots.Generation == Run.Connection
		&& Start->Resume->Host.Phase == ERTSReturnPhase::Running && not Start->Resume->Blocked()
		&& Start->Owner->Remote.Phase == EOwnerPhase::Interactive
		&& GuestUnit(Host, PDMerge::QuillWalker) && GuestUnit(Source, PDMerge::Crawler)
		&& PDMerge::Read(*Host, Intake) && PDMerge::ReadSource(*Source, Link)
		// Arm the stock half-second poll at nine. The runner waits for the guest's
		// BEFORE_DROP, which requires the next real feeding contact on this offer.
		&& Intake.Paid == DropPaid && Link.ClosedMembers == LeftAtCut && Link.Host.Get() == Host
		&& Source->GetCurrentAliveSquadUnitCountPure() == LeftAtCut && Link.ExecutionSerial
		&& (not Run.bReady || (SameContact(Intake, Link, *Host) && Link.ExecutionSerial == Run.Execution
			&& Link.FeedingMember.Get() == Run.Donor.Actor.Get() && Link.PhaseDueSeconds - PDMerge::Core::GameSeconds(GetWorld()->GetTimeSeconds()) >= KillLead));
}

void UPDMergePair::TickReturnNineHost(FRTSMatchStart& Start)
{
	using namespace PDMergePairReturnNine;
	if (not Start.Resume || not Start.Orders || not Start.Owner)
	{
		return;
	}
	auto& Run = M_ReturnNine;
	const auto& Resume = *Start.Resume;
	const double Wall = FPlatformTime::Seconds();
	if (not Resume.Blocked() && Wall >= M_NextClear)
	{
		M_NextClear = Wall + 3.0;
		ClearEnemies();
	}
	const FLane& Lane = M_Lanes[GuestLane];
	AActor* Host = Lane.Actors[0].Get();
	auto* Source = Cast<ASquadController>(Lane.Actors[2].Get());
	FPDMergeSnapshot Intake;
	if (not GuestUnit(Host, PDMerge::QuillWalker) || not PDMerge::Read(*Host, Intake) || not PDMerge::Core::HasPermanentOrigin(*Host))
	{
		Finish(TEXT("nine_authority_host_changed"));
		return;
	}
	const int32 Paid = Intake.Paid;
	if (Paid < Run.Paid || Paid > Run.Paid + 1 || Paid > FinalPaid || (Paid > DropPaid && not Run.bReleased))
	{
		Finish(TEXT("nine_payment_crossed_cut_or_skipped"));
		return;
	}
	if (not Run.Connection)
	{
		Run.Connection = Start.Slots.Generation;
		Run.Host = Host;
		Run.Source = Source;
		Run.HostKey = Lane.Keys[0];
		Run.SourceKey = Lane.Keys[2];
		Run.Squad = Lane.SquadIds[1];
		Run.NextOrder = Start.Orders->Remote.Processed();
		LogReturnNine(TEXT("nine_authority"), Run.Connection, FString::Printf(
			TEXT("host_key=%llu source_key=%llu squad=%u first_key=%llu first_squad=%u first=%s second=%s orders=%u"),
			Run.HostKey, Run.SourceKey, Run.Squad, Lane.Keys[1], Lane.SquadIds[0], *SlotsText(Lane.Originals[0]),
			*SlotsText(Lane.Originals[1]), Run.NextOrder));
		M_StepWall = FPlatformTime::Seconds();
	}

	const auto& Cut = Resume.Host.Fence.Cut;
	const double Now = PDMerge::Core::GameSeconds(GetWorld()->GetTimeSeconds());
	const auto LiveOriginal = [](const FBody& Body)
	{
		auto* const Unit = Cast<ASquadUnit>(Body.Actor.Get());
		return IsValid(Unit) && Unit->IsUnitAlive() && not Unit->IsActorBeingDestroyed();
	};
	if (Paid > Run.Paid)
	{
		const auto& Originals = Lane.Originals[Paid <= PackSize ? 0 : 1];
		const int32 Alive = Originals.FilterByPredicate(LiveOriginal).Num();
		const int32 Closed = PackSize - Alive;
		const ASquadController* Paying = Cast<ASquadController>(Lane.Actors[Paid <= PackSize ? 1 : 2].Get());
		FPDMergeSourceSnapshot Link;
		if (Closed != (Paid - 1) % PackSize + 1 || (Closed == PackSize && Paying && not Paying->IsActorBeingDestroyed())
			|| (Closed != PackSize && (not GuestUnit(Paying, PDMerge::Crawler) || not PDMerge::ReadSource(*Paying, Link)
				|| Link.ClosedMembers != Closed || Paying->GetCurrentAliveSquadUnitCountPure() != Alive))
			|| (Paid > DropPaid && Closed != PackSize && Link.ExecutionSerial != Run.Execution))
		{
			Finish(TEXT("nine_unmatched_authority_debit"));
			return;
		}
		if (Paid > DropPaid)
		{
			const int32 Index = Run.Remaining.IndexOfByPredicate([&](const FBody& Body) { return not LiveOriginal(Body); });
			if (Index == INDEX_NONE || (Paid == DropPaid + 1 && (not Run.Remaining[Index].Actor.HasSameIndexAndSerialNumber(Run.Donor.Actor)
				|| Now + ClockTolerance < Run.FeedDue)))
			{
				Finish(TEXT("nine_wrong_post_return_original_or_due"));
				return;
			}
			const FBody& Body = Run.Remaining[Index];
			LogReturnNine(TEXT("nine_debit"), Start.Slots.Generation, FString::Printf(
				TEXT("paid=%d closed=%d left=%d original=%s rebound=%s sim_ms=%llu execution=%llu"),
				Paid, Closed, Alive, *SlotText(Body), *SlotText(Run.Rebound[Index]), Ms(Now), Run.Execution));
			Run.Remaining.RemoveAt(Index);
			Run.Rebound.RemoveAt(Index);
		}
		else
		{
			LogReturnNine(TEXT("nine_debit"), Run.Connection, FString::Printf(
				TEXT("paid=%d closed=%d left=%d sim_ms=%llu"), Paid, Closed, Alive, Ms(Now)));
		}
		Run.Paid = Paid;
		M_StepWall = FPlatformTime::Seconds();
	}
	if (Paid == FinalPaid)
	{
		const auto* Component = PDMerge::Core::Component(*Host);
		if (not Run.Remaining.IsEmpty() || Run.Source.IsValid() || Intake.FeedingMember.IsValid()
			|| not IsValid(Component) || Component->ReservedPoints() != 0)
		{
			Finish(TEXT("nine_authority_terminal_mismatch"));
			return;
		}
		LogReturnNine(TEXT("nine_host_done"), Start.Slots.Generation, FString::Printf(TEXT("paid=%d left=0 execution=%llu"), Paid, Run.Execution));
		Finish();
		return;
	}
	if (Paid != DropPaid)
	{
		return;
	}

	FPDMergeSourceSnapshot Link;
	const auto* Component = PDMerge::Core::Component(*Host);
	const auto Alive = Lane.Originals[1].FilterByPredicate(LiveOriginal);
	if (not GuestUnit(Source, PDMerge::Crawler) || Run.Source.Get() != Source || not PDMerge::Core::HasPermanentOrigin(*Source)
		|| not IsValid(Component) || not PDMerge::ReadSource(*Source, Link) || not Link.ExecutionSerial
		|| Link.ClosedMembers != LeftAtCut || Alive.Num() != LeftAtCut || Source->GetCurrentAliveSquadUnitCountPure() != LeftAtCut)
	{
		Finish(TEXT("nine_authority_source_or_closed_changed"));
		return;
	}
	for (const FBody& Body : Alive)
	{
		if (not Source->GetSquadUnitsForNetRoster().Contains(Cast<ASquadUnit>(Body.Actor.Get())))
		{
			Finish(TEXT("nine_authority_replaced_original"));
			return;
		}
	}

	const UCommandData* Commands = Source->GetIsValidCommandData();
	TArray<FQueueCommand> Orders;
	if (IsValid(Commands))
	{
		Commands->CopyPDMergeOrders(Orders);
	}
	if (Orders.Num() != 1 || Orders[0].TargetActor.Get() != Host || Orders[0].CustomType <= 0
		|| Commands->GetCurrentCommandExecutionSerial() != Link.ExecutionSerial)
	{
		Finish(TEXT("nine_authority_offer_entry_changed"));
		return;
	}
	const auto ContactFields = [&]()
	{
		return FString::Printf(TEXT("paid=%d closed=%u left=%d execution=%llu offer_id=%d actor=%u host_actor=%u host_key=%llu source_key=%llu squad=%u originals=%s donor=%s start_ms=%llu due_ms=%llu"),
			Paid, Link.ClosedMembers, Alive.Num(), Run.Execution, Run.OfferId, Source->GetUniqueID(), Host->GetUniqueID(),
			Run.HostKey, Run.SourceKey, Run.Squad, *SlotsText(Alive), *SlotText(Run.Donor), Ms(Run.FeedStart), Ms(Run.FeedDue));
	};
	if (not Run.bReady)
	{
		if (not SameContact(Intake, Link, *Host))
		{
			return;
		}
		const FBody* Donor = Alive.FindByPredicate([&](const FBody& Body) { return Body.Actor.Get() == Link.FeedingMember.Get(); });
		const ACPPController* Guest = Start.Owner->Remote.Endpoint.Get();
		if (not Donor || Component->ReservedPoints() != LeftAtCut || Start.Orders->Remote.Processed() != Run.NextOrder + 2
			|| not IsValid(Guest) || Guest->IsLocalController() || not FRTSPlayerStates::CanControlInMatch(Guest, FRTSMatchSlots::Guest)
			|| FRTSPlayerStates::CanControlInMatch(Guest, FRTSMatchSlots::Host))
		{
			Finish(TEXT("nine_authority_original_guest_order_missing"));
			return;
		}
		Run.Donor = *Donor;
		Run.Remaining = Alive;
		Run.Execution = Link.ExecutionSerial;
		Run.OfferId = Orders[0].CustomType;
		Run.FeedStart = Link.PhaseStartSeconds;
		Run.FeedDue = Link.PhaseDueSeconds;
		Run.bReady = true;
		LogReturnNine(TEXT("nine_offer_live"), Run.Connection, ContactFields() + FString::Printf(
			TEXT(" sim_ms=%llu request=%u"), Ms(Now), Start.Orders->Remote.Processed()));
	}
	if (not SameContact(Intake, Link, *Host) || Link.ExecutionSerial != Run.Execution || Orders[0].CustomType != Run.OfferId
		|| Link.FeedingMember.Get() != Run.Donor.Actor.Get() || Component->ReservedPoints() != LeftAtCut
		|| not FMath::IsNearlyEqual(Link.PhaseStartSeconds, Run.FeedStart, ClockTolerance)
		|| not FMath::IsNearlyEqual(Link.PhaseDueSeconds, Run.FeedDue, ClockTolerance))
	{
		Finish(TEXT("nine_authority_execution_or_window_changed"));
		return;
	}
	if (not Run.bCut && Resume.Host.Fence.bHeld && GetWorld()->IsPaused())
	{
		if (not Resume.Blocked() || not Cut.Tick || not Cut.Simulation || Cut.Simulation >= Ms(Run.FeedDue)
			|| not FMath::IsNearlyEqual(Now, double(Cut.Simulation) / 1000.0, ClockTolerance))
		{
			Finish(TEXT("nine_invalid_native_frozen_cut"));
			return;
		}
		Run.bCut = true;
		Run.CutTick = Cut.Tick;
		Run.CutMs = Cut.Simulation;
		LogReturnNine(TEXT("nine_cut"), Run.Connection, ContactFields() + FString::Printf(TEXT(" cut_tick=%u cut_ms=%llu"), Cut.Tick, Cut.Simulation));
		M_StepWall = FPlatformTime::Seconds();
	}
	if (not Run.bCut || Run.bReleased || Resume.Blocked() || Resume.bAwaitingRights || not Start.bReleased || GetWorld()->IsPaused())
	{
		return;
	}

	const auto* Guest = Start.Owner->Remote.Endpoint.Get();
	uint64 HostKey = 0, SourceKey = 0;
	uint32 Squad = 0;
	TArray<FBody> Bodies;
	if (Start.Slots.Generation <= Run.Connection || Resume.Host.Generation != Start.Slots.Generation
		|| Cut.Tick != Run.CutTick || Cut.Simulation != Run.CutMs || not IsValid(Guest) || Guest->IsLocalController()
		|| Start.Owner->Remote.Seat != FRTSMatchSlots::Guest || Start.Owner->Remote.Phase != EOwnerPhase::Interactive
		|| not Start.Orders->bOpen || not FRTSPlayerStates::CanControlInMatch(Guest, FRTSMatchSlots::Guest)
		|| FRTSPlayerStates::CanControlInMatch(Guest, FRTSMatchSlots::Host))
	{
		Finish(TEXT("nine_authority_rights_or_generation_not_restored"));
		return;
	}
	if (not LookupPair(Start, *Host, *Source, HostKey, SourceKey) || not ReadBodies(Start, *Source, Squad, Bodies))
	{
		return;
	}
	if (Bodies.Num() != LeftAtCut)
	{
		Finish(TEXT("nine_authority_rebind_count"));
		return;
	}
	for (const FBody& Original : Run.Remaining)
	{
		const FBody* Rebound = Bodies.FindByPredicate([&](const FBody& Body) { return Body.Actor == Original.Actor; });
		if (not Rebound)
		{
			Finish(TEXT("nine_authority_rebind_replaced_original"));
			return;
		}
		Run.Rebound.Add(*Rebound);
	}
	Run.bReleased = true;
	LogReturnNine(TEXT("nine_release"), Start.Slots.Generation, ContactFields() + FString::Printf(
		TEXT(" cut_tick=%u cut_ms=%llu new_host_key=%llu new_source_key=%llu new_squad=%u"),
		Cut.Tick, Cut.Simulation, HostKey, SourceKey, Squad));
	for (int32 Index = 0; Index < Run.Remaining.Num(); ++Index)
	{
		LogReturnNine(TEXT("nine_rebind"), Start.Slots.Generation, FString::Printf(TEXT("original=%s rebound=%s"),
			*SlotText(Run.Remaining[Index]), *SlotText(Run.Rebound[Index])));
	}
	M_StepWall = FPlatformTime::Seconds();
}

void UPDMergePair::TickReturnNineGuest(FRTSMatchStart& Start, ACPPController& Controller)
{
	using namespace PDMergePairReturnNine;
	auto& Run = M_ReturnNine;
	const FLane& Lane = M_Lanes[GuestLane];
	AActor* Host = Lane.Actors[0].Get();
	if (not Start.Resume || not Start.Orders)
	{
		return;
	}
	if (not Run.Connection)
	{
		if (Start.Resume->bReturning || Start.Slots.Generation != 1 || Start.Resume->Host.Generation != Start.Slots.Generation
			|| not FParse::Param(FCommandLine::Get(), TEXT("NetSmokeFirstGuest")))
		{
			Finish(TEXT("nine_not_original_smoke_guest"));
			return;
		}
		Run.Connection = Start.Slots.Generation;
		Run.HostKey = Lane.Keys[0];
		Run.SourceKey = Lane.Keys[2];
		Run.Squad = Lane.SquadIds[1];
	}
	FPDMergeSnapshot Intake;
	int32 Reserved = INDEX_NONE;
	if (not GuestUnit(Host, PDMerge::QuillWalker) || not PDMerge::Read(*Host, Intake)
		|| not PDMerge::Net::ReadGuestRoom(*Host, Reserved))
	{
		return;
	}
	if (Start.Slots.Generation != Run.Connection || Intake.Paid > DropPaid || Intake.Paid < Run.Paid)
	{
		Finish(TEXT("nine_original_guest_passed_checkpoint"));
		return;
	}
	Run.Paid = Intake.Paid;
	if (Run.Submitted < 2 && Run.Accepted == Run.Submitted && Intake.Paid == Run.Submitted * PackSize && Reserved == 0)
	{
		const int32 Group = Run.Submitted;
		auto* Source = Cast<ASquadController>(Lane.Actors[Group + 1].Get());
		if (not GuestUnit(Source, PDMerge::Crawler) || Intake.FeedingMember.IsValid()
			|| (Group == 1 && Lane.Actors[1].IsValid()))
		{
			return;
		}
		// Start after the smoke fixture opens its 25 s drop window. The runner also requires its actual initial report.
		constexpr double SmokeDropSeconds = 25.0;
		if (GetWorld()->GetTimeSeconds() < SmokeDropSeconds)
		{
			return;
		}
		const auto Quote = PDMerge::Quote(*Source, *Host);
		if (Quote.Result != EPDMergeResult::Allowed)
		{
			return;
		}
		FRTSPlayerCommand Command;
		if (Quote.Offer.Limit != PackSize || Quote.Offer.Members.Num() != PackSize
			|| not PDMergeUI::MakeMergeCommand(Source, Host, Quote.Offer, true, Command))
		{
			Finish(TEXT("nine_ordinary_six_member_offer_unavailable"));
			return;
		}
		for (const FBody& Body : Lane.Originals[Group])
		{
			if (not Quote.Offer.Members.Contains(Cast<ASquadUnit>(Body.Actor.Get())))
			{
				Finish(TEXT("nine_quote_changed_originals"));
				return;
			}
		}
		++Run.Submitted;
		Run.Request = 0;
		M_StepWall = FPlatformTime::Seconds();
		FRTSPlayerCommandResult Result;
		FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
		if (not Result.PendingId || Result.PendingId != Run.Request || Result.NumAccepted)
		{
			Finish(TEXT("nine_guest_router_mismatch"));
		}
		return;
	}
	if (Intake.Paid != DropPaid || Run.Accepted != 2 || Run.bReady)
	{
		return;
	}
	auto* Source = Cast<ASquadController>(Lane.Actors[2].Get());
	FPDMergeSourceSnapshot Link;
	TArray<FBody> Bodies;
	uint32 Squad = 0;
	if (not GuestUnit(Source, PDMerge::Crawler) || not PDMerge::Net::ReadGuestSource(*Source, Link)
		|| not ReadBodies(Start, *Source, Squad, Bodies) || not SameContact(Intake, Link, *Host))
	{
		return;
	}
	const FBody* Donor = Bodies.FindByPredicate([&](const FBody& Body) { return Body.Actor.Get() == Link.FeedingMember.Get(); });
	if (not Donor || Link.ClosedMembers != LeftAtCut || Reserved != LeftAtCut || Bodies.Num() != LeftAtCut || Squad != Run.Squad
		|| not PDMerge::Net::IsGuestOriginal(*Source))
	{
		Finish(TEXT("nine_guest_contact_or_grant_mismatch"));
		return;
	}
	for (const FBody& Body : Bodies)
	{
		if (not Body.Actor.IsValid() || not PDMerge::Net::IsGuestOriginal(*Body.Actor.Get())
			|| not Lane.Originals[1].ContainsByPredicate([&](const FBody& Original)
				{ return Original.Actor == Body.Actor && Original.Slot == Body.Slot && Original.Generation == Body.Generation; }))
		{
			Finish(TEXT("nine_guest_paid_or_replaced_original"));
			return;
		}
	}
	PDMerge::Net::FHostState Installed;
	if (not ReadInstalledContact(Start, *Host, Run.HostKey, Intake, Installed))
	{
		return;
	}
	Run.bReady = true;
	LogReturnNine(TEXT("nine_guest_cut_ready"), Run.Connection, FString::Printf(
		TEXT("paid=%d closed=%u left=%d host_key=%llu source_key=%llu squad=%u originals=%s donor=%s request=%u reserved=%d start_ms=%u due_ms=%u"),
		Intake.Paid, Link.ClosedMembers, Bodies.Num(), Run.HostKey, Run.SourceKey, Squad, *SlotsText(Bodies), *SlotText(*Donor), Run.Request, Reserved, Installed.FeedStartMs, Installed.FeedDueMs));
	EmitBeforeDrop();
	M_StepWall = FPlatformTime::Seconds();
}

void UPDMergePair::ReturnNineReceipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result)
{
	using namespace PDMergePairReturnNine;
	if (&World != GetWorld() || bM_Finished || Intent.Kind != ERTSUnitOrderKind::PDMerge)
	{
		return;
	}
	auto& Run = M_ReturnNine;
	if (Run.bCut || Run.Submitted == Run.Accepted || not Result.Id || (Run.Request && Result.Id != Run.Request)
		|| Intent.Sources.Num() != 1 || Intent.Sources[0].Address.Key() != M_Lanes[GuestLane].Keys[Run.Submitted]
		|| Intent.Target.Address.Key() != Run.HostKey || not Intent.PDMergeOffer
		|| Intent.PDMergeOffer->Limit != PackSize || Intent.PDMergeOffer->Members.Num() != PackSize
		|| Intent.PDMergeOffer->SquadId != M_Lanes[GuestLane].SquadIds[Run.Submitted - 1])
	{
		Finish(TEXT("nine_unexpected_merge_receipt"));
		return;
	}
	Run.Request = Result.Id;
	if (not Result.Tick && Result.Reason == ERTSOrderReason::None && not Result.Accepted)
	{
		return;
	}
	if (not Result.Tick || Result.Accepted != 1 || Result.Status() != ERTSOrderStatus::Accepted || Result.Reason != ERTSOrderReason::None)
	{
		Finish(TEXT("nine_guest_offer_refused"));
		return;
	}
	const auto& Original = M_Lanes[GuestLane].Originals[Run.Submitted - 1];
	for (const FBody& Body : Original)
	{
		if (not Intent.PDMergeOffer->Members.ContainsByPredicate([&](const FRTSPDMergeOrderMember& Member)
			{ return Member.Slot == Body.Slot && Member.Generation == Body.Generation; }))
		{
			Finish(TEXT("nine_guest_receipt_originals_changed"));
			return;
		}
	}
	++Run.Accepted;
	LogReturnNine(TEXT("nine_receipt"), Run.Connection, FString::Printf(
		TEXT("offer=%d limit=%u request=%u tick=%u host_key=%llu source_key=%llu squad=%u originals=%s"),
		Run.Accepted, Intent.PDMergeOffer->Limit, Run.Request, Result.Tick, Run.HostKey, Intent.Sources[0].Address.Key(),
		Intent.PDMergeOffer->SquadId, *SlotsText(Original)));
	M_StepWall = FPlatformTime::Seconds();
}

void UPDMergePair::TickReturnNineReplacement(FRTSMatchStart& Start)
{
	using namespace PDMergePairReturnNine;
	auto& Run = M_ReturnNine;
	if (not Start.Resume || not Start.Orders || not Start.Owner)
	{
		return;
	}
	const auto& Resume = *Start.Resume;
	const auto& Cut = Resume.Host.Fence.Cut;
	M_Seat = FRTSMatchSlots::Guest;
	if (not M_ReceiptHandle.IsValid())
	{
		M_ReceiptHandle = FRTSOrderFeedback::Notice.AddUObject(this, &UPDMergePair::ReturnNineReceipt);
	}
	if (Resume.bReturning && Resume.Reader.bComplete && not Run.bCut)
	{
		const auto& Manifest = Resume.Reader.Manifest;
		if (not ReturningGuest(Start) || not GetWorld()->IsPaused() || not Resume.Host.Fence.bHeld || Start.Orders->bOpen
			|| not Manifest.Id || not Manifest.Epoch || not Cut.Tick || not Cut.Simulation
			|| Manifest.Cut.Tick != Cut.Tick || Manifest.Cut.Simulation != Cut.Simulation)
		{
			Finish(TEXT("nine_return_missing_frozen_readback"));
			return;
		}
		M_Epoch = Manifest.Epoch;
		Run.Connection = Start.Slots.Generation;
		Run.CutTick = Cut.Tick;
		Run.CutMs = Cut.Simulation;
		Run.bCut = true;
		LogReturnNine(TEXT("nine_readback"), Run.Connection, FString::Printf(TEXT("manifest=%u sections=%d cut_tick=%u cut_ms=%llu orders_open=%d"),
			Manifest.Id, RTSResumeWire::Sections, Cut.Tick, Cut.Simulation, int32(Start.Orders->bOpen)));
		M_StepWall = FPlatformTime::Seconds();
	}
	M_PairWait = TEXT("return_release_or_unpause");
	if (Resume.Blocked() || Resume.bAwaitingRights || not Start.bReleased || GetWorld()->IsPaused())
	{
		return;
	}
	auto* Controller = Start.Owner->Local.Endpoint.Get();
	auto* Channel = Start.Channel.Get();
	M_PairWait = TEXT("return_interactive_endpoint_or_open_orders");
	if (not IsValid(Controller) || not Channel || Start.Owner->Local.Phase != EOwnerPhase::Interactive || not Start.Orders->bOpen)
	{
		return;
	}
	if (not Run.bCut || Run.Connection != Start.Slots.Generation || Resume.Host.Generation != Run.Connection
		|| Cut.Tick != Run.CutTick || Cut.Simulation != Run.CutMs || not Controller->IsLocalController()
		|| Start.Owner->Local.Seat != FRTSMatchSlots::Guest || not Start.Owner->Mirror.Ready()
		|| not FRTSPlayerStates::CanControlInMatch(Controller, FRTSMatchSlots::Guest)
		|| FRTSPlayerStates::CanControlInMatch(Controller, FRTSMatchSlots::Host))
	{
		Finish(TEXT("nine_return_rights_generation_or_unexpected_order"));
		return;
	}
	// The replacement skips the initial roster drive. Start its case clock once rights and orders are live.
	if (M_Step == EStep::Start)
	{
		Advance(EStep::Move);
	}
	if (not Run.bReleased)
	{
		ASquadController* Source = nullptr;
		FPDMergeSourceSnapshot Link;
		const auto& Squads = Channel->GetClientSquads();
		for (const auto& Entry : Squads.GetRoster().GetSquads())
		{
			auto* Candidate = Cast<ASquadController>(Squads.FindSquadActor(Entry.Key));
			FPDMergeSourceSnapshot CandidateLink;
			if (not GuestUnit(Candidate, PDMerge::Crawler) || not PDMerge::Net::ReadGuestSource(*Candidate, CandidateLink)
				|| CandidateLink.ClosedMembers != LeftAtCut || CandidateLink.Phase != EPDMergePhase::Feeding
				|| not GuestUnit(CandidateLink.Host.Get(), PDMerge::QuillWalker))
			{
				continue;
			}
			if (Source && Source != Candidate)
			{
				Finish(TEXT("nine_ambiguous_return_source"));
				return;
			}
			Source = Candidate;
			Link = CandidateLink;
		}
		AActor* Host = Link.Host.Get();
		FPDMergeSnapshot Intake;
		int32 Reserved = INDEX_NONE;
		TArray<FBody> Bodies;
		if (not Source || not Host)
		{
			M_PairWait = TEXT("return_three_closed_live_link");
		}
		else if (not PDMerge::Read(*Host, Intake) || not PDMerge::Net::ReadGuestRoom(*Host, Reserved))
		{
			M_PairWait = TEXT("return_host_snapshot_or_room_grant");
		}
		else if (not LookupPair(Start, *Host, *Source, Run.HostKey, Run.SourceKey))
		{
			M_PairWait = TEXT("return_order_addresses");
		}
		else if (not ReadBodies(Start, *Source, Run.Squad, Bodies))
		{
			M_PairWait = TEXT("return_drawn_originals");
		}
		else if (not SameContact(Intake, Link, *Host))
		{
			M_PairWait = TEXT("return_matching_donor_and_window");
		}
		else
		{
			M_PairWait = nullptr;
		}
		if (M_PairWait)
		{
			if (FPlatformTime::Seconds() >= M_NextReturnLog)
			{
				M_NextReturnLog = FPlatformTime::Seconds() + 1.;
				UE_LOG(LogTemp, Display, TEXT("PDMerge return wait=%s orders_open=1 paid=%d reserved=%d bodies=%d link=%.4f..%.4f host=%.4f..%.4f"),
					M_PairWait, Intake.Paid, Reserved, Bodies.Num(), Link.PhaseStartSeconds, Link.PhaseDueSeconds,
					Intake.FeedStartSeconds, Intake.FeedEndSeconds);
			}
			return;
		}
		const FBody* Donor = Bodies.FindByPredicate([&](const FBody& Body) { return Body.Actor.Get() == Link.FeedingMember.Get(); });
		if (Intake.Paid != DropPaid || Reserved != LeftAtCut || Bodies.Num() != LeftAtCut || not Donor
			|| not PDMerge::Net::IsGuestOriginal(*Source) || not PDMerge::Net::IsGuestOriginal(*Host)
			|| Controller->GetPrimarySelectedUnit() == Host || Controller->TSelectedPawnMasters.Contains(Cast<ASelectablePawnMaster>(Host)))
		{
			Finish(TEXT("nine_return_contact_grant_or_selection_mismatch"));
			return;
		}
		for (const FBody& Body : Bodies)
		{
			if (not Body.Actor.IsValid() || not PDMerge::Net::IsGuestOriginal(*Body.Actor.Get()))
			{
				Finish(TEXT("nine_return_original_grant_missing"));
				return;
			}
		}
		PDMerge::Net::FHostState Installed;
		if (not ReadInstalledContact(Start, *Host, Run.HostKey, Intake, Installed))
		{
			M_PairWait = TEXT("return_installed_contact_revision");
			return;
		}
		if (Installed.FeedStartMs > Run.CutMs || Run.CutMs >= Installed.FeedDueMs)
		{
			Finish(TEXT("nine_installed_interval_excludes_cut"));
			return;
		}
		UE_LOG(LogTemp, Display, TEXT("PDMerge return orders_open=1 local=%.4f window=%.4f..%.4f paid=%d"),
			GetWorld()->GetTimeSeconds(), Intake.FeedStartSeconds, Intake.FeedEndSeconds, Intake.Paid);
		Run.Paid = Intake.Paid;
		Run.Host = Host;
		Run.Source = Source;
		Run.Remaining = Bodies;
		Run.bReleased = true;
		LogReturnNine(TEXT("nine_guest_restored"), Run.Connection, FString::Printf(
			TEXT("paid=%d closed=%u left=%d reserved=%d host_key=%llu source_key=%llu squad=%u bound=%s donor=%s cut_tick=%u cut_ms=%llu start_ms=%u due_ms=%u"),
			Intake.Paid, Link.ClosedMembers, Bodies.Num(), Reserved, Run.HostKey, Run.SourceKey, Run.Squad, *SlotsText(Bodies),
			*SlotText(*Donor), Cut.Tick, Cut.Simulation, Installed.FeedStartMs, Installed.FeedDueMs));
		M_StepWall = FPlatformTime::Seconds();
		return;
	}
	AActor* Host = Run.Host.Get();
	FPDMergeSnapshot Intake;
	int32 Reserved = INDEX_NONE;
	if (not GuestUnit(Host, PDMerge::QuillWalker) || Controller->GetPrimarySelectedUnit() == Host
		|| Controller->TSelectedPawnMasters.Contains(Cast<ASelectablePawnMaster>(Host)))
	{
		Finish(TEXT("nine_return_stale_selection_handoff_or_host_lost"));
		return;
	}
	M_PairWait = TEXT("return_final_host_or_room_grant");
	if (not PDMerge::Read(*Host, Intake) || not PDMerge::Net::ReadGuestRoom(*Host, Reserved))
	{
		return;
	}
	if (Intake.Paid != Run.Paid)
	{
		UE_LOG(LogTemp, Display, TEXT("PDMerge returned guest orders_open=1 paid=%d reserved=%d"), Intake.Paid, Reserved);
		if (Intake.Paid != Run.Paid + 1)
		{
			Finish(TEXT("nine_guest_skipped_or_regressed_payment"));
			return;
		}
		Run.Paid = Intake.Paid;
	}
	if (Intake.Paid < FinalPaid)
	{
		M_PairWait = TEXT("return_next_payment");
		return;
	}
	M_PairWait = TEXT("return_final_original_removal");
	if (Intake.Paid != FinalPaid || Reserved != 0 || Intake.FeedingMember.IsValid())
	{
		Finish(TEXT("nine_guest_terminal_state_mismatch"));
		return;
	}
	if (Run.Source.IsValid() || Run.Remaining.ContainsByPredicate([](const FBody& Body) { return Body.Actor.IsValid(); })
		|| Start.Orders->Resolver.Bindings.Contains(Run.SourceKey))
	{
		return;
	}
	LogReturnNine(TEXT("nine_guest_done"), Run.Connection, FString::Printf(
		TEXT("paid=%d left=0 new_merges=%d host_selected=0 host_key=%llu source_key=%llu"), Intake.Paid, Run.Submitted, Run.HostKey, Run.SourceKey));
	Finish();
}
#endif
