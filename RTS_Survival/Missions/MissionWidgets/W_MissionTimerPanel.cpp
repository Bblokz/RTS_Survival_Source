// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_MissionTimerPanel.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/RichTextBlock.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace MissionTimerPanel
{
	constexpr float Width = 316.f;
	// Clear the screws and lower rail of HudTopPanel.
	const FMargin PlatePadding(28.f, 12.f, 20.f, 27.f);
	constexpr float ClockGap = 12.f;
	constexpr float ClockReserve = 68.f;
	constexpr float SlideSeconds = 0.24f;

	const UCanvasPanelSlot* FindPlateSlot(const APlayerController* Owner)
	{
		const ACPPController* Controller = Cast<ACPPController>(Owner);
		const UMainGameUI* HUD = IsValid(Controller) ? Controller->GetMainMenuUI() : nullptr;
		const UWidget* Plate = IsValid(HUD) ? HUD->GetWidgetFromName(TEXT("HudTopPanel")) : nullptr;
		return IsValid(Plate) ? Cast<UCanvasPanelSlot>(Plate->Slot) : nullptr;
	}
}

UW_MissionTimerPanel* UW_MissionTimerPanel::FindOn(const UUserWidget& Timer)
{
	const UCanvasPanel* Canvas = Cast<UCanvasPanel>(Timer.GetRootWidget());
	if (not IsValid(Canvas))
	{
		return nullptr;
	}
	for (int32 Index = 0; Index < Canvas->GetChildrenCount(); ++Index)
	{
		if (UW_MissionTimerPanel* Panel = Cast<UW_MissionTimerPanel>(Canvas->GetChildAt(Index)))
		{
			return Panel;
		}
	}
	return nullptr;
}

void UW_MissionTimerPanel::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	const TCHAR* const MaterialPath = TEXT("/Game/RTS_Survival/Textures/GameUI/Skins/13_Frontstahl_Gunmetal/Slice/"
		"Instances/MI9_RTS_T_Sidebar_TopPanel_128x128_u_n.MI9_RTS_T_Sidebar_TopPanel_128x128_u_n");
	USizeBox* SizeBox = WidgetTree->ConstructWidget<USizeBox>();
	WidgetTree->RootWidget = SizeBox;
	SizeBox->SetWidthOverride(MissionTimerPanel::Width);
	UBorder* Plate = WidgetTree->ConstructWidget<UBorder>();
	Plate->SetBrush(RTSSteel::SliceBrush(LoadObject<UMaterialInterface>(nullptr, MaterialPath)));
	Plate->SetPadding(MissionTimerPanel::PlatePadding);
	SizeBox->SetContent(Plate);
	M_Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	Plate->SetContent(M_Rows);

	SetVisibility(ESlateVisibility::Collapsed);
	SetClipping(EWidgetClipping::ClipToBounds);
	ApplySlide();
}

void UW_MissionTimerPanel::AttachTo(UCanvasPanel& Canvas)
{
	if (GetParent() == &Canvas)
	{
		return;
	}
	if (GetParent())
	{
		RemoveFromParent();
	}
	UCanvasPanelSlot* PanelSlot = Canvas.AddChildToCanvas(this);
	if (not IsValid(PanelSlot))
	{
		return;
	}

	// Default MainGameUI_HUD layout while the controller is still creating its HUD.
	FAnchors Anchors(1.f, 0.f);
	constexpr float DefaultPlateWidth = 316.f;
	FVector2D Corner(-DefaultPlateWidth, 0.f);
	if (const UCanvasPanelSlot* Plate = MissionTimerPanel::FindPlateSlot(GetOwningPlayer()))
	{
		Anchors = Plate->GetAnchors();
		Corner = Plate->GetPosition() - Plate->GetAlignment() * Plate->GetSize();
	}
	// The plate artwork begins five units inside its slot.
	constexpr float RimOverlap = 7.f;
	PanelSlot->SetAnchors(Anchors);
	PanelSlot->SetAlignment(FVector2D(1.f, 0.f));
	PanelSlot->SetPosition(Corner + FVector2D(RimOverlap, 0.f));
	PanelSlot->SetAutoSize(true);
}

void UW_MissionTimerPanel::BeginRows()
{
	if (not GetIsValidRows())
	{
		return;
	}
	M_Rows->ClearChildren();
	bM_Opening = true;
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

URichTextBlock* UW_MissionTimerPanel::MakeText(const URichTextBlock& Source) const
{
	URichTextBlock* Copy = WidgetTree->ConstructWidget<URichTextBlock>();
	Copy->SetTextStyleSet(Source.GetTextStyleSet());
	Copy->SetDefaultTextStyle(Source.GetCurrentDefaultTextStyle());
	Copy->SetDefaultColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(FColor(236, 232, 220))));
	Copy->SetDefaultShadowOffset(FVector2D(1.f, 1.f));
	Copy->SetDefaultShadowColorAndOpacity(FLinearColor::Black);
	Copy->SetText(Source.GetText());
	return Copy;
}

URichTextBlock* UW_MissionTimerPanel::AddRow(const URichTextBlock& Label, const URichTextBlock& Clock)
{
	using namespace MissionTimerPanel;
	if (not GetIsValidRows())
	{
		return nullptr;
	}
	constexpr float RowGap = 4.f;
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	const float TopGap = M_Rows->GetChildrenCount() > 0 ? RowGap : 0.f;
	M_Rows->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, TopGap, 0.f, 0.f));

	URichTextBlock* Caption = MakeText(Label);
	Caption->SetWrapTextAt(MissionTimerPanel::Width - PlatePadding.Left - PlatePadding.Right - ClockGap - ClockReserve);
	Caption->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
	UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(Caption);
	LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	LabelSlot->SetVerticalAlignment(VAlign_Center);
	LabelSlot->SetPadding(FMargin(0.f, 0.f, ClockGap, 0.f));

	URichTextBlock* Readout = MakeText(Clock);
	Row->AddChildToHorizontalBox(Readout)->SetVerticalAlignment(VAlign_Center);
	return Readout;
}

void UW_MissionTimerPanel::Close()
{
	bM_Opening = false;
}

void UW_MissionTimerPanel::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const float Target = bM_Opening ? 1.f : 0.f;
	if (bM_Opening && M_OpenFraction >= Target)
	{
		return;
	}
	M_OpenFraction = FMath::FInterpConstantTo(M_OpenFraction, Target, InDeltaTime, 1.f / MissionTimerPanel::SlideSeconds);
	ApplySlide();
	if (not bM_Opening && M_OpenFraction <= 0.f)
	{
		// Avoid mutating the parent canvas while Slate is painting its children.
		SetVisibility(ESlateVisibility::Collapsed);
		if (GetIsValidRows())
		{
			M_Rows->ClearChildren();
		}
	}
}

void UW_MissionTimerPanel::ApplySlide() const
{
	// Move only the content inside the fixed clip, never across the minimap.
	const float Distance = MissionTimerPanel::Width * FMath::Square(1.f - M_OpenFraction);
	GetRootWidget()->SetRenderTranslation(FVector2D(Distance, 0.f));
}

bool UW_MissionTimerPanel::GetIsValidRows() const
{
	if (IsValid(M_Rows))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Mission timer side panel has no row container.");
	return false;
}
