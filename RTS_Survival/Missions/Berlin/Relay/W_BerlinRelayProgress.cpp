// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_BerlinRelayProgress.h"

#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"

bool UW_BerlinRelayProgress::Initialize()
{
	const bool bInitializedNow = Super::Initialize();
	// Drawn over the world: clicks must reach the units and ground underneath.
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (not bInitializedNow || not IsValid(WidgetTree) || WidgetTree->RootWidget)
	{
		return bInitializedNow;
	}
	// Roboto Bold with a dark outline stays readable over the concrete at 720p.
	constexpr int32 FontSize = 24;
	constexpr int32 OutlineSize = 2;
	const FLinearColor Blue(0.10f, 0.45f, 1.f, 1.f);
	M_Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RelayProgressText"));
	M_Text->SetFont(FCoreStyle::GetDefaultFontStyle(FName(TEXT("Bold")), FontSize,
		FFontOutlineSettings(OutlineSize, FLinearColor(0.f, 0.f, 0.f, 0.9f))));
	M_Text->SetColorAndOpacity(FSlateColor(Blue));
	M_Text->SetJustification(ETextJustify::Center);
	WidgetTree->RootWidget = M_Text;
	return bInitializedNow;
}

void UW_BerlinRelayProgress::OnHideAllGameUI(const bool bHide)
{
	SetVisibility(bHide ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UW_BerlinRelayProgress::SetProgress(const int32 Seconds, const int32 TotalSeconds, const bool bPaused)
{
	if (not IsValid(M_Text)
		|| (Seconds == M_ShownSeconds && TotalSeconds == M_ShownTotal && bPaused == bM_ShownPaused))
	{
		return;
	}
	M_ShownSeconds = Seconds;
	M_ShownTotal = TotalSeconds;
	bM_ShownPaused = bPaused;
	const FText Format = bPaused
		? NSLOCTEXT("BerlinRelay", "ProgressPaused", "{0} / {1} s (paused)")
		: NSLOCTEXT("BerlinRelay", "Progress", "{0} / {1} s");
	M_Text->SetText(FText::Format(Format, FText::AsNumber(Seconds), FText::AsNumber(TotalSeconds)));
}

FText UW_BerlinRelayProgress::GetShownText() const
{
	return IsValid(M_Text) ? M_Text->GetText() : FText::GetEmpty();
}
