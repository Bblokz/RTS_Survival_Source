// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class ATeamWeaponController;
class UWorld;
enum class ETeamWeaponState : uint8;

/**
 * @brief For map tests: logs every change of state of every gun (RTS_GUN_STATE) and counts the guns that are marked as
 * deployed while they travel. Such a gun gives its crew guard orders instead of keeping it in formation.
 */
class FTeamWeaponStateWatch
{
public:
	void Step(const UWorld& World, double Seconds);
	int32 GetGunsSeen() const { return M_Samples.Num(); }
	int32 GetGunsDeployedOnTheMove() const { return M_Faults; }

private:
	struct FSample
	{
		FVector Place = FVector::ZeroVector;
		ETeamWeaponState State = static_cast<ETeamWeaponState>(0);
		bool bIsKnown = false;
		bool bIsFaulty = false;
	};

	void Look(const ATeamWeaponController& Gun, double Seconds);

	TMap<TWeakObjectPtr<const ATeamWeaponController>, FSample> M_Samples;
	double M_NextLook = 0.0;
	int32 M_Faults = 0;
};

#endif
