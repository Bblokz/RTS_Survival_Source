// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawHudModel.h"

class AFowManager;
class AWarsawDirector;

/** @brief Keeps the icons on the minimap equal to the marks of the model. A mark that fails is not tried again. */
class FWarsawMarks
{
public:
	void Show(AFowManager& Fog, const AWarsawDirector& Director, const TArray<FWarsawMark>& Marks);

private:
	void Add(AFowManager& Fog, const AWarsawDirector& Director, const FWarsawMark& Mark);

	TMap<FName, EMinimapIconType> M_Shown;
};
