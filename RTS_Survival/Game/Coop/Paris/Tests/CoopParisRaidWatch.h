// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
class ACoopParisEnemyController;
class UWorld;

/**
 * @brief For the long test match: says of every raider whether it got to the base through the ruined streets, or where it stood
 * instead. The match log only says that a raid set out. Logs one line RTS_PARIS_RAID for each unit when its raid ends.
 */
class FCoopParisRaidWatch
{
public:
	void Step(const UWorld& World, double Seconds);

private:
	struct FRaider
	{
		FString Name;
		int32 Bank = 0;
		double StartedAt = 0.0;
		TOptional<double> ArrivedAt;
		double NearestCm = TNumericLimits<double>::Max();
		FVector Place = FVector::ZeroVector;
		double StandsSince = 0.0;
		// Before it arrived.
		double LongestStand = 0.0;
		FVector LongestStandAt = FVector::ZeroVector;
	};

	void LookAt(AActor& Unit, int32 Bank, const FVector& Target, double Seconds);
	static void LogEnd(const FRaider& Raider, bool bIsAlive, double Seconds);

	TMap<TWeakObjectPtr<AActor>, FRaider> M_Raiders;
	TWeakObjectPtr<const ACoopParisEnemyController> M_Controller;
	double M_NextLook = 0.0;
};

#endif
