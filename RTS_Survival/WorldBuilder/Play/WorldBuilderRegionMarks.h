// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"

#include "WorldBuilderRegionMarks.generated.h"

class UWorldBuilderGuideLines;
class UWorldBuilderTerrain;

/**
 * @brief Shows the players of a match the regions that the objectives ask for: their edge on the ground and an icon with
 * the name on the minimap. Every PC makes its own.
 */
UCLASS(NotBlueprintable, NotPlaceable, Transient)
class AWorldBuilderRegionMarks : public AActor
{
	GENERATED_BODY()

public:
	AWorldBuilderRegionMarks();

	/** Call right after spawning, with the ground of the map already in the level. */
	void Init(const FWorldBuilderMission& Mission, const UWorldBuilderTerrain& Terrain);
	int32 GetIconCount() const { return M_IconCount; }

protected:
	virtual void BeginPlay() override;

private:
	/** The minimap can be ready later than this actor. */
	void TryAddIcons();

	UPROPERTY()
	TObjectPtr<UWorldBuilderGuideLines> M_Lines = nullptr;

	TArray<FWorldBuilderPoint> M_Regions;
	int32 M_IconCount = 0;
	FTimerHandle M_IconTimerHandle;
};
