// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDBracedWalker.h"
#include "PDQuillWalker.generated.h"

class APDQuillTurret;

/**
 * @brief The Quill Walker: throws a spike of glass at armour from far away. It has to stand and plant its legs first,
 * and it cannot hit what is near.
 * @note Setup in Blueprint: as APDBracedWalker, with an APDQuillTurret.
 */
UCLASS()
class RTS_SURVIVAL_API APDQuillWalker : public APDBracedWalker
{
	GENERATED_BODY()

public:
	APDQuillWalker(const FObjectInitializer& ObjectInitializer);

	APDQuillTurret* GetQuillTurret() const;

protected:
	virtual FPDHull GetHull() const override;
	virtual float GetBraceSeconds() const override;
	virtual void OnTurretReady(ACPPTurretsMaster& Turret) override;
	virtual void OnWaitsForBrace(ACPPTurretsMaster& Turret) override;

private:
	void OnQuillShot();
};
