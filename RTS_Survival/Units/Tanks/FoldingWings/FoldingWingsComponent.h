// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FoldingWingsComponent.generated.h"

class ATrackedTankMaster;
class USceneComponent;

/**
 * @brief Swings the vehicle's wing meshes out while it digs in and back when it breaks cover. Looks only: it follows
 * the dig-in phase, which clients of a networked match receive as well. Add it to a tank Blueprint and tag the wings.
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UFoldingWingsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFoldingWingsComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	/** @return 0 folded along the hull, 1 fully out; tests read it. */
	float GetDeployAlpha() const { return M_DeployAlpha; }

protected:
	virtual void BeginPlay() override;

private:
	// Component tags of the wing meshes. Folded is their yaw 0.
	UPROPERTY(EditDefaultsOnly, Category = "Wings")
	FName M_LeftWingTag = TEXT("WingLeft");

	UPROPERTY(EditDefaultsOnly, Category = "Wings")
	FName M_RightWingTag = TEXT("WingRight");

	UPROPERTY(EditDefaultsOnly, Category = "Wings", meta = (Units = "Degrees"))
	float M_DeployedYaw = 73.3f;

	// Same as the dig-in time of EDigInType::RusSu76Screen, so the plates stop when the screen starts to stop shots.
	UPROPERTY(EditDefaultsOnly, Category = "Wings", meta = (ClampMin = "0.1", Units = "Seconds"))
	float M_SwingOutSeconds = 2.f;

	UPROPERTY(EditDefaultsOnly, Category = "Wings", meta = (ClampMin = "0.1", Units = "Seconds"))
	float M_SwingInSeconds = 1.5f;

	UPROPERTY()
	TObjectPtr<USceneComponent> M_LeftWing = nullptr;

	UPROPERTY()
	TObjectPtr<USceneComponent> M_RightWing = nullptr;
	bool GetAreWingsValid() const;

	float M_DeployAlpha = 0.f;
	float M_TargetAlpha = 0.f;

	void OnDigInPhaseChanged(uint8 NewPhase);
	void ApplyWingYaw() const;
};
