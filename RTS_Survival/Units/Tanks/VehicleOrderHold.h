// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Interfaces/Commands.h"

/**
 * @brief Keeps the order that is starting now waiting until a part of the vehicle is out of the way, and starts it
 * again afterwards. For parts that have to come down before the hull drives: a raised gun, a bow plate.
 */
struct FVehicleOrderHold
{
	bool GetIsHolding() const { return bM_IsHolding; }

	/**
	 * @brief Starts or ends the hold; asking twice for the same is harmless.
	 * @param Vehicle Unit whose orders wait.
	 * @param Source The part that holds them. A destroyed source no longer holds anything.
	 * @param bHold True to let the orders wait, false to go on with them.
	 */
	void Set(ICommands& Vehicle, UObject& Source, const bool bHold)
	{
		if (bM_IsHolding == bHold)
		{
			return;
		}
		UCommandData* const CommandData = Vehicle.GetIsValidCommandData();
		if (not IsValid(CommandData))
		{
			return;
		}
		// Set first: ending the hold starts the order that waited, which asks the part again.
		bM_IsHolding = bHold;
		if (bHold)
		{
			CommandData->BeginCommandExecutionHold(&Source);
			return;
		}
		CommandData->EndCommandExecutionHold(&Source);
	}

private:
	bool bM_IsHolding = false;
};
