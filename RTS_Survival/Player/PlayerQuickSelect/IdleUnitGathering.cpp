// Copyright (C) Bas Blokzijl - All rights reserved.

#include "IdleUnitGathering.h"

#include "EngineUtils.h"
#include "UObject/UObjectIterator.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSIdleUnitsPrivate
{
	bool GetIsOwnedByLocalPlayer(const AActor& Actor)
	{
		const URTSComponent* const RTSComponent = Actor.FindComponentByClass<URTSComponent>();
		return IsValid(RTSComponent) && FRTSPlayerStates::CanLocalControl(&Actor, RTSComponent->GetOwningPlayer());
	}

	bool GetIsCommandIdle(AActor& Actor)
	{
		ICommands* const Commands = Cast<ICommands>(&Actor);
		return Commands != nullptr && Commands->GetIsUnitIdle();
	}
}

void RTSIdleUnits::GatherIdleHarvesters(const UWorld* World, TArray<AActor*>& OutIdleUnits)
{
	using namespace RTSIdleUnitsPrivate;
	if (not IsValid(World))
	{
		return;
	}
	for (TObjectIterator<UHarvester> It; It; ++It)
	{
		if (It->GetWorld() != World)
		{
			continue;
		}
		AActor* const HarvesterActor = It->GetOwner();
		if (RTSFunctionLibrary::RTSIsValid(HarvesterActor) && GetIsOwnedByLocalPlayer(*HarvesterActor)
			&& GetIsCommandIdle(*HarvesterActor))
		{
			OutIdleUnits.Add(HarvesterActor);
		}
	}
}

void RTSIdleUnits::GatherIdleNomadicTrucks(UWorld* World, TArray<AActor*>& OutIdleUnits)
{
	using namespace RTSIdleUnitsPrivate;
	if (not IsValid(World))
	{
		return;
	}
	for (TActorIterator<ANomadicVehicle> It(World); It; ++It)
	{
		ANomadicVehicle* const NomadicVehicle = *It;
		if (RTSFunctionLibrary::RTSIsValid(NomadicVehicle) && NomadicVehicle->GetIsInTruckMode()
			&& GetIsOwnedByLocalPlayer(*NomadicVehicle) && GetIsCommandIdle(*NomadicVehicle))
		{
			OutIdleUnits.Add(NomadicVehicle);
		}
	}
}
