// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UGameUnitManager;

/** One soldier or vehicle that can be shot at. */
struct FWarsawBody
{
	AActor* Body = nullptr;
	FVector Place = FVector::ZeroVector;
	// The squad of a soldier, crews of guns included, or the vehicle.
	FString Name;
	bool bIsVehicle = false;
};

namespace WarsawBattleUnits
{
	/** @return Every living soldier and vehicle of the player, crews of guns too, which no list of combat units has. */
	TArray<FWarsawBody> GetBodies(const UGameUnitManager& Manager, int32 Player);
}
