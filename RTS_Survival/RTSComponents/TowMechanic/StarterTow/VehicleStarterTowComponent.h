// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "VehicleStarterTowComponent.generated.h"

class ASquadController;
class ATankMaster;
class ATeamWeaponController;

/**
 * @brief Add to a towing vehicle that is trained together with a crewed gun: the gun comes hooked on.
 * @note SET IN BP: M_SquadToTow. The vehicle also needs a VehicleTowComponent and a CargoComponent.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UVehicleStarterTowComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UVehicleStarterTowComponent();

	bool GetHasHookedStarterGun() const { return bM_HasHookedGun; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// The squad with the gun. It is a normal squad of the vehicle's owner without extra cost.
	UPROPERTY(EditDefaultsOnly, Category="StarterTow")
	ESquadSubtype M_SquadToTow = ESquadSubtype::Squad_None;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_Squad;

	FTimerHandle M_StepTimer;
	int32 M_HookAttempts = 0;
	bool bM_HasAskedForSquad = false;
	bool bM_HasHookedGun = false;

	/**
	 * @brief Waits for the vehicle to be in play, asks once for the squad and hooks its gun when it is loaded.
	 * Runs on a timer because both units finish loading at their own time.
	 */
	void StepStarterTow();
	bool GetIsVehicleInPlay(ATankMaster& Vehicle) const;
	void RequestSquad(const ATankMaster& Vehicle);
	void OnSquadSpawned(AActor* SpawnedActor);
	void TryHookGun(ATankMaster& Vehicle);
	void Stop();
};
