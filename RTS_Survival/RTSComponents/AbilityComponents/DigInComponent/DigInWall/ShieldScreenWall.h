// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverSocketSource.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInWall/DigInWall.h"
#include "ShieldScreenWall.generated.h"

/**
 * @brief The deployed armoured wings of the SU-76 "Zaslon": the dig-in wall that takes the enemy's shots and carries
 * trench cover for infantry. The wings themselves are drawn by the vehicle (UFoldingWingsComponent); this mesh is hidden.
 * Also the base of the other unfolding screens; their settings (visible mesh, finer build steps, raised stands) are off
 * by default.
 */
UCLASS()
class RTS_SURVIVAL_API AShieldScreenWall : public ADigInWall, public IRTSCoverSocketSource
{
	GENERATED_BODY()

public:
	AShieldScreenWall(const FObjectInitializer& ObjectInitializer);

	virtual void StartBuildingWall(const float NewMaxHealth, const float BuildTime, const uint8 OwningPlayer,
	                               UDigInComponent* OwningDigInComponent, const FVector& ScalingFactor) override;

	/** @return Where the soldiers stand, in this actor's space; tests read it. */
	const TArray<FTransform>& GetCoverStands() const { return M_CoverStands; }

	virtual void NetCopy_ShowBuilt() override;

	/** Only used for raised stands (M_StandApproaches). */
	virtual void GetUsableCoverSockets(TArray<FRTSActorCoverSocket>& OutCoverSockets) const override;

protected:
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;
	virtual void OnWallBuilt() override;
	virtual float GetBuildUpdateInterval() const override;

	virtual void RegisterTrenchCover();
	/** Takes the points away and revokes them, so soldiers leave at once instead of after the loss tolerance. */
	virtual void RemoveTrenchCover();

private:
	// Feet of each soldier, looking at the plate. Actor space: X forward, Y right, origin under the vehicle.
	UPROPERTY(EditDefaultsOnly, Category = "Cover")
	TArray<FTransform> M_CoverStands;

	// For stands above the ground (decks): the spot on the ground from which the soldier is placed on the stand, one
	// per stand, in actor space. Leave empty for stands on the ground.
	UPROPERTY(EditDefaultsOnly, Category = "Cover")
	TArray<FVector> M_StandApproaches;

	// Show the wall mesh once the screen is built, for a part the vehicle does not draw itself (sandbags).
	UPROPERTY(EditDefaultsOnly, Category = "Screen")
	bool bM_ShowWallMeshWhenBuilt = false;

	// Seconds between two build steps; 0 keeps the one second of the sandbag walls. The screen is only done on a step,
	// so a build time of 2.5 s needs 0.5 here.
	UPROPERTY(EditDefaultsOnly, Category = "Screen", meta = (ClampMin = "0.0", Units = "Seconds"))
	float M_BuildStepSeconds = 0.f;

	// Raised stands only carry soldiers between the end of opening and the start of closing.
	bool bM_AreRaisedStandsUsable = false;
	void SetRaisedStandsUsable(bool bAreUsable);

	void ListenForOwnerChange();
	void OnVehicleOwnerChanged(uint8 OldOwner, uint8 NewOwner);
};
