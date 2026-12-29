// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class ADestructableEnvActor;
class UPurpleDeathGrowthSubsystem;
struct FPurpleDeathDevourStats;

/**
 * @brief Street furniture in the cover (lamps, dead trees, kiosks, cars): it breaks one piece at a time after a while,
 * by the same death as under a tank, so the guest hears of it in the usual way. Host only. Metro entrances stay.
 */
class FPurpleDeathDevourStreets
{
public:
	explicit FPurpleDeathDevourStreets(FPurpleDeathDevourStats& Stats) : M_Stats(Stats) {}

	void TickHost(const UPurpleDeathGrowthSubsystem& Growth);
	void Reset();

	/** @return Whether a class with this path is street furniture that the cover may break. */
	static bool GetIsFurniture(const FString& ClassPath);

private:
	struct FPiece
	{
		TWeakObjectPtr<ADestructableEnvActor> Actor;
		// Growth time at which it breaks; Never while no cover touches it.
		float BreakTime = 0.f;
		bool bIsCovered = false;
	};

	FPurpleDeathDevourStats& M_Stats;
	TArray<FPiece> M_Pieces;
	int32 M_NextPiece = 0;
	float M_NextBreakTime = 0.f;
	bool bM_HasSearched = false;

	void FindPieces(const UPurpleDeathGrowthSubsystem& Growth);
};
