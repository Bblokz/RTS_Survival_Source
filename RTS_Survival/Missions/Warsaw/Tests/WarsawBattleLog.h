// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class AWarsawDirector;

/**
 * @brief Test runs only: writes every unit the player loses, where, and the three enemies nearest to it; and for
 * every death on both sides which unit fired the last shot.
 */
struct FWarsawBattleLog
{
public:
	void Start();
	void Step(AWarsawDirector& Director);

private:
	struct FUnit
	{
		FString Name;
		FVector Place = FVector::ZeroVector;
	};

	void NoteLosses(AWarsawDirector& Director);
	static FString DescribeNearest(const AWarsawDirector& Director, const FVector& Place);
	/** @brief How many units of the player stand at the places the battle passes. */
	static void CountPlaces(const AWarsawDirector& Director);

	TMap<TWeakObjectPtr<AActor>, FUnit> M_Units;
	double M_NextCountAt = 0.0;
	double M_NextSumAt = 0.0;
	bool bM_IsOn = false;
};
