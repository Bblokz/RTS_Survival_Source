// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailCraneYardComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSupplyComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailCraneYardStation.h"
#include "ShieldRailDropOffSettings.h"
#include "ShieldRailStock.h"
#include "TimerManager.h"

namespace ShieldRailCraneYardPrivate
{
	constexpr float ThinkSeconds = 0.5f;
}

UShieldRailCraneYardComponent* UShieldRailCraneYardComponent::FindOrAdd(AActor& Building, AShieldRailBase& Base)
{
	UShieldRailCraneYardComponent* Yard = Building.FindComponentByClass<UShieldRailCraneYardComponent>();
	if (not IsValid(Yard))
	{
		Yard = NewObject<UShieldRailCraneYardComponent>(&Building);
		Yard->RegisterComponent();
		Building.AddInstanceComponent(Yard);
	}
	Yard->M_Base = &Base;
	return Yard;
}

void UShieldRailCraneYardComponent::BeginPlay()
{
	Super::BeginPlay();
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		GetWorld()->GetTimerManager().SetTimer(
			M_ThinkTimer, this, &UShieldRailCraneYardComponent::Think, ShieldRailCraneYardPrivate::ThinkSeconds, true);
	}
}

void UShieldRailCraneYardComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(GetWorld()))
	{
		GetWorld()->GetTimerManager().ClearTimer(M_ThinkTimer);
	}
	if (AShieldRailCraneYardStation* Station = M_Station.Get(); IsValid(Station) && EndPlayReason == EEndPlayReason::Destroyed)
	{
		Station->Destroy();
	}
	Super::EndPlay(EndPlayReason);
}

bool UShieldRailCraneYardComponent::GetIsStanding() const
{
	ABuildingExpansion* Building = Cast<ABuildingExpansion>(GetOwner());
	return RTSFunctionLibrary::RTSIsValid(Building) && Building->GetIsStanding();
}

int32 UShieldRailCraneYardComponent::GetRoom() const
{
	return IsValid(M_Stock) && GetIsStanding() ? M_Stock->GetDropOffCapacity(ERTSResourceType::Resource_Radixite) : 0;
}

void UShieldRailCraneYardComponent::Think()
{
	if (not GetIsStanding())
	{
		M_Stop.Reset();
		return;
	}
	if (not IsValid(M_Stock))
	{
		Open();
	}
	if (IsValid(M_Stock))
	{
		M_Stock->SetHoldsPlayerResources(not UShieldRailSupplyComponent::GetIsCutOff(GetOwner()));
		UpdateStop();
	}
}

void UShieldRailCraneYardComponent::Open()
{
	const ABuildingExpansion* Building = Cast<ABuildingExpansion>(GetOwner());
	UStaticMeshComponent* Mesh = Building->GetBuildingMeshComponent();
	if (not IsValid(Mesh))
	{
		RTSFunctionLibrary::ReportError(TEXT("Crane yard: the building has no mesh."));
		return;
	}
	// The name keeps the drop-off from asking its owner for storage visuals; the crane shows the piles.
	M_Stock = NewObject<UShieldRailStock>(GetOwner(), TEXT("ResourceDropOff"));
	M_Stock->RegisterComponent();
	GetOwner()->AddInstanceComponent(M_Stock);
	const int32 Capacity = GetDefault<UShieldRailDropOffSettings>()->BayCapacity * ShieldRailCraneYardLayout::BayCount;
	M_Stock->InitResourceDropOff({{ERTSResourceType::Resource_Radixite, Capacity}}, Mesh, TEXT("DropOff"));
	M_Station = AShieldRailCraneYardStation::SpawnStation(*GetOwner(), *Mesh, *M_Stock);
}

void UShieldRailCraneYardComponent::UpdateStop()
{
	const AShieldRailBase* Base = M_Base.Get();
	if (not IsValid(Base) || M_StopRevision == Base->GetState().GetTravelRevision())
	{
		return;
	}
	M_StopRevision = Base->GetState().GetTravelRevision();
	const FTransform Place(GetOwner()->GetActorRotation(), GetOwner()->GetActorLocation());
	M_Stop = ShieldRailCraneYardLayout::FindCartStop(Base->GetState().GetNetwork(), Place);
	if (AShieldRailCraneYardStation* Station = M_Station.Get())
	{
		Station->SetCartStop(M_Stop);
	}
}
