// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawGrainCargoComponent.h"

#include "Engine/World.h"
#include "Components/SlateWrapperTypes.h"
#include "GameFramework/DamageType.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Enemy/Convoy/SurrenderingCargoTruck/SurrenderingCargoTruck.h"
#include "RTS_Survival/RTSComponents/HealthInterface/HealthBarOwner.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "WarsawDeathSubsystem.h"
#include "WarsawDeathTuning.h"

UWarsawGrainCargoComponent::UWarsawGrainCargoComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWarsawGrainCargoComponent::BeginPlay()
{
	Super::BeginPlay();
	if (UWarsawDeathSubsystem* const Death = GetWorld()->GetSubsystem<UWarsawDeathSubsystem>())
	{
		Death->RegisterTuning(Tuning);
		Death->RegisterCargo(this);
	}
	IHealthBarOwner* const Truck = Cast<IHealthBarOwner>(GetOwner());
	FOnUnitDies* const OnDeath = Truck != nullptr ? Truck->GetOnUnitDiesDelegate() : nullptr;
	if (OnDeath == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("Grain cargo sits on an actor that cannot die: ") + GetNameSafe(GetOwner()));
		return;
	}
	M_DeathHandle = OnDeath->AddUObject(this, &UWarsawGrainCargoComponent::OnTruckDied);
}

void UWarsawGrainCargoComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	IHealthBarOwner* const Truck = Cast<IHealthBarOwner>(GetOwner());
	FOnUnitDies* const OnDeath = Truck != nullptr ? Truck->GetOnUnitDiesDelegate() : nullptr;
	if (OnDeath != nullptr)
	{
		OnDeath->Remove(M_DeathHandle);
	}
	Super::EndPlay(EndPlayReason);
}

bool UWarsawGrainCargoComponent::GetIsOfConvoy() const
{
	if (not bM_HasGrain || not IsValid(GetOwner()))
	{
		return false;
	}
	const ASurrenderingCargoTruck* const Truck = Cast<ASurrenderingCargoTruck>(GetOwner());
	return not IsValid(Truck) || not Truck->GetHasSurrendered();
}

void UWarsawGrainCargoComponent::OnTruckDied()
{
	UWarsawDeathSubsystem* const Death = IsValid(GetWorld()) ? GetWorld()->GetSubsystem<UWarsawDeathSubsystem>() : nullptr;
	if (not bM_HasGrain || not IsValid(Death) || not IsValid(GetOwner()))
	{
		return;
	}
	// A truck falls apart once; its death may be told more than once.
	bM_HasGrain = false;
	(void)Death->SpillGrain(GetOwner()->GetActorLocation(), NumLoads);
}
