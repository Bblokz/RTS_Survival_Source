// Copyright (C) Bas Blokzijl - All rights reserved.

#include "NomadicBuildingDecorComponent.h"

#include "Components/SceneComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

UNomadicBuildingDecorComponent::UNomadicBuildingDecorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UNomadicBuildingDecorComponent::BeginPlay()
{
	Super::BeginPlay();

	M_NomadOwner = Cast<ANomadicVehicle>(GetOwner());
	if (not GetIsValidNomadOwner())
	{
		return;
	}
	ANomadicVehicle* NomadOwner = M_NomadOwner.Get();
	M_FinishedBuildingHandle = NomadOwner->OnNomadFinishedConvertToBuilding.AddUObject(
		this, &UNomadicBuildingDecorComponent::HandleBuildingExpanded);
	M_PackUpStartedHandle = NomadOwner->OnNomadConvertToVehicle.AddUObject(
		this, &UNomadicBuildingDecorComponent::HandlePackUpStarted);
	M_PackUpCancelledHandle = NomadOwner->OnNomadCancelledConvertToVehicle.AddUObject(
		this, &UNomadicBuildingDecorComponent::HandleBuildingExpanded);
	SetDecorVisible(NomadOwner->GetNomadicStatus() == ENomadStatus::Building);
}

void UNomadicBuildingDecorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ANomadicVehicle* NomadOwner = M_NomadOwner.Get())
	{
		NomadOwner->OnNomadFinishedConvertToBuilding.Remove(M_FinishedBuildingHandle);
		NomadOwner->OnNomadConvertToVehicle.Remove(M_PackUpStartedHandle);
		NomadOwner->OnNomadCancelledConvertToVehicle.Remove(M_PackUpCancelledHandle);
	}
	Super::EndPlay(EndPlayReason);
}

bool UNomadicBuildingDecorComponent::GetIsValidNomadOwner() const
{
	if (M_NomadOwner.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_NomadOwner"),
		TEXT("UNomadicBuildingDecorComponent::GetIsValidNomadOwner"),
		GetOwner());
	return false;
}

void UNomadicBuildingDecorComponent::HandleBuildingExpanded()
{
	SetDecorVisible(true);
}

void UNomadicBuildingDecorComponent::HandlePackUpStarted()
{
	SetDecorVisible(false);
}

void UNomadicBuildingDecorComponent::SetDecorVisible(const bool bVisible) const
{
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	for (UActorComponent* Component : Owner->GetComponentsByTag(USceneComponent::StaticClass(), M_DecorTag))
	{
		USceneComponent* Scene = Cast<USceneComponent>(Component);
		if (not IsValid(Scene))
		{
			continue;
		}
		Scene->SetVisibility(bVisible, true);
		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Scene))
		{
			// Decoration never blocks: units and shells pass it as they would the building's own net.
			Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
}
