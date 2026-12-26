// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"

#include "ShieldRailSupplyComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FOnShieldRailSupplyChanged, bool /*bHasSupply*/);

/**
 * @brief Marks a building that was bought with a region of a rail base. While cut rails leave it without supply it stands,
 * but training, income and research wait and keep their progress. Buildings without this component always have supply.
 */
UCLASS()
class RTS_SURVIVAL_API UShieldRailSupplyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** @return Whether cut rails keep this building from working; false for every building outside a rail base. */
	static bool GetIsCutOff(const AActor* Building);
	static UShieldRailSupplyComponent* FindOrAdd(AActor& Building, int32 RegionId);

	void SetHasSupply(bool bHasSupply);
	bool GetHasSupply() const { return bM_HasSupply; }
	int32 GetRegionId() const { return M_RegionId; }

	FOnShieldRailSupplyChanged OnSupplyChanged;

private:
	int32 M_RegionId = INDEX_NONE;
	bool bM_HasSupply = true;
};
