// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDCloud.h"
#include "PDSporeFog.generated.h"

/**
 * @brief A slow bank of fog without a weapon. Hostile units in it see much less far, those of its own side are hidden
 * until they fire.
 * @note Setup in Blueprint: as APDCloud.
 */
UCLASS()
class RTS_SURVIVAL_API APDSporeFog : public APDCloud
{
	GENERATED_BODY()

public:
	APDSporeFog(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay_SetupNativeVehicle() override;
	virtual FPDHull GetHull() const override;
	virtual FPDCloudLook GetLook() const override;
	virtual FPDCloudWeakness GetWeakness() const override;
	virtual float GetClearanceCm() const override;
	virtual float GetAccelerationCms() const override;
	virtual float GetRiseCms() const override;
	// Walls stand in it.
	virtual bool GetRisesOverWalls() const override { return false; }

private:
	float M_SecondsToWork = 0.f;

	void BlindHostilesInIt();
	void HideFriendsInIt();
};
