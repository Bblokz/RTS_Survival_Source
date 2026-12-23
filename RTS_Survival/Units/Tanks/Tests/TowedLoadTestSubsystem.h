// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "DeployTestSubsystem.h"
#include "TowedLoadTestSubsystem.generated.h"

class ATeamWeaponController;

/**
 * @brief -StarterTowValidate: the vehicle gets its gun hooked on, pulls it, lets it go and is destroyed. The rocket
 * table, on vehicles that have one, must stay folded while a gun hangs behind.
 */
UCLASS()
class UStarterTowTestSubsystem : public UDeployTestSubsystem
{
	GENERATED_BODY()

protected:
	virtual const TCHAR* GetTestSwitch() const override { return TEXT("StarterTowValidate"); }
	virtual void TickTest() override;

private:
	float M_MaxTurnOnHook = 0.f;

	void CheckHooked();
	void WatchDrive();
	void OrderDetach();
	void CheckDetached();
	AActor* GetTowedActor() const;
	int32 CountGunSquads() const;
	float GetTableAlpha() const;
};

/**
 * @brief -FuelTrailerValidate: the flame tank pulls its trailer, loses it, lives on with the lost-trailer behaviour and
 * is destroyed.
 */
UCLASS()
class UFuelTrailerTestSubsystem : public UDeployTestSubsystem
{
	GENERATED_BODY()

protected:
	virtual const TCHAR* GetTestSwitch() const override { return TEXT("FuelTrailerValidate"); }
	virtual void TickTest() override;

private:
	int32 M_BehavioursBefore = 0;

	void CheckTrailer();
	void ShootTrailerAway();
	void CheckTankLivesOn();
	int32 CountBehaviours() const;
	int32 CountTrailers() const;
};
