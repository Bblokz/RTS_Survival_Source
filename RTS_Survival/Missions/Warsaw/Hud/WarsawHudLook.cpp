// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawHudLook.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawHudModel.h"

FLinearColor WarsawHudLook::GetFoodColour(const FWarsawPocketRow& Row)
{
	return Row.bIsStarving ? AlarmRed : Wheat;
}

FLinearColor WarsawHudLook::GetPocketColour(const FWarsawPocketRow& Row)
{
	if (not Row.GetIsAlive())
	{
		return DeadGrey;
	}
	if (Row.bIsStarving)
	{
		return AlarmRed;
	}
	return Row.Life == EWarsawPocketLife::Joined ? FriendBlue : Wheat;
}

FLinearColor WarsawHudLook::GetProgressColour(const FWarsawPocketRow& Row)
{
	if (not Row.GetIsAlive())
	{
		return DeadGrey;
	}
	return Row.Life == EWarsawPocketLife::Joined ? FriendBlue : TrucksWhite;
}

FLinearColor WarsawHudLook::GetTruckColour(const FWarsawTruckRow& Row)
{
	switch (Row.Trouble)
	{
	case EWarsawTruckTrouble::RoadBlocked: return AlarmRed;
	case EWarsawTruckTrouble::PurpleDeath: return BloomPurple;
	default: return TrucksWhite;
	}
}

UWidget* WarsawHudLook::MakeBar(UWidgetTree& Tree, const float Height, UProgressBar*& OutBar)
{
	USizeBox* const Sized = Tree.ConstructWidget<USizeBox>();
	Sized->SetHeightOverride(Height);
	OutBar = Tree.ConstructWidget<UProgressBar>();
	FProgressBarStyle Style;
	Style.SetBackgroundImage(FSlateColorBrush(BarBack));
	Style.SetFillImage(FSlateColorBrush(FLinearColor::White));
	OutBar->SetWidgetStyle(Style);
	// A row is a button; its bar must not take the click.
	OutBar->SetVisibility(ESlateVisibility::HitTestInvisible);
	Sized->SetContent(OutBar);
	return Sized;
}
