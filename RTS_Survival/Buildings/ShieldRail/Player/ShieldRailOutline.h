// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "ShieldRailOutline.generated.h"

class AShieldRailBase;
class UInstancedStaticMeshComponent;
struct FShieldRailRegion;
struct FShieldRailTrackPlan;

/** @brief Red lines on the ground where a plate or track cannot come, so that the player sees what to move. */
UCLASS(NotPlaceable, Transient)
class AShieldRailOutline : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailOutline();

	/** @brief Shows the edge of a plate. */
	void ShowPlate(const AShieldRailBase& Base, const FShieldRailRegion& Region);
	/** @brief Shows the line of refused track; the straight line between the points when no curve could be made. */
	void ShowTrack(const AShieldRailBase& Base, const FShieldRailTrackPlan& Plan, const TArray<FVector2D>& Points);
	void Clear() const;

private:
	UPROPERTY(VisibleAnywhere, Category = "Shield Rail")
	TObjectPtr<UInstancedStaticMeshComponent> M_Bars;

	void ShowLine(const AShieldRailBase& Base, const TArray<FVector2D>& Points) const;
	void AddBar(const FVector& From, const FVector& To) const;
};
