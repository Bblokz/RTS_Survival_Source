// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PDUnitsWatch.generated.h"

/**
 * @brief -PDUnitsWatch: logs once a second where the creatures of the Purple Death are on this machine, their health and
 * whether they are braced or dead, to compare a co-op guest with its host. Not in shipping.
 */
UCLASS()
class UPDUnitsWatch : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	double M_NextLog = 0.0;

	void LogCrawlers(UWorld& World) const;
	void LogVehicles(UWorld& World) const;
	void LogHusks(UWorld& World) const;
	/** What the creature is doing that only it can do. */
	static FString DescribeWork(const class APDVehicle& Creature);
};
