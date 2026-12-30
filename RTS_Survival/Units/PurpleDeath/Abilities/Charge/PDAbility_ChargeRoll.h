// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDAbility_ChargeHold.h"
#include "PDAbility_ChargeRules.h"
#include "PDAbility_ChargeRoll.generated.h"

class ATankMaster;

/**
 * @brief The roll of one struck vehicle. It sits on the vehicle, not on the Ram, so it finishes whatever happens to the
 * Ram. It places the hull every frame along a path chosen beforehand, without physics, and removes itself once the
 * vehicle stands. Should the vehicle die on the way, it stands on its landing before its wreck is made.
 * Host and single player only.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_ChargeRoll : public UActorComponent
{
	GENERATED_BODY()

public:
	UPDAbility_ChargeRoll();

	/** @return The roll the actor is in, null when it is not rolling. */
	static UPDAbility_ChargeRoll* FindOn(const AActor& Actor);

	/** @brief Starts the roll. Call only for a living vehicle that does not roll yet. */
	static void StartOn(ATankMaster& Vehicle, const FPDRamRollPath& Path, float Seconds);

	const FPDRamRollPath& GetPath() const { return M_Path; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	FPDRamRollPath M_Path;
	FPDRamVehicleHold M_Hold;
	FDelegateHandle M_DeathHandle;
	float M_Seconds = 1.f;
	float M_Elapsed = 0.f;

	void Begin(ATankMaster& Vehicle, const FPDRamRollPath& Path, float Seconds);
	void OnVehicleDies();
	/** Stands it upright on its landing, or beside it when a hull has come there since. */
	void PlaceOnLanding(ATankMaster& Vehicle) const;
	void Finish(EPDRamRelease How);
};
