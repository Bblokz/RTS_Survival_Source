// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "TutorialGoldMarker.generated.h"

class UDecalComponent;
class UMaterialInterface;
class UPointLightComponent;
class UResourceConverterComponent;

/**
 * @brief The golden effect a tutorial puts around a resource converter it asks the player to switch on: a pulsing
 * ground ring and light, plus the gold pulse on the switch-on button. Removes itself once conversion is switched on
 * or the converter is gone.
 */
UCLASS(NotPlaceable, Transient)
class ATutorialGoldMarker : public AActor
{
	GENERATED_BODY()

public:
	ATutorialGoldMarker();

	/**
	 * @brief Call once right after spawning.
	 * @param Converter The building to ring.
	 * @param RingMaterial Decal material of the ground ring.
	 */
	void InitMarker(AActor* Converter, UMaterialInterface* RingMaterial);

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY()
	TObjectPtr<UDecalComponent> M_Ring;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> M_Light;

	TWeakObjectPtr<AActor> M_Converter;
	TWeakObjectPtr<UResourceConverterComponent> M_ConverterComponent;

	// Whether this marker added its highlight of the switch-on button, so it removes exactly that one.
	bool bM_IsHighlightingButton = false;

	/** @return False once there is nothing left to ask of the player. */
	bool GetIsStillAsking() const;
};
