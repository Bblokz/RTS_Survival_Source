// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShieldRailSupplyRun.h"
#include "ShieldRailSupplyTrain.generated.h"

class ABuildingExpansion;
class AShieldRailBase;
class UAudioComponent;
class UStaticMeshComponent;

/** @brief The meshes of one wagon. */
USTRUCT()
struct FShieldRailSupplyWagon
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Bogies;
};

/** @brief A place where the supply line crosses other track. */
struct FShieldRailSupplyCrossingPlace
{
	FVector2D Place = FVector2D::ZeroVector;
	// Along the line of the train.
	FVector2D Part = FVector2D::ZeroVector;
	bool bIsHeld = false;
};

/**
 * @brief The supply train of one region with a supply line, and the tunnel it comes from. It drives in, unloads and backs out, as
 * long as the line is whole and the building works. Nobody can shoot it: the track is what an enemy has to cut.
 * It lives as long as the region does; a building that is lost and bought again gets the same train.
 */
UCLASS(NotBlueprintable)
class RTS_SURVIVAL_API AShieldRailSupplyTrain : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailSupplyTrain();

	static AShieldRailSupplyTrain* FindOrSpawn(AShieldRailBase& Base, int32 RegionId);
	static AShieldRailSupplyTrain* Find(const AShieldRailBase& Base, int32 RegionId);

	const FShieldRailSupplyRun& GetRun() const { return M_Run; }
	int32 GetDeliveryCount() const { return M_DeliveryCount; }
	bool GetIsTunnelShown() const;
	/** For tests: the next train comes at once. */
	void ComeNow() { M_Run.SkipWait(1.0e6); }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	TWeakObjectPtr<AShieldRailBase> M_Base;
	int32 M_RegionId = INDEX_NONE;
	FShieldRailSupplyRun M_Run;
	TArray<FShieldRailSupplyCrossingPlace> M_Crossings;
	// Parts of the line that are cut.
	TArray<FVector2D> M_Cuts;
	int32 M_TravelRevision = INDEX_NONE;
	bool bM_IsLineBuilt = false;
	bool bM_IsHeard = false;
	int32 M_DeliveryCount = 0;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Tunnel;

	UPROPERTY(Transient)
	TArray<FShieldRailSupplyWagon> M_Wagons;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> M_DriveSound;

	/** Reads the line, its crossings and its cuts again. @return False when the region or its line is gone. */
	bool ReadTrack();
	void MakeMeshes();
	UStaticMeshComponent* AddPart(class UStaticMesh* Mesh);
	void ShowTunnel();
	ABuildingExpansion* FindBuilding() const;
	FShieldRailSupplyLeave GetLeave();
	/** Takes the crossings it is about to drive over and gives back those behind it. @return How far it may go. */
	double HoldCrossings();
	void OnEvent(EShieldRailSupplyEvent Event);
	void SetIsFull(bool bIsFull);
	void Deliver() const;
	void ShowUnloading() const;
	void PlaceWagons();
	void PlaySounds();
};
