#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Harvester/HarvesterInterface/HarvesterInterface.h"
#include "Engine/World.h"
#include "TimerManager.h"

bool UHarvester::NetCopy_ReadHarvesting() const
{
	if (bM_NetHarvesting)
	{
		return true;
	}
	const UWorld* const World = GetWorld();
	return World && World->GetTimerManager().IsTimerActive(M_HarvestAnimationWatchdog);
}

void UHarvester::NetCopy_ApplyHarvesting(const bool bWorking)
{
	if (not GetIsValidOwnerHarvesterInterface())
	{
		return;
	}
	bM_NetHarvesting = bWorking;
	SetOwnerKeepsMontagesTicking(bWorking);
	if (bWorking)
	{
		M_IOwnerHarvesterInterface->Execute_PlayHarvesterAnimation(GetOwner());
		return;
	}
	M_IOwnerHarvesterInterface->Execute_StopHarvesterAnimation(GetOwner());
}
