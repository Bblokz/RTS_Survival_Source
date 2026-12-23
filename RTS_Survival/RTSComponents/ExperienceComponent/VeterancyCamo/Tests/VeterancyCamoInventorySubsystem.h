// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "VeterancyCamoInventorySubsystem.generated.h"

class ACPPController;
class UMeshComponent;

/**
 * @brief Headless inventory for the veterancy camo tools (-VeterancyCamoInventory -VCIList=<file> -VCIOut=<file>
 * -VCIAt=X,Y): spawns every vehicle class in the list (one class path per line) in small batches, waits until turrets
 * and Blueprint-set meshes exist, and writes one line per mesh material slot: vehicle, actor, component, mesh, slot,
 * material. Materials set at runtime are only visible this way, not in the assets. -VCITeamColor=R,G,B picks a team
 * colour and adds custom primitive data 4-7 (colour) and 24-35 (chevron) to each line; -VCIPlayer=<n> spawns for
 * another player. Checked by Tools/SovietVehicleTeamColor/run_chevron_test.sh. Run with
 * Tools/VeterancyCamo/run_veterancy_camo_inventory.sh.
 */
UCLASS()
class UVeterancyCamoInventorySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

private:
	void OnWorldBeginPlay_PickTeamColor(const UWorld& InWorld);
	bool TryStartGame();
	void KeepGameRunning() const;
	bool TryGetCentre(FVector& OutCentre) const;
	void SpawnNextBatch();
	void DumpAndDestroyBatch();
	void DumpActor(const FString& VehicleClass, const AActor& Actor, const int32 Depth);
	void DumpMesh(const FString& VehicleClass, const AActor& Actor, const UMeshComponent& Mesh);
	void Finish();

	TArray<FString> M_ClassPaths;
	int32 M_PlayerIndex = 1;
	bool bM_WritePrimitiveData = false;
	TArray<FString> M_Lines;
	TArray<TPair<FString, TWeakObjectPtr<AActor>>> M_Batch;

	UPROPERTY()
	TWeakObjectPtr<ACPPController> M_PlayerController;

	FVector M_Centre = FVector::ZeroVector;
	double M_StartRealSeconds = 0.0;
	float M_BatchSpawnGameSeconds = 0.f;
	int32 M_NextClassIndex = 0;
	bool bM_IsActive = false;
	bool bM_HasStartedGame = false;
	bool bM_IsFinished = false;
};
