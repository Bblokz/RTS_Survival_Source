// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/Weapons/Turret/Clearance/DeckTurretClearance.h"
#include "TurretClearanceComponent.generated.h"

class ACPPTurretsMaster;
class ATankMaster;

/**
 * @brief Angles at which two turrets on one hull get in each other's way. Measured on the T-34/76 Pastukh meshes; other
 * vehicles need their own sweep. Yaws are degrees away from straight back (main gun) or straight ahead (rear guns).
 */
USTRUCT(BlueprintType)
struct FTurretClearanceSettings
{
	GENERATED_BODY()

	// Lowest pitch of the main gun while it points over the rear turret; its anim blueprint must reach this pitch.
	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Main Gun")
	float MainGunLiftPitch = 28.f;

	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Main Gun")
	float FullLiftYawFromBack = 38.f;

	// Between FullLiftYawFromBack and this the lift blends in; further round the main gun is free.
	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Main Gun")
	float NoLiftYawFromBack = 58.f;

	// Lowest pitch of the rear guns while they fire over the main turret's roof.
	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Rear Guns")
	float RearGunRoofPitch = 14.f;

	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Rear Guns")
	float FullRoofPitchYawFromFront = 34.f;

	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Rear Guns")
	float NoRoofPitchYawFromFront = 44.f;

	// While the main gun is within this many degrees of straight back, the rear turret gives way: its guns stay below
	// RearGunMaxPitchUnderBarrel and it leaves the front arc. Wider than the lift so the rear turret is clear in time.
	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Giving Way")
	float GiveWayMainYawFromBack = 85.f;

	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Giving Way")
	float RearClosedFrontHalfArc = 78.f;

	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Giving Way")
	float RearGunMaxPitchUnderBarrel = 0.f;

	// Degrees per second at which the rear guns' highest pitch comes down and goes up again.
	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Giving Way", meta = (ClampMin = "1"))
	float RearPitchLimitSpeed = 120.f;
};

/**
 * @brief Keeps a tank's main gun and a second turret on its engine deck from passing through each other. It only limits
 * the pitch the barrels show and the arc the rear turret may turn through; shells still fly at the target.
 * Small turrets on the front deck (DeckTurrets) use the same limits; a vehicle has a rear turret or deck turrets.
 * @note InitTurretClearance: call in the vehicle's blueprint BeginPlay, after both turrets were set up.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UTurretClearanceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTurretClearanceComponent();

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Turret Clearance")
	void InitTurretClearance(ACPPTurretsMaster* MainTurret, ACPPTurretsMaster* RearTurret);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance")
	FTurretClearanceSettings ClearanceSettings;

	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Setup")
	FName MainTurretComponentName = TEXT("Turret");

	// Name of the child actor component of the rear turret. When set, this component registers that turret on the tank
	// and starts itself; leave it empty to call InitTurretClearance from the vehicle's blueprint.
	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Setup")
	FName RearTurretComponentName = NAME_None;

	// Mesh of the rear or deck turret that carries its armour boxes.
	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Setup")
	FName RearArmorMeshName = TEXT("TurretCollision");

	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Setup")
	TArray<FArmorSettings> RearTurretArmor;

	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Deck Turrets")
	FDeckTurretClearanceSettings DeckClearanceSettings;

	// Fill this instead of RearTurretComponentName for a tank with small turrets on its front deck.
	UPROPERTY(EditDefaultsOnly, Category = "Turret Clearance|Deck Turrets")
	TArray<FDeckTurret> DeckTurrets;

private:
	// The turrets belong to the vehicle's child actor components and can be destroyed before this component.
	TWeakObjectPtr<ACPPTurretsMaster> M_MainTurret;
	TWeakObjectPtr<ACPPTurretsMaster> M_RearTurret;

	float M_RearMaxPitch = 0.f;

	void SetupTurretsByName();
	ACPPTurretsMaster* FindTurret(const FName ComponentName) const;
	void SetupSecondTurretArmor(const ATankMaster& Tank, const ACPPTurretsMaster& SecondTurret,
	                            const TArray<FArmorSettings>& Armor) const;
	void SetupDeckTurrets(ATankMaster& Tank, ACPPTurretsMaster& MainTurret);
	void TickMainGunOverDeck();

	void UpdateMainGunLift(const float MainYawFromBack) const;
	void UpdateRearTurret(const float MainYawFromBack, const float DeltaTime);

	/** @return Yaw of the turret's guns in the vehicle's frame, -180..180, 0 straight ahead. */
	float GetYawOnVehicle(const ACPPTurretsMaster& Turret) const;

	/** @return PitchInside up to InsideYaw, PitchOutside from OutsideYaw on, blended in between. */
	static float GetBlendedPitch(const float YawAway, const float InsideYaw, const float OutsideYaw,
	                             const float PitchInside, const float PitchOutside);
};
