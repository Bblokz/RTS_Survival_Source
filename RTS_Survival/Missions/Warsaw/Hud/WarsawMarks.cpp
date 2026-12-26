// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawMarks.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"

void FWarsawMarks::Show(AFowManager& Fog, const AWarsawDirector& Director, const TArray<FWarsawMark>& Marks)
{
	for (auto Shown = M_Shown.CreateIterator(); Shown; ++Shown)
	{
		const FName Id = Shown.Key();
		if (Marks.ContainsByPredicate([Id](const FWarsawMark& Mark) { return Mark.Id == Id; }))
		{
			continue;
		}
		(void)Fog.RemoveCustomMiniMapIcon(Id);
		Shown.RemoveCurrent();
	}
	for (const FWarsawMark& Mark : Marks)
	{
		EMinimapIconType* const Shown = M_Shown.Find(Mark.Id);
		if (Shown == nullptr)
		{
			Add(Fog, Director, Mark);
			continue;
		}
		if (*Shown != Mark.Icon)
		{
			*Shown = Mark.Icon;
			(void)Fog.SwapCustomMiniMapIcon(Mark.Id, Mark.Icon);
		}
	}
}

void FWarsawMarks::Add(AFowManager& Fog, const AWarsawDirector& Director, const FWarsawMark& Mark)
{
	M_Shown.Add(Mark.Id, Mark.Icon);
	FVector Ground(Mark.Place, 0.0);
	if (not Mark.Point.IsNone() && not Director.TryGetGround(Mark.Point, Ground))
	{
		return;
	}
	(void)Fog.AddCustomMiniMapIcon(Mark.Id, Mark.Icon, Ground, FRotator::ZeroRotator, FMinimapIconTextPayload());
}
