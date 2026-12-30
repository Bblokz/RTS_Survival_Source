// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDBracedWalker.h"
#include "PDMortarBloom.generated.h"

class APDPodTube;

/**
 * @brief The Mortar Bloom: carries a tube of flesh and lobs one spore pod at a time over cover. It has to stand and
 * plant its legs first, a mark on the ground tells where the pod comes down, and it cannot hit what is near.
 * @note Setup in Blueprint: as APDBracedWalker, with an APDPodTube.
 */
UCLASS()
class RTS_SURVIVAL_API APDMortarBloom : public APDBracedWalker
{
	GENERATED_BODY()

public:
	APDMortarBloom(const FObjectInitializer& ObjectInitializer);

	APDPodTube* GetPodTube() const;

protected:
	virtual FPDHull GetHull() const override;
	virtual float GetBraceSeconds() const override;
	virtual void SetupWeapons(int32 OwningPlayer) override;
	virtual void OnTurretReady(ACPPTurretsMaster& Turret) override;

private:
	void OnThrow(const FVector& Direction);
};
