// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"

#include "ParisContainmentStation.generated.h"

/**
 * @brief The Director of Harvest's sedative plant round a crown of Coop_Paris. The mission calls SetRunning on both
 * players' machines. Plant parts, lamps, steam and sound are components of the Blueprint; the switch finds them itself.
 */
UCLASS()
class AParisContainmentStation : public AEnvironmentActor
{
	GENERATED_BODY()

public:
	AParisContainmentStation(const FObjectInitializer& ObjectInitializer);

	// Lamps, gauges, steam and pump sound on or off. Repeated calls do nothing.
	UFUNCTION(BlueprintCallable, Category="Catacombs")
	void SetRunning(const bool bRunning);

	UFUNCTION(BlueprintPure, Category="Catacombs")
	bool GetIsRunning() const { return bM_IsRunning; }

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Catacombs")
	TObjectPtr<USceneComponent> StationRoot;

	// State shown when the map starts, and in the editor.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Catacombs")
	bool bStartsRunning = true;

private:
	void BeginPlay_SetupCollision() const;

	void ApplyMeshLook() const;
	void ApplyLights() const;
	void ApplyEffects() const;
	void ApplySounds() const;

	bool bM_IsRunning = true;
	// A SetRunning before BeginPlay wins over bStartsRunning.
	bool bM_IsStateRequested = false;
};
