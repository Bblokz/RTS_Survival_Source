// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLamp.h"

#include "WorldBuilderLampLights.generated.h"

class UPointLightComponent;
class UWorldBuilderTerrain;

/**
 * @brief Shows the lights that the player placed, in the builder and in a match. Init it once, then call Sync after every
 * change. The lights cast no shadows and are not replicated: both PCs of a two-player match make their own.
 */
UCLASS(NotBlueprintable, NotPlaceable, Transient)
class AWorldBuilderLampLights : public AActor
{
	GENERATED_BODY()

public:
	AWorldBuilderLampLights();

	virtual void Tick(float DeltaSeconds) override;

	void Init(const UWorldBuilderTerrain& Terrain);
	/** Makes the lights fit the list; what did not change stays as it is. */
	void Sync(const TArray<FWorldBuilderLamp>& Lamps);
	/** Puts the lights in a world rectangle above the ground again after it was sculpted. */
	void SyncHeights(const FBox2D& WorldRect);
	/** @return How many lights shine. */
	int32 GetShownCount() const;

private:
	bool GetIsValidTerrain() const;
	void RemoveMissing(const TArray<FWorldBuilderLamp>& Lamps);
	UPointLightComponent* CreateLight(const FWorldBuilderLamp& Lamp);
	void Place(UPointLightComponent& Light, const FWorldBuilderLamp& Lamp) const;
	static void ApplyLook(UPointLightComponent& Light, const FWorldBuilderLampLook& Look);

	UPROPERTY()
	TObjectPtr<const UWorldBuilderTerrain> M_Terrain = nullptr;

	// By the key of their lamp, as is M_Shown.
	UPROPERTY()
	TMap<int32, TObjectPtr<UPointLightComponent>> M_Lights;

	TMap<int32, FWorldBuilderLamp> M_Shown;
};
