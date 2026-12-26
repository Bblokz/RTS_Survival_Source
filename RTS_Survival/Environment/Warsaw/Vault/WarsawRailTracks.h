// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WarsawRailTracks.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UStaticMesh;

/** @brief One line of track in the actor's space. */
USTRUCT(BlueprintType)
struct FWarsawRailLine
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rail")
	TArray<FVector> Points;
};

/** @brief The tracks of the Praga yard, laid from one short piece as instances. They stop nobody. */
UCLASS()
class RTS_SURVIVAL_API AWarsawRailTracks : public AActor
{
	GENERATED_BODY()

public:
	AWarsawRailTracks();

	UFUNCTION(BlueprintPure, Category = "Warsaw|Rail")
	int32 GetNumPieces() const;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rail")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Pieces;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rail")
	TObjectPtr<UStaticMesh> PieceAsset;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rail", meta = (ClampMin = "100", Units = "Centimeters"))
	float PieceLength = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rail")
	TArray<FWarsawRailLine> Lines;

private:
	void LayLine(const FWarsawRailLine& Line);
};
