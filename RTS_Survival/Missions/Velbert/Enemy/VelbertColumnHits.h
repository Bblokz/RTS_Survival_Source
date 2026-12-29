// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class AProjectile;
class UWorld;

/**
 * @brief Writes into the log which shells end on the vehicles of the column and who fired them, so that a lie that broke can be
 * explained. It decides nothing. Weapons without a projectile (machine guns) leave no trace here.
 */
class FVelbertColumnHits
{
public:
	/** @param Meant Who may hurt the column now; empty while nobody may. */
	void Step(const UWorld& World, const TArray<AActor*>& Vehicles, const FString& Meant);

private:
	struct FShot
	{
		TWeakObjectPtr<AActor> Vehicle;
		// Middle to middle at the last look.
		double DistanceCm = 0.0;
		FVector From = FVector::ZeroVector;
		int32 Player = INDEX_NONE;
		// Another one means: the pool has fired it again.
		uint32 Serial = 0;
	};

	void Follow(const AProjectile& Projectile, const TArray<AActor*>& Vehicles);
	static void Report(const UWorld& World, const FShot& Shot, const FString& Meant);

	// Shells in the air near a vehicle.
	TMap<TWeakObjectPtr<const AProjectile>, FShot> M_Near;
};
