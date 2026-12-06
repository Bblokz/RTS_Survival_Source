// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#include "W_ActionCursorIndicator.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace ActionCursorIndicatorLook
{
	// Slate units; about a command card icon, so it reads clearly next to the cursor (~35 px at 720p).
	constexpr float IndicatorSize = 52.f;
	constexpr float IconPadding = 3.f;
	constexpr float FrameCornerRadius = 3.f;
	constexpr float FrameOutlineWidth = 1.5f;
	// Worn gunmetal plate with a cream rim, the HUD's colours; no cyan or glass.
	const FLinearColor FrameFill(0.025f, 0.025f, 0.022f, 0.8f);
	const FLinearColor FrameOutline(0.72f, 0.64f, 0.47f, 0.9f);
}

bool UW_ActionCursorIndicator::Initialize()
{
	if (not Super::Initialize())
	{
		return false;
	}
	Initialize_CreateDefaultLayout();
	SetDormant();
	return true;
}

void UW_ActionCursorIndicator::Initialize_CreateDefaultLayout()
{
	if (not IsValid(WidgetTree) || IsValid(WidgetTree->RootWidget))
	{
		// A Blueprint child brings its own tree.
		return;
	}

	M_IndicatorSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("M_IndicatorSizeBox"));
	M_IndicatorFrame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("M_IndicatorFrame"));
	M_IndicatorIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("M_IndicatorIcon"));
	if (not GetIsLayoutReady())
	{
		return;
	}

	M_IndicatorSizeBox->SetWidthOverride(ActionCursorIndicatorLook::IndicatorSize);
	M_IndicatorSizeBox->SetHeightOverride(ActionCursorIndicatorLook::IndicatorSize);
	M_IndicatorFrame->SetPadding(FMargin(ActionCursorIndicatorLook::IconPadding));
	M_IndicatorFrame->SetHorizontalAlignment(HAlign_Fill);
	M_IndicatorFrame->SetVerticalAlignment(VAlign_Fill);
	Initialize_StyleDefaultFrame();

	M_IndicatorFrame->AddChild(M_IndicatorIcon);
	M_IndicatorSizeBox->AddChild(M_IndicatorFrame);
	WidgetTree->RootWidget = M_IndicatorSizeBox;
}

void UW_ActionCursorIndicator::Initialize_StyleDefaultFrame() const
{
	const FSlateRoundedBoxBrush FrameBrush(
		ActionCursorIndicatorLook::FrameFill,
		ActionCursorIndicatorLook::FrameCornerRadius,
		ActionCursorIndicatorLook::FrameOutline,
		ActionCursorIndicatorLook::FrameOutlineWidth);
	M_IndicatorFrame->SetBrush(FrameBrush);
}

bool UW_ActionCursorIndicator::ShowIndicator(UObject* IconResource, const EAbilityID AbilityId,
                                             const int32 CustomType)
{
	if (not IsValid(IconResource) || not GetIsValidIndicatorIcon())
	{
		// A brush without a resource draws as a solid white quad; show nothing instead.
		SetDormant();
		return false;
	}

	FSlateBrush IconBrush = M_IndicatorIcon->GetBrush();
	IconBrush.SetResourceObject(IconResource);
	IconBrush.DrawAs = ESlateBrushDrawType::Image;
	IconBrush.Tiling = ESlateBrushTileType::NoTile;
	M_IndicatorIcon->SetBrush(IconBrush);
	M_IndicatorIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
	// Must never take the target click itself: the widget sits right next to the cursor hotspot.
	SetVisibility(ESlateVisibility::HitTestInvisible);
	BP_OnIndicatorShown(AbilityId, CustomType);
	return true;
}

void UW_ActionCursorIndicator::SetDormant()
{
	SetVisibility(ESlateVisibility::Collapsed);
}

bool UW_ActionCursorIndicator::GetIsLayoutReady() const
{
	return IsValid(M_IndicatorSizeBox) && IsValid(M_IndicatorFrame) && GetIsValidIndicatorIcon();
}

bool UW_ActionCursorIndicator::GetIsValidIndicatorIcon() const
{
	if (IsValid(M_IndicatorIcon))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_IndicatorIcon"),
	                                                             TEXT("GetIsValidIndicatorIcon"), this);
	return false;
}
