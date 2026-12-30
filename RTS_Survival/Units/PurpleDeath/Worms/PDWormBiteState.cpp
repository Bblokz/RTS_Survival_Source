// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormBiteState.h"

#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "PDWormBiteComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "TimerManager.h"

void UPDWormBiteState::InitBite(UPDWormBiteComponent& Mouth, const float WindUpSeconds)
{
	M_Mouth = &Mouth;
	M_WindUpSeconds = WindUpSeconds;
}

void UPDWormBiteState::CancelBite()
{
	if (IsValid(World))
	{
		World->GetTimerManager().ClearTimer(M_HitTimer);
	}
}

void UPDWormBiteState::FireWeaponSystem()
{
	if (not bM_ReplayingRound && FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (not IsValid(World) || not IsValid(WeaponOwner.GetObject()) || not IsValid(MeshComponent))
	{
		return;
	}
	if (not M_Mouth.IsValid())
	{
		return;
	}
	const FVector Goal = bM_NetClient ? ExplicitAimPoint : M_Mouth->FindBiteGoal();
	OnWindUp.ExecuteIfBound(Goal);
	const bool bIsReplay = bM_ReplayingRound;
	if (M_WindUpSeconds <= 0.f)
	{
		Super::FireWeaponSystem();
		return;
	}
	TWeakObjectPtr<UPDWormBiteState> WeakThis(this);
	constexpr bool bLoops = false;
	World->GetTimerManager().SetTimer(M_HitTimer, FTimerDelegate::CreateLambda([WeakThis, Goal, bIsReplay]
	{
		if (WeakThis.IsValid())
		{
			WeakThis->LandBite(Goal, bIsReplay);
		}
	}), M_WindUpSeconds, bLoops);
}

void UPDWormBiteState::LandBite(const FVector& Goal, const bool bIsReplay)
{
	if (not IsValid(World) || not IsValid(WeaponOwner.GetObject()) || not IsValid(MeshComponent) || not M_Mouth.IsValid())
	{
		return;
	}
	if (not M_Mouth->GetMayLand() || (not bM_NetClient && not M_Mouth->GetStillReachesTarget()))
	{
		return;
	}
	TGuardValue<bool> Replay(bM_ReplayingRound, bIsReplay);
	if (bM_NetClient)
	{
		// The next round may have been announced in the meantime.
		ExplicitAimPoint = Goal;
	}
	Super::FireWeaponSystem();
}
