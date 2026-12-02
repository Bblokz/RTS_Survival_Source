// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SquadExperienceBehaviour.h"

#include "RTS_Survival/Units/SquadController.h"

void USquadExperienceBehaviour::OnRemoved(AActor* BehaviourOwner)
{
	UnregisterReinforcementCallback();
	// Base restores the stat multipliers (our override) and the weapon changes.
	Super::OnRemoved(BehaviourOwner);
	M_PendingStackCount = 0;
	M_SquadController = nullptr;
	bM_HasRegisteredSquadLoadedCallback = false;
}

void USquadExperienceBehaviour::ApplyOwnerComponentMultipliers()
{
	// Called once on add and once per stack; the squad's health and vision live on its soldiers.
	ASquadController* SquadController = nullptr;
	if (not TryGetSquadController(SquadController))
	{
		return;
	}
	RegisterReinforcementCallback(SquadController);
	M_PendingStackCount++;
	if (not SquadController->GetIsSquadFullyLoadedAndInitialized())
	{
		RegisterSquadFullyLoadedCallback(SquadController);
		return;
	}
	ApplyPendingStacksToSquad();
}

void USquadExperienceBehaviour::RestoreOwnerComponentMultipliers()
{
	M_PendingStackCount = 0;
	if (M_AppliedStackCount <= 0)
	{
		return;
	}
	ASquadController* SquadController = nullptr;
	if (not TryGetSquadController(SquadController))
	{
		M_AppliedStackCount = 0;
		return;
	}
	const float Stacks = static_cast<float>(M_AppliedStackCount);
	SquadController->ApplyExperienceStatMultipliers(
		1.f / FMath::Pow(HealthMultiplier, Stacks),
		1.f / FMath::Pow(SquadMovementSpeedMultiplier, Stacks),
		1.f / FMath::Pow(VisionRadiusMultiplier, Stacks));
	M_AppliedStackCount = 0;
}

void USquadExperienceBehaviour::ApplyPendingStacksToSquad()
{
	ASquadController* SquadController = nullptr;
	if (not TryGetSquadController(SquadController))
	{
		return;
	}
	for (; M_PendingStackCount > 0; --M_PendingStackCount)
	{
		SquadController->ApplyExperienceStatMultipliers(HealthMultiplier, SquadMovementSpeedMultiplier,
		                                                VisionRadiusMultiplier);
		M_AppliedStackCount++;
	}
}

void USquadExperienceBehaviour::RegisterSquadFullyLoadedCallback(ASquadController* SquadController)
{
	if (bM_HasRegisteredSquadLoadedCallback || not IsValid(SquadController))
	{
		return;
	}
	const TWeakObjectPtr<USquadExperienceBehaviour> WeakThis(this);
	SquadController->SquadDataCallbacks.CallbackOnSquadDataLoaded([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->ApplyPendingStacksToSquad();
	}, this);
	bM_HasRegisteredSquadLoadedCallback = true;
}

void USquadExperienceBehaviour::RegisterReinforcementCallback(ASquadController* SquadController)
{
	if (M_ReinforcementHandle.IsValid() || not IsValid(SquadController))
	{
		return;
	}
	M_ReinforcementHandle = SquadController->OnSquadReinforcementDataApplied.AddUObject(
		this, &USquadExperienceBehaviour::OnSquadReinforcementDataApplied);
}

void USquadExperienceBehaviour::UnregisterReinforcementCallback()
{
	if (not M_ReinforcementHandle.IsValid())
	{
		return;
	}
	if (M_SquadController.IsValid())
	{
		M_SquadController->OnSquadReinforcementDataApplied.Remove(M_ReinforcementHandle);
	}
	M_ReinforcementHandle.Reset();
}

void USquadExperienceBehaviour::OnSquadReinforcementDataApplied()
{
	// Health, speed and vision were re-initialised by the squad with its experience multipliers included;
	// the new soldiers' weapons still need this level's weapon bonus.
	RefreshAppliedWeaponEffects(FMath::Max(1, M_AppliedStackCount));
}

bool USquadExperienceBehaviour::TryGetSquadController(ASquadController*& OutSquadController)
{
	OutSquadController = M_SquadController.Get();
	if (IsValid(OutSquadController))
	{
		return true;
	}
	OutSquadController = Cast<ASquadController>(GetOwningActor());
	if (not IsValid(OutSquadController))
	{
		return false;
	}
	M_SquadController = OutSquadController;
	return true;
}
