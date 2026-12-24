// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Tanks/TrailLayer/TowedTrailLayerComponent.h"
#include "RTS_Survival/Units/Tanks/TrailLayer/RadixiteStrip.h"
#include "RadixiteSprayComponent.generated.h"

class UNiagaraComponent;

/**
 * @brief Crop Duster of the Harvest T-70: spray booms that leave a Radixite strip on the ground while it drives.
 * @note One ARadixiteStrip actor per use holds all patches; it outlives the vehicle.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API URadixiteSprayComponent : public UTowedTrailLayerComponent
{
	GENERATED_BODY()

public:
	URadixiteSprayComponent();

	const ARadixiteStrip* GetStrip() const { return M_Strip.Get(); }

protected:
	virtual void BeginPlay() override;
	virtual void OnLayingStarted() override;
	virtual void OnLayingStopped() override;
	virtual bool DropAt(const FTransform& GroundTransform, uint8 OwningPlayer) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radixite Spray")
	FRadixiteStripSettings StripSettings;

	// Niagara components on the booms (bAutoActivate off); they run while the booms spray.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radixite Spray")
	TArray<FName> SprayEffectComponentNames;

private:
	UPROPERTY()
	TWeakObjectPtr<ARadixiteStrip> M_Strip;

	UPROPERTY()
	TArray<TWeakObjectPtr<UNiagaraComponent>> M_SprayEffects;

	void SetSprayEffectsActive(bool bSetActive);
};
