// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisOverlay.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisDirector.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "CoopParisOverlay"

namespace CoopParisOverlayPrivate
{
	constexpr int32 ResultSize = 34;
	constexpr int32 ReasonSize = 20;
	const FMargin ReasonGap(0.f, 10.f, 0.f, 0.f);
	const FMargin ButtonGap(0.f, 26.f, 0.f, 0.f);

	const FLinearColor ResultShade(0.004f, 0.006f, 0.01f, 0.9f);
}

void UCoopParisOverlay::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	M_Skin.Load();
	M_Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = M_Canvas;
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UCoopParisOverlay::ShowResult(const FCoopParisStageText& Text, const bool bIsVictory)
{
	using namespace CoopParisOverlayPrivate;
	const FWorldBuilderParts Parts{*WidgetTree, M_Skin};
	UBorder* const Shade = WidgetTree->ConstructWidget<UBorder>();
	Shade->SetBrushColor(ResultShade);
	Shade->SetHorizontalAlignment(HAlign_Center);
	Shade->SetVerticalAlignment(VAlign_Center);
	UVerticalBox* const Lines = WidgetTree->ConstructWidget<UVerticalBox>();
	Shade->SetContent(Lines);
	constexpr bool bIsBold = true;
	Lines->AddChildToVerticalBox(Parts.Steel().MakeText(Text.Title, ResultSize,
		bIsVictory ? M_Skin.Accept() : M_Skin.Warning(), bIsBold))->SetHorizontalAlignment(HAlign_Center);
	UVerticalBoxSlot* const ReasonSlot =
		Lines->AddChildToVerticalBox(Parts.Steel().MakeText(Text.Description, ReasonSize, M_Skin.Bright()));
	ReasonSlot->SetHorizontalAlignment(HAlign_Center);
	ReasonSlot->SetPadding(ReasonGap);
	constexpr bool bIsActive = false;
	UVerticalBoxSlot* const ButtonSlot = Lines->AddChildToVerticalBox(Parts.MakeButton(
		LOCTEXT("Menu", "Back to menu"), bIsActive, [WeakThis = TWeakObjectPtr<UCoopParisOverlay>(this)]()
		{
			if (WeakThis.IsValid())
			{
				WeakThis->LeaveMatch();
			}
		}));
	ButtonSlot->SetHorizontalAlignment(HAlign_Center);
	ButtonSlot->SetPadding(ButtonGap);
	UCanvasPanelSlot* const ShadeSlot = M_Canvas->AddChildToCanvas(Shade);
	ShadeSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	ShadeSlot->SetOffsets(FMargin(0.f));
	if (APlayerController* const Viewer = GetOwningPlayer())
	{
		Viewer->SetShowMouseCursor(true);
		Viewer->SetInputMode(FInputModeUIOnly());
	}
}

void UCoopParisOverlay::LeaveMatch() const
{
	if (UCoopParisDirector* const Director = GetWorld()->GetSubsystem<UCoopParisDirector>())
	{
		Director->LeaveMatch();
	}
}

#undef LOCTEXT_NAMESPACE
