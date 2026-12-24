// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"

float UWeaponState::NetCopy_ReloadProgress() const
{
	const UWorld* const ClockWorld = World;
	if (not HasNetMagazine() || not M_NetMagazine->Timer.Duration || not IsValid(ClockWorld))
	{
		return 0.f;
	}
	const auto* const Start = FRTSMatchStart::Find(ClockWorld);
	if (not Start || not Start->Owner)
	{
		return 0.f;
	}
	const uint64 Now = FMath::Max(Start->Owner->View.Frame.Stamp, FRTSOwnerView::Simulation(*Start));
	const auto& Timer = M_NetMagazine->Timer;
	return float(Timer.Display(Now)) / Timer.Duration;
}

bool UWeaponState::GetIsReloading() const
{
	if (not HasNetMagazine())
	{
		return bM_IsReloading;
	}
	auto& Display = *M_NetMagazine;
	const bool bVisible = Display.Timer.Duration && NetCopy_ReloadProgress() < 1.f;
	if (Display.bNeedsProof && (bVisible || not Display.Timer.Duration))
	{
		Display.bNeedsProof = false;
		FRTSNetCues::Proof(Display.Subject.Get(), TEXT("Reload"),
			FString::Printf(TEXT("%u/%u"), Display.Mount, Display.Timer.Duration));
	}
	return bVisible;
}

void UWeaponState::SetReloadPaused(const bool bPause)
{
	// The timer handle is shared with the cooldown and the burst; only a reload may be held.
	if (bM_NetClient || not bM_IsReloading || not IsValid(World))
	{
		return;
	}
	FTimerManager& TimerManager = World->GetTimerManager();
	if (bPause)
	{
		TimerManager.PauseTimer(M_WeaponTimerHandle);
		return;
	}
	TimerManager.UnPauseTimer(M_WeaponTimerHandle);
}

float UWeaponState::GetReloadProgress() const
{
	if (HasNetMagazine())
	{
		return NetCopy_ReloadProgress();
	}
	if (not bM_IsReloading || not IsValid(World))
	{
		return 0.0f;
	}
	const FTimerManager& TimerManager = World->GetTimerManager();
	const float Elapsed = TimerManager.GetTimerElapsed(M_WeaponTimerHandle);
	const float Remaining = TimerManager.GetTimerRemaining(M_WeaponTimerHandle);
	const float Total = Elapsed + Remaining;
	if (Elapsed < 0.0f || Total <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}
	return FMath::Clamp(Elapsed / Total, 0.0f, 1.0f);
}
