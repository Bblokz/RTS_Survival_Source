// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertFilmBars.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Components/WidgetComponent.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "UObject/UObjectIterator.h"

namespace VelbertFilmBarsPrivate
{
	/** The pools of flying texts and icons show and hide their own widgets; only what hangs on a unit is ours to hide. */
	bool GetIsOverUnit(const UWidgetComponent& Widget, const UWorld& World)
	{
		const AActor* const Owner = Widget.GetOwner();
		if (Widget.GetWorld() != &World || Widget.GetWidgetSpace() != EWidgetSpace::Screen || not IsValid(Owner))
		{
			return false;
		}
		return Owner->IsA<APawn>() || IsValid(Owner->FindComponentByClass<UHealthComponent>());
	}
}

void FVelbertFilmBars::Show(const UWorld& World, const bool bIsFilmPlaying)
{
	if (bIsFilmPlaying)
	{
		HideAll(World);
		return;
	}
	GiveBack();
}

void FVelbertFilmBars::HideAll(const UWorld& World)
{
	for (TObjectIterator<UWidgetComponent> Widget; Widget; ++Widget)
	{
		// Hidden in game is a switch of its own: the fog and the health settings use the visibility.
		if (IsValid(*Widget) && not Widget->bHiddenInGame && VelbertFilmBarsPrivate::GetIsOverUnit(**Widget, World))
		{
			Widget->SetHiddenInGame(true);
			M_Hidden.Add(*Widget);
		}
	}
}

void FVelbertFilmBars::GiveBack()
{
	for (const TWeakObjectPtr<UWidgetComponent>& Widget : M_Hidden)
	{
		if (Widget.IsValid())
		{
			Widget->SetHiddenInGame(false);
		}
	}
	M_Hidden.Reset();
}
