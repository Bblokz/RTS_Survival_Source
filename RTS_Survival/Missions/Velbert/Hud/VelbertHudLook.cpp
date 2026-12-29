// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertHudLook.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertHudModel.h"

FLinearColor VelbertHudLook::GetToneColour(const EVelbertTone Tone)
{
	switch (Tone)
	{
	case EVelbertTone::Lit: return LampYellow;
	case EVelbertTone::Safe: return SafeBlue;
	case EVelbertTone::Alarm: return AlarmRed;
	default: return TitleColour;
	}
}

FLinearColor VelbertHudLook::GetDummyColour(const EVelbertDummy Dummy)
{
	switch (Dummy)
	{
	case EVelbertDummy::StandingAndLit: return LampYellow;
	case EVelbertDummy::Standing: return SafeBlue;
	case EVelbertDummy::Burnt: return AlarmRed;
	default: return DeadGrey;
	}
}

FLinearColor VelbertHudLook::GetRingColour(const EVelbertRingHolder Holder)
{
	switch (Holder)
	{
	case EVelbertRingHolder::Player: return SafeBlue;
	case EVelbertRingHolder::Shield: return AlarmRed;
	case EVelbertRingHolder::Both: return LampYellow;
	default: return NoteColour;
	}
}

FLinearColor VelbertHudLook::GetForecastColour(const EVelbertForecast Forecast, const bool bIsWorkshop)
{
	const bool bIsBad = Forecast == EVelbertForecast::Clue || (Forecast == EVelbertForecast::Target && bIsWorkshop);
	return bIsBad ? AlarmRed : TitleColour;
}

UWidget* VelbertHudLook::MakeBar(UWidgetTree& Tree, const float Height, UProgressBar*& OutBar)
{
	USizeBox* const Sized = Tree.ConstructWidget<USizeBox>();
	Sized->SetHeightOverride(Height);
	OutBar = Tree.ConstructWidget<UProgressBar>();
	FProgressBarStyle Style;
	Style.SetBackgroundImage(FSlateColorBrush(BarBack));
	Style.SetFillImage(FSlateColorBrush(FLinearColor::White));
	OutBar->SetWidgetStyle(Style);
	OutBar->SetVisibility(ESlateVisibility::HitTestInvisible);
	Sized->SetContent(OutBar);
	return Sized;
}
