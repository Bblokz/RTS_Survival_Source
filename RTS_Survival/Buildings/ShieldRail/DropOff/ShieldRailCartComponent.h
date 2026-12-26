// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "ShieldRailCartRules.h"
#include "ShieldRailCartComponent.generated.h"

class AShieldRailBase;
class AShieldRailCar;
class AShieldRailCartStation;
class UResourceDropOff;
class UShieldRailCraneYardComponent;
class UShieldRailStock;
class UShieldRailTrafficComponent;

UENUM()
enum class EShieldRailCartStep : uint8
{
	ToStop,
	// Takes loads from harvesters.
	AtStop,
	ToYard,
	AtYard,
	ToHQ,
	// In the hall, being emptied.
	AtHQ
};

/** @brief A drop-off cart with what it does. */
USTRUCT()
struct FShieldRailCart
{
	GENERATED_BODY()

	TWeakObjectPtr<AShieldRailCar> Car;
	TWeakObjectPtr<AShieldRailCartStation> Station;
	TWeakObjectPtr<UShieldRailStock> Stock;
	TWeakObjectPtr<UShieldRailCraneYardComponent> Yard;
	EShieldRailCartStep Step = EShieldRailCartStep::ToStop;
	// Where harvesters come to it.
	FVector Stop = FVector::ZeroVector;
	// The stop it drove to last, whether it came there or not.
	FVector LastTry = FVector::ZeroVector;
	// A player picked the stop; otherwise the cart looks for the place nearest to ore.
	bool bIsStopOrdered = false;
	bool bHasStop = false;
	double StepSeconds = 0.0;
	// On the way without moving: cut track or a jam.
	double StandingSeconds = 0.0;
	FVector LastLocation = FVector::ZeroVector;
};

/**
 * @brief The drop-off carts of a rail base. A cart waits at its stop, takes two harvester loads and brings them home: radixite to
 * a crane yard with room, everything else into the hall of the HQ. What does not fit stays on the cart, and without room
 * anywhere it waits at its stop. An order moves its stop; a cart that is lost drops its load.
 */
UCLASS()
class RTS_SURVIVAL_API UShieldRailCartComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	int32 GetCartCount() const { return M_Carts.Num(); }
	int32 GetCartLimit() const;
	/** Lets a cart come out of the HQ. @return Null when it cannot start now: try again a little later. */
	AShieldRailCar* AddCart();
	/** Moves the stop of a cart to the track nearest to a place. */
	bool OrderStop(const AShieldRailCar& Car, const FVector& Place);
	const TArray<FShieldRailCart>& GetCarts() const { return M_Carts; }
	/** @return How much all carts carry now. */
	int32 GetAmountOnCarts(ERTSResourceType Resource) const;
	int32 GetDeliveryCount() const { return M_DeliveryCount; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	TArray<FShieldRailCart> M_Carts;

	FTimerHandle M_ThinkTimer;
	int32 M_DeliveryCount = 0;

	AShieldRailBase* GetBase() const;
	UShieldRailTrafficComponent* GetTraffic() const;
	void Think();
	void ThinkStep(FShieldRailCart& Cart);
	void ThinkAtStop(FShieldRailCart& Cart);
	void ThinkUnderWay(FShieldRailCart& Cart, EShieldRailCartStep Arrival);
	void ThinkAtYard(FShieldRailCart& Cart);
	void ThinkAtHQ(FShieldRailCart& Cart);
	void SetStep(FShieldRailCart& Cart, EShieldRailCartStep Step);
	void DriveToStop(FShieldRailCart& Cart);
	/** Sends a cart with its load to where there is room for it. @return False when there is none. */
	bool TryDeliver(FShieldRailCart& Cart);
	FShieldRailCartView MakeView(const FShieldRailCart& Cart, UShieldRailCraneYardComponent*& OutYard) const;
	/** @return A yard with room that no other cart uses. */
	UShieldRailCraneYardComponent* FindYard(const FShieldRailCart& Cart) const;
	UResourceDropOff* FindHeadquartersStock() const;
	/** @return A place on the track where harvesters can stand beside the cart, near ore; unset without one. */
	TOptional<FVector> FindStop(const FShieldRailCart& Cart) const;
	bool GetHasRoomForHarvester(const FTransform& Place) const;
	/** @return Whether the cart is gone and has to be forgotten. */
	bool HandleLoss(FShieldRailCart& Cart) const;
	void DropLoad(const FShieldRailCart& Cart) const;
};
