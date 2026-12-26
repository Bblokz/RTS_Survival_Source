// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailSupplyComponent.h"

#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyBuildingTrainerComponent.h"

bool UShieldRailSupplyComponent::GetIsCutOff(const AActor* Building)
{
	const UShieldRailSupplyComponent* Supply =
		IsValid(Building) ? Building->FindComponentByClass<UShieldRailSupplyComponent>() : nullptr;
	return IsValid(Supply) && not Supply->bM_HasSupply;
}

UShieldRailSupplyComponent* UShieldRailSupplyComponent::FindOrAdd(AActor& Building, const int32 RegionId)
{
	UShieldRailSupplyComponent* Supply = Building.FindComponentByClass<UShieldRailSupplyComponent>();
	if (not IsValid(Supply))
	{
		Supply = NewObject<UShieldRailSupplyComponent>(&Building);
		Supply->RegisterComponent();
		Building.AddInstanceComponent(Supply);
	}
	Supply->M_RegionId = RegionId;
	return Supply;
}

void UShieldRailSupplyComponent::SetHasSupply(const bool bHasSupply)
{
	if (bM_HasSupply == bHasSupply)
	{
		return;
	}
	bM_HasSupply = bHasSupply;
	// The trainer runs on one timer per unit, so it has to be told; everything else asks when it thinks.
	if (UEnemyBuildingTrainerComponent* Trainer = GetOwner()->FindComponentByClass<UEnemyBuildingTrainerComponent>())
	{
		Trainer->SetIsPaused(not bHasSupply);
	}
	if (UTrainerComponent* PlayerTrainer = GetOwner()->FindComponentByClass<UTrainerComponent>())
	{
		PlayerTrainer->SetPauseQueue(not bHasSupply);
	}
	OnSupplyChanged.Broadcast(bHasSupply);
}
