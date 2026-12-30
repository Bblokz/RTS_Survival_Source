// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_Haul.generated.h"

class ATankMaster;

/** The rules of Haul that need no map. Ways are lists of points, measured flat. */
namespace PDHaulRules
{
	/**
	 * @param FromDistance Where on the way it was before; it never goes back.
	 * @param SearchAheadCm How far ahead of that it looks, so that it does not jump over to a later part of the way.
	 * @return How far along the way the location is.
	 */
	float DistanceAlong(const TArray<FVector>& Way, const FVector& Location, float FromDistance, float SearchAheadCm);

	/** @return The point this far along the way, its ends for what lies outside; zero for an empty way. */
	FVector PointAt(const TArray<FVector>& Way, float Distance);

	/**
	 * @brief A dragged hull swings into line with the pull, bow or stern first, whichever is nearer: tracks and wheels
	 * roll that way and do not have to be scraped sideways.
	 * @return Degrees per second to turn.
	 */
	float YawRateDegrees(float HullYaw, float TravelYaw, float AlignSeconds, float MostDegreesPerSecond);

	/**
	 * @brief Friction and brakes eat part of the speed that is asked for, by how much differs per vehicle.
	 * @return The new factor on the asked speed, between 1 and MostBoost.
	 */
	float StepBoost(float Boost, float MeasuredSpeed, float WantedSpeed, float GainPerSecond, float MostBoost,
	                float DeltaSeconds);

	/**
	 * @param Headquarters Of the owner, unset when there is none.
	 * @param Buildings The other places that are the owner's lines.
	 * @return False when the owner has nothing to haul to.
	 */
	bool ChooseHome(const FVector& From, const TOptional<FVector>& Headquarters, const TArray<FVector>& Buildings,
	                FVector& OutHome);
}

/**
 * @brief The Lasher's Haul: while coiled on a vehicle it drags it slowly towards the owner's headquarters, or without
 * one the nearest own building or nest. A toggle; it also ends when the Lasher lets go, either of them dies or they
 * arrive.
 *
 * The hull stays a physics body and is only given a velocity along a navigation path, so walls still stop it and it
 * follows the ground by itself.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_Haul : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	UPDAbility_Haul();

	virtual EPDAbility GetAbility() const override { return EPDAbility::Haul; }
	virtual EPDAbilityTarget GetTargeting() const override { return EPDAbilityTarget::Toggle; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

	virtual void TickComponent(float DeltaTime, enum ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;
	virtual void OnDeactivated() override;

private:
	// The vehicle that is dragged now.
	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Prey;

	TArray<FVector> M_Way;
	FVector M_Home = FVector::ZeroVector;
	float M_AlongWay = 0.f;
	float M_Boost = 1.f;
	float M_SecondsSincePlan = 0.f;

	// Where the hull was a frame ago, for the speed it really makes.
	FVector M_LastPlace = FVector::ZeroVector;

	// Where it was at the start of this stall window, and how many windows in a row it did not get on.
	FVector M_StallPlace = FVector::ZeroVector;
	float M_SecondsInStallWindow = 0.f;
	int32 M_NumStalls = 0;

	/** @return The vehicle the Lasher is coiled on, if that one can be dragged; null otherwise. */
	ATankMaster* GetHaulablePrey() const;
	bool FindHome(const FVector& From, FVector& OutHome) const;
	/** @return Whether a way from the vehicle towards home was found; the old way stays when not. */
	bool PlanWay(ATankMaster& Prey);
	bool GetHasArrived(const FVector& Place) const;
	/** @return False when it has not got on for too long. */
	bool UpdateStall(ATankMaster& Prey, float DeltaSeconds);
	void Pull(ATankMaster& Prey, float DeltaSeconds);
	/** @brief As a driving vehicle it must not carve the navigation mesh under itself. */
	static void SetPreyBlocksNavigation(ATankMaster& Prey, bool bBlocks);
};
