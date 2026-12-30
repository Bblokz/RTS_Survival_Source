// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Collapse/CollapseFXParameters.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "PDHuskSoldier.generated.h"

class USkeletalMesh;
class USkeletalMeshComponent;

/**
 * @brief A soldier the growth walks: his body, his rifle and his clips, with the growth sitting on him. He feels nothing:
 * no lying down, no running for cover, no screams. When he dies the glass head on him bursts, and what is left lies there
 * and sinks away with him.
 * @note Setup in Blueprint: mesh, anim class and Weapon of the soldier he was, plus Growth and HeadBurst.
 */
UCLASS()
class RTS_SURVIVAL_API APDHuskSoldier : public ASquadUnit
{
	GENERATED_BODY()

public:
	APDHuskSoldier(const FObjectInitializer& ObjectInitializer);

	virtual bool GetIsHumanSoldier() const override { return false; }
	virtual void NetCopy_PlayDeath(const FRTSNetDeathLook& Look, float LateSeconds) override;

	/** @return Whether the growth sits on him and moves with him. */
	bool GetWearsGrowth() const;
	bool GetHasHeadBurst() const { return bM_HasHeadBurst; }

protected:
	virtual void PostInitializeComponents() override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;

	virtual bool GetCanUseAutomaticCover() const override { return false; }
	virtual bool GetMayKeepAutomaticCover() const override { return false; }
	virtual bool GetMayRelocateFromCoverForStress() const override { return false; }

	// Has the bones of the soldier's own mesh, so it takes over his pose.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<USkeletalMesh> Growth;

	// Bone the glass head sits on.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FName HeadBone;

	// Middle of the glass head in the pose the growth was modelled in, in the space of the mesh.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FVector HeadCenter = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FCollapseFX HeadBurst;

private:
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> M_Growth;

	bool bM_HasHeadBurst = false;

	void PostInitializeComponents_PutGrowthOn();
	/** Once, on every machine. The glass would otherwise sink into the ground when he falls on his back. */
	void BurstHead();
	void HideGlass() const;
	FVector GetHeadLocation() const;
};
