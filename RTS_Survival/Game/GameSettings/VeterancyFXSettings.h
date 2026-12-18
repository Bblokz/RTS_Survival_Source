// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "VeterancyFXSettings.generated.h"

class UBehaviour;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class UVeterancyCamoData;

/**
 * @brief Defines the shared veterancy FX assets used by the game state cache.
 *
 * Configure these settings once in project settings so level-up FX can be reused
 * without spawning new components at runtime.
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Veterancy FX"))
class RTS_SURVIVAL_API UVeterancyFXSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UVeterancyFXSettings();

	UPROPERTY(EditAnywhere, Config, Category="Veterancy FX")
	TSoftObjectPtr<UNiagaraSystem> M_VeterancyNiagaraSystem;

	UPROPERTY(EditAnywhere, Config, Category="Veterancy FX")
	TSoftObjectPtr<USoundBase> M_VeterancySound;

	UPROPERTY(EditAnywhere, Config, Category="Veterancy FX")
	TSoftObjectPtr<USoundAttenuation> M_VeterancySoundAttenuation;

	UPROPERTY(EditAnywhere, Config, Category="Veterancy FX")
	TSoftObjectPtr<USoundConcurrency> M_VeterancySoundConcurrency;

	UPROPERTY(EditAnywhere, Config, Category="Veterancy FX", meta=(ClampMin="0.01"))
	float M_VeterancyFXActiveDuration = 2.0f;

	// Level-up behaviour per level index (0 = first promotion) for every squad whose experience component has no
	// LevelUpBehaviourPerLevel of its own; a squad Blueprint that fills its own list keeps that list.
	UPROPERTY(EditAnywhere, Config, Category="Veterancy Level-Up")
	TArray<TSoftClassPtr<UBehaviour>> M_DefaultSquadLevelUpBehaviours;

	// Level-up behaviour per level index for every weapon pit and bunker (building expansion) whose experience
	// component has no LevelUpBehaviourPerLevel of its own ("Steady crew", UDefenseExperienceBehaviour).
	UPROPERTY(EditAnywhere, Config, Category="Veterancy Level-Up")
	TArray<TSoftClassPtr<UBehaviour>> M_DefaultDefenseLevelUpBehaviours;

	// Veterancy camos tracked vehicles switch to at a veterancy level (see UVeterancyCamoData).
	UPROPERTY(EditAnywhere, Config, Category="Veterancy Camo")
	TSoftObjectPtr<UVeterancyCamoData> M_VeterancyCamoData;

	static const UVeterancyFXSettings* Get();
};
