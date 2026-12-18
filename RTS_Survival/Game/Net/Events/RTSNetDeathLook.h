// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "UObject/Interface.h"
#include "RTSNetEventTypes.h"
#include "RTSNetDeathLook.generated.h"

/** @brief Allow native death dispatch across actor families without a gameplay class list. */
UINTERFACE(NotBlueprintable)
class URTSNetDeathLook : public UInterface
{
	GENERATED_BODY()
};

/** @brief Override on package-owned classes. Start the entire look even on a late delivery. */
class IRTSNetDeathLook
{
	GENERATED_BODY()
public:
	virtual void NetCopy_PlayDeath(const FRTSNetDeathLook&, float)
	{
	}
};
