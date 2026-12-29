// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDeathLink.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

// The Purple Death of this map is made by another package; both sides build without the other.
#if __has_include("RTS_Survival/Environment/Velbert/Death/VelbertDeathSubsystem.h") && __has_include("RTS_Survival/Environment/Velbert/Death/VelbertDemeterSite.h")
#define VELBERT_HAS_DEATH 1
#include "RTS_Survival/Environment/Velbert/Death/VelbertDeathSubsystem.h"
#include "RTS_Survival/Environment/Velbert/Death/VelbertDemeterSite.h"
#else
#define VELBERT_HAS_DEATH 0
#endif

bool VelbertDeathLink::SetBasketLit(AActor* const Basket, const bool bIsLit)
{
#if VELBERT_HAS_DEATH
	AVelbertDemeterSite* const Site = Cast<AVelbertDemeterSite>(Basket);
	if (not IsValid(Site))
	{
		return false;
	}
	if (bIsLit)
	{
		Site->LightBasket();
	}
	else
	{
		Site->PutOutBasket();
	}
	return true;
#else
	return false;
#endif
}

void VelbertDeathLink::NoteSalvo(const UWorld& World, const FVector& Centre)
{
#if VELBERT_HAS_DEATH
	if (UVelbertDeathSubsystem* const Death = World.GetSubsystem<UVelbertDeathSubsystem>())
	{
		(void)Death->NoteSalvo(Centre);
	}
#endif
}

void VelbertDeathLink::EndAll(const UWorld& World)
{
#if VELBERT_HAS_DEATH
	if (UVelbertDeathSubsystem* const Death = World.GetSubsystem<UVelbertDeathSubsystem>())
	{
		constexpr bool bIsInstant = false;
		Death->EndAll(bIsInstant);
	}
#endif
}

void VelbertDeathLink::ListenToFreed(const UWorld& World, const FScriptDelegate& Listener)
{
#if VELBERT_HAS_DEATH
	if (UVelbertDeathSubsystem* const Death = World.GetSubsystem<UVelbertDeathSubsystem>())
	{
		Death->OnDeathFreed.AddUnique(Listener);
	}
#endif
}

void VelbertDeathLink::StopListening(const UWorld& World, const FScriptDelegate& Listener)
{
#if VELBERT_HAS_DEATH
	if (UVelbertDeathSubsystem* const Death = World.GetSubsystem<UVelbertDeathSubsystem>())
	{
		Death->OnDeathFreed.Remove(Listener);
	}
#endif
}
