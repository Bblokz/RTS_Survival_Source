// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "WallRowProbe.generated.h"

class ADestructableEnvActor;

/**
 * @brief Proof that ordinary walls and props keep their behaviour on any map (-RTSWallRows): the host hits the same 36 of them
 * at the same places, and host and guest log health, life and the network rows of each (RTS_WALLROWS lines). Knows nothing of
 * ruins that fall in sections, so it also runs in a build without them.
 */
UCLASS()
class UWallRowProbe : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void Choose();
	void HitAll(int32 Round) const;
	void LogAll(const TCHAR* When) const;

	TArray<TWeakObjectPtr<ADestructableEnvActor>> M_Subjects;
	double M_Seconds = 0.;
	int32 M_Step = 0;
};
