#include "RTS_Survival/Game/Net/RTSNetRole.h"
// Copyright (C) Bas Blokzijl - All rights reserved.

void URTSBlueprintFunctionLibrary::DestroyAllTankMastersInRange(
	const FVector& Origin,
	float Range,
	const UObject* WorldContext)
{
	if (not WorldContext)
	{
		return;
	}

	UWorld* World = WorldContext->GetWorld();
	if (not World)
	{
		return;
	}
	// A client removes no unit by itself.
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}

	TArray<AActor*> FoundActors;
	UGameplayStatics::GetAllActorsOfClass(World, ATankMaster::StaticClass(), FoundActors);

	const float RangeSq = FMath::Square(Range);

	for (AActor* Actor : FoundActors)
	{
		if (ATankMaster* Tank = Cast<ATankMaster>(Actor))
		{
			if (FRTSNetRole::GetIsLingeringDeadPawn(Tank))
			{
				continue;
			}
			float DistSq = FVector::DistSquared(Tank->GetActorLocation(), Origin);
			if (DistSq <= RangeSq)
			{
				// This will mark the actor for destruction at the end of this frame
				Tank->Destroy();
			}
		}
	}
}
