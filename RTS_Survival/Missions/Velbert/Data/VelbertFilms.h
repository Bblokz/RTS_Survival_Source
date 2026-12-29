// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/GameUI/CameraTour/MissionCameraTourTypes.h"

#include "VelbertFilms.generated.h"

USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FVelbertFilm
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TArray<FMissionCameraTourShot> Shots;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FMissionCameraTourSettings Settings;

	// Said by radio instead when another film runs.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	FName RadioCue;
};

/** @brief DA_Velbert_Films: written from Source/Tools/VelbertMap/cinema/shots.json; edit the films there. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UVelbertFilms : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert")
	TMap<FName, FVelbertFilm> Films;
};
