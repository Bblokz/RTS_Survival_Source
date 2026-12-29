// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UWidgetComponent;

/** @brief Takes the health bars and icons over the units off the screen while a film plays, and gives back only those it took. */
struct FVelbertFilmBars
{
public:
	/** @brief Call it often: units also appear during a film. */
	void Show(const UWorld& World, bool bIsFilmPlaying);

private:
	void HideAll(const UWorld& World);
	void GiveBack();

	TArray<TWeakObjectPtr<UWidgetComponent>> M_Hidden;
};
