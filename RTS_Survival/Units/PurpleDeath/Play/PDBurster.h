// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDContactVehicle.h"
#include "RTS_Survival/Collapse/CollapseFXParameters.h"
#include "PDBurster.generated.h"

/**
 * @brief The Burster: runs at its target, swells beside it and bursts once. It also bursts when it is killed on the way,
 * but weaker, so it is best shot from afar. Its own side and allies are not hurt, as by every charge of this game.
 * @note Setup in Blueprint: as APDContactVehicle, and BurstFx and SwellSound. The part that swells is on the bone "swell".
 */
UCLASS()
class RTS_SURVIVAL_API APDBurster : public APDContactVehicle
{
	GENERATED_BODY()

public:
	APDBurster(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;

	/** @return Whether it has started to swell; nothing stops it any more. The same on every machine. */
	bool GetIsSwelling() const { return GetIsPartDeployed(DeployedPartChannels::External); }

protected:
	virtual FPDHull GetHull() const override;
	virtual FPDContact GetContact() const override;
	virtual void SetupWeapons(int32 OwningPlayer) override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;
	virtual void PlayDeathPose(const FVector& Push) override;
	virtual FPDCorpse GetCorpse() const override;
	virtual bool GetMayTurnToTarget() override { return false; }

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FCollapseFX BurstFx;

	// The warning: heard when it starts to swell.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<USoundBase> SwellSound;

private:
	float M_SecondsSwelling = 0.f;
	float M_SecondsToTargetCheck = 0.f;
	bool bM_HasBurst = false;

	void UpdateSwelling(float DeltaSeconds);
	void StartSwelling();
	/** @param Scale Share of the damage. */
	void Burst(float Scale);
};
