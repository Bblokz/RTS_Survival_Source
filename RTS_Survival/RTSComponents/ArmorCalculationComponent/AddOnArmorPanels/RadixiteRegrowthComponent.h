// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"

#include "RadixiteRegrowthComponent.generated.h"

class UAddOnArmorPanelsComponent;
class URTSComponent;
class UStaticMeshComponent;

namespace RadixiteRegrowthMask
{
	// Written next to AddOnArmorPanelMask::HiddenPanelsPrimitiveDataIndex (8) and read by M_RadixiteGarden only.
	inline constexpr int32 GrowingClumpsPrimitiveDataIndex = 9;
	inline constexpr int32 GrowthStartTimePrimitiveDataIndex = 10;

	// Component tag of the turret's crystal mesh; its uv 3 holds the clump index like the hull's crystals.
	inline const FName TurretCrystalsTag(TEXT("RadixiteTurretCrystals"));
}

/**
 * @brief Add beside UAddOnArmorPanelsComponent on a tank whose add-on armour is living Radixite. While the tank has
 * been out of combat long enough, the crystal zones regain module health step by step and the clumps grow back.
 * A clump that breaks off sprays splinters that hurt hostile infantry standing next to it.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class URadixiteRegrowthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URadixiteRegrowthComponent();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// Seconds without firing or being hit before the crystals start to grow.
	UPROPERTY(EditDefaultsOnly, Category="Radixite|Regrowth", meta=(ClampMin="0.0"))
	float M_CalmSecondsBeforeRegrowth = 20.f;

	UPROPERTY(EditDefaultsOnly, Category="Radixite|Regrowth", meta=(ClampMin="0.1"))
	float M_SecondsPerGrowthStep = 3.f;

	// Share of a zone's maximum module health regained per step; one clump of nine is about 0.11.
	UPROPERTY(EditDefaultsOnly, Category="Radixite|Regrowth", meta=(ClampMin="0.01", ClampMax="1.0"))
	float M_HealthFractionPerStep = 0.112f;

	UPROPERTY(EditDefaultsOnly, Category="Radixite|Splinters", meta=(ClampMin="0.0"))
	float M_SplinterRadius = 350.f;

	UPROPERTY(EditDefaultsOnly, Category="Radixite|Splinters", meta=(ClampMin="0.0"))
	float M_SplinterDamage = 20.f;

	UPROPERTY()
	TWeakObjectPtr<UAddOnArmorPanelsComponent> M_PanelsComponent;

	UPROPERTY()
	TWeakObjectPtr<URTSComponent> M_RTSComponent;

	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_TurretCrystals;

	FTimerHandle M_GrowthTimerHandle;
	FDelegateHandle M_PanelsChangedHandle;
	int32 M_PreviousHiddenMask = 0;

	void BeginPlay_InitReferences();
	bool GetIsValidPanelsComponent() const;
	bool GetIsValidRTSComponent() const;

	void OnPanelsChanged(int32 HiddenPanelMask, bool bThrowsDebris);
	void OnPanelsChanged_SprayBrokenClumps(int32 BrokenMask) const;
	void StartGrowthTimer();
	void StopGrowthTimer();
	void GrowOneStep();

	/** @brief The turret's clumps follow the share of hull clumps that is left; the turret has no zone of its own. */
	void UpdateTurretCrystals(int32 HiddenPanelMask, float WorldSeconds);
	UStaticMeshComponent* FindTurretCrystals() const;
	static void WriteGrowth(UStaticMeshComponent& Mesh, int32 GrowingMask, float WorldSeconds);
	void SpraySplinters(const FVector& WorldLocation) const;
};
