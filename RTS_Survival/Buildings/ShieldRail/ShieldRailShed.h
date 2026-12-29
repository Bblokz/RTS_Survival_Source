// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Storage/ShieldRailStorage.h"

#include "ShieldRailShed.generated.h"

class AShieldRailBase;
class ANomadicVehicle;
class UPointLightComponent;
class UShieldRailDerrick;
class UStaticMeshComponent;
struct FShieldRailPlatform;

enum class EShieldRailShedState : uint8
{
	// There is no HQ vehicle on the HQ's platform, or it has not started to unfold.
	NoHeadquarters,
	Rising,
	Standing,
	// It was destroyed; no new cars.
	Lost
};

/**
 * @brief Turns the HQ of a rail base into the Rotunda: gives the HQ vehicle its building mesh, and has the keyhole doors, the
 * signals and the light in the hall, the derrick on the dome, and the stores with their cranes beside it. The doors open for
 * every car near them, so host and guest each work it out themselves.
 * The rail base makes one on every machine.
 */
UCLASS()
class RTS_SURVIVAL_API AShieldRailShed : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailShed();

	static AShieldRailShed* SpawnShed(AShieldRailBase& Base);

	EShieldRailShedState GetState() const { return M_State; }
	/** @return Whether a car can drive through the door now. */
	bool GetIsOpen() const;
	/** @return The stores on the plate; without a station while the HQ does not stand. */
	const FShieldRailStorage& GetStorage() const { return M_Storage; }

	/** @return Where the health bar hangs, in the axes of the building: beside the post of the derrick. */
	static FVector GetHealthBarPlace();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Shed")
	TObjectPtr<UStaticMeshComponent> M_DoorLeft;

	UPROPERTY(VisibleAnywhere, Category = "Shed")
	TObjectPtr<UStaticMeshComponent> M_DoorRight;

	UPROPERTY(VisibleAnywhere, Category = "Shed")
	TObjectPtr<UStaticMeshComponent> M_Lamps;

	UPROPERTY(VisibleAnywhere, Category = "Shed")
	TObjectPtr<UPointLightComponent> M_Light;

	// Comes out of the ground in place of the vehicle's own mesh, which already stands there for paths and shells.
	UPROPERTY(VisibleAnywhere, Category = "Shed")
	TObjectPtr<UStaticMeshComponent> M_RisingBuilding;

	UPROPERTY(VisibleAnywhere, Category = "Shed")
	TObjectPtr<UShieldRailDerrick> M_Derrick;

	TWeakObjectPtr<AShieldRailBase> M_Base;
	TWeakObjectPtr<ANomadicVehicle> M_Headquarters;
	FShieldRailStorage M_Storage;
	EShieldRailShedState M_State = EShieldRailShedState::NoHeadquarters;
	double M_RiseSeconds = 0.0;
	double M_NextSearchSeconds = 0.0;
	double M_NextWorkSearchSeconds = 0.0;
	bool bM_IsWorkGoingOn = false;
	// From closed to open.
	double M_DoorAlpha = 0.0;

	bool GetIsValidBase() const;
	void SetUpMeshes();
	ANomadicVehicle* FindHeadquarters(const FShieldRailPlatform& Platform) const;
	/** Gives the vehicle the shed as its building, before or after it unfolded. */
	void DressHeadquarters(ANomadicVehicle& Headquarters) const;
	void MoveDecoration(const ANomadicVehicle& Headquarters) const;
	EShieldRailShedState ReadState();
	void SetState(EShieldRailShedState State);
	/**
	 * @brief Puts the building on the platform to the centimetre, wherever the vehicle came to rest.
	 * @return Whether it stood somewhere else.
	 */
	bool PlaceBuilding() const;
	void Rise(double Seconds);
	void ShowRising(bool bIsRising) const;
	void PaintTeamColor() const;
	bool GetIsCarNearDoor(const FShieldRailPlatform& Platform) const;
	void PlaceDoors(double Height) const;
	void MoveDoors(bool bToOpen, double Seconds);
	void MoveDerrick(double Seconds);
	/** @return Whether a building of this player goes up near the HQ, or a bay on its plate serves a unit. */
	bool FindWorkGoingOn() const;
};
