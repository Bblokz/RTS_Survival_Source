// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/Units/TeamWeapons/TowSway/TeamWeaponTowSway.h"
#include "InfernusFuelTrailer.generated.h"

class ATrackedTankMaster;
class UBehaviour;
class UStaticMeshComponent;

/**
 * @brief Fuel trailer that hangs behind a flame tank for its whole life. Place it as a child actor on the hull socket
 * TrailerHitch. When it is shot away the tank lives on with shorter flames; it never pushes or blocks a vehicle.
 * @note SET IN BP: M_TrailerLostBehaviour, the three meshes and a HealthComponent.
 */
UCLASS()
class RTS_SURVIVAL_API AInfernusFuelTrailer : public AHPActorObjectsMaster
{
	GENERATED_BODY()

public:
	AInfernusFuelTrailer(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;

	/** @return 0 for a lost trailer, else 1 to 255 for its health. */
	uint8 NetCopy_ReadHealthByte() const;

	/** @brief Shows a client what the host says about this trailer; 0 takes it away. */
	void NetCopy_ApplyHealthByte(const uint8 HealthByte);

protected:
	virtual void BeginPlay() override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;

	/** @brief Effects only, on both machines of a match: the wreck comes from M_TrailerWreckClass. */
	UFUNCTION(BlueprintImplementableEvent, Category = "FuelTrailer")
	void BP_OnTrailerLost();

	// Blueprint child of UBehaviourWeapon with DamageTicks -2: the flame iterations are the burn time.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "FuelTrailer")
	TSubclassOf<UBehaviour> M_TrailerLostBehaviour;

	// Optional; put on the ground where the trailer was lost.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "FuelTrailer")
	TSubclassOf<AActor> M_TrailerWreckClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "FuelTrailer", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float M_HealthFractionOfTank = 0.25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "FuelTrailer", meta = (ClampMin = "1.0"))
	float M_WheelRadiusCm = 50.f;

	// Point between the wheels on the ground, from the drawbar eye that is the origin of the trailer.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "FuelTrailer")
	FVector M_AxleGroundOffsetCm = FVector(-235.f, 0.f, -57.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "FuelTrailer")
	FTeamWeaponTowSwaySettings M_TowSwaySettings;

private:
	// Origin at the drawbar eye, nose +X towards the tank.
	UPROPERTY(VisibleDefaultsOnly, Category = "FuelTrailer")
	TObjectPtr<UStaticMeshComponent> M_TrailerMesh;

	UPROPERTY(VisibleDefaultsOnly, Category = "FuelTrailer")
	TObjectPtr<UStaticMeshComponent> M_WheelLeftMesh;

	UPROPERTY(VisibleDefaultsOnly, Category = "FuelTrailer")
	TObjectPtr<UStaticMeshComponent> M_WheelRightMesh;

	UPROPERTY()
	TWeakObjectPtr<ATrackedTankMaster> M_Tank;

	FTeamWeaponTowSwaySimulation M_TowSway;
	FTowedWheelSpin M_WheelSpin;

	void BeginPlay_SetupCollision() const;
	void BeginPlay_FollowTankOwner();
	void SetupHealthFromTank();
	void OnTankOwnerChanged(uint8 OldOwningPlayer, uint8 NewOwningPlayer);
	void SetWeaponCollisionForPlayer(const int32 OwningPlayer) const;
	void ApplyTrailerLostToTank() const;
	void SpawnWreck() const;
	void SpinWheels();
};
