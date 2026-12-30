// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDCloud.h"
#include "PDSwarm.generated.h"

class UPDContactWeaponComponent;
class UStaticMeshComponent;
enum class ETargetPreference : uint8;

/** What a swarm does; the balance is in PDUnitNumbers.h. */
struct FPDSwarmBite
{
	FName WeaponName = NAME_None;
	// How far it looks for prey, and how far round its middle it eats.
	float HuntRangeCm = 0.f;
	float EatRadiusCm = 0.f;
	float SecondsBetween = 0.5f;
	// To each soldier, vehicle and building under it; armour does not help.
	float SoldierDamagePerSecond = 0.f;
	float VehicleDamagePerSecond = 0.f;
	float BuildingDamagePerSecond = 0.f;
};

/**
 * @brief A swarm that eats what is under it: it flows after its prey, over walls and soldiers, and hurts everything
 * hostile that it lies on, also while it is on its way somewhere else.
 * @note Setup in Blueprint: as APDCloud, and the effects of BiteWeapon.
 */
/** Host: told of every actor that one of its bites killed, with its player and life span from before the hit. */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FPDOnSwarmKill, const AActor& /*Victim*/, int32 /*VictimPlayer*/,
                                       float /*VictimLifeSpan*/);

UCLASS(Abstract)
class RTS_SURVIVAL_API APDSwarm : public APDCloud
{
	GENERATED_BODY()

public:
	APDSwarm(const FObjectInitializer& ObjectInitializer);

	virtual float GetVehicleHighestWeaponRange() const override { return GetBite().HuntRangeCm; }
	virtual void Tick(float DeltaSeconds) override;

	UPDContactWeaponComponent* GetBiteWeapon() const { return BiteWeapon; }

	/** Host: told of what its bites kill. */
	FPDOnSwarmKill OnBiteKilled;

	/** @brief Host: a small swarm that an ability brought up bites this share of a grown one. */
	void SetBiteShare(const float Share) { M_BiteShare = FMath::Max(0.f, Share); }
	/** @brief Host: and round this share of the radius. */
	void SetBiteReachShare(const float Share) { M_BiteReachShare = FMath::Max(0.f, Share); }
	/** @brief Abilities: its bodies pour onto this ground as onto prey; unset ends it. Look only, this machine only. */
	void SetFeedPoint(const TOptional<FVector>& Foot) { M_FeedPoint = Foot; }

protected:
	virtual FPDSwarmBite GetBite() const { return FPDSwarmBite(); }
	virtual ETargetPreference GetFavourite() const;
	/** @brief Host: told of everything it hurts, after the damage. */
	virtual void OnEats(AActor& Food) const {}

	virtual void SetupWeapons(int32 OwningPlayer) override;
	virtual TOptional<FVector> FindVictim() const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Purple Death")
	TObjectPtr<UPDContactWeaponComponent> BiteWeapon;

private:
	// Shows nothing: the weapon code measures from a mesh.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_BitePoint;

	float M_SecondsToBite = 0.f;
	float M_SecondsToHunt = 0.f;
	FVector M_HuntGoal = FVector::ZeroVector;
	float M_BiteShare = 1.f;
	float M_BiteReachShare = 1.f;
	TOptional<FVector> M_FeedPoint;

	TOptional<bool> AskIsInReach(const AActor& Target) const;
	void Hunt();
	/** @return Middle of what it bites round: its cloud reaches from the ground to where it is. */
	FVector GetMouth() const;
	/** @return Whether it may go after its target now: not during a move, and not when it was told to hold its place. */
	bool GetMayHunt() const;
	void BiteAllUnderIt();
	void Bite(AActor& Food);
};

/** Eats soldiers. */
UCLASS()
class RTS_SURVIVAL_API APDPurpleSwarm : public APDSwarm
{
	GENERATED_BODY()

public:
	APDPurpleSwarm(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

protected:
	virtual FPDHull GetHull() const override;
	virtual FPDSwarmBite GetBite() const override;
	virtual FPDCloudWeakness GetWeakness() const override;
	virtual float GetClearanceCm() const override;
	virtual float GetAccelerationCms() const override;
	virtual float GetRiseCms() const override;
};

/** Eats metal: thins the armour of vehicles and jams their turrets. */
UCLASS()
class RTS_SURVIVAL_API APDRustSwarm : public APDSwarm
{
	GENERATED_BODY()

public:
	APDRustSwarm(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

protected:
	virtual FPDHull GetHull() const override;
	virtual FPDSwarmBite GetBite() const override;
	virtual FPDCloudLook GetLook() const override;
	virtual FPDCloudWeakness GetWeakness() const override;
	virtual ETargetPreference GetFavourite() const override;
	virtual void OnEats(AActor& Food) const override;
	virtual float GetClearanceCm() const override;
	virtual float GetAccelerationCms() const override;
	virtual float GetRiseCms() const override;
};
