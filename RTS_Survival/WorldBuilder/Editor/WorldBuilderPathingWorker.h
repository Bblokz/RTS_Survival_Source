// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "Async/Future.h"
#include "CoreMinimal.h"
#include "WorldBuilderPathing.h"

/**
 * @brief Keeps the pathing of the map up to date without stopping the game: some time after the last change it copies what
 * counts and works out the answer on another thread. Call MarkOld after changes and Tick every frame while it is shown.
 */
class FWorldBuilderPathingWorker
{
public:
	/** @param bAtOnce Whether the next Tick starts, instead of waiting for more changes. */
	void MarkOld(bool bAtOnce = false);
	/**
	 * @param bMayStart False while the player is still changing the map.
	 * @param MakeInput Copies what the calculation needs.
	 * @return Whether there is a new map to show.
	 */
	bool Tick(bool bMayStart, TFunctionRef<FWorldBuilderPathingInput()> MakeInput);
	/** Works out the map right now. */
	void Run(const FWorldBuilderPathingInput& Input);

	bool GetIsBusy() const { return bM_IsOld || M_Result.IsValid(); }
	const FWorldBuilderPathingMap& GetMap() const { return M_Map; }

private:
	TFuture<FWorldBuilderPathingMap> M_Result;
	FWorldBuilderPathingMap M_Map;
	double M_StartSeconds = 0.0;
	bool bM_IsOld = true;
};
