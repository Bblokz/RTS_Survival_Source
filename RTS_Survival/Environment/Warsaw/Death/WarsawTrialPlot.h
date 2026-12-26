// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/DestructableEnvActor/CrushDestructionTypes/ECrushDestructionType.h"
#include "WarsawTrialPlot.generated.h"

class UDecalComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/** @brief What marks a field as a plot that somebody measured out. Empty parts are left away. */
USTRUCT(BlueprintType)
struct FWarsawPlotLook
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plot")
	TObjectPtr<UStaticMesh> StakeMesh = nullptr;

	// Runs 4 m along +X from stake to stake; stretched to fit.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plot")
	TObjectPtr<UStaticMesh> CordMesh = nullptr;

	// Its painted side looks along +Y.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plot")
	TObjectPtr<UStaticMesh> SignMesh = nullptr;

	// Decal of tilled ground; gets the place and size of the field and the rows of the plants.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plot")
	TObjectPtr<UMaterialInterface> SoilMaterial = nullptr;

	// World yaw of the sign. 0: readable for the camera a match starts with, which looks along -Y.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plot")
	float SignWorldYaw = 0.f;
};

/** @brief Size of a plot and what its field knows about it. */
struct FWarsawPlotShape
{
	FVector2D SizeCm = FVector2D::ZeroVector;
	float RowSpacing = 100.f;
	int32 Seed = 0;
	ECrushDestructionType CrushType = ECrushDestructionType::AnyTank;
};

/**
 * @brief Stakes with cord, a sign and tilled soil round one of Harvest's trial fields. Scenery without collision: a vehicle
 * that is heavy enough to crush the wheat also pushes the stakes over. Transient, made anew by its field.
 */
UCLASS()
class UWarsawTrialPlot : public UObject
{
	GENERATED_BODY()

public:
	void Build(AActor& Field, const FWarsawPlotLook& Look, const FWarsawPlotShape& Shape);
	void Clear();
	// Pushes over what stands under a vehicle now. Call when plants of the field went down.
	void PushOverUnderVehicles();
	// Pushes one stake over along Heading; the cords on it drop.
	void PushOver(int32 StakeIndex, const FVector& Heading);

	int32 GetNumStakes() const { return M_Stakes.Num(); }
	int32 GetNumFallenStakes() const;

private:
	struct FStake
	{
		FVector Foot = FVector::ZeroVector;
		FRotator Turn = FRotator::ZeroRotator;
		// The cord to the next stake, INDEX_NONE without one.
		int32 CordIndex = INDEX_NONE;
		bool bHasFallen = false;
	};

	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> M_Field;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> M_StakeMeshes;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> M_CordMeshes;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Sign;

	UPROPERTY(Transient)
	TObjectPtr<UDecalComponent> M_Soil;

	FWarsawPlotShape M_Shape;
	TArray<FStake> M_Stakes;

	void PlaceStakes(const FRandomStream& Random);
	void PlaceCords(const FRandomStream& Random);
	void PlaceSign(const FWarsawPlotLook& Look);
	void PlaceSoil(UMaterialInterface& Material);
	void DropCord(int32 StakeIndex);

	template <typename TMeshComponent>
	TMeshComponent* CreateMesh(UStaticMesh* Mesh) const;
	// World position on the ground under a point of the field.
	FVector FindGround(const FVector2D& LocalPoint) const;
};
