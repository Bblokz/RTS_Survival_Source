// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawPart.h"

#include "WarsawTrucksPart.generated.h"

class ASurrenderingCargoTruck;
class AWarsawGrainTruck;

UENUM(BlueprintType)
enum class EWarsawTruckState : uint8
{
	// Waits because no landing is held yet.
	WaitsForLanding,
	Drives,
	// Waits short of the yard: a raid has dug in on the road.
	WaitsForRoad
};

/** A captured grain truck on its way. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FWarsawTruck
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	TWeakObjectPtr<AWarsawGrainTruck> Truck;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	EWarsawTruckState State = EWarsawTruckState::Drives;

	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	EWarsawPocket Pocket = EWarsawPocket::None;

	// Counts the captured trucks of the match, so that the player can tell them apart.
	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	int32 Number = 0;

	// Stands in front of spilled grain that the Purple Death has taken. Apart from the state, because the road behind
	// the bloom can be blocked too.
	UPROPERTY(BlueprintReadOnly, Category = "Warsaw")
	bool bWaitsForBloom = false;

	// Where its state sends it: the yard, or the place where it waits for the road.
	FTransform Goal;

	float UntilBloomCheck = 0.f;
};

/**
 * @brief Captured grain trucks. Each drives off to the default pocket at once; the player can send it to another one
 * until it arrives.
 */
UCLASS()
class RTS_SURVIVAL_API UWarsawTrucksPart : public UWarsawPart
{
	GENERATED_BODY()

public:
	virtual void Match(const FWarsawState& State, bool bInstant) override;
	virtual void Step(float Seconds) override;
	virtual void ApplyCheckpoint(const FWarsawCheckpoint& Checkpoint) override;

	/** @brief A truck was captured (convoy, Praga or checkpoint); it drives to the default pocket. */
	void Register(AWarsawGrainTruck& Truck);
	void OnDelivered(AWarsawGrainTruck& Truck);
	void OnLost(AWarsawGrainTruck& Truck);

	const TArray<FWarsawTruck>& GetTrucks() const { return M_Trucks; }
	FTransform GetDeliveryPoint(EWarsawPocket Pocket) const;

	/** @brief Sends one truck to another living pocket, which is also the default for the next ones. */
	UFUNCTION(BlueprintCallable, Category = "Warsaw")
	void Redirect(int32 TruckNumber, EWarsawPocket Pocket);

	/** @return Where a new truck goes: the pocket the player chose last, or the hungriest living one. */
	UFUNCTION(BlueprintPure, Category = "Warsaw")
	EWarsawPocket GetDefaultPocket() const;

	int32 CountUnderway(EWarsawPocket Pocket) const;

	/** @brief Lets the truck of Praga surrender at once (developer shortcut). */
	void CaptureStranded();

	/** @brief Spawns a truck, for the stranded one of Praga, checkpoints and the console. */
	void SpawnTruck(const FVector& Place, float Yaw, bool bIsCaptured);

private:
	void Send(FWarsawTruck& Row);
	void SendTo(FWarsawTruck& Row, EWarsawPocket Pocket);
	/** @return Living pocket to use instead of a fallen one, or None when all have fallen. */
	EWarsawPocket FindLiving(EWarsawPocket Wanted) const;
	/** @brief Lets a truck that drives stand still in front of a bloom, and go on when the road is dry. */
	void WatchBloom(FWarsawTruck& Row, float Seconds);
	FTransform GetWaitingPoint(EWarsawPocket Pocket, const AWarsawGrainTruck& Truck) const;

	UPROPERTY()
	TArray<FWarsawTruck> M_Trucks;

	// Stands in Praga until somebody takes it.
	TWeakObjectPtr<ASurrenderingCargoTruck> M_Stranded;

	EWarsawPocket M_LastChoice = EWarsawPocket::None;
	int32 M_TrucksSoFar = 0;
};
