#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergePair.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderCodec.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRules.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftGeometry.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeReplication.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDContactWeaponComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"
#include "RTS_Survival/Units/SquadController.h"

namespace PDMergePair
{
	FVector OrdinaryGoal(int32 Lane);
	bool Centre(AActor* Pack, FVector& Out);
	float Health(const AActor& Actor);
}

namespace PDMergePairCastCase
{
	constexpr int32 MealSize = 6;
	constexpr float AimDistanceCm = 450.f;
	constexpr float SecondAimOffsetCm = 25.f;
	constexpr double PointToleranceCm = 1.1;
	constexpr uint32 ClockToleranceMs = 2;

	uint32 Millis(const double Seconds)
	{
		return uint32(FMath::RoundToInt64(Seconds * 1000.0));
	}

	bool FullyRecovered(const double WorldTime, const FPDMergeSnapshot& State, const int32 Capacity)
	{
		return PDMerge::Core::GameSeconds(WorldTime) >= State.ReadySeconds && State.Ripe == float(Capacity);
	}

	FString Point(const TCHAR* Prefix, const FVector& Position)
	{
		return FString::Printf(TEXT("%s_x=%.3f %s_y=%.3f %s_z=%.3f"),
			Prefix, Position.X, Prefix, Position.Y, Prefix, Position.Z);
	}

	bool Origin(const AActor& Host, const EPDGiftShape Shape, FVector& Out)
	{
		Out = Host.GetActorLocation();
		if (Shape == EPDGiftShape::Wire)
		{
			return true;
		}
		const APDRam* CastRam = Cast<APDRam>(&Host);
		const UPDContactWeaponComponent* Drill = IsValid(CastRam) ? CastRam->GetContactWeapon() : nullptr;
		if (Shape != EPDGiftShape::Fan || not IsValid(Drill))
		{
			return false;
		}
		Out = Drill->GetBowLocation();
		return not Out.Equals(Host.GetActorLocation());
	}
}

bool UPDMergePair::IsCastCase() const
{
	return M_Case == TEXT("Cast") || M_Case == TEXT("CastReverse");
}

const TCHAR* UPDMergePair::CastTimeoutReason() const
{
	switch (M_CastStep)
	{
	case ECastStep::PeerReady: return TEXT("missing_evidence_cast_peer_roster_or_native_move_stop");
	case ECastStep::FirstMeal: return TEXT("missing_evidence_cast_first_offer");
	case ECastStep::Trial: return TEXT("missing_evidence_cast_six_ripe_or_legal_trial");
	case ECastStep::TrialRelease: return TEXT("missing_evidence_cast_trial_receipt_visible_start_or_release");
	case ECastStep::SecondMeal: return TEXT("missing_evidence_cast_second_offer");
	case ECastStep::Full: return TEXT("missing_evidence_cast_twelve_ripe_or_recovery");
	case ECastStep::Proof: return UsesSpring() && not HasSpringProof()
		? TEXT("missing_evidence_spring_crossing_damage_venom_recross_or_install")
		: TEXT("missing_evidence_cast_full_receipt_or_both_lanes_visible_release_recovery");
	}
	return TEXT("missing_evidence_cast");
}

void UPDMergePair::AdvanceCast(const ECastStep Step)
{
	M_CastStep = Step;
	M_StepWall = FPlatformTime::Seconds();
}

void UPDMergePair::TickCast(FRTSMatchStart& Start, ACPPController& Controller, const bool bPoll)
{
	TickGuestFanCapture(Controller);
	if (bM_Finished)
	{
		return;
	}
	const int32 LocalLane = M_Seat - FRTSMatchSlots::Host;
	if (M_CastStep == ECastStep::PeerReady)
	{
		if (not bPoll || bM_WaitingReceipt)
		{
			return;
		}
		if (M_Step != EStep::OrdinaryDone)
		{
			Drive(Start, Controller);
			return;
		}
		FVector PeerCentre;
		const int32 PeerLane = 1 - LocalLane;
		if (not PDMergePair::Centre(M_Lanes[PeerLane].Actors[3].Get(), PeerCentre)
			|| FVector::DistSquared2D(PeerCentre, PDMergePair::OrdinaryGoal(PeerLane)) > FMath::Square(220.0))
		{
			return;
		}
		Log(TEXT("ordinary"), FString::Printf(TEXT("lane=%d source_key=%llu move_observed=1 stop_request=%u stop_accepted=1"),
			LocalLane, M_Lanes[LocalLane].Keys[3], M_Request));
		Advance(EStep::Meal);
		AdvanceCast(ECastStep::FirstMeal);
	}
	if (UsesSpring())
	{
		TickSpring(Start);
	}
	for (int32 LaneIndex = 0; LaneIndex < 2 && not bM_Finished; ++LaneIndex)
	{
		SampleCastLane(Start, LaneIndex);
	}
	if (bM_Finished)
	{
		return;
	}
	if (M_AimWall > 0.0)
	{
		Confirm(Controller);
		return;
	}
	if (bPoll && not bM_WaitingReceipt)
	{
		AActor* Host = M_Lanes[LocalLane].Actors[0].Get();
		if (not IsValid(Host) || not FRTSPlayerStates::CanControlInMatch(&Controller, M_Seat))
		{
			Finish(TEXT("cast_local_host_or_control_lost"));
			return;
		}
		DriveCast(Controller, *Host, LocalLane);
	}
}

void UPDMergePair::DriveCast(ACPPController& Controller, AActor& Host, const int32 LaneIndex)
{
	const FCastLane& Proof = M_CastLanes[LaneIndex];
	switch (M_CastStep)
	{
	case ECastStep::PeerReady: return;
	case ECastStep::FirstMeal:
		if (StartCastMeal(Controller, Host, LaneIndex, 0))
		{
			AdvanceCast(ECastStep::Trial);
		}
		return;
	case ECastStep::Trial:
		SubmitCast(Controller, Host, LaneIndex, 0);
		return;
	case ECastStep::TrialRelease:
		if (M_CastRequests[0] && Proof.Shots[0].bReleased)
		{
			AdvanceCast(ECastStep::SecondMeal);
		}
		return;
	case ECastStep::SecondMeal:
		if (StartCastMeal(Controller, Host, LaneIndex, 1))
		{
			AdvanceCast(ECastStep::Full);
		}
		return;
	case ECastStep::Full:
		SubmitCast(Controller, Host, LaneIndex, 1);
		return;
	case ECastStep::Proof:
		if (M_CastRequests[0] && M_CastRequests[1] && Proof.bRecovered && M_CastLanes[1 - LaneIndex].bRecovered
			&& (not UsesSpring() || HasSpringProof()))
		{
			if (UsesSpring())
			{
				LogSpringSurvivors();
			}
			Finish(GuestFanCaptureFailure());
		}
		return;
	}
}

bool UPDMergePair::StartCastMeal(ACPPController& Controller, AActor& Host, const int32 LaneIndex, const int32 PackIndex)
{
	ASquadController* Pack = Cast<ASquadController>(M_Lanes[LaneIndex].Actors[PackIndex + 1].Get());
	if (not IsValid(Pack))
	{
		Finish(TEXT("cast_original_pack_lost_before_offer"));
		return false;
	}
	FPDMergeSourceSnapshot Source;
	if (not bM_Host && not PDMerge::Net::ReadGuestSource(*Pack, Source))
	{
		return false;
	}
	return Merge(Controller, *Pack, Host, false, PDMergePairCastCase::MealSize);
}

void UPDMergePair::SubmitCast(ACPPController& Controller, AActor& Host, const int32 LaneIndex, const int32 ShotIndex)
{
	using namespace PDMergePairCastCase;
	FPDMergeSnapshot State;
	if (UsesSpring() && LaneIndex == 1 && ShotIndex == 1
		&& (not M_Spring.SquadId || not M_Spring.bRosterShown || M_Spring.LiveMask != M_Spring.InitialMask))
	{
		return;
	}
	const int32 Paid = MealSize * (ShotIndex + 1);
	if (not PDMerge::Read(Host, State) || State.Paid != Paid || State.Ripe < float(Paid)
		|| PDMerge::CanSpend(Host) != EPDMergeResult::Allowed)
	{
		return;
	}
	if (State.bTrialSpent != (ShotIndex != 0) || State.Cast.Serial || PDMerge::Core::GameSeconds(GetWorld()->GetTimeSeconds()) < State.ReadySeconds)
	{
		Finish(*FString::Printf(TEXT("cast_ready_state_mismatch Now=%.9f ReadySeconds=%.9f Ripe=%.9f"),
			GetWorld()->GetTimeSeconds(), State.ReadySeconds, State.Ripe));
		return;
	}
	const float Distance = AimDistanceCm + (ShotIndex != 0 ? SecondAimOffsetCm : 0.f);
	const FVector Aim = Host.GetActorLocation() + Host.GetActorForwardVector() * Distance;
	FVector Ground;
	if (not GlobalAbilityHelpers::TryFindGroundLocation(&Host, Aim, Ground))
	{
		Finish(TEXT("cast_ground_probe_failed"));
		return;
	}
	FPDGiftCast Preview;
	FRTSPlayerCommand Command;
	if (PDMerge::Aim(Host, Ground, Preview) != EPDMergeResult::Allowed
		|| not PDMergeUI::HasCard(Host, EAbilityID::IdPDGift, PDMergeUI::GiftSubtype)
		|| not PDMergeUI::MakeGiftCommand(&Host, Ground, PDMergeUI::GiftSubtype, Command))
	{
		Finish(TEXT("cast_card_or_aim_refused"));
		return;
	}
	if (not Expect(Host, static_cast<int32>(Command.Type)))
	{
		return;
	}
	M_CastRequestPoint = Command.Location;
	M_CastPendingShot = ShotIndex;
	AdvanceCast(ShotIndex == 0 ? ECastStep::TrialRelease : ECastStep::Proof);
	Log(TEXT("cast_send"), FString::Printf(TEXT("lane=%d host_key=%llu shot=%d paid=%d ripe_milli=%u shape=%u %s %s"),
		LaneIndex, M_ExpectedKey, ShotIndex + 1, State.Paid, Millis(State.Ripe), static_cast<uint8>(Preview.Shape),
		*Point(TEXT("aim"), Command.Location), *Point(TEXT("origin"), Preview.Origin)));
	FRTSPlayerCommandResult Result;
	FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
	if (not bM_Finished && (not Result.PendingId || M_Request != Result.PendingId))
	{
		Finish(TEXT("cast_router_did_not_issue_request"));
	}
}

void UPDMergePair::CastReceipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result)
{
	using namespace PDMergePairCastCase;
	if (&World != GetWorld() || bM_Finished)
	{
		return;
	}
	if (M_CastPendingShot == INDEX_NONE || not bM_WaitingReceipt || not Result.Id
		|| (M_Request && Result.Id != M_Request) || Intent.Type != ERTSPlayerCommandType::UnitOrder
		|| Intent.Sources.Num() != 1 || Intent.Sources[0].Address.Key() != M_ExpectedKey
		|| Intent.Flags != 0 || Intent.Subtype != PDMergeUI::GiftSubtype || Intent.Target.Address.Key() != 0
		|| not Intent.Point.Equals(M_CastRequestPoint, PointToleranceCm))
	{
		Finish(TEXT("cast_unexpected_or_duplicate_receipt"));
		return;
	}
	M_Request = Result.Id;
	if (not Result.Tick && Result.Reason == ERTSOrderReason::None && not Result.Accepted)
	{
		return;
	}
	if (Result.Status() != ERTSOrderStatus::Accepted || Result.Accepted != 1 || Result.Reason != ERTSOrderReason::None
		|| (M_CastPendingShot == 1 && M_CastRequests[0] == Result.Id))
	{
		Finish(TEXT("cast_terminal_receipt_refused_or_reused"));
		return;
	}
	M_CastRequests[M_CastPendingShot] = Result.Id;
	Log(TEXT("cast_receipt"), FString::Printf(TEXT("lane=%d host_key=%llu shot=%d request=%u tick=%u accepted=%u flags=%u %s"),
		M_Seat - FRTSMatchSlots::Host, M_ExpectedKey, M_CastPendingShot + 1, Result.Id, Result.Tick,
		Result.Accepted, Intent.Flags, *Point(TEXT("aim"), Intent.Point)));
	M_CastPendingShot = INDEX_NONE;
	bM_WaitingReceipt = false;
}

bool UPDMergePair::CheckCastNative(AActor& Host, FCastLane& Proof)
{
	ICommands* Unit = Cast<ICommands>(&Host);
	UCommandData* Data = Unit ? Unit->GetIsValidCommandData() : nullptr;
	if (not IsValid(Data) || Data->GetCurrentlyActiveCommandType() != EAbilityID::IdIdle
		|| Data->GetHasQueuedMovementCommandAfterActive() || Unit->GetActiveCommandTargetActor())
	{
		return false;
	}
	if (Proof.NativeData.IsExplicitlyNull())
	{
		Proof.NativeData = Data;
		Proof.NativeSerial = Data->GetCurrentCommandExecutionSerial();
	}
	return Proof.NativeData.Get() == Data && Proof.NativeSerial == Data->GetCurrentCommandExecutionSerial();
}

void UPDMergePair::SampleCastLane(const FRTSMatchStart& Start, const int32 LaneIndex)
{
	using namespace PDMergePairCastCase;
	FLane& Lane = M_Lanes[LaneIndex];
	AActor* Host = Lane.Actors[0].Get();
	FPDMergeSettings Settings;
	if (not IsValid(Host) || not PDMerge::GetSettings(*Host, Settings))
	{
		Finish(TEXT("cast_fixture_host_lost"));
		return;
	}
	FPDMergeSnapshot State;
	if (not PDMerge::Read(*Host, State))
	{
		return; // Loss of visibility cannot supply a checkpoint.
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const EPDMergeResult Availability = not bM_Host && LaneIndex != M_Seat - FRTSMatchSlots::Host
		? PDMerge::Core::GiftAvailability(State, PDMerge::Core::GameSeconds(Now), Settings) : PDMerge::CanSpend(*Host);
	PDMerge::Net::FHostState Observation;
	if (bM_Host)
	{
		if (PDMerge::Core::Owner(*Host) != FRTSMatchSlots::Host + LaneIndex
			|| not CheckCastNative(*Host, M_CastLanes[LaneIndex]) || State.Paid < Lane.LastPaid
			|| State.Paid > Lane.LastPaid + 1 || not FMath::IsNearlyEqual(PDMergePair::Health(*Host), Lane.InitialHP))
		{
			Finish(TEXT("cast_authority_native_queue_health_or_payment_changed"));
			return;
		}
		SampleAuthority(Lane, LaneIndex, State, Now);
		Lane.LastPaid = State.Paid;
		Observation.Header.StampMs = Millis(Now);
		Observation.Paid = State.Paid;
		Observation.RipeMilliPoints = Millis(State.Ripe);
		Observation.bTrialSpent = State.bTrialSpent;
		Observation.ReadyMs = Millis(State.ReadySeconds);
		Observation.Shape = State.Cast.Shape;
		Observation.CastSerial = State.Cast.Serial;
		Observation.CastStartMs = Millis(State.Cast.StartSeconds);
		Observation.CastEndMs = State.Cast.Serial ? Millis(State.Cast.Shape == EPDGiftShape::Wire
			? PDMergeGifts::Expiry(State.Cast, Settings) : PDMergeGifts::Arms(State.Cast, Settings)) : 0;
		Observation.Aim = State.Cast.Aim;
		Observation.Origin = State.Cast.Origin;
	}
	else
	{
		const ARTSNetStateChannel* Channel = Start.Channel.Get();
		FRTSNetWorldRecord Record;
		Record.Address = Lane.Keys[0];
		Record.Facet = static_cast<uint8>(ERTSNetFacet::PDMerge);
		Record.Version = static_cast<uint16>(State.Revision);
		if (not IsValid(Channel) || not PDMerge::Net::ReadInstalledMergeFacet(*Channel, Record)
			|| not PDMerge::Net::ReadHost(Record.Body, Settings, Observation))
		{
			return;
		}
		if (Observation.ConnectionGeneration != Start.Slots.Generation || Observation.Paid != State.Paid
			|| Observation.bTrialSpent != State.bTrialSpent || (LaneIndex != M_Seat - FRTSMatchSlots::Host
				&& (Observation.bRoom || Observation.Reserved)))
		{
			Finish(TEXT("cast_installed_projection_binding_or_privacy_mismatch"));
			return;
		}
	}
	if (not bM_Finished)
	{
		ObserveCast(LaneIndex, State, Settings, Observation, Availability);
	}
}

void UPDMergePair::ObserveCast(const int32 LaneIndex, const FPDMergeSnapshot& State, const FPDMergeSettings& Settings,
	const PDMerge::Net::FHostState& Observation, const EPDMergeResult Availability)
{
	using namespace PDMergePairCastCase;
	FCastLane& Proof = M_CastLanes[LaneIndex];
	Proof.ObservedStamp = Observation.Header.StampMs;
	Proof.ObservedSerial = Observation.CastSerial;
	const uint64 HostKey = M_Lanes[LaneIndex].Keys[0];
	if (UsesSpring() && not bM_Host && LaneIndex == 1 && Observation.SpringSerial)
	{
		ObserveInstalledSpring(Observation);
		if (bM_Finished)
		{
			return;
		}
	}
	if (Observation.Paid > MealSize * 2 || (Observation.SpringSerial && (not UsesSpring() || LaneIndex != 1))
		|| (Proof.Shots[0].StartMs && not Observation.bTrialSpent))
	{
		Finish(TEXT("cast_unexpected_spring_payment_or_trial_reset"));
		return;
	}
	if (Observation.CastSerial)
	{
		ObserveCastStart(LaneIndex, State, Settings, Observation);
		return;
	}
	const int32 ShotIndex = Proof.Shots[1].StartMs ? 1 : 0;
	FCastShot& Shot = Proof.Shots[ShotIndex];
	if (not Shot.StartMs)
	{
		return;
	}
	if (Observation.ReadyMs != Shot.ReadyMs || State.Cast.Serial != 0)
	{
		Finish(TEXT("cast_release_or_cooldown_changed"));
		return;
	}
	if (UsesSpring() && bM_Host && LaneIndex == 1 && ShotIndex == 0
		&& Observation.Header.StampMs + ClockToleranceMs < Shot.EndMs)
	{
		Finish(TEXT("spring_trial_wire_cleared_before_quiet_expiry"));
		return;
	}
	if (Observation.Header.StampMs + ClockToleranceMs < Shot.EndMs
		&& (not UsesSpring() || not AllowSpringRelease(LaneIndex, ShotIndex, Observation.Header.StampMs)))
	{
		return; // A projected timeout using the old sample is not a stamped release.
	}
	if (not Shot.bReleased)
	{
		if ((bM_Host && ShotIndex == 0 && Availability != EPDMergeResult::Spent)
			|| (ShotIndex == 1 && Availability != EPDMergeResult::Cooling))
		{
			Finish(TEXT("cast_release_missing_spent_or_cooling_state"));
			return;
		}
		if (Settings.Shape == EPDGiftShape::Wire && not Shot.bArmed)
		{
			Finish(TEXT("cast_wire_missing_active_armed_window"));
			return;
		}
		if (UsesSpring() && LaneIndex == 1 && ShotIndex == 1
			&& (Observation.Header.StampMs >= Shot.EndMs || not AllowSpringRelease(LaneIndex, ShotIndex, Observation.Header.StampMs)))
		{
			Finish(TEXT("spring_full_wire_did_not_clear_early_with_evidence"));
			return;
		}
		Shot.bReleased = true;
		Log(TEXT("cast_release"), FString::Printf(TEXT("lane=%d host_key=%llu shot=%d paid=%d stamp_ms=%u ready_ms=%u"),
			LaneIndex, HostKey, ShotIndex + 1, State.Paid, Observation.Header.StampMs, Observation.ReadyMs));
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (ShotIndex == 1 && Availability == EPDMergeResult::Allowed && not Proof.bRecovered)
	{
		if (not FullyRecovered(Now, State, Settings.Capacity))
		{
			Finish(*FString::Printf(TEXT("cast_recovered_before_full_shared_deadline Now=%.9f GameSeconds=%.9f ReadySeconds=%.9f Ripe=%.9f lane=%d"),
				Now, PDMerge::Core::GameSeconds(Now), State.ReadySeconds, State.Ripe, LaneIndex));
			return;
		}
		Proof.bRecovered = true;
		Log(TEXT("cast_recovered"), FString::Printf(TEXT("lane=%d host_key=%llu paid=%d ripe_milli=%u ready_ms=%u native_serial=%llu local_ms=%u local_ready_ms=%u"),
			LaneIndex, HostKey, State.Paid, Millis(State.Ripe), Shot.ReadyMs, Proof.NativeSerial,
			Millis(Now), Millis(State.ReadySeconds)));
	}
}

void UPDMergePair::ObserveCastStart(const int32 LaneIndex, const FPDMergeSnapshot& State, const FPDMergeSettings& Settings,
	const PDMerge::Net::FHostState& Observation)
{
	using namespace PDMergePairCastCase;
	FCastLane& Proof = M_CastLanes[LaneIndex];
	const uint32 Serial = Observation.CastSerial;
	if (Serial > 2 || (Serial == 2 && not Proof.Shots[0].bReleased))
	{
		Finish(TEXT("cast_serial_skipped_or_trial_release_not_seen"));
		return;
	}
	const uint64 HostKey = M_Lanes[LaneIndex].Keys[0];
	FCastShot& Shot = Proof.Shots[Serial - 1];
	const bool bWire = Settings.Shape == EPDGiftShape::Wire;
	const uint32 Delay = Millis(Settings.DelaySeconds);
	const uint32 Duration = Millis(Settings.DelaySeconds + (bWire ? Settings.WireLifeSeconds : 0.f));
	if (Shot.StartMs)
	{
		if (Shot.bReleased || Shot.StartMs != Observation.CastStartMs || Shot.EndMs != Observation.CastEndMs
			|| Shot.ReadyMs != Observation.ReadyMs || Shot.Aim != Observation.Aim || Shot.Origin != Observation.Origin)
		{
			Finish(TEXT("cast_replayed_or_frozen_geometry_changed"));
			return;
		}
		const double Now = GetWorld()->GetTimeSeconds();
		if (bWire && not Shot.bArmed && State.Cast.Serial == Serial && PDMergeGifts::IsArmedAt(State.Cast, Settings, Now))
		{
			Shot.bArmed = true;
			Log(TEXT("cast_armed"), FString::Printf(TEXT("lane=%d host_key=%llu shot=%u age_ms=%u"),
				LaneIndex, HostKey, Serial, Millis(Now - State.Cast.StartSeconds)));
		}
		return;
	}
	const int32 Paid = MealSize * int32(Serial);
	if (Observation.Shape != Settings.Shape || not Observation.CastStartMs
		|| Observation.Paid != Paid || Observation.RipeMilliPoints != uint32(Paid * 1000)
		|| not Observation.bTrialSpent || Observation.ReadyMs <= Observation.CastEndMs
		|| FMath::Abs(int64(Observation.CastEndMs) - int64(Observation.CastStartMs) - Duration) > ClockToleranceMs
		|| FMath::Abs(int64(Observation.ReadyMs) - int64(Observation.CastStartMs) - Millis(Settings.CooldownSeconds)) > ClockToleranceMs
		|| (Serial == 2 && Observation.CastStartMs < Proof.Shots[0].ReadyMs))
	{
		Finish(TEXT("cast_shape_payment_or_clock_mismatch"));
		return;
	}
	if (UsesSpring() && LaneIndex == 1 && Serial == 2
		&& (not M_Spring.SquadId || not M_Spring.bRosterShown || M_Spring.LiveMask != M_Spring.InitialMask))
	{
		Finish(TEXT("spring_full_cast_before_complete_shown_roster"));
		return;
	}
	// In the guest, an expired installed row alone does not establish a visible cast.
	if (State.Cast.Serial != Serial)
	{
		return;
	}
	AActor* Host = M_Lanes[LaneIndex].Actors[0].Get();
	FVector ExpectedOrigin;
	if (not State.Cast.Origin.Equals(Observation.Origin, PointToleranceCm) || not State.Cast.Aim.Equals(Observation.Aim, PointToleranceCm)
		|| (bM_Host && (not IsValid(Host) || not Origin(*Host, Settings.Shape, ExpectedOrigin)
			|| not Observation.Origin.Equals(ExpectedOrigin, PointToleranceCm))))
	{
		Finish(TEXT("cast_visible_or_authoritative_geometry_mismatch"));
		return;
	}
	Shot = {Observation.CastStartMs, Observation.CastEndMs, Observation.ReadyMs, Observation.Aim, Observation.Origin};
	Log(TEXT("cast_start"), FString::Printf(TEXT("lane=%d host_key=%llu shot=%u paid=%d ripe_milli=%u shape=%u start_ms=%u end_ms=%u ready_ms=%u stamp_ms=%u delay_ms=%u native_serial=%llu %s %s"),
		LaneIndex, HostKey, Serial, Observation.Paid, Observation.RipeMilliPoints, static_cast<uint8>(Observation.Shape),
		Shot.StartMs, Shot.EndMs, Shot.ReadyMs, Observation.Header.StampMs, Delay, Proof.NativeSerial,
		*Point(TEXT("aim"), Shot.Aim), *Point(TEXT("origin"), Shot.Origin)));
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergePairRecoveryClock, "RTS.PDMerge.Pair.CastRecoveryClock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergePairRecoveryClock::RunTest(const FString&)
{
	using namespace PDMergePairCastCase;
	FPDMergeSnapshot State;
	State.ReadySeconds = 61.284;
	State.Ripe = 12.f;
	TestFalse(TEXT("Previous gameplay millisecond is still cooling"), FullyRecovered(61.28349, State, 12));
	TestTrue(TEXT("Gameplay rounds into the ready millisecond"), FullyRecovered(61.28375, State, 12));
	TestTrue(TEXT("At the deadline"), FullyRecovered(61.284, State, 12));
	State.Ripe = 11.99999f;
	TestFalse(TEXT("Partial growth never rounds up"), FullyRecovered(61.285, State, 12));
	return true;
}
#endif
#endif
