// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PDWormsWatch.generated.h"

/**
 * @brief -PDWormsWatch: logs twice a second what each worm does on this machine, to compare a co-op guest with its host.
 * Not in shipping.
 */
UCLASS()
class UPDWormsWatch : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	double M_NextLog = 0.0;
};
