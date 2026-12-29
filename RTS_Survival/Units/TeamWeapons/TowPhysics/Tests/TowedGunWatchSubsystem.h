// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TowedWheelProbe.h"
#include "TowedGunWatchSubsystem.generated.h"

class ATeamWeapon;

/**
 * @brief -TowGunWatch, next to another test: measures every gun on a hook and logs its wheels, on a host and on a guest.
 * -TowGunHang=Squad_Rus_53K_45MM[,...] also gives each vehicle that test spawns such a gun, in turn.
 */
UCLASS()
class UTowedGunWatchSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	struct FWatchedGun
	{
		TWeakObjectPtr<const ATeamWeapon> Gun;
		FTowedWheelProbe Probe;
		float LargestHookGap = 0.f;
		float LargestAngle = 0.f;
		double FirstSeconds = 0.0;
	};

	TArray<FWatchedGun> M_Guns;
	TSet<TWeakObjectPtr<const AActor>> M_SeenVehicles;
	double M_NextLogSeconds = 0.0;
	int32 M_NumHung = 0;

	void HangGuns(UWorld& World);
	void WatchGun(const ATeamWeapon& Gun, double NowSeconds);
	void LogGuns(const UWorld& World) const;
};
