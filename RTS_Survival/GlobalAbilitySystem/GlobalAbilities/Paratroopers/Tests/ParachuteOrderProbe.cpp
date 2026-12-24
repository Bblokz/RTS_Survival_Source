// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ParachuteOrderProbe.h"

#if RTS_WITH_MAP_TESTS

#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Paratroopers/ParachuteDescentComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/SquadMovePreview/SquadMovePreviewComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace ParachuteOrderProbePrivate
{
	constexpr float LethalDamage = 100000.f;
	constexpr float WalkingSpeed = 50.f;
	// A soldier needs a moment to get up to speed; waiting for the squad would take seconds.
	constexpr float MaxStartDelaySeconds = 0.6f;
	constexpr float MaxArrivalErrorCm = 500.f;
	constexpr float MaxStayedErrorCm = 250.f;
	constexpr float ArrivalTimeoutSeconds = 25.f;
	constexpr float StaySeconds = 4.f;
	constexpr float ArrowSettleSeconds = 0.2f;
}

FParachuteOrderProbe::FParachuteOrderProbe(ASquadController& Squad, const EParachuteOrderCase Case,
                                           const FVector& Destination)
	: M_Squad(&Squad), M_Case(Case), M_Destination(Destination)
{
	for (ASquadUnit* Soldier : Squad.GetSquadUnitsChecked())
	{
		M_Soldiers.AddDefaulted_GetRef().Soldier = Soldier;
	}
}

TArray<ASquadUnit*> FParachuteOrderProbe::GetGliders() const
{
	TArray<ASquadUnit*> Gliders;
	for (const FSoldierTrack& Track : M_Soldiers)
	{
		ASquadUnit* Soldier = Track.Soldier.Get();
		if (IsValid(Soldier) && Soldier->IsUnitAlive() && Soldier->GetIsInParachuteDrop())
		{
			Gliders.Add(Soldier);
		}
	}
	return Gliders;
}

void FParachuteOrderProbe::Tick(const float Now)
{
	ASquadController* Squad = M_Squad.Get();
	if (bM_IsDone || not IsValid(Squad))
	{
		bM_IsDone = true;
		return;
	}
	TrackSoldiers(Now);
	const TArray<ASquadUnit*> Gliders = GetGliders();
	if (M_OrderSeconds < 0.f)
	{
		const bool bHasLander = Gliders.Num() < M_Soldiers.Num();
		if (bHasLander)
		{
			GiveOrder(*Squad, Now);
		}
		return;
	}
	if (Squad->GetIsInParachuteDrop())
	{
		TickGliding(*Squad, Now);
		return;
	}
	TickLanded(*Squad, Now);
}

void FParachuteOrderProbe::TrackSoldiers(const float Now)
{
	using namespace ParachuteOrderProbePrivate;
	for (FSoldierTrack& Track : M_Soldiers)
	{
		const ASquadUnit* Soldier = Track.Soldier.Get();
		if (not IsValid(Soldier) || Soldier->GetIsInParachuteDrop())
		{
			continue;
		}
		if (Track.LandedSeconds < 0.f)
		{
			Track.LandedSeconds = Now;
			Track.LandedAt = Soldier->GetActorLocation();
			M_LastLandingSeconds = Now;
		}
		if (Track.StartedWalkingSeconds < 0.f && Soldier->GetVelocity().Size2D() > WalkingSpeed)
		{
			Track.StartedWalkingSeconds = Now;
		}
	}
}

void FParachuteOrderProbe::GiveOrder(ASquadController& Squad, const float Now)
{
	M_OrderSeconds = Now;
	for (FSoldierTrack& Track : M_Soldiers)
	{
		Track.bHadLandedAtOrder = Track.LandedSeconds >= 0.f;
	}
	constexpr bool bSetUnitToIdle = true;
	if (M_Case == EParachuteOrderCase::PatrolWaits)
	{
		bM_IsOrderAccepted = Squad.PatrolToLocation(M_Destination, bSetUnitToIdle) == ECommandQueueError::NoError;
		return;
	}
	if (M_Case == EParachuteOrderCase::PlannedMove)
	{
		const ACPPController* Controller = FRTS_Statics::GetRTSController(Squad.GetWorld());
		USquadMovePreviewComponent* Preview = IsValid(Controller)
			                                      ? Controller->FindComponentByClass<USquadMovePreviewComponent>()
			                                      : nullptr;
		uint32 IssuedCount = 0;
		bM_IsOrderAccepted = IsValid(Preview) && Preview->TryIssuePlannedMove(
			{&Squad}, M_Destination, false, FRotator::ZeroRotator, false, IssuedCount) && IssuedCount == 1;
		return;
	}
	if (M_Case == EParachuteOrderCase::AttackMove)
	{
		bM_IsOrderAccepted = Squad.AttackMoveToLocation(M_Destination, bSetUnitToIdle, FRotator::ZeroRotator) ==
			ECommandQueueError::NoError;
		return;
	}
	bM_IsOrderAccepted = Squad.MoveToLocation(M_Destination, bSetUnitToIdle, FRotator::ZeroRotator) ==
		ECommandQueueError::NoError;
}

void FParachuteOrderProbe::TrackArrows(const TArray<ASquadUnit*>& Gliders, const float Now)
{
	const bool bExpectsArrow = M_Case != EParachuteOrderCase::PatrolWaits && not bM_HasCancelled;
	// The descent component draws in its own tick, so the arrow may be one frame behind the order.
	const bool bArrowsSettled = Now - M_OrderSeconds > ParachuteOrderProbePrivate::ArrowSettleSeconds;
	const bool bCancelSettled = bM_HasCancelled &&
		Now - M_CancelSeconds > ParachuteOrderProbePrivate::ArrowSettleSeconds;
	for (const ASquadUnit* Glider : Gliders)
	{
		const UParachuteDescentComponent* Descent = Glider->FindComponentByClass<UParachuteDescentComponent>();
		if (not IsValid(Descent))
		{
			continue;
		}
		const int32 ShownLines = Descent->GetMoveArrow().GetShownLineCount();
		M_MaxArrowLines = FMath::Max(M_MaxArrowLines, ShownLines);
		if (bExpectsArrow && bArrowsSettled && ShownLines == 0)
		{
			++M_ArrowsMissing;
		}
		if (bCancelSettled && ShownLines > 0)
		{
			++M_ArrowsAfterCancel;
		}
	}
}

void FParachuteOrderProbe::TickGliding(ASquadController& Squad, const float Now)
{
	const TArray<ASquadUnit*> Gliders = GetGliders();
	TrackArrows(Gliders, Now);
	if (M_Case == EParachuteOrderCase::PatrolWaits)
	{
		for (const FSoldierTrack& Track : M_Soldiers)
		{
			bM_PatrolRanTooEarly |= Track.StartedWalkingSeconds >= 0.f;
		}
	}
	if (M_Case == EParachuteOrderCase::MoveCancelled && not bM_HasCancelled &&
		Now - M_OrderSeconds > ParachuteOrderProbePrivate::ArrowSettleSeconds)
	{
		bM_HasCancelled = true;
		M_CancelSeconds = Now;
		Squad.SetUnitToIdle();
	}
	if (M_Case == EParachuteOrderCase::LastGliderDies && not bM_HasKilledGlider && Gliders.Num() == 1)
	{
		bM_HasKilledGlider = true;
		UGameplayStatics::ApplyDamage(Gliders[0], ParachuteOrderProbePrivate::LethalDamage, nullptr, nullptr,
		                              UDamageType::StaticClass());
	}
}

void FParachuteOrderProbe::TickLanded(ASquadController& Squad, const float Now)
{
	using namespace ParachuteOrderProbePrivate;
	const float SinceLanding = Now - M_LastLandingSeconds;
	const bool bOnlyWaitsForTime = M_Case == EParachuteOrderCase::PatrolWaits ||
		M_Case == EParachuteOrderCase::MoveCancelled;
	if (bOnlyWaitsForTime)
	{
		bM_IsDone = SinceLanding >= StaySeconds;
		return;
	}
	const bool bIsIdle = Squad.GetActiveCommandID() == EAbilityID::IdIdle;
	if (bIsIdle && M_DoneSeconds < 0.f)
	{
		M_DoneSeconds = Now;
	}
	bM_IsDone = bIsIdle || SinceLanding >= ArrivalTimeoutSeconds;
}

void FParachuteOrderProbe::Report(TFunctionRef<void(bool, const FString&, const FString&)> Check) const
{
	using namespace ParachuteOrderProbePrivate;
	static const TCHAR* const CaseNames[] = {
		TEXT("Move"), TEXT("PlannedMove"), TEXT("LastGliderDies"), TEXT("PatrolWaits"), TEXT("MoveCancelled"),
		TEXT("AttackMove")
	};
	const FString Name = CaseNames[static_cast<int32>(M_Case)];
	const bool bIsMove = M_Case == EParachuteOrderCase::Move || M_Case == EParachuteOrderCase::PlannedMove ||
		M_Case == EParachuteOrderCase::LastGliderDies || M_Case == EParachuteOrderCase::AttackMove;
	ASquadController* Squad = M_Squad.Get();
	Check(IsValid(Squad) && not Squad->GetIsInParachuteDrop(), Name + TEXT(".squad_released"), FString());
	Check(bM_IsOrderAccepted, Name + TEXT(".order_accepted"), FString());
	Check(M_LastLandingSeconds > M_OrderSeconds || bM_HasKilledGlider, Name + TEXT(".order_given_during_drop"),
	      FString::Printf(TEXT("order=%.2f last_landing=%.2f"), M_OrderSeconds, M_LastLandingSeconds));
	if (not IsValid(Squad))
	{
		return;
	}
	for (const FSoldierTrack& Track : M_Soldiers)
	{
		ASquadUnit* Soldier = Track.Soldier.Get();
		if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
		{
			continue;
		}
		const float MayWalkFrom = FMath::Max(Track.LandedSeconds, M_OrderSeconds);
		const float ToDestination = FVector::Dist2D(Soldier->GetActorLocation(), M_Destination);
		const float FromLanding = FVector::Dist2D(Soldier->GetActorLocation(), Track.LandedAt);
		const FString Details = FString::Printf(
			TEXT("%s landed=%.2f walking=%.2f last_landing=%.2f to_destination=%.0f from_landing=%.0f"),
			*Soldier->GetName(), Track.LandedSeconds, Track.StartedWalkingSeconds, M_LastLandingSeconds,
			ToDestination, FromLanding);
		if (bIsMove)
		{
			Check(Track.StartedWalkingSeconds >= 0.f && Track.StartedWalkingSeconds - MayWalkFrom <= MaxStartDelaySeconds,
			      Name + TEXT(".walks_as_soon_as_landed"), Details);
			Check(ToDestination <= MaxArrivalErrorCm, Name + TEXT(".arrived"), Details);
		}
		if (M_Case == EParachuteOrderCase::PatrolWaits)
		{
			Check(Track.StartedWalkingSeconds >= 0.f, Name + TEXT(".walks_after_release"), Details);
		}
		if (M_Case == EParachuteOrderCase::MoveCancelled && not Track.bHadLandedAtOrder)
		{
			Check(FromLanding <= MaxStayedErrorCm, Name + TEXT(".stays_after_cancel"), Details);
		}
	}
	if (bIsMove)
	{
		Check(M_DoneSeconds >= 0.f, Name + TEXT(".command_finished"),
		      FString::Printf(TEXT("active=%s"), *UEnum::GetValueAsString(Squad->GetActiveCommandID())));
		Check(M_MaxArrowLines > 2 && M_ArrowsMissing == 0, Name + TEXT(".arrow_shown_while_gliding"),
		      FString::Printf(TEXT("max_lines=%d missing=%d"), M_MaxArrowLines, M_ArrowsMissing));
	}
	if (M_Case == EParachuteOrderCase::LastGliderDies)
	{
		Check(bM_HasKilledGlider, Name + TEXT(".glider_killed"), FString());
	}
	if (M_Case == EParachuteOrderCase::PatrolWaits)
	{
		Check(not bM_PatrolRanTooEarly, Name + TEXT(".waited_for_whole_squad"), FString());
		Check(M_MaxArrowLines == 0, Name + TEXT(".no_arrow"), FString());
	}
	if (M_Case == EParachuteOrderCase::MoveCancelled)
	{
		Check(bM_HasCancelled, Name + TEXT(".cancelled_in_the_air"), FString());
		Check(M_MaxArrowLines > 0 && M_ArrowsAfterCancel == 0, Name + TEXT(".arrow_gone_after_cancel"),
		      FString::Printf(TEXT("max_lines=%d after_cancel=%d"), M_MaxArrowLines, M_ArrowsAfterCancel));
	}
}

#endif
