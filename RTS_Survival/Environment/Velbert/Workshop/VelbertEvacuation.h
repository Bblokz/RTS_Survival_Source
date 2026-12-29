// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"
#include "RTS_Survival/Environment/Warsaw/Vault/WarsawVaultTypes.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"

#include "VelbertEvacuation.generated.h"

// The numbers are the states of VEL_Evacuation in the build contract: do not reorder.
UENUM(BlueprintType)
enum class EVelbertEvacuationState : uint8
{
	UnderRepair = 0,
	Ready = 1,
	Gone = 2
};

/** @brief One vehicle of the workshop and its two drives; all points are in the space of the actor. */
USTRUCT(BlueprintType)
struct FVelbertEvacuationVehicle
{
	GENERATED_BODY()

	// Name of the mesh component in the Blueprint.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Evacuation")
	FName ComponentName;

	// From the stand to the place in the column.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Evacuation")
	TArray<FVector> WayToColumn;

	// From the place in the column out of the valley; at its end the vehicle disappears.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Evacuation")
	TArray<FVector> WayOut;

	// Seconds between the order and the first metre, so that no two vehicles meet.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Evacuation", meta = (ClampMin = "0", Units = "Seconds"))
	float ColumnDelay = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Evacuation", meta = (ClampMin = "0", Units = "Seconds"))
	float ExitDelay = 0.f;

	// Turn of the mesh that makes its front look along +X.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Evacuation")
	float MeshYaw = 0.f;

	// Played where the vehicle stands when its engine starts.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Evacuation")
	FWarsawPropEffect EngineStart;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnVelbertEvacuationStateChanged, EVelbertEvacuationState, State, bool, bInstant);

/**
 * @brief The tanks and trucks in the yard of the hammer mills: under repair on their stands, ready in a column, gone.
 * In play the vehicles drive from one place to the next; the actor ticks only during such a drive.
 * @note The Blueprint adds the vehicles as mesh components named in Vehicles, everything else that changes as components
 * with the tags UnderRepair, Ready and Gone. The vehicles are scenery: no health, no collision, no orders.
 */
UCLASS()
class RTS_SURVIVAL_API AVelbertEvacuation : public AEnvironmentActor, public IVelbertStateful
{
	GENERATED_BODY()

public:
	AVelbertEvacuation(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;

	virtual void SetVelbertState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetVelbertState_Implementation() const override { return static_cast<int32>(M_State); }

	/**
	 * @brief The mission and the films ask the yard for its places, so a moved mesh never leaves a wrong number elsewhere.
	 * @param PointTag Column, Truck or Exit.
	 * @return World transforms in the order of the component names; +X looks the way a vehicle there should face.
	 */
	UFUNCTION(BlueprintPure, Category = "Velbert|Evacuation")
	TArray<FTransform> GetPoints(const FName PointTag) const;

	// Vehicles are still on their way to the place that belongs to the state.
	UFUNCTION(BlueprintPure, Category = "Velbert|Evacuation")
	bool GetIsDriving() const { return M_Drives.Num() > 0; }

	UPROPERTY(BlueprintAssignable, Category = "Velbert|Evacuation")
	FOnVelbertEvacuationStateChanged OnVelbertStateChanged;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evacuation")
	TObjectPtr<USceneComponent> YardRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evacuation")
	TArray<TObjectPtr<UBoxComponent>> NavBoxes;

	// Stands and heavy dressing; never the lane of the tanks.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Evacuation")
	TArray<FWarsawNavBlock> NavBlocks;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Evacuation")
	TArray<FVelbertEvacuationVehicle> Vehicles;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Evacuation", meta = (ClampMin = "1"))
	float DriveSpeed = 420.f;

	// Length over which a vehicle gets up to speed and brakes.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Evacuation", meta = (ClampMin = "1"))
	float EaseDistance = 350.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Evacuation")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Evacuation")
	TObjectPtr<USoundConcurrency> SoundConcurrency;

private:
	struct FDrive
	{
		// Found once at the start of the drive: searching the components of the yard in every frame was the cost of a drive.
		TWeakObjectPtr<USceneComponent> VehicleMesh;
		int32 VehicleIndex = INDEX_NONE;
		float SecondsToWait = 0.f;
		float Distance = 0.f;
		float Length = 0.f;
	};

	const TArray<FVector>& GetWay(const FVelbertEvacuationVehicle& Vehicle) const;
	USceneComponent* FindVehicle(const FVelbertEvacuationVehicle& Vehicle) const;

	void ShowState(bool bInstant) const;
	// Every vehicle to the end of the way of the current state.
	void PlaceVehicles() const;
	// Every vehicle under way to the place it has reached by now, also when the camera is far.
	void PlaceDrivingVehicles() const;
	void StartDrives();
	/** @return True when the vehicle has arrived. */
	bool AdvanceDrive(FDrive& Drive, float DeltaSeconds) const;
	// True without a camera as well, so that a server and a test see the real places.
	bool GetIsNearCamera(const FVector& PlaceInYard) const;
	void PlaceOnWay(USceneComponent& VehicleMesh, const TArray<FVector>& Way, float Distance, float MeshYaw) const;

	static float GetLength(const TArray<FVector>& Way);
	static FVector GetPointAt(const TArray<FVector>& Way, float Distance);

	EVelbertEvacuationState M_State = EVelbertEvacuationState::UnderRepair;

	TArray<FDrive> M_Drives;
};
