// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "ShieldRailMagazineLayout.h"
#include "ShieldRailShells.h"
#include "ShieldRailShellCartComponent.generated.h"

class AShieldRailBase;
class AShieldRailCar;
class UShieldRailMagazineComponent;
class UShieldRailShellReceiver;
class UShieldRailTrafficComponent;
class UStaticMeshComponent;

UENUM()
enum class EShieldRailShellCartStep : uint8
{
	// Empty, and no magazine is free.
	Waiting,
	ToMagazine,
	Loading,
	// Full, and no gun needs shells.
	Loaded,
	ToGun,
	Unloading
};

/** @brief A shell cart with what it does. */
struct FShieldRailShellCart
{
	TWeakObjectPtr<AShieldRailCar> Car;
	TWeakObjectPtr<UShieldRailMagazineComponent> Magazine;
	TWeakObjectPtr<UShieldRailShellReceiver> Gun;
	TWeakObjectPtr<UStaticMeshComponent> TrayMeshes[ShieldRailMagazineLayout::TraysPerCart];
	EShieldRailShellCartStep Step = EShieldRailShellCartStep::Waiting;
	EShieldRailShellKind Kind = EShieldRailShellKind::ArmourPiercing;
	int32 Trays = 0;
	// It came into the magazine backwards, so its first tray is at its other end.
	bool bIsTurned = false;
	double StepSeconds = 0.0;
	// Since it was full, also while it looks for a gun again and again.
	double WaitedSeconds = 0.0;
	// On the way without moving: cut track or a jam.
	double StandingSeconds = 0.0;
	FVector LastLocation = FVector::ZeroVector;
	// The gun it could not reach, which is left alone for a while.
	TWeakObjectPtr<UShieldRailShellReceiver> LostGun;
	double LostGunSeconds = 0.0;
	// It stands in the dead end of a gun and has to come out, also when there is no magazine to go to.
	bool bIsInGunEnd = false;
};

/**
 * @brief The shell carts of a rail base. A cart is filled at a sunken magazine, takes its shells to a gun of the base and comes
 * back. It waits full in the magazine while no gun needs shells. A gun or a way that is lost makes it look for another one; a
 * cart that is lost is gone. UShieldRailTrafficComponent does all the driving, by the rules that hold for every car.
 */
UCLASS()
class RTS_SURVIVAL_API UShieldRailShellCartComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static UShieldRailShellCartComponent* FindOrAdd(AShieldRailBase& Base);

	int32 GetCartCount() const { return M_Carts.Num(); }
	static int32 GetCartLimit();
	/** Lets a cart come out of the HQ. @return Null when it cannot start now: try again a little later. */
	AShieldRailCar* AddCart();
	const TArray<FShieldRailShellCart>& GetCarts() const { return M_Carts; }
	int32 GetDeliveryCount() const { return M_DeliveryCount; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	TArray<FShieldRailShellCart> M_Carts;
	TArray<FVector> M_Threats;
	FTimerHandle M_ThinkTimer;
	double M_NextLookForThreats = 0.0;
	int32 M_DeliveryCount = 0;
	bool bM_IsLookingForThreats = false;

	AShieldRailBase* GetBase() const;
	UShieldRailTrafficComponent* GetTraffic() const;
	void Think();
	void ThinkStep(FShieldRailShellCart& Cart);
	void ThinkWaiting(FShieldRailShellCart& Cart);
	void ThinkToMagazine(FShieldRailShellCart& Cart);
	void ThinkLoading(FShieldRailShellCart& Cart);
	void ThinkLoaded(FShieldRailShellCart& Cart);
	void ThinkToGun(FShieldRailShellCart& Cart);
	void ThinkUnloading(FShieldRailShellCart& Cart);
	void SetStep(FShieldRailShellCart& Cart, EShieldRailShellCartStep Step);
	/** @return Whether the cart is gone and has to be forgotten. */
	bool HandleLoss(FShieldRailShellCart& Cart) const;
	void LeaveMagazine(FShieldRailShellCart& Cart) const;
	void LeaveGun(FShieldRailShellCart& Cart) const;
	/** Leaves the gun alone for a while: there was no way to it. */
	void GiveUpGun(FShieldRailShellCart& Cart) const;
	/** Drives out of the dead end of a gun to the nearest place beside the way. */
	void ClearGunEnd(FShieldRailShellCart& Cart) const;
	/** Drives to a gun with a car of its own as soon as that car is away. */
	void StartToHeavyGun(FShieldRailShellCart& Cart);
	/** @return A working magazine that no other cart uses. */
	UShieldRailMagazineComponent* FindMagazine(const FShieldRailShellCart& Cart) const;
	/** Drives to the best gun for the load. @return False when no gun needs it. */
	bool TryDeliver(FShieldRailShellCart& Cart);
	TArray<UShieldRailShellReceiver*> FindGuns() const;
	TOptional<double> GetDistanceToEnemy(const FVector& Place) const;
	void LookForThreats();
	void MakeTrays(FShieldRailShellCart& Cart) const;
	/** @param Count How many trays lie on the deck now. */
	static void ShowTrays(const FShieldRailShellCart& Cart, int32 Count);
};
