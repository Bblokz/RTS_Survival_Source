// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShieldRailTravel.h"

#include "ShieldRailCar.generated.h"

class AStandaloneTurret;
class UStaticMesh;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EShieldRailCarKind : uint8
{
	Gun,
	Crane,
	// Brings ammunition to one gun. It carries no turret, so nobody can shoot or select it.
	Ammo,
	// Takes the loads of harvesters and brings them home, see UShieldRailCartComponent.
	Cart
};

/** @brief How a car looks and what it carries. */
USTRUCT(BlueprintType)
struct FShieldRailCarDesign
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Config, Category = "Car")
	TSoftObjectPtr<UStaticMesh> Chassis;

	// Turns round the origin of the chassis, for a crane; may be empty.
	UPROPERTY(EditAnywhere, Config, Category = "Car")
	TSoftObjectPtr<UStaticMesh> Boom;

	// The unit on the car: it has the health, the weapon and the orders. The car lives as long as it does. An ammunition car
	// has none.
	UPROPERTY(EditAnywhere, Config, Category = "Car")
	TSoftClassPtr<AStandaloneTurret> Turret;

	UPROPERTY(EditAnywhere, Config, Category = "Car")
	float TurretScale = 0.42f;

	UPROPERTY(EditAnywhere, Config, Category = "Car")
	FVector TurretOffset = FVector(0.0, 0.0, 130.0);

	UPROPERTY(EditAnywhere, Config, Category = "Car", meta = (ClampMin = "10"))
	float Speed = 500.f;
};

/**
 * @brief A car on the track of a rail base. It only drives the route it is given; UShieldRailTrafficComponent decides where
 * cars go. The turret on it is an ordinary standalone turret, so that aiming, damage, orders, veterancy and the selection
 * work as for every other one.
 */
UCLASS()
class RTS_SURVIVAL_API AShieldRailCar : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailCar();

	static AShieldRailCar* SpawnCar(
		UWorld& World, int32 Player, EShieldRailCarKind Kind, const FShieldRailCarDesign& Design,
		const FTransform& Location);

	EShieldRailCarKind GetKind() const { return M_Kind; }
	AStandaloneTurret* GetTurret() const { return M_Turret.Get(); }
	UStaticMeshComponent* GetChassis() const { return M_Chassis; }
	bool GetIsAlive() const;
	/** What it was needed for is gone: it sinks away. For a car without a turret. */
	void Retire() { bM_IsRetired = true; }
	/** Sets what lies on the deck while the car is loaded. */
	void SetLoadMesh(UStaticMesh* Mesh);
	void SetIsLoaded(bool bIsLoaded);
	/** A car never turns round: turned, its load still lies as the crane of the gun expects it. */
	void SetIsLoadTurned(bool bIsTurned);
	bool GetIsLoaded() const { return bM_IsLoaded; }

	void DriveRoute(const FShieldRailWay& Route);
	void StopDriving() { bM_IsDriving = false; }
	bool GetIsDriving() const { return bM_IsDriving; }
	/** Holds the car where it is, with its route, while something is in the way. */
	void SetIsHeld(const bool bIsHeld) { bM_IsHeld = bIsHeld; }
	bool GetIsHeld() const { return bM_IsHeld; }
	const FShieldRailWay& GetRoute() const { return M_Route; }
	double GetRouteDistance() const { return M_RouteDistance; }
	double GetTopSpeed() const { return M_TopSpeed; }
	double GetSpeed() const { return M_Speed; }
	/** While stowed the turret holds its fire and the boom lies along the car, so that both fit through the door. */
	void SetIsStowed(bool bIsStowed);
	bool GetIsStowed() const { return bM_IsStowed; }
	/** Turns the boom of a crane to a place. */
	void PointBoomAt(const FVector& Location);
	/** Which way the boom points, for the guest of a co-op match. */
	uint8 NetCopy_ReadBoom() const;
	void NetCopy_ShowBoom(uint8 Yaw);

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Car")
	TObjectPtr<UStaticMeshComponent> M_Chassis;

	UPROPERTY(VisibleAnywhere, Category = "Car")
	TObjectPtr<UStaticMeshComponent> M_Boom;

	UPROPERTY(VisibleAnywhere, Category = "Car")
	TObjectPtr<UStaticMeshComponent> M_Load;

	TWeakObjectPtr<AStandaloneTurret> M_Turret;
	EShieldRailCarKind M_Kind = EShieldRailCarKind::Gun;
	FShieldRailWay M_Route;
	double M_RouteDistance = 0.0;
	double M_Speed = 0.0;
	double M_TopSpeed = 500.0;
	TOptional<FVector> M_BoomTarget;
	double M_SinkSeconds = -1.0;
	bool bM_IsDriving = false;
	bool bM_IsHeld = false;
	bool bM_IsStowed = false;
	bool bM_IsRetired = false;
	bool bM_IsLoaded = false;

	bool SpawnTurret(int32 Player, const FShieldRailCarDesign& Design);
	void Drive(double Seconds);
	void PlaceOnRoute(double Seconds);
	void TurnBoom(double Seconds);
	void Sink(double Seconds);
};
