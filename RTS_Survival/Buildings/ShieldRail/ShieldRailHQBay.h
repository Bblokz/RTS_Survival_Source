// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"

#include "ShieldRailHQBay.generated.h"

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UShieldRailHQBay : public UInterface
{
	GENERATED_BODY()
};

/** @brief A bay on the plate of a rail HQ that takes in one unit at a time and makes it whole. */
class RTS_SURVIVAL_API IShieldRailHQBay
{
	GENERATED_BODY()

public:
	/** @return Whether the bay can help this unit at all: the right kind, of the same player, damaged. */
	virtual bool GetCanServe(const AActor& Unit) const = 0;
	/** @brief Sends the unit in, or lets it wait when the bay is taken. @return False when it is refused. */
	virtual bool OrderInto(AActor& Unit) = 0;
	/** @brief Lets a unit go that got another order, at any moment. */
	virtual void Release(AActor& Unit) = 0;
	/** @return Why the unit is refused; empty when it is not. */
	virtual FText GetRefusal(const AActor& Unit) const = 0;
	/** @return Whether a unit is being served now; the crane of the HQ works meanwhile. */
	virtual bool GetIsWorking() const = 0;
};
