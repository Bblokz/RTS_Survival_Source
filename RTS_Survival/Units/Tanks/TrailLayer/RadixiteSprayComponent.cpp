// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/Tanks/TrailLayer/RadixiteSprayComponent.h"

#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

URadixiteSprayComponent::URadixiteSprayComponent()
{
	DropSpacingCm = 250.f;
	MaxDropsPerUse = 24;
	DropDistanceBehindCm = 270.f;
}

void URadixiteSprayComponent::BeginPlay()
{
	Super::BeginPlay();
	TInlineComponentArray<UNiagaraComponent*> NiagaraComponents(GetOwner());
	for (UNiagaraComponent* NiagaraComponent : NiagaraComponents)
	{
		if (IsValid(NiagaraComponent) && SprayEffectComponentNames.Contains(NiagaraComponent->GetFName()))
		{
			M_SprayEffects.Add(NiagaraComponent);
		}
	}
}

void URadixiteSprayComponent::OnLayingStarted()
{
	Super::OnLayingStarted();
	// Every use has its own strip; the previous one dries up by itself.
	M_Strip = nullptr;
	SetSprayEffectsActive(true);
}

void URadixiteSprayComponent::OnLayingStopped()
{
	Super::OnLayingStopped();
	SetSprayEffectsActive(false);
}

void URadixiteSprayComponent::SetSprayEffectsActive(const bool bSetActive)
{
	for (const TWeakObjectPtr<UNiagaraComponent>& SprayEffect : M_SprayEffects)
	{
		if (not SprayEffect.IsValid())
		{
			continue;
		}
		if (bSetActive)
		{
			SprayEffect->Activate(true);
			continue;
		}
		SprayEffect->Deactivate();
	}
}

bool URadixiteSprayComponent::DropAt(const FTransform& GroundTransform, const uint8 OwningPlayer)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	if (not M_Strip.IsValid())
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ARadixiteStrip* NewStrip = World->SpawnActor<ARadixiteStrip>(ARadixiteStrip::StaticClass(), GroundTransform,
		                                                              SpawnParameters);
		if (not IsValid(NewStrip))
		{
			return false;
		}
		NewStrip->InitStrip(StripSettings, OwningPlayer);
		M_Strip = NewStrip;
	}
	M_Strip->AddPatch(GroundTransform);
	return true;
}
