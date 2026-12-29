// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class ASquadController;
class ASquadUnit;
class FCoopParisSetDown;
class UWorld;

/**
 * @brief For the long test match: finds soldiers of all players that stand on ground they cannot walk on, or from which no way
 * leads to the Soviet base, however they got there. Logs RTS_PARIS_OFF_GROUND, and RTS_PARIS_DROP_FIELD for every air drop field.
 */
class FCoopParisGroundWatch
{
public:
	/** @param Goal Open ground that every unit must be able to reach. */
	void Step(const UWorld& World, const FVector& Goal, double Seconds);
	int32 GetSoldiersSeen() const { return M_Places.Num(); }
	int32 GetCount() const { return M_Count; }

private:
	void Look(ASquadController& Squad, const FCoopParisSetDown& Ground, double Seconds);
	void LookAtFields(const UWorld& World, const FCoopParisSetDown& Ground, double Seconds);

	TMap<TWeakObjectPtr<ASquadUnit>, FVector> M_Places;
	TSet<TWeakObjectPtr<ASquadUnit>> M_Reported;
	TSet<TWeakObjectPtr<ASquadController>> M_SquadsWithWay;
	TSet<TWeakObjectPtr<AActor>> M_Fields;
	double M_NextLook = 0.0;
	int32 M_WaysThisLook = 0;
	int32 M_Count = 0;
};

#endif
