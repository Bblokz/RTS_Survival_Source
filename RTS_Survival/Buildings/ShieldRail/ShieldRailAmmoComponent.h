// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"

#include "ShieldRailAmmoComponent.generated.h"

class AShieldRailBase;
class AShieldRailCar;
class UShieldRailTrafficComponent;
class UWeaponState;
struct FShieldRailRegion;

/** What the ammunition car of a gun does. */
UENUM()
enum class EShieldRailAmmoStep : uint8
{
	// Stands empty at the gun, or is not there yet.
	Waiting,
	ToHQ,
	Loading,
	ToGun,
	// The gun reloads from the car.
	Unloading
};

/**
 * @brief Lets a heavy gun of a rail base reload only from its ammunition car. An empty magazine sends the car to the HQ; the
 * reload of the weapon, with its normal length, starts when the car is back, whether or not there is a target. Without track
 * to the HQ no ammunition comes. The base adds it to every building whose plate has a spur.
 */
UCLASS()
class RTS_SURVIVAL_API UShieldRailAmmoComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static UShieldRailAmmoComponent* FindOrAdd(AActor& Building, AShieldRailBase& Base, int32 RegionId);

	EShieldRailAmmoStep GetStep() const { return M_Step; }
	AShieldRailCar* GetCar() const { return M_Car.Get(); }
	/** @return How often the car brought ammunition. */
	int32 GetDeliveryCount() const { return M_DeliveryCount; }

	/** @return Whether a cart of the sunken magazine may bring the next load instead of its own car. */
	bool GetCanReserve() const;
	/**
	 * @brief Keeps its own car away from the gun for a shell cart; again while reserved makes it last longer.
	 * @param Seconds After this its own car comes, so the gun never waits for a cart that is lost.
	 * @return False while its own car brings a load.
	 */
	bool TryReserve(double Seconds);
	void EndReservation();
	bool GetIsReserved() const;
	/** @return Whether its own car is out of the dead end. */
	bool GetIsDeadEndFree() const;
	/** @return Where a car stands at the gun; unset without a plate. */
	TOptional<FVector> FindPlaceAtGun() const;
	/** Another cart brought ammunition: the gun reloads as from its own car. */
	void TakeDelivery();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	TWeakObjectPtr<AShieldRailBase> M_Base;
	TWeakObjectPtr<AShieldRailCar> M_Car;
	// Weapons that still have to reload from the load on the car.
	TSet<TWeakObjectPtr<UWeaponState>> M_ToServe;
	// Weapons whose magazine is watched.
	TSet<TWeakObjectPtr<UWeaponState>> M_Known;
	FTimerHandle M_ThinkTimer;
	int32 M_RegionId = INDEX_NONE;
	int32 M_DeliveryCount = 0;
	// When the load is on the car, and at the gun when it is off.
	double M_StepEndsAt = 0.0;
	double M_ReservedUntil = 0.0;
	EShieldRailAmmoStep M_Step = EShieldRailAmmoStep::Waiting;

	TArray<UWeaponState*> GetWeapons() const;
	const FShieldRailRegion* FindRegion() const;
	UShieldRailTrafficComponent* GetTraffic() const;
	bool GetIsGunStanding() const;
	bool GetNeedsAmmo() const;
	void Think();
	/** Watches weapons that came since and blocks every reload that the car did not bring. */
	void KeepWeaponsWaiting();
	void SetStep(EShieldRailAmmoStep Step);
	/** @return Whether there is a car. A new one comes from the HQ, so it has a load when the gun is empty. */
	bool KeepCar(UShieldRailTrafficComponent& Traffic, const FVector& PlaceAtGun);
	void SendForAmmo(UShieldRailTrafficComponent& Traffic);
	void ThinkStep(UShieldRailTrafficComponent& Traffic, const FVector& PlaceAtGun);
	void StartUnloading();
	void ServeWeapons();
	/** Marks every weapon that is not full for a reload. */
	void AddWeaponsToServe();
	void ReloadServedWeapons();
	void OnMagazineChanged(int32 Rounds, TWeakObjectPtr<UWeaponState> Weapon);
	void RetireCar();
};
