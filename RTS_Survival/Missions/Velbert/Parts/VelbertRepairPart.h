// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPart.h"

#include "VelbertRepairPart.generated.h"

struct FEnemyPlacementUnit;

/**
 * @brief Brings the tanks that the workshop has repaired: one after the other they appear behind the goods shed, drive
 * through the tank lane and stop beside the high road. The rules decide when; from the first order on a tank is the player's.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertRepairPart : public UVelbertPart
{
	GENERATED_BODY()

public:
	virtual void Hear(const FVelbertEvent& Event) override;
	virtual void Step(float Seconds) override;

private:
	/** @return Whether the place behind the shed is empty; a tank that still stands there holds up the next one. */
	bool GetIsPlaceFree(const FVector& Place) const;
	/** @return The tank with this number (1 = first) for the player's division, or null when the data names none. */
	const FEnemyPlacementUnit* FindTank(int32 Number) const;
	void Request(int32 Number, const TArray<FVector>& Way);
	void OnArrived(int32 Number, AActor* Unit);
	/** @brief The whole way out as orders in the queue of the tank; any order of the player replaces them. */
	void SendOut(int32 Number, AActor& Unit) const;

	/** @brief The tank stays owed: it is asked for again after some seconds. */
	void TryLater(int32 Number, const TCHAR* Reason);

	// Numbers of finished tanks that are not on the map yet, the next one first.
	TArray<int32> M_Waiting;
	bool bM_IsLoading = false;
	float M_UntilNextTry = 0.f;
	// Of the tank that waits now, for the log.
	bool bM_IsDelayTold = false;
};
