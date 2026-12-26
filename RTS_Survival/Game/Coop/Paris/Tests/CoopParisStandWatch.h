// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
class UWorld;

/**
 * @brief For the long test match: finds units of the players that stand still for long although they have an order to move,
 * or to attack a target that loses no health. Logs RTS_PARIS_STILL, also when such a unit dies.
 */
class FCoopParisStandWatch
{
public:
	void Step(const UWorld& World, double Seconds);
	int32 GetCount() const { return M_Count; }

private:
	struct FStand
	{
		FString Name;
		FVector Place = FVector::ZeroVector;
		TWeakObjectPtr<AActor> Target;
		float TargetHealth = 0.f;
		double Since = 0.0;
		bool bIsLogged = false;
	};

	void Look(AActor& Unit, double Seconds);
	void ForgetTheDead(double Seconds);

	TMap<TWeakObjectPtr<AActor>, FStand> M_Stands;
	double M_NextLook = 0.0;
	int32 M_Count = 0;
};

#endif
