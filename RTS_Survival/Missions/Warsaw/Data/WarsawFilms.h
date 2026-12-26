// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/GameUI/CameraTour/MissionCameraTourTypes.h"

#include "WarsawFilms.generated.h"

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawFilm
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TArray<FMissionCameraTourShot> Shots;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	FMissionCameraTourSettings Settings;

	// Said by radio instead when another film runs.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	FName RadioCue;
};

/** @brief DA_Warschau_Films: written from Source/Tools/WarsawMap/cinema/shots.json; edit the films there. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UWarsawFilms : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TMap<FName, FWarsawFilm> Films;
};
