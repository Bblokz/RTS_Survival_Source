// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MiniMapObjectiveAreaSubsystem.generated.h"

USTRUCT(BlueprintType)
struct FMiniMapObjectiveAreaStyle
{
	GENERATED_BODY()

	// Leave empty to retain the usual per-actor progress markers.
	UPROPERTY(EditAnywhere, Category = "Objective Area")
	FText Label;

	UPROPERTY(EditAnywhere, Category = "Objective Area")
	FLinearColor LineColor = FLinearColor::Green;

	UPROPERTY(EditAnywhere, Category = "Objective Area")
	FLinearColor BorderColor = FLinearColor::Transparent;

	UPROPERTY(EditAnywhere, Category = "Objective Area")
	bool bKeepMissionTitle = false;
};

struct FMiniMapObjectiveArea
{
	FMiniMapObjectiveAreaStyle Style;
	// Keep the full footprint even as individual targets fall.
	TArray<FVector> InitialLocations;
	TArray<TWeakObjectPtr<AActor>> LiveTargets;
};

/** @brief Shares tracked objective areas between maps without keeping stages or targets alive. */
UCLASS()
class UMiniMapObjectiveAreaSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	FMiniMapObjectiveArea& AddArea(UObject* Stage)
	{
		return M_Areas.Add(Stage);
	}

	void RemoveArea(UObject* Stage)
	{
		M_Areas.Remove(Stage);
	}

	const TMap<TWeakObjectPtr<UObject>, FMiniMapObjectiveArea>& GetAreas() const
	{
		return M_Areas;
	}

	void RemoveTarget(UObject* Stage, const int32 Index)
	{
		FMiniMapObjectiveArea* const Area = M_Areas.Find(Stage);
		if (Area && Area->LiveTargets.IsValidIndex(Index))
		{
			Area->LiveTargets[Index].Reset();
		}
	}

private:
	TMap<TWeakObjectPtr<UObject>, FMiniMapObjectiveArea> M_Areas;
};
