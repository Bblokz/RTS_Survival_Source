// Copyright (C) 2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"

#include "TeamWeaponDeployLegComponent.generated.h"

/**
 * @brief A folding leg (outrigger, spade, trail) on a team weapon without leg bones: add it to the gun Blueprint at
 * the hinge with the mesh's origin on the hinge. ATeamWeapon folds every one of them over the deploy/pack time when
 * its pack and deploy montages play, and snaps them when those are applied instantly.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UTeamWeaponDeployLegComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	UTeamWeaponDeployLegComponent();

	/**
	 * @brief Swings the leg towards its packed or deployed rotation; continues from wherever an earlier fold left it.
	 * @param bDeployed True to spread the leg (deploying), false to fold it in (packing).
	 * @param DeployOrPackSeconds The gun's deploy/pack time; zero or less snaps the leg at once.
	 */
	void FoldTo(const bool bDeployed, const float DeployOrPackSeconds);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

protected:
	// Relative rotation while the gun is packed (moving, carried, towed).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TeamWeapon|DeployLeg")
	FRotator PackedRelativeRotation = FRotator::ZeroRotator;

	// Relative rotation while the gun is deployed and firing.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TeamWeapon|DeployLeg")
	FRotator DeployedRelativeRotation = FRotator::ZeroRotator;

	// Part of the deploy/pack time the swing takes; the crew handles the legs first, then the gun settles.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TeamWeapon|DeployLeg",
		meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float FoldTimeFraction = 0.8f;

private:
	void ApplyFoldAlpha();

	// 0 = packed, 1 = deployed; eased when applied.
	float M_FoldAlpha = 0.f;
	float M_TargetFoldAlpha = 0.f;
	float M_FoldAlphaPerSecond = 1.f;
};
