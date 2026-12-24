// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class AEnemyController;
struct FWorldBuilderGroup;
struct FWorldBuilderMission;

/**
 * Sends what planes have landed for a force on patrol along its stops. The planes of one drop land one after the other
 * and some are shot down, so the units wait for each other for a while and then leave together.
 */
class FWorldBuilderAirPatrols
{
public:
	/** @return Whether the units of a force patrol after they have landed; otherwise the enemy AI takes them. */
	static bool GetIsWanted(const FWorldBuilderGroup& Group);
	/** @return Whether units that have landed set off now. */
	static bool GetSetsOff(int32 StillComing, bool bIsDropOver, bool bIsLoading, double SecondsSinceLanding);

	/**
	 * @brief Call for each unit that a plane has put on the ground.
	 * @param StillComing How many units of the same drop are in the air.
	 */
	void NoteLanded(const AActor* AirDrop, AActor* Unit, int32 Key, int32 StillComing);
	/** @param GetPlace Finds the ground where units can stand. */
	void Advance(const FWorldBuilderMission& Mission, AEnemyController* Enemy, TFunctionRef<FVector(const FVector2D&)> GetPlace);

private:
	/** The units of one drop that are on the ground and wait. */
	struct FLanding
	{
		TWeakObjectPtr<const AActor> AirDrop;
		TArray<TWeakObjectPtr<AActor>> Units;
		int32 Key = INDEX_NONE;
		int32 StillComing = 0;
		double LastSeconds = 0.0;
	};

	/** Orders what is left of the units to go round the stops of their force. */
	static void SendAway(const FLanding& Landing, const FWorldBuilderGroup& Group, AEnemyController& Enemy,
	                     TFunctionRef<FVector(const FVector2D&)> GetPlace);

	TArray<FLanding> M_Landings;
};
