// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertDrivers.h"
#include "UObject/Object.h"

#include "VelbertAmmoTrucks.generated.h"

class AVelbertDirector;

/** One truck and its escort on the road. */
struct FVelbertAmmoConvoy
{
	TArray<FVelbertDriver> Drivers;
	// The gun place it drives to, 0-2.
	int32 GunPlace = 0;
	bool bIsTruckLost = false;
};

/** @brief The ammunition trucks from the edge of the map to the howitzers. Tells the rules when one is shot. */
UCLASS()
class RTS_SURVIVAL_API UVelbertAmmoTrucks : public UObject
{
	GENERATED_BODY()

public:
	void Begin(AVelbertDirector& Director);
	/** @brief Takes every truck off the map without a loss. */
	void Clear();
	/** @brief Sends a truck, unless the most that may drive at once are on the road. */
	void Depart(int32 GunPlace);
	void Step(float Seconds);

	/** @return Where the living trucks are, without their escort. */
	TArray<FVector> GetPlaces() const;
	/** @return False when no truck is on the road. */
	bool KillOne();

private:
	TArray<FVector> MakeWay(int32 GunPlace) const;
	/** @brief Asks the spawner for the next unit of a convoy. @return True when one was asked for. */
	bool RequestNext(FVelbertAmmoConvoy& Convoy);
	void StepConvoy(FVelbertAmmoConvoy& Convoy, float Seconds);
	void NoticeLoss(FVelbertAmmoConvoy& Convoy);
	/** @brief The howitzers left while the truck was on the road: it follows them. */
	void FollowGuns(FVelbertAmmoConvoy& Convoy);
	FVelbertDriver* FindDriver(int32 Id);
	/** @return The truck of a convoy, or null when it is not there yet or lost. */
	static const FVelbertDriver* FindLivingTruck(const FVelbertAmmoConvoy& Convoy);

	TWeakObjectPtr<AVelbertDirector> M_Director;
	TArray<FVelbertAmmoConvoy> M_Convoys;
	int32 M_NextId = 0;
};
