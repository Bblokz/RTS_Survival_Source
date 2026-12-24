// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "BehRadixFuelInjection.h"

#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/ChassisAnimationBase/ChassisAnimInstance.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RadixFuelInjectionBehaviour
{
	// Overheat keeps the vehicle's turning: only travel and drive pull suffer.
	constexpr float OverheatTurnRateMultiplier = 1.f;
	// The behaviour component ticks every 2 s by default; the burst-to-overheat switch and the expiry need to land on
	// time (a 2 s tick would stretch the burst by up to 2 s). Only runs for the 18 s the ability is active.
	constexpr float ComponentTickIntervalSeconds = 0.1f;
}

UBehRadixFuelInjection::UBehRadixFuelInjection()
{
	BehaviourLifeTime = EBehaviourLifeTime::Timed;
	// A second activation while one runs is dropped, so the speed factor can never be applied twice.
	BehaviourStackRule = EBehaviourStackRule::Exclusive;
	bM_UsesTick = true;
	M_ComponentTickIntervalSeconds = RadixFuelInjectionBehaviour::ComponentTickIntervalSeconds;
	BehaviourIcon = EBehaviourIcon::EngineOverclocking;
	M_BuffType = EBuffDebuffType::Buff;
	M_TitleText = TEXT("Radix Fuel Injection");
	M_DisplayText = TEXT("Radixite in the fuel: much higher top speed, then the engine overheats for a moment.");
}

void UBehRadixFuelInjection::PostInitProperties()
{
	Super::PostInitProperties();
	// The lifetime is derived, so the burst and overheat durations are the only values a designer sets.
	M_LifeTimeDuration = BurstSeconds + OverheatSeconds;
}

void UBehRadixFuelInjection::OnAdded(AActor* BehaviourOwner)
{
	Super::OnAdded(BehaviourOwner);
	CacheTargets(BehaviourOwner);
	if (not GetIsValidTank())
	{
		return;
	}
	EnterBurst();
}

void UBehRadixFuelInjection::OnRemoved(AActor* BehaviourOwner)
{
	RemoveBurstSpeed();
	RemoveOverheatRestriction();
	RestoreExhaustSystem();
	M_Phase = ERadixFuelInjectionPhase::Inactive;
	Super::OnRemoved(BehaviourOwner);
}

void UBehRadixFuelInjection::OnTick(const float DeltaTime)
{
	Super::OnTick(DeltaTime);
	M_ElapsedSeconds += DeltaTime;
	if (M_Phase != ERadixFuelInjectionPhase::Burst || M_ElapsedSeconds < BurstSeconds)
	{
		return;
	}
	EnterOverheat();
}

void UBehRadixFuelInjection::NetCopy_Shown(AActor& Unit)
{
	CacheTargets(&Unit);
	const FRadixFuelExhaustLooks* const Looks = GetExhaustLooks();
	if (Looks == nullptr)
	{
		return;
	}
	SwapExhaustSystem(Looks->BurstSystem);
	Unit.GetWorldTimerManager().SetTimer(M_NetOverheatTimer, FTimerDelegate::CreateWeakLambda(this, [this]
	{
		if (const FRadixFuelExhaustLooks* const Overheat = GetExhaustLooks())
		{
			SwapExhaustSystem(Overheat->OverheatSystem);
		}
	}), BurstSeconds, false);
}

void UBehRadixFuelInjection::NetCopy_Hidden()
{
	if (const AActor* const Unit = M_Targets.Tank.Get())
	{
		Unit->GetWorldTimerManager().ClearTimer(M_NetOverheatTimer);
	}
	RestoreExhaustSystem();
}

void UBehRadixFuelInjection::CacheTargets(AActor* BehaviourOwner)
{
	M_Targets = FRadixFuelInjectionTargets();
	ATankMaster* Tank = Cast<ATankMaster>(BehaviourOwner);
	if (not IsValid(Tank))
	{
		return;
	}
	M_Targets.Tank = Tank;
	if (const AAITankMaster* Controller = Tank->GetAIController(); IsValid(Controller))
	{
		M_Targets.PathFollowing = Cast<UTrackPathFollowingComponent>(Controller->GetPathFollowingComponent());
	}
	UNiagaraComponent* Exhaust = FindExhaustComponent(*Tank);
	if (not IsValid(Exhaust))
	{
		return;
	}
	M_Targets.Exhaust = Exhaust;
	M_Targets.OriginalExhaustSystem = Exhaust->GetAsset();
}

UNiagaraComponent* UBehRadixFuelInjection::FindExhaustComponent(const ATankMaster& Tank) const
{
	// The chassis anim instance (tracked and wheeled alike) holds the exhaust the vehicle drives with.
	if (const USkeletalMeshComponent* TankMesh = Tank.GetTankMesh(); IsValid(TankMesh))
	{
		const UChassisAnimInstance* ChassisAnim = Cast<UChassisAnimInstance>(TankMesh->GetAnimInstance());
		if (IsValid(ChassisAnim) && IsValid(ChassisAnim->GetExhaustParticleComponent()))
		{
			return ChassisAnim->GetExhaustParticleComponent();
		}
	}
	// Fallback: the first Niagara component that runs one of the known exhaust systems.
	TArray<UNiagaraComponent*> NiagaraComponents;
	Tank.GetComponents<UNiagaraComponent>(NiagaraComponents);
	for (UNiagaraComponent* NiagaraComponent : NiagaraComponents)
	{
		if (IsValid(NiagaraComponent) && ExhaustLooksBySource.Contains(NiagaraComponent->GetAsset()))
		{
			return NiagaraComponent;
		}
	}
	return nullptr;
}

bool UBehRadixFuelInjection::GetIsValidTank() const
{
	if (M_Targets.Tank.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Targets.Tank", "GetIsValidTank", this);
	return false;
}

void UBehRadixFuelInjection::EnterBurst()
{
	M_Phase = ERadixFuelInjectionPhase::Burst;
	M_ElapsedSeconds = 0.f;
	ApplyBurstSpeed();
	const FRadixFuelExhaustLooks* Looks = GetExhaustLooks();
	if (Looks == nullptr)
	{
		return;
	}
	SwapExhaustSystem(Looks->BurstSystem);
}

void UBehRadixFuelInjection::EnterOverheat()
{
	M_Phase = ERadixFuelInjectionPhase::Overheat;
	RemoveBurstSpeed();
	ApplyOverheatRestriction();
	const FRadixFuelExhaustLooks* Looks = GetExhaustLooks();
	if (Looks == nullptr)
	{
		return;
	}
	SwapExhaustSystem(Looks->OverheatSystem);
}

void UBehRadixFuelInjection::ApplyBurstSpeed()
{
	UTrackPathFollowingComponent* PathFollowing = M_Targets.PathFollowing.Get();
	if (not IsValid(PathFollowing))
	{
		return;
	}
	// Multiply now, divide later: other speed modifiers that also multiply stay intact whatever their order.
	PathFollowing->SetDesiredSpeed(PathFollowing->BP_GetDesiredSpeed() * BurstSpeedMultiplier,
	                               ESpeedUnits::CentimetersPerSecond);
	M_AppliedSpeedMultiplier = BurstSpeedMultiplier;
}

void UBehRadixFuelInjection::RemoveBurstSpeed()
{
	if (FMath::IsNearlyEqual(M_AppliedSpeedMultiplier, 1.f))
	{
		return;
	}
	const float AppliedSpeedMultiplier = M_AppliedSpeedMultiplier;
	M_AppliedSpeedMultiplier = 1.f;
	UTrackPathFollowingComponent* PathFollowing = M_Targets.PathFollowing.Get();
	if (not IsValid(PathFollowing))
	{
		return;
	}
	PathFollowing->SetDesiredSpeed(PathFollowing->BP_GetDesiredSpeed() / AppliedSpeedMultiplier,
	                               ESpeedUnits::CentimetersPerSecond);
}

void UBehRadixFuelInjection::ApplyOverheatRestriction()
{
	ATankMaster* Tank = M_Targets.Tank.Get();
	if (not IsValid(Tank))
	{
		return;
	}
	Tank->SetMobilityRestriction(this, OverheatSpeedMultiplier,
	                             RadixFuelInjectionBehaviour::OverheatTurnRateMultiplier,
	                             OverheatAccelerationMultiplier);
}

void UBehRadixFuelInjection::RemoveOverheatRestriction() const
{
	ATankMaster* Tank = M_Targets.Tank.Get();
	if (not IsValid(Tank))
	{
		return;
	}
	// Removes only this behaviour's entry; a damaged engine or running gear keeps its own limit.
	Tank->ClearMobilityRestriction(this);
}

const FRadixFuelExhaustLooks* UBehRadixFuelInjection::GetExhaustLooks() const
{
	const UNiagaraSystem* OriginalSystem = M_Targets.OriginalExhaustSystem.Get();
	if (OriginalSystem == nullptr)
	{
		return nullptr;
	}
	for (const TPair<TObjectPtr<UNiagaraSystem>, FRadixFuelExhaustLooks>& Entry : ExhaustLooksBySource)
	{
		if (Entry.Key == OriginalSystem)
		{
			return &Entry.Value;
		}
	}
	return nullptr;
}

void UBehRadixFuelInjection::SwapExhaustSystem(UNiagaraSystem* NewSystem) const
{
	UNiagaraComponent* Exhaust = M_Targets.Exhaust.Get();
	if (not IsValid(Exhaust) || NewSystem == nullptr)
	{
		return;
	}
	// SetAsset reactivates an active component; the chassis anim keeps writing the PlayRate user parameter.
	Exhaust->SetAsset(NewSystem, false);
}

void UBehRadixFuelInjection::RestoreExhaustSystem() const
{
	UNiagaraComponent* Exhaust = M_Targets.Exhaust.Get();
	UNiagaraSystem* OriginalSystem = M_Targets.OriginalExhaustSystem.Get();
	if (not IsValid(Exhaust) || OriginalSystem == nullptr || Exhaust->GetAsset() == OriginalSystem)
	{
		return;
	}
	// A dying vehicle's exhaust may be torn down already; only swap back what this behaviour put on.
	const FRadixFuelExhaustLooks* Looks = GetExhaustLooks();
	const UNiagaraSystem* CurrentSystem = Exhaust->GetAsset();
	if (Looks == nullptr || (CurrentSystem != Looks->BurstSystem && CurrentSystem != Looks->OverheatSystem))
	{
		return;
	}
	Exhaust->SetAsset(OriginalSystem, false);
}
