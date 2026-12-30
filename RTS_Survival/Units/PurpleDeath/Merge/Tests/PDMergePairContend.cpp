#include "PDMergePair.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PDMergePairContend
{
	constexpr int32 Full = 12;
	constexpr int32 Seed = 6;
	constexpr int32 First = 4;
	constexpr int32 Second = 2;
	constexpr double MarkerRadius = 250.;
	constexpr double EndRadius = 420.;

	uint32 Tick(const FRTSMatchStart& Start, const bool bAuthority)
	{
		return bAuthority ? Start.SimulationTick() : Start.HostTick;
	}

	bool Near(const ASquadController& Pack, const FVector& Goal, const double Radius)
	{
		FVector Centre = FVector::ZeroVector;
		int32 Count = 0;
		for (const ASquadUnit* Member : Pack.GetSquadUnitsForNetRoster())
		{
			if (IsValid(Member) && not Member->IsActorBeingDestroyed())
			{
				Centre += Member->GetActorLocation();
				++Count;
			}
		}
		return Count && FVector::DistSquared2D(Centre / Count, Goal) <= FMath::Square(Radius);
	}

	FVector MarkerGoal(const AActor& Other)
	{
		// The guest can still be gathering its 700 cm pad baseline when the host moves.
		constexpr double MarkerTravelCm = 420.;
		return Other.GetActorLocation() + FVector(1600., MarkerTravelCm, 0.);
	}

	FVector Guard(const AActor& Other)
	{
		return Other.GetActorLocation() + FVector(1600., -2100., 0.);
	}

	FVector Exit(const AActor& ContestedRam)
	{
		return ContestedRam.GetActorLocation() + FVector(1650., 1600., 0.);
	}

	FVector FirstExit(const AActor& ContestedRam)
	{
		return ContestedRam.GetActorLocation() + FVector(-1300., 1700., 0.);
	}
}

bool UPDMergePair::IsContendCase() const
{
	return M_Case == TEXT("Contend") || M_Case == TEXT("ContendReverse");
}

int32 UPDMergePair::ContendRamLane() const
{
	return M_Case == TEXT("ContendReverse") ? 1 : 0;
}

void UPDMergePair::TickContend(FRTSMatchStart& Start, ACPPController& Controller, const bool bPoll)
{
	using namespace PDMergePairContend;
	const int32 RamLane = ContendRamLane();
	FLane& Lane = M_Lanes[RamLane];
	const FLane& Other = M_Lanes[1 - RamLane];
	AActor* ContestedRam = Lane.Actors[0].Get();
	AActor* PeerHost = Other.Actors[0].Get();
	auto* GuardPack = Cast<ASquadController>(Other.Actors[3].Get());
	auto* Challenger = Cast<ASquadController>(Lane.Actors[3].Get());
	auto* Leader = Cast<ASquadController>(Lane.Actors[2].Get());
	if (not IsValid(Leader) || not IsValid(ContestedRam) || not IsValid(PeerHost) || not IsValid(GuardPack) || not IsValid(Challenger)
		|| PDMerge::Core::Owner(*ContestedRam) != FRTSMatchSlots::Host + RamLane
		|| PDMerge::Core::Owner(*GuardPack) != FRTSMatchSlots::Host + 1 - RamLane
		|| PDMerge::Core::Owner(*Leader) != PDMerge::Core::Owner(*ContestedRam)
		|| PDMerge::Core::Owner(*Challenger) != PDMerge::Core::Owner(*ContestedRam)
		|| PDMerge::Core::Pick(*ContestedRam) != PDMerge::Ram)
	{
		Finish(TEXT("contend_lost_actor_or_owner"));
		return;
	}
	FPDMergeSnapshot State;
	if (not PDMerge::Read(*ContestedRam, State))
	{
		return;
	}
	FContend& Run = M_Contend;
	int32 Reserved = INDEX_NONE;
	if (bM_Host)
	{
		const auto* Intake = PDMerge::Core::Component(*ContestedRam);
		if (not IsValid(Intake))
		{
			Finish(TEXT("contend_no_intake"));
			return;
		}
		Reserved = Intake->ReservedPoints();
		ObserveContendAuthority(Start, State, Reserved);
		if (bM_Finished)
		{
			return;
		}
		FPDMergeSourceSnapshot Foreign;
		UCommandData* Card = GuardPack->GetIsValidCommandData();
		if (not Card || not PDMerge::ReadSource(*GuardPack, Foreign) || Foreign.Host.IsValid()
			|| Foreign.Phase != EPDMergePhase::None || Foreign.ClosedMembers != 0
			|| GuardPack->GetHasCommandInQueue(EAbilityID::IdPDMerge))
		{
			Finish(TEXT("contend_foreign_lease_or_queue_changed"));
			return;
		}
		const TOptional<FVector> MoveGoal = Card->GetLastMoveGoal();
		const bool bGuardMove = Card->GetCurrentActiveCommand() == EAbilityID::IdMove && MoveGoal.IsSet()
			&& FVector::DistSquared2D(MoveGoal.GetValue(), Guard(*PeerHost)) <= FMath::Square(EndRadius);
		if (Run.bMarker && bGuardMove && not Run.GuardSerial)
		{
			Run.GuardSerial = Card->GetCurrentCommandExecutionSerial();
			const auto* SeedPack = Cast<ASquadController>(Lane.Actors[1].Get());
			FPDMergeSourceSnapshot Feeding;
			if (not Run.GuardSerial || State.Paid < 1 || State.Paid >= Seed || not IsValid(SeedPack)
				|| not PDMerge::ReadSource(*SeedPack, Feeding) || Feeding.Host.Get() != ContestedRam
				|| not Intake->HasLease(*SeedPack, Feeding.ExecutionSerial))
			{
				Finish(TEXT("contend_guard_outside_live_seed_window"));
				return;
			}
			Log(TEXT("contend_guard"), FString::Printf(TEXT("step=start source_key=%llu serial=%llu paid=%d tick=%u"),
				Other.Keys[3], Run.GuardSerial, State.Paid, Start.SimulationTick()));
		}
		const bool bAtGuard = Near(*GuardPack, Guard(*PeerHost), EndRadius);
		if (Run.GuardSerial && not Run.bGuardArrived && not bAtGuard
			&& (not bGuardMove || Card->GetCurrentCommandExecutionSerial() != Run.GuardSerial))
		{
			Finish(TEXT("contend_guard_move_interrupted"));
			return;
		}
		if (Run.GuardSerial && bAtGuard && not Run.bGuardArrived)
		{
			Run.bGuardArrived = true;
			Log(TEXT("contend_guard"), FString::Printf(TEXT("step=arrive source_key=%llu serial=%llu paid=%d tick=%u"),
				Other.Keys[3], Run.GuardSerial, State.Paid, Start.SimulationTick()));
		}
		if (not Run.bExitQueued)
		{
			UCommandData* ExitCard = Challenger->GetIsValidCommandData();
			if (ExitCard && ExitCard->GetCurrentActiveCommand() == EAbilityID::IdPDMerge
				&& ExitCard->GetHasQueuedMovementCommandAfterActive())
			{
				Run.bExitQueued = true;
				Log(TEXT("contend_exit_queue"), FString::Printf(TEXT("source_key=%llu serial=%llu paid=%d tick=%u"),
					Lane.Keys[3], ExitCard->GetCurrentCommandExecutionSerial(), State.Paid, Start.SimulationTick()));
			}
		}
	}
	else
	{
		if (State.Paid > Run.LastPaid)
		{
			Run.LastPaid = State.Paid;
			M_StepWall = FPlatformTime::Seconds();
		}
		int32 RoomProjection = 0;
		if (M_Seat == FRTSMatchSlots::Host + RamLane && PDMerge::Net::ReadGuestRoom(*ContestedRam, RoomProjection))
		{
			Reserved = RoomProjection;
		}
	}
	if (not Run.bMarker && Near(*GuardPack, MarkerGoal(*PeerHost), MarkerRadius))
	{
		Run.bMarker = true;
		if (bM_Host)
		{
			Log(TEXT("contend_marker"), FString::Printf(TEXT("source_key=%llu paid=%d tick=%u"),
				Other.Keys[3], State.Paid, Start.SimulationTick()));
		}
	}
	if (not bPoll)
	{
		return;
	}
	if (Run.Pending == EContendOrder::None)
	{
		DriveContend(Start, Controller, State, Reserved);
	}
	if (not bM_Finished && State.Paid == Full && Near(*GuardPack, Guard(*PeerHost), EndRadius)
		&& Near(*Leader, FirstExit(*ContestedRam), EndRadius) && Near(*Challenger, Exit(*ContestedRam), EndRadius))
	{
		CompleteContend(Start);
	}
}

void UPDMergePair::ObserveContendAuthority(const FRTSMatchStart& Start, const FPDMergeSnapshot& State, const int32 Reserved)
{
	using namespace PDMergePairContend;
	FLane& Lane = M_Lanes[ContendRamLane()];
	FContend& Run = M_Contend;
	if (State.Paid < Run.LastPaid || State.Paid > Run.LastPaid + 1 || Reserved < 0 || State.Paid + Reserved > Full)
	{
		Finish(TEXT("contend_nonmonotonic_payment_or_capacity"));
		return;
	}
	if (State.Paid != Run.LastPaid)
	{
		const int32 Group = State.Paid <= Seed ? 0 : State.Paid <= Seed + First ? 1 : 2;
		const FBody& Body = Lane.DebitMember;
		auto* Original = Cast<ASquadUnit>(Body.Actor.Get());
		const uint32 Bit = 1u << Body.Slot;
		if (Lane.DebitSquadId != Lane.SquadIds[Group] || Lane.DebitDue <= 0.0
			|| GetWorld()->GetTimeSeconds() + 0.001 < Lane.DebitDue
			|| (IsValid(Original) && Original->IsUnitAlive() && not Original->IsActorBeingDestroyed())
			|| (Run.PaidMasks[Group] & Bit) != 0)
		{
			Finish(TEXT("contend_wrong_original_duplicate_or_order"));
			return;
		}
		Run.PaidMasks[Group] |= Bit;
		Log(TEXT("contend_debit"), FString::Printf(TEXT("paid=%d reserved=%d tick=%u host_key=%llu source_key=%llu squad=%u slot=%u slot_gen=%u"),
			State.Paid, Reserved, Start.SimulationTick(), Lane.Keys[0], Lane.Keys[Group + 1],
			Lane.DebitSquadId, Body.Slot, Body.Generation));
		Run.LastPaid = State.Paid;
		M_StepWall = FPlatformTime::Seconds();
	}
	Lane.DebitDue = 0.0;
	const ASquadUnit* Member = State.FeedingMember.Get();
	if (State.FeedEndSeconds > 0.0 && IsValid(Member))
	{
		const int32 Group = State.Paid < Seed ? 0 : State.Paid < Seed + First ? 1 : 2;
		const FBody* Body = Lane.Originals[Group].FindByPredicate([Member](const FBody& Item) { return Item.Actor.Get() == Member; });
		if (not Body || State.Paid == Full)
		{
			Finish(TEXT("contend_contact_wrong_claim"));
			return;
		}
		Lane.DebitMember = *Body;
		Lane.DebitSquadId = Lane.SquadIds[Group];
		Lane.DebitDue = State.FeedEndSeconds;
	}
	FPDMergeSourceSnapshot Leader, Challenger;
	auto* FirstPack = Cast<ASquadController>(Lane.Actors[2].Get());
	auto* SecondPack = Cast<ASquadController>(Lane.Actors[3].Get());
	if (not IsValid(FirstPack) || not IsValid(SecondPack)
		|| PDMerge::Core::Owner(*FirstPack) != PDMerge::Core::Owner(*SecondPack)
		|| not PDMerge::ReadSource(*FirstPack, Leader) || not PDMerge::ReadSource(*SecondPack, Challenger))
	{
		Finish(TEXT("contend_claim_source_lost"));
		return;
	}
	if (not Run.bRace && Challenger.Phase != EPDMergePhase::None)
	{
		AActor* ContestedRam = Lane.Actors[0].Get();
		const auto* Intake = PDMerge::Core::Component(*ContestedRam);
		if (State.Paid < Seed || State.Paid >= Seed + First || State.Paid + Reserved != Full
			|| Leader.Phase == EPDMergePhase::None || Challenger.Phase != EPDMergePhase::Waiting
			|| Leader.Host.Get() != ContestedRam || Challenger.Host.Get() != ContestedRam
			|| not Intake->HasLease(*FirstPack, Leader.ExecutionSerial)
			|| not Intake->HasLease(*SecondPack, Challenger.ExecutionSerial))
		{
			Finish(TEXT("contend_missing_overlapping_claims"));
			return;
		}
		Run.bRace = true;
		Log(TEXT("contend_race"), FString::Printf(TEXT("paid=%d reserved=%d tick=%u host_key=%llu first_key=%llu second_key=%llu first_serial=%llu second_serial=%llu"),
			State.Paid, Reserved, Start.SimulationTick(), Lane.Keys[0], Lane.Keys[2], Lane.Keys[3],
			Leader.ExecutionSerial, Challenger.ExecutionSerial));
	}
}

void UPDMergePair::DriveContend(FRTSMatchStart& Start, ACPPController& Controller, const FPDMergeSnapshot& State,
	const int32 Reserved)
{
	using namespace PDMergePairContend;
	FContend& Run = M_Contend;
	const auto Done = [&Run](EContendOrder Order) { return Run.Requests[static_cast<uint8>(Order)] != 0; };
	const int32 RamLane = ContendRamLane();
	const FLane& Lane = M_Lanes[RamLane];
	const bool bOwner = M_Seat == FRTSMatchSlots::Host + RamLane;
	if (not bOwner)
	{
		if (not Done(EContendOrder::Mark))
		{
			SubmitContend(Start, Controller, EContendOrder::Mark);
		}
		else if (Run.bMarker && State.Paid >= 1 && State.Paid < Seed)
		{
			if (not Done(EContendOrder::Guard))
			{
				SubmitContend(Start, Controller, EContendOrder::Guard);
			}
			else if (not Run.bForeignRefused && (not bM_Host || (Run.GuardSerial && not Run.bGuardArrived)))
			{
				const FLane& Other = M_Lanes[1 - RamLane];
				const auto* Pack = Cast<ASquadController>(Other.Actors[3].Get());
				if (not Near(*Pack, Guard(*Other.Actors[0].Get()), EndRadius))
				{
					Run.AttemptPaid = State.Paid;
					SubmitContend(Start, Controller, EContendOrder::Foreign);
				}
			}
		}
		return;
	}
	AActor& ContestedRam = *Lane.Actors[0].Get();
	if (not Done(EContendOrder::Seed))
	{
		auto* Source = Cast<ASquadController>(Lane.Actors[1].Get());
		if (Run.bMarker && State.Paid == 0 && IsValid(Source)
			&& PDMerge::Quote(*Source, ContestedRam).Offer.Limit == Seed)
		{
			SubmitContend(Start, Controller, EContendOrder::Seed);
		}
	}
	else if (State.Paid == Seed && Reserved == 0 && not Done(EContendOrder::First))
	{
		auto* GuardPack = Cast<ASquadController>(M_Lanes[1 - RamLane].Actors[3].Get());
		AActor& Other = *M_Lanes[1 - RamLane].Actors[0].Get();
		auto* Source = Cast<ASquadController>(Lane.Actors[2].Get());
		if (Near(*GuardPack, Guard(Other), EndRadius) && PDMerge::Quote(*Source, ContestedRam).Offer.Limit == Seed)
		{
			SubmitContend(Start, Controller, EContendOrder::First);
		}
	}
	else if (Done(EContendOrder::First) && not Done(EContendOrder::Second)
		&& State.Paid >= Seed && State.Paid < Seed + First && Reserved > 0 && State.Paid + Reserved == Seed + First)
	{
		auto* Leader = Cast<ASquadController>(Lane.Actors[2].Get());
		auto* Challenger = Cast<ASquadController>(Lane.Actors[3].Get());
		FPDMergeSourceSnapshot Leading;
		if (PDMerge::ReadSource(*Leader, Leading) && Leading.Host.Get() == &ContestedRam && Leading.Phase != EPDMergePhase::None
			&& PDMerge::Quote(*Challenger, ContestedRam).Offer.Limit == Second)
		{
			Log(TEXT("contend_attempt"), FString::Printf(TEXT("order=second paid=%d reserved=%d tick=%u host_key=%llu source_key=%llu lead_serial=%llu"),
				State.Paid, Reserved, PDMergePairContend::Tick(Start, bM_Host), Lane.Keys[0], Lane.Keys[3], Leading.ExecutionSerial));
			SubmitContend(Start, Controller, EContendOrder::Second);
		}
	}
	else if (Done(EContendOrder::Second) && not Done(EContendOrder::Exit))
	{
		SubmitContend(Start, Controller, EContendOrder::Exit);
	}
	else if (Done(EContendOrder::Exit) && State.Paid == Full && not Done(EContendOrder::FirstExit))
	{
		SubmitContend(Start, Controller, EContendOrder::FirstExit);
	}
}

void UPDMergePair::SubmitContend(FRTSMatchStart& Start, ACPPController& Controller, const EContendOrder Order)
{
	using namespace PDMergePairContend;
	const int32 RamLane = ContendRamLane();
	FLane& Lane = M_Lanes[RamLane];
	FLane& Other = M_Lanes[1 - RamLane];
	const bool bForeign = Order == EContendOrder::Foreign;
	const bool bMerge = bForeign || Order == EContendOrder::Seed || Order == EContendOrder::First || Order == EContendOrder::Second;
	const bool bOther = bForeign || Order == EContendOrder::Mark || Order == EContendOrder::Guard;
	const int32 Group = Order == EContendOrder::Seed ? 0
		: Order == EContendOrder::First || Order == EContendOrder::FirstExit ? 1 : 2;
	FLane& SourceLane = bOther ? Other : Lane;
	auto* Pack = Cast<ASquadController>(SourceLane.Actors[Group + 1].Get());
	AActor* ContestedRam = Lane.Actors[0].Get();
	AActor* PeerHost = Other.Actors[0].Get();
	const int32 SourceSeat = FRTSMatchSlots::Host + (bOther ? 1 - RamLane : RamLane);
	if (not IsValid(Pack) || not IsValid(ContestedRam) || not IsValid(PeerHost)
		|| M_Seat != SourceSeat || PDMerge::Core::Owner(*Pack) != SourceSeat
		|| not FRTSPlayerStates::CanControlInMatch(&Controller, SourceSeat)
		|| FRTSPlayerStates::CanControlInMatch(&Controller, FRTSMatchSlots::Host + (bOther ? RamLane : 1 - RamLane)))
	{
		Finish(TEXT("contend_wrong_driver"));
		return;
	}
	FRTSPlayerCommand Command;
	if (bMerge)
	{
		FPDMergeOffer Offer;
		// Freeze the fixture's original weak identities. The second claim submits a larger consent
		// ceiling than the remaining two positions, so admission and execution must clip it.
		Offer.Limit = Order == EContendOrder::First ? First : Seed;
		if (Order == EContendOrder::Seed || Order == EContendOrder::First)
		{
			int32 Ceiling = Offer.Limit;
			Offer = PDMergeUI::TakePreviewShare(PDMerge::Quote(*Pack, *ContestedRam).Offer, Ceiling);
			if (Ceiling != 0)
			{
				Finish(TEXT("contend_legal_offer_changed"));
				return;
			}
		}
		else
		{
			for (const FBody& Body : SourceLane.Originals[Group])
			{
				ASquadUnit* Member = Cast<ASquadUnit>(Body.Actor.Get());
				if (not IsValid(Member) || (not bM_Host && not PDMerge::Net::IsGuestOriginal(*Member)))
				{
					Finish(TEXT("contend_offer_original_unavailable"));
					return;
				}
				Offer.Members.Add(Member);
			}
		}
		if (not PDMergeUI::MakeMergeCommand(Pack, ContestedRam, Offer, true, Command))
		{
			Finish(TEXT("contend_make_merge_failed"));
			return;
		}
		if (bForeign)
		{
			FRTSOrderAddress SourceKey, TargetKey;
			auto* Stream = Start.Channel.Get();
			const bool bVisible = not ContestedRam->IsHidden() && (bM_Host ? FRTSVisionBindings::CanOrder(*ContestedRam, M_Seat)
				: FRTSVisionBindings::Eligible(ContestedRam));
			if (not bVisible || not Stream || not Start.Orders->Resolver.Lookup(*Stream, Pack, SourceKey)
				|| not Start.Orders->Resolver.Lookup(*Stream, ContestedRam, TargetKey)
				|| SourceKey.Address.Key() != Other.Keys[3] || TargetKey.Address.Key() != Lane.Keys[0]
				|| (not bM_Host && (not PDMerge::Net::IsGuestOriginal(*Pack) || PDMerge::Net::IsGuestOriginal(*ContestedRam))))
			{
				Finish(TEXT("contend_foreign_gate_preconditions"));
				return;
			}
			Log(TEXT("contend_attempt"), FString::Printf(TEXT("order=foreign paid=%d tick=%u host_key=%llu source_key=%llu guard_request=%u visible=1 bound=1"),
				M_Contend.AttemptPaid, PDMergePairContend::Tick(Start, bM_Host), Lane.Keys[0], Other.Keys[3],
				M_Contend.Requests[static_cast<uint8>(EContendOrder::Guard)]));
		}
	}
	else
	{
		const FVector Goal = Order == EContendOrder::Mark ? MarkerGoal(*PeerHost)
			: Order == EContendOrder::Guard ? Guard(*PeerHost)
			: Order == EContendOrder::FirstExit ? FirstExit(*ContestedRam) : Exit(*ContestedRam);
		Command.Type = ERTSPlayerCommandType::MoveUnits;
		Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, Order != EContendOrder::Exit);
		auto& Unit = Command.Units.AddDefaulted_GetRef();
		Unit.Unit.Actor = Pack;
		if (not GlobalAbilityHelpers::TryFindGroundLocation(Pack, Goal, Unit.Location))
		{
			Finish(TEXT("contend_move_goal_has_no_ground"));
			return;
		}
		Command.Location = Unit.Location;
	}
	M_Contend.Pending = Order;
	M_Contend.PendingId = 0;
	bM_WaitingReceipt = true;
	FRTSPlayerCommandResult Result;
	FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
	if (bM_Finished)
	{
		return;
	}
	if (bForeign && not bM_Host)
	{
		if (Result.PendingId || not M_Contend.bForeignRefused)
		{
			Finish(TEXT("contend_guest_foreign_escaped_local_gate"));
		}
	}
	else if (not Result.PendingId || (M_Contend.PendingId && Result.PendingId != M_Contend.PendingId))
	{
		Finish(TEXT("contend_missing_pending_request"));
	}
	else
	{
		M_Contend.PendingId = Result.PendingId;
	}
}

void UPDMergePair::ContendReceipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result)
{
	using namespace PDMergePairContend;
	FContend& Run = M_Contend;
	const EContendOrder Order = Run.Pending;
	if (&World != GetWorld() || bM_Finished || Order == EContendOrder::None)
	{
		return;
	}
	const FLane& Lane = M_Lanes[ContendRamLane()];
	const FLane& Other = M_Lanes[1 - ContendRamLane()];
	const bool bForeign = Order == EContendOrder::Foreign;
	const bool bMerge = bForeign || Order == EContendOrder::Seed || Order == EContendOrder::First || Order == EContendOrder::Second;
	const bool bOther = bForeign || Order == EContendOrder::Mark || Order == EContendOrder::Guard;
	const bool bReset = Order != EContendOrder::Exit;
	const bool bLocalForeign = bForeign && not bM_Host;
	const int32 Group = Order == EContendOrder::Seed ? 0
		: Order == EContendOrder::First || Order == EContendOrder::FirstExit ? 1 : 2;
	const FLane& SourceLane = bOther ? Other : Lane;
	const uint64 SourceKey = SourceLane.Keys[Group + 1];
	if (Intent.Type != (bMerge ? ERTSPlayerCommandType::UnitOrder : ERTSPlayerCommandType::MoveUnits)
		|| Intent.Kind != (bMerge ? ERTSUnitOrderKind::PDMerge : ERTSUnitOrderKind::None))
	{
		return;
	}
	if (bLocalForeign)
	{
		// The production emitter reports a synchronous local failure with type and kind only.
		if (Result.Id || Result.Tick || Result.Accepted || Result.Reason != ERTSOrderReason::Unavailable)
		{
			Finish(TEXT("contend_guest_foreign_wrong_refusal"));
			return;
		}
	}
	else
	{
		if (not Result.Id || (Run.PendingId && Result.Id != Run.PendingId) || Intent.Sources.Num() != 1
			|| Intent.Sources[0].Address.Key() != SourceKey
			|| Intent.Target.Address.Key() != (bMerge ? Lane.Keys[0] : 0))
		{
			return;
		}
		Run.PendingId = Result.Id;
		if (not Result.Tick && Result.Reason == ERTSOrderReason::None && not Result.Accepted)
		{
			return;
		}
		const auto ExpectedReason = bForeign ? ERTSOrderReason::Foreign : ERTSOrderReason::None;
		const auto ExpectedStatus = bForeign ? ERTSOrderStatus::Rejected : ERTSOrderStatus::Accepted;
		if (not Result.Tick || Result.Accepted != (bForeign ? 0 : 1) || Result.Reason != ExpectedReason
			|| Result.Status() != ExpectedStatus || ((Intent.Flags & RTSPlayerCommandFlags::ResetQueue) != 0) != bReset)
		{
			Finish(TEXT("contend_wrong_terminal_receipt"));
			return;
		}
	}
	Run.Pending = EContendOrder::None;
	bM_WaitingReceipt = false;
	M_StepWall = FPlatformTime::Seconds();
	if (bForeign)
	{
		auto* ContestedRam = Lane.Actors[0].Get();
		const FRTSMatchStart* Start = FRTSMatchStart::Find(&World);
		FPDMergeSnapshot After;
		if (not Start || not IsValid(ContestedRam) || not PDMerge::Read(*ContestedRam, After)
			|| After.Paid < Run.AttemptPaid || After.Paid >= Seed)
		{
			Finish(TEXT("contend_foreign_receipt_outside_seed_window"));
			return;
		}
		Run.bForeignRefused = true;
		Log(TEXT("contend_refusal"), FString::Printf(TEXT("gate=%s request=%u tick=%u seen_tick=%u paid=%d host_key=%llu source_key=%llu accepted=%u reason=%u"),
			bLocalForeign ? TEXT("guest_original") : TEXT("authority_owner"), Result.Id, Result.Tick, PDMergePairContend::Tick(*Start, bM_Host),
			After.Paid, Lane.Keys[0], SourceKey, Result.Accepted, static_cast<uint8>(Result.Reason)));
		return;
	}
	const TCHAR* Names[] = {TEXT("none"), TEXT("mark"), TEXT("guard"), TEXT("foreign"),
		TEXT("seed"), TEXT("first"), TEXT("second"), TEXT("exit"), TEXT("first_exit")};
	static_assert(UE_ARRAY_COUNT(Names) == static_cast<uint8>(EContendOrder::Count));
	const uint8 Index = static_cast<uint8>(Order);
	Run.Requests[Index] = Result.Id;
	Log(TEXT("contend_receipt"), FString::Printf(TEXT("order=%s request=%u tick=%u source_key=%llu host_key=%llu accepted=%u reason=%u reset=%d"),
		Names[Index], Result.Id, Result.Tick, SourceKey, bMerge ? Lane.Keys[0] : 0, Result.Accepted,
		static_cast<uint8>(Result.Reason), int32(bReset)));
	if (bMerge)
	{
		RecordContendConsent(Intent, Order, Names[Index], Result.Id);
	}
}

void UPDMergePair::RecordContendConsent(const FRTSOrderIntent& Intent, const EContendOrder Order,
	const TCHAR* OrderName, const uint32 Request)
{
	using namespace PDMergePairContend;
	const FLane& Lane = M_Lanes[ContendRamLane()];
	const int32 Group = Order == EContendOrder::Seed ? 0 : Order == EContendOrder::First ? 1 : 2;
	const int32 Limit = Order == EContendOrder::First ? First : Seed;
	const auto& Offer = Intent.PDMergeOffer;
	if (not Offer || Offer->Limit != Limit || Offer->Members.Num() != Limit
		|| (bM_Host ? not Offer->HostOriginals || Offer->HostOriginals->Limit != Limit
			|| Offer->HostOriginals->Members.Num() != Limit : Offer->HostOriginals.IsValid() || Offer->SquadId != Lane.SquadIds[Group]))
	{
		Finish(TEXT("contend_receipt_consent_shape"));
		return;
	}
	uint32 Seen = 0;
	for (int32 MemberIndex = 0; MemberIndex < Limit; ++MemberIndex)
	{
		const auto& Wire = Offer->Members[MemberIndex];
		const ASquadUnit* Original = bM_Host ? Offer->HostOriginals->Members[MemberIndex].Get() : nullptr;
		const FBody* Body = Lane.Originals[Group].FindByPredicate([this, Original, &Wire](const FBody& Item)
		{
			return bM_Host ? Original && Item.Actor.Get() == Original
				: Item.Slot == Wire.Slot && Item.Generation == Wire.Generation;
		});
		if (not Body || (Seen & (1u << Body->Slot)) != 0)
		{
			Finish(TEXT("contend_receipt_consent_substitution"));
			return;
		}
		Seen |= 1u << Body->Slot;
		Log(TEXT("contend_consent"), FString::Printf(TEXT("order=%s request=%u host_key=%llu source_key=%llu squad=%u slot=%u slot_gen=%u"),
			OrderName, Request, Lane.Keys[0], Lane.Keys[Group + 1], Lane.SquadIds[Group], Body->Slot, Body->Generation));
	}
}

void UPDMergePair::CompleteContend(FRTSMatchStart& Start)
{
	using namespace PDMergePairContend;
	const int32 RamLane = ContendRamLane();
	const FLane& Lane = M_Lanes[RamLane];
	const FContend& Run = M_Contend;
	const bool bOwner = M_Seat == FRTSMatchSlots::Host + RamLane;
	if (Run.Pending != EContendOrder::None || (bOwner && not Run.Requests[static_cast<uint8>(EContendOrder::FirstExit)])
		|| (not bOwner && not Run.bForeignRefused))
	{
		return;
	}
	auto* Stream = Start.Channel.Get();
	AActor* ContestedRam = Lane.Actors[0].Get();
	FPDMergeSnapshot Final;
	if (not IsValid(Stream) || not IsValid(ContestedRam) || not PDMerge::Read(*ContestedRam, Final) || Final.Paid != Full)
	{
		return;
	}
	if (bM_Host)
	{
		const auto* Intake = PDMerge::Core::Component(*ContestedRam);
		if (not Run.bRace || not Run.GuardSerial || not Run.bGuardArrived || not Run.bExitQueued
			|| Run.LastPaid != Full || not IsValid(Intake) || Intake->ReservedPoints() != 0
			|| Final.FeedingMember.IsValid() || Final.FeedEndSeconds != 0.0)
		{
			Finish(TEXT("contend_missing_authority_checkpoints"));
			return;
		}
		if (Lane.Actors[1].IsValid())
		{
			Finish(TEXT("contend_seed_not_retired"));
			return;
		}
	}
	else
	{
		const auto* SeedRoster = Stream->GetClientSquads().GetRoster().FindSquad(Lane.SquadIds[0]);
		if ((SeedRoster && SeedRoster->LiveMask != 0) || Final.FeedingMember.IsValid() || Final.FeedEndSeconds != 0.0)
		{
			return;
		}
	}

	TArray<FBody> Survivors[2][3];
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FLane& Current = M_Lanes[Index];
		for (int32 Group = 0; Group < 3; ++Group)
		{
			const bool bRamLane = Index == RamLane;
			if (bRamLane && Group == 0)
			{
				continue;
			}
			auto* Pack = Cast<ASquadController>(Current.Actors[Group + 1].Get());
			const int32 Expected = bRamLane ? Seed - (Group == 1 ? First : Second) : Seed;
			auto& Bodies = Survivors[Index][Group];
			uint32 SquadId = 0;
			if (not IsValid(Pack) || not ReadBodies(Start, *Pack, SquadId, Bodies) || Bodies.Num() != Expected)
			{
				return; // Wait for the final shown roster and its soldier puppets to agree.
			}
			if (SquadId != Current.SquadIds[Group] || PDMerge::Core::Owner(*Pack) != FRTSMatchSlots::Host + Index)
			{
				Finish(TEXT("contend_survivor_pack_replaced"));
				return;
			}
			uint32 Seen = 0;
			for (const FBody& Body : Bodies)
			{
				const uint32 Bit = 1u << Body.Slot;
				if ((Seen & Bit) || (bM_Host && bRamLane && (Run.PaidMasks[Group] & Bit))
					|| not Current.Originals[Group].ContainsByPredicate([&Body](const FBody& Original)
					{
						return Original.Slot == Body.Slot && Original.Generation == Body.Generation
							&& Original.Actor.HasSameIndexAndSerialNumber(Body.Actor);
					}))
				{
					Finish(TEXT("contend_survivor_original_replaced"));
					return;
				}
				Seen |= Bit;
			}
			if (bM_Host || (bOwner && bRamLane))
			{
				FPDMergeSourceSnapshot Source;
				const int32 Closed = bRamLane ? Seed - Expected : 0;
				if (not PDMerge::ReadSource(*Pack, Source) || Source.ClosedMembers != Closed
					|| Source.Host.IsValid() || Source.Phase != EPDMergePhase::None)
				{
					return; // Guest controller pose and the cleared source facet can arrive separately.
				}
			}
		}
	}

	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FLane& Current = M_Lanes[Index];
		for (int32 Group = 0; Group < 3; ++Group)
		{
			for (const FBody& Body : Survivors[Index][Group])
			{
				Log(TEXT("contend_survivor"), FString::Printf(TEXT("source_key=%llu squad=%u slot=%u slot_gen=%u"),
					Current.Keys[Group + 1], Current.SquadIds[Group], Body.Slot, Body.Generation));
			}
		}
	}
	Log(TEXT("contend_final"), FString::Printf(TEXT("host_key=%llu paid=%d tick=%u seed_squad=%u seed_live=0 guard_arrived=1 first_arrived=1 second_arrived=1"),
		Lane.Keys[0], Final.Paid, PDMergePairContend::Tick(Start, bM_Host), Lane.SquadIds[0]));
	Finish();
}
#endif
