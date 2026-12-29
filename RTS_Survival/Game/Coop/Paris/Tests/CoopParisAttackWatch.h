// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
class ASupplyPoint;
class UCoopParisCrownKeeper;
class UCoopParisDirector;
class UWorld;
struct FCoopParisCaptureGroup;

/**
 * @brief For the long test match: follows every group that the Soviets send to take a crown back, because the match log only
 * says that it failed. Logs RTS_PARIS_ATTACK for every unit that enters the circle or falls, and one line at the end.
 */
class FCoopParisAttackWatch
{
public:
	void Step(const UWorld& World, const UCoopParisDirector& Director, double Seconds);

private:
	struct FUnit
	{
		FString Name;
		// Unset while the unit has not been in the circle.
		TOptional<double> InsideSince;
		double DistanceCm = 0.0;
		bool bIsAlive = true;
	};

	struct FAttack
	{
		ECoopParisCrown Target = ECoopParisCrown::Tower;
		double StartedAt = 0.0;
		TOptional<double> LeftGatheringAt;
		TOptional<double> FirstInsideAt;
		double NearestCm = TNumericLimits<double>::Max();
		// How far the flag of the players came down while a Soviet unit stood in the circle.
		float LowestFlag = 1.f;
		bool bIsRunning = true;
		TMap<TWeakObjectPtr<AActor>, FUnit> Units;
	};

	const UCoopParisCrownKeeper* FindKeeper(const UWorld& World);
	void LookAtGroup(const FCoopParisCaptureGroup& Group, const ASupplyPoint& Point, double Seconds);
	static void LookAtUnit(int32 Id, FAttack& Attack, AActor& Actor, const ASupplyPoint& Point, double Seconds);
	static void LogLosses(int32 Id, FAttack& Attack, double Seconds);
	static void LogEnd(int32 Id, const FAttack& Attack, bool bIsTaken, double Seconds);

	// By the number of the group, which is also the number of the counterattack.
	TMap<int32, FAttack> M_Attacks;
	TWeakObjectPtr<const UCoopParisCrownKeeper> M_Keeper;
	double M_NextLook = 0.0;
};

#endif
