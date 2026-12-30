#include "PDMergePair.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRules.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PDMergePairTakeover
{
	constexpr int32 GuestLane = FRTSMatchSlots::Guest - FRTSMatchSlots::Host;
	constexpr int32 OriginalCount = 6;
	constexpr double CheckpointTravelCm = 350.0;
	constexpr double CheckpointGoalToleranceCm = 250.0;

	bool IsGuestPair(const AActor& Walker, const ASquadController& Pack)
	{
		return not Walker.IsActorBeingDestroyed() && not Pack.IsActorBeingDestroyed()
			&& PDMerge::Core::Pick(Walker) == PDMerge::QuillWalker && PDMerge::Core::Pick(Pack) == PDMerge::Crawler
			&& PDMerge::Core::Owner(Walker) == FRTSMatchSlots::Guest && PDMerge::Core::Owner(Pack) == FRTSMatchSlots::Guest;
	}

	bool IsEmpty(const FPDMergeSnapshot& Intake)
	{
		return Intake.Paid == 0 && Intake.Ripe == 0.f && Intake.FeedEndSeconds == 0.0 && not Intake.FeedingMember.IsValid();
	}

	bool NoCastOrDamage(const AActor& Walker, const FPDMergeSnapshot& Intake, const float InitialHP)
	{
		const UHealthComponent* Health = Walker.FindComponentByClass<UHealthComponent>();
		return IsValid(Health) && InitialHP > 0.f && FMath::IsNearlyEqual(Health->GetCurrentHealth(), InitialHP)
			&& not Intake.bTrialSpent && Intake.Cast.Serial == 0 && Intake.Cast.Shape == EPDGiftShape::None;
	}
}

void UPDMergePair::AdvanceTakeover(const ETakeoverStep Step)
{
	M_Takeover.Step = Step;
	M_StepWall = FPlatformTime::Seconds();
}

const TCHAR* UPDMergePair::TakeoverTimeoutReason() const
{
	switch (M_Takeover.Step)
	{
	case ETakeoverStep::Checkpoint: return TEXT("missing_evidence_takeover_guest_checkpoint_or_move");
	case ETakeoverStep::GuestWatching: return TEXT("missing_evidence_takeover_runner_drop");
	case ETakeoverStep::Probe: return TEXT("missing_evidence_takeover_predelegation_denial");
	case ETakeoverStep::DropReady: return TEXT("missing_evidence_takeover_guest_loss");
	case ETakeoverStep::Lost: return TEXT("missing_evidence_takeover_delegation_or_unpause");
	case ETakeoverStep::Feeding: return M_Takeover.bAccepted ? TEXT("missing_evidence_takeover_single_debit")
		: TEXT("missing_evidence_takeover_accepted_receipt");
	}
	return TEXT("missing_evidence_takeover");
}

bool UPDMergePair::HasTakeoverOriginals(const ASquadController& Pack, const bool bAfterDebit) const
{
	using namespace PDMergePairTakeover;
	const auto& OriginalBodies = M_Lanes[GuestLane].Originals[0];
	const auto& Current = Pack.GetSquadUnitsForNetRoster();
	const int32 Expected = OriginalCount - (bAfterDebit ? 1 : 0);
	if (OriginalBodies.Num() != OriginalCount || Current.Num() != Expected)
	{
		return false;
	}
	int32 LiveOriginals = 0;
	for (const FBody& Body : OriginalBodies)
	{
		ASquadUnit* Member = Cast<ASquadUnit>(Body.Actor.Get());
		const bool bLive = IsValid(Member) && Member->IsUnitAlive() && not Member->IsActorBeingDestroyed();
		if (bAfterDebit && Body.Actor.HasSameIndexAndSerialNumber(M_Takeover.Original.Actor))
		{
			if (bLive || Current.Contains(Member))
			{
				return false;
			}
			continue;
		}
		if (not bLive || not Current.Contains(Member) || PDMerge::Core::Owner(*Member) != FRTSMatchSlots::Guest
			|| (bM_Host ? not PDMerge::Core::HasPermanentOrigin(*Member) : not PDMerge::Net::IsGuestOriginal(*Member)))
		{
			return false;
		}
		++LiveOriginals;
	}
	return LiveOriginals == Expected;
}

void UPDMergePair::TickTakeoverGuest(FRTSMatchStart& Start, ACPPController& Controller)
{
	using namespace PDMergePairTakeover;
	const FLane& Lane = M_Lanes[GuestLane];
	AActor* Walker = Lane.Actors[0].Get();
	ASquadController* Pack = Cast<ASquadController>(Lane.Actors[1].Get());
	if (not IsValid(Walker) || not IsValid(Pack) || not IsGuestPair(*Walker, *Pack)
		|| not FRTSPlayerStates::CanControlInMatch(&Controller, PDMerge::Core::Owner(*Walker))
		|| not FRTSPlayerStates::CanControlInMatch(&Controller, PDMerge::Core::Owner(*Pack)))
	{
		Finish(TEXT("takeover_guest_actor_or_control_lost"));
		return;
	}
	FPDMergeSnapshot Intake;
	FPDMergeSourceSnapshot Source;
	int32 Reserved = INDEX_NONE;
	if (not PDMerge::Read(*Walker, Intake) || not PDMerge::Net::ReadGuestSource(*Pack, Source)
		|| not PDMerge::Net::ReadGuestRoom(*Walker, Reserved))
	{
		if (M_Takeover.Step == ETakeoverStep::GuestWatching)
		{
			Finish(TEXT("takeover_guest_facets_lost_after_verdict"));
		}
		return;
	}
	if (not IsEmpty(Intake) || not NoCastOrDamage(*Walker, Intake, Lane.InitialHP) || Reserved != 0
		|| Source.ClosedMembers != 0 || Source.Phase != EPDMergePhase::None)
	{
		Finish(TEXT("takeover_guest_checkpoint_not_empty"));
		return;
	}
	const bool bOriginals = PDMerge::Net::IsGuestOriginal(*Walker) && PDMerge::Net::IsGuestOriginal(*Pack)
		&& HasTakeoverOriginals(*Pack);
	if (M_Takeover.Step == ETakeoverStep::GuestWatching)
	{
		if (not bOriginals)
		{
			Finish(TEXT("takeover_guest_originals_lost_after_verdict"));
		}
		return;
	}
	ARTSNetStateChannel* Stream = Start.Channel.Get();
	FRTSOrderAddress HostAddress;
	FRTSOrderAddress PackAddress;
	if (not bOriginals || not IsValid(Stream) || not Start.Orders->Resolver.Lookup(*Stream, Walker, HostAddress)
		|| not Start.Orders->Resolver.Lookup(*Stream, Pack, PackAddress))
	{
		return;
	}
	if (HostAddress.Address.Key() != Lane.Keys[0] || PackAddress.Address.Key() != Lane.Keys[1])
	{
		Finish(TEXT("takeover_guest_checkpoint_rebound"));
		return;
	}
	FVector Ground;
	if (not GlobalAbilityHelpers::TryFindGroundLocation(Pack, M_Takeover.MoveGoal, Ground))
	{
		Finish(TEXT("takeover_guest_checkpoint_has_no_ground"));
		return;
	}
	AdvanceTakeover(ETakeoverStep::GuestWatching);
	EmitBeforeDrop();
	Move(Controller, *Pack, Ground, true);
}

void UPDMergePair::SubmitTakeoverMerge(ACPPController& Controller, ASquadController& Pack, AActor& Walker)
{
	const bool bProbe = M_Takeover.Step == ETakeoverStep::Probe;
	const auto& OriginalBodies = M_Lanes[PDMergePairTakeover::GuestLane].Originals[0];
	const FPDMergeQuote Quote = PDMerge::Quote(Pack, Walker);
	if (Quote.Result != EPDMergeResult::Allowed || Quote.Paid != 0 || Quote.Reserved != 0 || Quote.Offer.Members.IsEmpty())
	{
		Finish(TEXT("takeover_merge_quote_unavailable"));
		return;
	}
	if (bProbe)
	{
		const ASquadUnit* Front = Quote.Offer.Members[0].Get();
		const FBody* Original = IsValid(Front) ? OriginalBodies.FindByPredicate([Front](const FBody& Body)
		{
			return Body.Actor.Get() == Front;
		}) : nullptr;
		if (not Original)
		{
			Finish(TEXT("takeover_offer_member_not_original"));
			return;
		}
		M_Takeover.Original = *Original;
	}
	ASquadUnit* Member = Cast<ASquadUnit>(M_Takeover.Original.Actor.Get());
	FPDMergeOffer Offer;
	FRTSPlayerCommand Command;
	if (not IsValid(Member) || not Quote.Offer.Members.Contains(Member))
	{
		Finish(TEXT("takeover_original_no_longer_eligible"));
		return;
	}
	// The public card builder accepts an ordinary immutable offer with one eligible body.
	Offer.Members.Add(Member);
	Offer.Limit = 1;
	if (not PDMergeUI::MakeMergeCommand(&Pack, &Walker, Offer, true, Command))
	{
		Finish(TEXT("takeover_merge_command_unavailable"));
		return;
	}
	M_Takeover.Request = 0;
	M_Takeover.bTerminal = false;
	M_Takeover.bAccepted = false;
	FRTSPlayerCommandResult Result;
	FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
	if (bM_Finished)
	{
		return;
	}
	if (Result.NumAccepted != 0 || Result.PendingId != M_Takeover.Request || (not bProbe && not Result.PendingId))
	{
		Finish(TEXT("takeover_merge_router_result_mismatch"));
		return;
	}
	// An early refusal can occur in the player router before it allocates an order ID.
	M_Takeover.bTerminal |= bProbe && not Result.PendingId;
}

void UPDMergePair::TakeoverReceipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result)
{
	const bool bProbe = M_Takeover.Step == ETakeoverStep::Probe;
	if (&World != GetWorld() || bM_Finished || (not bProbe && M_Takeover.Step != ETakeoverStep::Feeding)
		|| not Result.Id || Intent.Kind != ERTSUnitOrderKind::PDMerge || Intent.Sources.Num() != 1)
	{
		return;
	}
	const FRTSMatchStart* Start = FRTSMatchStart::Find(&World);
	const FLane& Lane = M_Lanes[PDMergePairTakeover::GuestLane];
	const AActor* Pack = Lane.Actors[1].Get();
	const AActor* Walker = Lane.Actors[0].Get();
	if (not Start || not Start->Orders || not IsValid(Pack) || not IsValid(Walker)
		|| Start->Orders->Resolver.Resolve(Intent.Sources[0]) != Pack || Start->Orders->Resolver.Resolve(Intent.Target) != Walker)
	{
		return;
	}
	if ((M_Takeover.Request && M_Takeover.Request != Result.Id) || M_Takeover.bTerminal)
	{
		Finish(TEXT("takeover_repeated_merge_receipt"));
		return;
	}
	M_Takeover.Request = M_Request = Result.Id;
	if (not Result.Tick && Result.Reason == ERTSOrderReason::None && not Result.Accepted)
	{
		return;
	}
	M_Takeover.bTerminal = true;
	if (bProbe)
	{
		if (Result.Accepted || Result.Status() != ERTSOrderStatus::Rejected)
		{
			Finish(TEXT("takeover_merge_accepted_before_delegation"));
		}
		return;
	}
	const auto& Offer = Intent.PDMergeOffer;
	const FPDMergeOffer* Originals = Offer ? Offer->HostOriginals.Get() : nullptr;
	const ASquadUnit* Member = Originals && Originals->Members.Num() == 1 ? Originals->Members[0].Get() : nullptr;
	if (Result.Accepted != 1 || Result.Reason != ERTSOrderReason::None || Result.Status() != ERTSOrderStatus::Accepted
		|| not Result.Tick || not Offer || Offer->Limit != 1 || not Originals || Originals->Limit != 1 || not IsValid(Member)
		|| M_Takeover.Original.Actor.Get() != Member || not Intent.Target.Valid())
	{
		Finish(TEXT("takeover_merge_refused_or_consent_changed"));
		return;
	}
	M_Takeover.BoundHostKey = Intent.Target.Address.Key();
	M_Takeover.bAccepted = true;
}

void UPDMergePair::CheckTakeoverDebit(ASquadController& Pack, AActor& Walker, const FPDMergeSnapshot& Intake, const int32 Reserved)
{
	using namespace PDMergePairTakeover;
	FPDMergeSourceSnapshot Source;
	const USquadReinforcementComponent* Places = Pack.FindComponentByClass<USquadReinforcementComponent>();
	if (not IsValid(Places) || not PDMerge::ReadSource(Pack, Source))
	{
		return;
	}
	const int32 Paid = Intake.Paid;
	if (Paid < 0 || Paid > 1 || (M_Takeover.bSawDebit && Paid != 1) || Reserved < 0 || Paid + Reserved > 1
		|| Source.ClosedMembers != Paid || Places->GetExpectedSquadUnitCount() != OriginalCount - Paid
		|| not HasTakeoverOriginals(Pack, Paid == 1))
	{
		Finish(TEXT("takeover_wrong_or_repeated_debit"));
		return;
	}
	const double GameSeconds = PDMerge::Core::GameSeconds(GetWorld()->GetTimeSeconds());
	if (Paid == 0)
	{
		if (Intake.FeedEndSeconds > 0.0)
		{
			if (not M_Takeover.bAccepted || Intake.FeedingMember.Get() != M_Takeover.Original.Actor.Get()
				|| not Intake.FeedingMember.IsValid() || Intake.FeedEndSeconds <= Intake.FeedStartSeconds)
			{
				Finish(TEXT("takeover_unaccepted_or_wrong_feeding_member"));
				return;
			}
			M_Takeover.FeedDue = Intake.FeedEndSeconds;
		}
		else
		{
			M_Takeover.FeedDue = 0.0;
		}
		return;
	}
	if (not M_Takeover.bAccepted || not M_Takeover.Request || not M_Takeover.BoundHostKey
		|| M_Takeover.FeedDue <= 0.0 || GameSeconds + 0.001 < M_Takeover.FeedDue)
	{
		Finish(TEXT("takeover_debit_missing_accepted_contact"));
		return;
	}
	M_Takeover.bSawDebit = true;
	const UCommandData* Commands = Pack.GetIsValidCommandData();
	if (not IsValid(Commands))
	{
		Finish(TEXT("takeover_pack_command_data_lost"));
		return;
	}
	TArray<FQueueCommand> LiveOrders;
	Commands->CopyPDMergeOrders(LiveOrders);
	if (Reserved != 0 || Intake.FeedEndSeconds != 0.0 || Source.Phase != EPDMergePhase::None || not LiveOrders.IsEmpty())
	{
		M_Takeover.SettledAt = -1.0;
		return;
	}
	if (M_Takeover.SettledAt < 0.0)
	{
		M_Takeover.SettledAt = GameSeconds;
	}
	FPDMergeSettings Settings;
	if (not PDMerge::GetSettings(Walker, Settings)
		|| GameSeconds - M_Takeover.SettledAt < FMath::Max(Settings.FeedSeconds, Settings.GrowthFeedSeconds))
	{
		return;
	}
	const FRTSMatchStart* Start = FRTSMatchStart::Find(GetWorld());
	const auto* Binding = Start && Start->Orders ? Start->Orders->Resolver.Bindings.Find(M_Takeover.BoundHostKey) : nullptr;
	if (not Binding || Binding->Key.Address.Key() != M_Takeover.BoundHostKey
		|| Binding->Actor.Get() != &Walker || Binding->Owner != PDMerge::Core::Owner(Walker))
	{
		Finish(TEXT("takeover_paid_host_binding_changed"));
		return;
	}
	Log(TEXT("delegated_payment"), FString::Printf(TEXT("driver=%d owner=%d request=%u host_key=%llu paid=%d"),
		FRTSPlayerStates::GetLocalPlayer(GetWorld()), PDMerge::Core::Owner(Walker), M_Takeover.Request, M_Takeover.BoundHostKey, Paid));
	Finish();
}

void UPDMergePair::TickTakeoverHost(FRTSMatchStart& Start)
{
	using namespace PDMergePairTakeover;
	const FLane& Lane = M_Lanes[GuestLane];
	AActor* Walker = Lane.Actors[0].Get();
	ASquadController* Pack = Cast<ASquadController>(Lane.Actors[1].Get());
	if (not IsValid(Walker) || not IsValid(Pack) || not IsGuestPair(*Walker, *Pack)
		|| not PDMerge::Core::HasPermanentOrigin(*Walker) || not PDMerge::Core::HasPermanentOrigin(*Pack))
	{
		Finish(TEXT("takeover_authority_actor_or_owner_changed"));
		return;
	}
	if (not Start.bHost || not Start.Owner || not Start.Orders || not Start.Resume)
	{
		return;
	}
	ACPPController* Controller = Start.Owner->Local.Endpoint.Get();
	if (not IsValid(Controller) || not Controller->IsLocalController() || Start.Owner->Local.Seat != FRTSMatchSlots::Host
		|| FRTSPlayerStates::GetLocalPlayer(GetWorld()) != FRTSMatchSlots::Host)
	{
		return;
	}
	FPDMergeSnapshot Intake;
	const UPDMergeComponent* IntakeComponent = PDMerge::Core::Component(*Walker);
	if (not IsValid(IntakeComponent) || not PDMerge::Read(*Walker, Intake))
	{
		return;
	}
	const int32 Reserved = IntakeComponent->ReservedPoints();
	const auto& Resume = *Start.Resume;
	const int32 WalkerOwner = PDMerge::Core::Owner(*Walker);
	const int32 PackOwner = PDMerge::Core::Owner(*Pack);
	const bool bControlsWalker = FRTSPlayerStates::CanControlInMatch(Controller, WalkerOwner);
	const bool bControlsPack = FRTSPlayerStates::CanControlInMatch(Controller, PackOwner);
	const bool bDelegated = Resume.Host.Phase == ERTSReturnPhase::Delegated;
	const bool bGrantControls = Resume.Host.Grant.Controls(FRTSMatchSlots::Host, WalkerOwner);
	if (not NoCastOrDamage(*Walker, Intake, Lane.InitialHP)
		|| (not bDelegated && (bControlsWalker || bControlsPack || bGrantControls)))
	{
		Finish(TEXT("takeover_early_control_or_host_changed"));
		return;
	}
	if (M_Takeover.Step == ETakeoverStep::Feeding)
	{
		if (not bDelegated || not bControlsWalker || not bControlsPack || not bGrantControls || GetWorld()->IsPaused())
		{
			Finish(TEXT("takeover_control_lost_during_feed"));
			return;
		}
		CheckTakeoverDebit(*Pack, *Walker, Intake, Reserved);
		return;
	}
	const UPDMergeComponent* PackComponent = PDMerge::Core::Component(*Pack);
	if (not IsValid(PackComponent))
	{
		return;
	}
	if (not IsEmpty(Intake) || Reserved != 0 || PackComponent->GetClosedMembers() != 0 || not HasTakeoverOriginals(*Pack))
	{
		Finish(TEXT("takeover_paid_or_roster_changed_before_submission"));
		return;
	}
	if (M_Takeover.Step == ETakeoverStep::Checkpoint || M_Takeover.Step == ETakeoverStep::Probe)
	{
		CheckTakeoverDrop(Start, *Controller, *Pack, *Walker);
		return;
	}
	CheckDelegation(Start, *Controller, *Pack, *Walker);
}

void UPDMergePair::CheckTakeoverDrop(FRTSMatchStart& Start, ACPPController& Controller, ASquadController& Pack, AActor& Walker)
{
	using namespace PDMergePairTakeover;
	const FLane& Lane = M_Lanes[GuestLane];
	const ACPPController* Guest = Start.Owner->Remote.Endpoint.Get();
	if (Start.Resume->Host.Phase != ERTSReturnPhase::Running || not Start.Channel.IsValid()
		|| Start.Owner->Remote.Phase != EOwnerPhase::Interactive || Start.Owner->Remote.Seat != FRTSMatchSlots::Guest
		|| not IsValid(Guest) || Guest->IsLocalController()
		|| not FRTSPlayerStates::CanControlInMatch(Guest, PDMerge::Core::Owner(Walker))
		|| not FRTSPlayerStates::CanControlInMatch(Guest, PDMerge::Core::Owner(Pack)))
	{
		Finish(TEXT("takeover_guest_lost_before_checkpoint"));
		return;
	}
	if (M_Takeover.Step == ETakeoverStep::Checkpoint)
	{
		M_Takeover.bSawGuestMove |= Pack.GetActiveCommandID() == EAbilityID::IdMove;
		FVector Centre = FVector::ZeroVector;
		for (const FBody& Body : Lane.Originals[0])
		{
			Centre += Body.Actor->GetActorLocation();
		}
		Centre /= OriginalCount;
		if (M_Takeover.bSawGuestMove && FVector::DistSquared2D(Centre, Lane.MoveStart) >= FMath::Square(CheckpointTravelCm)
			&& FVector::DistSquared2D(Centre, M_Takeover.MoveGoal) <= FMath::Square(CheckpointGoalToleranceCm))
		{
			AdvanceTakeover(ETakeoverStep::Probe);
			SubmitTakeoverMerge(Controller, Pack, Walker);
		}
		return;
	}
	if (M_Takeover.bTerminal)
	{
		Log(TEXT("takeover_checkpoint"), FString::Printf(TEXT("owner=%d host_key=%llu source_key=%llu move_observed=1 host_control=0 paid=0 denied=1"),
			PDMerge::Core::Owner(Walker), Lane.Keys[0], Lane.Keys[1]));
		AdvanceTakeover(ETakeoverStep::DropReady);
	}
}

void UPDMergePair::CheckDelegation(FRTSMatchStart& Start, ACPPController& Controller, ASquadController& Pack, AActor& Walker)
{
	const auto& Resume = *Start.Resume;
	const bool bDelegated = Resume.Host.Phase == ERTSReturnPhase::Delegated;
	if (M_Takeover.Step == ETakeoverStep::DropReady && not bDelegated && Resume.Host.Phase != ERTSReturnPhase::Running)
	{
		AdvanceTakeover(ETakeoverStep::Lost);
	}
	if (not bDelegated)
	{
		return;
	}
	FRTSMatchSlots* Slots = URTSPlayerStatesSubsystem::Match(GetWorld());
	const FRTSSeatBinding* Guest = Slots ? Slots->Binding(FRTSMatchSlots::Guest) : nullptr;
	if (M_Takeover.Step != ETakeoverStep::Lost || not Guest || Guest->State != ERTSSeatState::Delegated
		|| not FRTSPlayerStates::CanControlInMatch(&Controller, PDMerge::Core::Owner(Walker))
		|| not FRTSPlayerStates::CanControlInMatch(&Controller, PDMerge::Core::Owner(Pack))
		|| not Resume.Host.Grant.Controls(FRTSMatchSlots::Host, PDMerge::Core::Owner(Walker)) || Start.Owner->Remote.Endpoint.IsValid())
	{
		Finish(TEXT("takeover_delegation_missing_or_guest_still_bound"));
		return;
	}
	if (not Start.bReleased || Resume.Blocked() || Resume.bAwaitingRights || Start.HeldByPause() || GetWorld()->IsPaused()
		|| Start.Owner->Local.Phase != EOwnerPhase::Interactive)
	{
		return;
	}
	AdvanceTakeover(ETakeoverStep::Feeding);
	SubmitTakeoverMerge(Controller, Pack, Walker);
}
#endif
