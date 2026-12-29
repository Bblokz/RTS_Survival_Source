// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class ATankMaster;
class UWorld;

/**
 * @brief For the long test match: logs each new Soviet vehicle with its distance to the factory. Vehicles that are called in
 * begin at the edge of the map, so the distance tells whether the factory built it; nothing else in the log does.
 */
class FCoopParisFactoryWatch
{
public:
	void Step(const UWorld& World, double Seconds);

private:
	/** @return The standing factory; unset while there is none. */
	static TOptional<FVector> FindFactory(const UWorld& World);

	TSet<TWeakObjectPtr<const ATankMaster>> M_Known;
	double M_NextLook = 0.0;
};

#endif
