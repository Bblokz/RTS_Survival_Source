// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailWheelReach.h"

#include "ShieldRailWheelReachDecal.generated.h"

class UDecalComponent;
class UMaterialInstanceDynamic;

/**
 * @brief Marks on the ground where a bucket wheel cart can dig while the player lays track: striped ground within one border, and
 * a ring round the ore in it. It lies under the fog of war, so it shows no ore that the player has not found.
 */
UCLASS(NotPlaceable, Transient)
class AShieldRailWheelReachDecal : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailWheelReachDecal();

	/** Without places nothing shows. */
	void Show(const FShieldRailWheelReachView& View);
	const FShieldRailWheelReachView& GetView() const { return M_View; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Rail base")
	TObjectPtr<UDecalComponent> M_Decal;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> M_Material;

	FShieldRailWheelReachView M_View;

	bool GetHasMaterial();
	void FitBox() const;
	void SetParameters() const;
};
