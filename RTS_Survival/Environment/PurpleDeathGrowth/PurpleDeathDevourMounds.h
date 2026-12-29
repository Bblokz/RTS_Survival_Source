// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PurpleDeathDevourTypes.h"

class AStaticMeshActor;
class UMaterialInstanceDynamic;
class UPurpleDeathGrowthSubsystem;

/**
 * @brief Swollen mounds with the shape of the vehicles that lie under them. They rise while the vehicle sinks, sag a
 * little, and dry when the cover round them is gone. Only a picture: no collision, nothing walks round them.
 */
class FPurpleDeathDevourMounds
{
public:
	void Apply(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathDevourNews& News);
	void Tick(UPurpleDeathGrowthSubsystem& Growth);
	void Capture(FPurpleDeathDevourNews& Out) const;
	void Reset();
	int32 Num() const { return M_Mounds.Num(); }

private:
	struct FMound
	{
		FPurpleDeathTakenEntry Entry;
		TWeakObjectPtr<AStaticMeshActor> Actor;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		FVector FullScale = FVector::OneVector;
		// Growth time at which the cover here was gone.
		float DrySince = PurpleDeath::Never;
	};

	TArray<FMound> M_Mounds;
	float M_NextLookTime = 0.f;

	static void Spawn(UPurpleDeathGrowthSubsystem& Growth, FMound& Mound);
	static void Pose(FMound& Mound, float Time);
};
