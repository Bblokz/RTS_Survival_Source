// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDAbility_SinkholeRules.h"
#include "PDAbility_SinkholeGrip.generated.h"

class ATrackedTankMaster;

/**
 * @brief One vehicle that is pulled into the ground. It sits on the vehicle, not on the Reclaimer, so it gives the
 * vehicle back whatever happens to the Reclaimer, and removes itself once that is done.
 *
 * The vehicle's orders wait in their queue and it cannot drive or turn; its weapons keep firing. Its hull is taken off
 * physics and placed every frame; collision stays as it is, so nothing can park where it has to come up again. Should it
 * die, it stands where it stood before its wreck is made. Host and single player only.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_SinkholeGrip : public UActorComponent
{
	GENERATED_BODY()

public:
	UPDAbility_SinkholeGrip();

	static UPDAbility_SinkholeGrip* FindOn(const AActor& Actor);

	/**
	 * @brief Starts pulling it down. Call only for a vehicle that GetCanBeDragged accepts.
	 * @param WormLocation The side it leans to and where the mouth takes hold.
	 */
	static UPDAbility_SinkholeGrip* StartOn(ATrackedTankMaster& Vehicle, const FVector& WormLocation);

	/** The vehicle starts to come up. Safe to call more than once. */
	void LetGo() { M_Clock.LetGo(); }
	bool GetIsRising() const { return M_Clock.bIsRising; }
	/** @return Where the mouth has it now; follows the vehicle down. */
	FVector GetMouthPlace() const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** How the vehicle is given back. */
	enum class EGiveBack : uint8
	{
		// Back where it stood, with its physics, navigation cut and orders.
		Alive,
		// Back where it stood with its physics, as the wreck code expects it.
		Dead,
		// Something else carries it off and places it; only what was taken from its drive and orders is given back.
		Carried,
		// The growth took it: it stays without physics.
		Swallowed
	};

	FPDSinkholeClock M_Clock;
	FTransform M_Start = FTransform::Identity;
	FVector M_BellyPivot = FVector::ZeroVector;
	FVector M_TowardsWorm = FVector::ForwardVector;
	// In the space of the vehicle.
	FVector M_MouthLocal = FVector::ZeroVector;
	float M_DepthCm = 0.f;
	float M_WholeHeightCm = 0.f;
	float M_AimAboveBellyCm = 0.f;
	FDelegateHandle M_DeathHandle;
	bool bM_IsHolding = false;
	bool bM_WasSimulating = false;

	void Begin(ATrackedTankMaster& Vehicle, const FVector& WormLocation);
	void Begin_Measure(ATrackedTankMaster& Vehicle, const FVector& WormLocation);
	void Begin_Take(ATrackedTankMaster& Vehicle);
	void Place(ATrackedTankMaster& Vehicle) const;
	/** @brief While it lies still it cuts the navigation mesh, as any vehicle that stands. */
	static void SetBlocksPaths(ATrackedTankMaster& Vehicle, bool bBlocks);
	void OnVehicleDies();
	void Finish(EGiveBack How);
	void Finish_Body(ATrackedTankMaster& Vehicle, EGiveBack How) const;
	void Finish_Orders(ATrackedTankMaster& Vehicle, EGiveBack How);
};
