// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInWall/DigInWall.h"
#include "ShieldScreenWall.generated.h"

/**
 * @brief The deployed armoured wings of the SU-76 "Zaslon": the dig-in wall that takes the enemy's shots and carries
 * trench cover for infantry. The wings themselves are drawn by the vehicle (UFoldingWingsComponent); this mesh is hidden.
 */
UCLASS()
class RTS_SURVIVAL_API AShieldScreenWall : public ADigInWall
{
	GENERATED_BODY()

public:
	AShieldScreenWall(const FObjectInitializer& ObjectInitializer);

	virtual void StartBuildingWall(const float NewMaxHealth, const float BuildTime, const uint8 OwningPlayer,
	                               UDigInComponent* OwningDigInComponent, const FVector& ScalingFactor) override;

	/** @return Where the soldiers stand, in this actor's space; tests read it. */
	const TArray<FTransform>& GetCoverStands() const { return M_CoverStands; }

protected:
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;
	virtual void OnWallBuilt() override;

private:
	// Feet of each soldier, looking at the plate. Actor space: X forward, Y right, origin under the vehicle.
	UPROPERTY(EditDefaultsOnly, Category = "Cover")
	TArray<FTransform> M_CoverStands;

	void RegisterTrenchCover();
	/** Takes the points away and revokes them, so soldiers leave at once instead of after the loss tolerance. */
	void RemoveTrenchCover();

	void ListenForOwnerChange();
	void OnVehicleOwnerChanged(uint8 OldOwner, uint8 NewOwner);
};
