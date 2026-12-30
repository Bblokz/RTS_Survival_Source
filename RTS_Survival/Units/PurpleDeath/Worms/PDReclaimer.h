// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDTow.h"
#include "PDWorm.h"
#include "PDReclaimer.generated.h"

class AScavengeableObject;
class UHarvesterScavengeComponent;

/** How far the Reclaimer is with a wreck; only the host knows it, guests see the two deployed parts. */
enum class EPDReclaim : uint8
{
	Idle,
	ToWreck,
	// Comes out of the ground and takes it in its mouth.
	Grabbing,
	Dragging,
	// The nest or the base takes the wreck apart.
	Feeding
};

/** Where wrecks go: a nest of the growth, or a building that stores resources. */
struct FPDWreckHome
{
	FVector Place = FVector::ZeroVector;
	// The body of the growth that it feeds; none for a building.
	FName Nest = NAME_None;
	bool bIsFound = false;
};

/**
 * @brief The Reclaimer: the worker. Ordered to scavenge a wreck it takes it in its mouth and drags it to the nearest own
 * nest or resource drop-off, where it is taken apart; the resources are those the game gives for that wreck, and a nest
 * is healed. A wreck belongs to one scavenger at a time and is free again when the Reclaimer lets it go or dies.
 * @note Setup in Blueprint: as APDWorm, anim class UPDWormAnimInstance.
 */
UCLASS()
class RTS_SURVIVAL_API APDReclaimer : public APDWorm
{
	GENERATED_BODY()

public:
	APDReclaimer(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;

	EPDReclaim GetReclaim() const { return M_Reclaim; }
	/** @return The wreck it works on; on a guest only while it drags it. */
	AScavengeableObject* GetWreck() const { return M_Wreck.Get(); }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual FPDHull GetHull() const override;
	virtual FPDWormBite GetBiteNumbers() const override;
	virtual float GetHuntRange() const override;
	virtual bool GetNeedsPoseNow() const override;
	virtual void SetupWeapons(int32 OwningPlayer) override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;
	virtual void OnBiteStrikes(const FVector& WorldTarget) override;

	virtual void ExecuteScavengeObject(AActor* TargetObject) override;
	virtual void TerminateScavengeObject() override;

	// Makes it a scavenger for the orders, the cursor and the payment of the game; it does not drive it.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Purple Death")
	TObjectPtr<UHarvesterScavengeComponent> Scavenging;

private:
	EPDReclaim M_Reclaim = EPDReclaim::Idle;

	UPROPERTY()
	TWeakObjectPtr<AScavengeableObject> M_Wreck;

	FPDTow M_Tow;
	FPDWreckHome M_Home;
	float M_SecondsInStep = 0.f;
	float M_SecondsToLook = 0.f;
	int32 M_NumTries = 0;
	// Every machine moves its own copy of the wreck.
	bool bM_IsTowing = false;
	// The body can only take hold while it stands; the wreck does not wait for that.
	bool bM_MouthHolds = false;
	float M_SecondsUp = 0.f;

	void SetStep(EPDReclaim Step);
	void LookOnHost();
	void LookForFight();
	void LookToWreck();
	void LookGrabbing();
	void LookDragging();
	void LookFeeding();
	void LookOnGuest();
	/** Until the mouth has hold of the wreck. */
	void TakeHold();

	bool GetHasWreck() const;
	bool GetIsBesideWreck() const;
	/** @return Whether a way was found. */
	bool DriveTo(const FVector& Place, float AcceptanceCm);
	bool GetHasArrived() const;
	void DriveToWreck();
	FPDWreckHome FindHome() const;
	FPDWreckHome FindNest() const;
	FPDWreckHome FindDropOff() const;

	void StartTow();
	void UpdateTow();
	void StopTow();
	/** @return Where its mouth holds the wreck. */
	FVector GetHandle() const;
	bool FindGround(const FVector& Place, float& OutHeight) const;
	/** Gives the wreck free for others, unless it is being taken apart to the end. */
	void LetGo();
	void FinishOrder();
};
