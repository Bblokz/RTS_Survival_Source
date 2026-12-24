// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetFightPose.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Weapons/Net/WeaponReplayMath.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/WeaponStateAircraftStrafeGun.h"
#include "RTS_Survival/Weapons/BulletStream/WeaponStateBulletStream.h"
#include "RTS_Survival/Weapons/FlameThrowerWeapon/UWeaponStateFlameThrower.h"
#include "RTS_Survival/Weapons/LaserWeapon/UWeaponStateLaser.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/SovietShrapnelTurret.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponOwner/WeaponOwner.h"
#include "Components/MeshComponent.h"
#include "TimerManager.h"

namespace RTSWeaponReplay
{
	bool IsLoop(const UWeaponState& State)
	{
		return State.IsA<UWeaponStateBulletStream>() || State.IsA<UWeaponStateLaser>()
			|| State.IsA<UWeaponStateFlameThrower>();
	}
}

float UWeaponState::GetReloadSecondsLeft() const
{
	return bM_IsReloading && World ? FMath::Max(0.f, World->GetTimerManager().GetTimerRemaining(M_WeaponTimerHandle)) : 0.f;
}

void UWeaponState::NetNoteTrigger(const int32 Count, const float Interval)
{
	bM_NetLoop = RTSWeaponReplay::IsLoop(*this);
	RTS_FIGHT_WEAPON(Trigger);
	if (const auto* Shrapnel = Cast<UShrapnelWeaponState>(this); Shrapnel && Shrapnel->GetIsWallGun())
	{
		// The guest heard about this volley when its warning began.
		return;
	}
	const auto* Strafe = Cast<UWeaponStateAircraftStrafeGun>(this);
	if ((not IsA<UWeaponStateTrace>() && not IsA<UWeaponStateLaser>() && not IsA<UWeaponStateFlameThrower>()
		&& not IsA<UShrapnelWeaponState>()) || (Strafe && not Strafe->NetUsesTrace()) || not IsValid(WeaponOwner.GetObject()))
	{
		return;
	}
	if (Count == 0)
	{
		FRTSNetEventNotes::NoteTraceBurst(*this, 0, 0.f, FVector::ZeroVector);
		return;
	}
	const FVector Aim = ExplicitAimPoint.IsZero() ? WeaponOwner->GetTargetLocation(WeaponIndex) : ExplicitAimPoint;
	FRTSNetEventNotes::NoteTraceBurst(*this, Count, Interval, Aim);
}

void UWeaponState::NetCopy_PlayLaunch(const FVector& Direction, const bool bFirst)
{
	if (not bM_NetClient || not IsValid(WeaponOwner.GetObject()) || not IsValid(MeshComponent))
	{
		return;
	}
	const bool bRandom = M_WeaponFireMode == EWeaponFireMode::RandomBurst;
	if (bFirst)
	{
		bM_BurstLaunchSoundPlayed = false;
	}
	if (bFirst || bRandom || IsA<UWeaponStateLaser>() || IsA<UWeaponStateFlameThrower>())
	{
		CreateLaunchVfx(GetLaunchAndForwardVector().Key, Direction, not bRandom || bM_CreateShellCaseOnEachRandomBurst);
	}
	else
	{
		DrawBatchedSmallArmsMuzzleForBurstRound();
	}
	if ((bFirst || WeaponData.bPlayFireAnimationPerBurstRound) && (IsA<URailgunWeaponState>() || GetShouldPlayWeaponAnimationBeforeFire())
		&& IsValid(WeaponOwner.GetObject()))
	{
		WeaponOwner->PlayWeaponAnimation(WeaponIndex, M_WeaponFireMode, WeaponData.WeaponCalibre);
	}
}

void UWeaponState::NetCopy_PlayRound(const bool bFirst)
{
	if (not FRTSNetRole::GetIsConnectedClient(World) || not IsValid(WeaponOwner.GetObject()) || not IsValid(MeshComponent))
	{
		return;
	}
	if (const auto* Goal = bM_NetLoop ? M_NetLoopActor.Get() : nullptr)
	{
		ExplicitAimPoint = Goal->GetActorLocation();
	}
	if (auto* Shrapnel = Cast<UShrapnelWeaponState>(this); Shrapnel && Shrapnel->GetIsWallGun())
	{
		Shrapnel->NetCopy_ShowWarning(true);
		return;
	}
	const FVector Direction = (ExplicitAimPoint - GetLaunchAndForwardVector().Key).GetSafeNormal();
	NetCopy_PlayLaunch(Direction, bFirst);
	TGuardValue<bool> ReplayRound(bM_ReplayingRound, true);
	if (auto* Multi = Cast<UWeaponStateMultiTrace>(this))
	{
		Multi->NetCopy_RegularTrace();
		return;
	}
	if (IsA<UWeaponStateTrace>() || IsA<UWeaponStateBulletStream>() || IsA<UShrapnelWeaponState>())
	{
		FireWeaponSystem();
	}
}

void UWeaponState::NetCopy_PlayBurst(const int32 NumRounds, const float Interval, const FVector& AimPoint, const float Late,
                                     const double HostSeconds, AActor& SourceActor)
{
	if (not bM_NetClient || not World || HostSeconds < M_NetBurstTime)
	{
		return;
	}
	M_NetBurstTime = HostSeconds;
	NetCopy_WakePose();
	if (NumRounds == 0)
	{
		World->GetTimerManager().ClearTimer(M_NetRounds);
		if (auto* Shrapnel = Cast<UShrapnelWeaponState>(this); Shrapnel && Shrapnel->GetIsWallGun())
		{
			Shrapnel->NetCopy_ShowWarning(false);
		}
		return;
	}
	const int32 First = RTSWeaponReplay::FirstRound(NumRounds, Interval, Late);
	// A late weapon swap can delay a trigger beyond its lifetime after event dispatch.
	constexpr float TriggerLifetime = 0.25f;
	if (First >= NumRounds || Late > TriggerLifetime || not SourceActor.IsUnitAlive())
	{
		return;
	}
	World->GetTimerManager().ClearTimer(M_NetRounds);
	ExplicitAimPoint = AimPoint;
	if (M_WeaponFireMode == EWeaponFireMode::RandomBurst && not bM_CreateShellCaseOnEachRandomBurst)
	{
		WeaponShellCase.SpawnShellCaseStartRandomBurst(NumRounds - First);
	}
	if (FRTSNetSmokeFight::Enabled() && IsValid(WeaponOwner.GetObject()) && IsValid(MeshComponent))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_BURST_PLAY stamp=%.4f late=%.5f rounds=%d"),
			HostSeconds, Late, NumRounds - First);
	}
	NetCopy_PlayRound(true);
	if (First + 1 >= NumRounds || Interval <= 0.f)
	{
		return;
	}
	const double Start = World->GetTimeSeconds() - Late;
	const TWeakObjectPtr<UWeaponState> WeakState(this);
	const TWeakObjectPtr<AActor> WeakSource(&SourceActor);
	FTimerDelegate Tick = FTimerDelegate::CreateWeakLambda(this, [WeakState, WeakSource, Start, NumRounds, Interval, Last = First]() mutable
	{
		UWeaponState* const State = WeakState.Get();
		if (not State || not State->World)
		{
			return;
		}
		AActor* const Shooter = WeakSource.Get();
		if (not Shooter || not Shooter->IsUnitAlive())
		{
			State->World->GetTimerManager().ClearTimer(State->M_NetRounds);
			return;
		}
		const float Age = State->World->GetTimeSeconds() - Start;
		const int32 Round = RTSWeaponReplay::FirstRound(NumRounds, Interval, Age + KINDA_SMALL_NUMBER);
		if (Round >= NumRounds - 1)
		{
			State->World->GetTimerManager().ClearTimer(State->M_NetRounds);
		}
		if (Round > Last && Round < NumRounds)
		{
			Last = Round;
			State->NetCopy_PlayRound(false);
		}
	});
	World->GetTimerManager().SetTimer(M_NetRounds, Tick, Interval, true, (First + 1) * Interval - Late);
}

void UWeaponState::NetCopy_SetLoopFiring(const bool bFiring, const FVector& AimPoint)
{
	if (not bM_NetClient || not World || not RTSWeaponReplay::IsLoop(*this))
	{
		return;
	}
	ExplicitAimPoint = AimPoint;
	// Laser and flame use timed pulses. Their virtual CreateLaunchVfx starts and stops the entire
	// beam/flame, without entering the gameplay iteration timers. Never invent pulses on cooldown.
	if (IsA<UWeaponStateLaser>() || IsA<UWeaponStateFlameThrower>())
	{
		bM_NetLoop = bFiring;
		RTS_NET_WEAPON_WRITE(Loop);
		return;
	}
	if (bM_NetLoop == bFiring)
	{
		return;
	}
	bM_NetLoop = bFiring;
	RTS_NET_WEAPON_WRITE(Loop);
	if (not bFiring)
	{
		World->GetTimerManager().ClearTimer(M_NetRounds);
		OnStopFire();
		return;
	}
	M_NetLoopRound = 0;
	NetCopy_PlayLoopRound();
	constexpr float MinimumInterval = 0.02f;
	const float Period = FMath::Max(MinimumInterval, M_BurstCooldown > 0 ? M_BurstCooldown : WeaponData.BaseCooldown);
	World->GetTimerManager().SetTimer(M_NetRounds, FTimerDelegate::CreateUObject(this, &UWeaponState::NetCopy_PlayLoopRound),
	                                  Period, true);
}

void UWeaponState::NetCopy_PlayLoopRound()
{
	// The host only says that the gun is firing. Count its bursts here: the casings, the recoil and the gunner's
	// montage belong to the first round of a burst and would restart every few hundredths of a second otherwise.
	const bool bBurstStart = M_NetLoopRound % FMath::Max(1, M_MaxBurstAmount) == 0;
	++M_NetLoopRound;
	if (IsValid(MeshComponent))
	{
		FRTSNetCues::ProofSome(MeshComponent->GetOwner(), bBurstStart ? TEXT("stream_burst") : TEXT("stream_round"));
	}
	if (bBurstStart && M_WeaponFireMode == EWeaponFireMode::RandomBurst && not bM_CreateShellCaseOnEachRandomBurst)
	{
		WeaponShellCase.SpawnShellCaseStartRandomBurst(M_MaxBurstAmount);
	}
	NetCopy_PlayRound(bBurstStart);
}
