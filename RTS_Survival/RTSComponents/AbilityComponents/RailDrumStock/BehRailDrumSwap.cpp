// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BehRailDrumSwap.h"

#include "RTS_Survival/RTSComponents/AbilityComponents/RailDrumStock/RailDrumStockComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

UBehRailDrumSwap::UBehRailDrumSwap()
{
	BehaviourLifeTime = EBehaviourLifeTime::Permanent;
	// A second use while the crane still waits must not add a second copy that nothing takes off again.
	BehaviourStackRule = EBehaviourStackRule::Exclusive;
}

void UBehRailDrumSwap::OnAdded(AActor* BehaviourOwner)
{
	Super::OnAdded(BehaviourOwner);
	if (not IsValid(BehaviourOwner))
	{
		return;
	}
	URailDrumStockComponent* const Stock = BehaviourOwner->FindComponentByClass<URailDrumStockComponent>();
	if (not IsValid(Stock))
	{
		RTSFunctionLibrary::ReportError("UBehRailDrumSwap needs a URailDrumStockComponent on " + BehaviourOwner->GetName());
		return;
	}
	Stock->BeginSwap(GetClass());
}
