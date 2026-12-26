// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_TrainingItem.h"
#include "RTS_Survival/GameUI/TutorialHighlight/TutorialHighlightSubsystem.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "Styling/SlateWidgetStyleAsset.h"
#include "Engine/Texture2D.h"
#include "RTS_Survival/GameUI/CooldownItem/W_CoolDownItem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Slate/SlateBrushAsset.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBoxSlot.h"
#include "Styling/CoreStyle.h"

namespace TrainingItemQueueStatusLook
{
	// Plain Roboto, condensed: the HUD's display face smears into its speed streaks at this size, and the condensed
	// cut fits "NO RADIXITE" across the tile at full size, so the label is not shrunk at 720p.
	const FName LabelTypeface(TEXT("BoldCondensed"));
	constexpr int32 LabelFontSize = 10;
	// Keeps the plate inside the item's frame rim: clear of the bevel at the top and the queue count at the bottom.
	const FMargin HoldPlateMargin(4.f, 0.f, 4.f, 0.f);
	const FMargin ShortPlateMargin(4.f, 9.f, 4.f, 0.f);
	const FMargin PlatePadding(1.f, 1.f, 1.f, 1.f);
	// Keeps the veil inside the frame art, so the gutter around a held item is not darkened into a fake outline.
	const FMargin VeilInset(3.f);

	// Light enough that the queue count and type icon under the veil stay readable.
	const FLinearColor HoldVeilColor(0.f, 0.f, 0.f, 0.35f);
	const FLinearColor HoldPlateColor(0.02f, 0.02f, 0.02f, 0.85f);
	const FColor HoldLabelAmberSRGB(255, 184, 28);
	// No dimming: a waiting item trains on its own once the items ahead finish, so it should not look held.
	const FLinearColor WaitingVeilColor(0.f, 0.f, 0.f, 0.f);

	// No red tint over the icon: the menu already tints items locked by a requirement red.
	const FLinearColor ShortVeilColor(0.f, 0.f, 0.f, 0.f);
	const FLinearColor ShortPlateColor(0.03f, 0.01f, 0.01f, 0.88f);
	const FColor ShortLabelOrangeSRGB(255, 112, 40);
}

UW_TrainingItem::UW_TrainingItem(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
	, M_TrainingItemSizeBox(nullptr)
	, M_TrainingItemButton(nullptr)
	, M_TrainingUIManager(nullptr)
	, M_Index(0)
	, M_CooldownIconTexture(nullptr)
	, M_ClockSecondsLeft(0.f)
	, M_ClockTotalTrainingTime(0)
	, bM_HasActiveClockState(false)
	, bM_IsClockPaused(false)
{
}

void UW_TrainingItem::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (IsDesignTime())
	{
		return;
	}
	// Wrapped once before Slate builds the item: wrapping it later would rebuild the button and the cooldown clock.
	if (EnsureQueueStatusWidgets())
	{
		M_QueueStatusWidgets.Veil->SetVisibility(ESlateVisibility::Collapsed);
		M_QueueStatusWidgets.Plate->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UW_TrainingItem::InitW_TrainingItem(
	UTrainingMenuManager* TrainingUIManager,
	int32 IndexInScrollBar)
{
	if (not IsValid(TrainingUIManager))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("TrainingUIManager is not valid in InitW_TrainingItem\n")
			TEXT(" at function UW_TrainingItem::InitW_TrainingItem"));
		return;
	}

	M_TrainingUIManager = TrainingUIManager;
	M_Index = IndexInScrollBar;
}

void UW_TrainingItem::UpdateTrainingItem(const FTrainingWidgetState& TrainingItemState)
{
	M_TrainingItemState = TrainingItemState;
	ResetCooldownItemForMissingBrush();
	ApplyQueueStatus();
	// propagate to blueprint
	OnUpdateTrainingItem(TrainingItemState);
}

void UW_TrainingItem::SetQueueStatus(const ETrainingItemQueueStatus NewQueueStatus,
                                     const ERTSResourceType ShortResource)
{
	M_TrainingItemState.QueueStatus = NewQueueStatus;
	M_TrainingItemState.ShortResource = NewQueueStatus == ETrainingItemQueueStatus::QS_ShortOfResources
		                                    ? ShortResource
		                                    : ERTSResourceType::Resource_None;
	ApplyQueueStatus();
}

bool UW_TrainingItem::EnsureQueueStatusWidgets()
{
	using namespace TrainingItemQueueStatusLook;
	if (M_QueueStatusWidgets.bIsBuilt)
	{
		return true;
	}
	if (not IsValid(M_TrainingItemSizeBox) || not IsValid(WidgetTree))
	{
		return false;
	}
	UWidget* const ItemContent = M_TrainingItemSizeBox->GetContent();
	if (not IsValid(ItemContent))
	{
		return false;
	}
	// The overlay takes the content's place in the size box, so the marker covers exactly the item's area.
	FMargin ContentPadding;
	if (const USizeBoxSlot* const ContentSlot = Cast<USizeBoxSlot>(ItemContent->Slot))
	{
		ContentPadding = ContentSlot->GetPadding();
	}
	UOverlay* const StatusOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	StatusOverlay->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	M_TrainingItemSizeBox->ClearChildren();
	if (USizeBoxSlot* const OverlaySlotInSizeBox = Cast<USizeBoxSlot>(M_TrainingItemSizeBox->AddChild(StatusOverlay)))
	{
		OverlaySlotInSizeBox->SetPadding(ContentPadding);
		OverlaySlotInSizeBox->SetHorizontalAlignment(HAlign_Fill);
		OverlaySlotInSizeBox->SetVerticalAlignment(VAlign_Fill);
	}
	if (UOverlaySlot* const ContentSlot = StatusOverlay->AddChildToOverlay(ItemContent))
	{
		ContentSlot->SetHorizontalAlignment(HAlign_Fill);
		ContentSlot->SetVerticalAlignment(VAlign_Fill);
	}

	// Neither the veil nor the label may take the clicks and hovers meant for the item's button.
	UImage* const Veil = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Veil->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UOverlaySlot* const VeilSlot = StatusOverlay->AddChildToOverlay(Veil))
	{
		VeilSlot->SetHorizontalAlignment(HAlign_Fill);
		VeilSlot->SetVerticalAlignment(VAlign_Fill);
		VeilSlot->SetPadding(VeilInset);
	}

	UBorder* const Plate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Plate->SetVisibility(ESlateVisibility::HitTestInvisible);
	Plate->SetPadding(PlatePadding);
	Plate->SetHorizontalAlignment(HAlign_Center);
	Plate->SetVerticalAlignment(VAlign_Center);
	// Safety net next to the scale box: no glyph may ever draw outside the plate, and so outside the tile.
	Plate->SetClipping(EWidgetClipping::ClipToBounds);
	if (UOverlaySlot* const PlateSlot = StatusOverlay->AddChildToOverlay(Plate))
	{
		PlateSlot->SetHorizontalAlignment(HAlign_Fill);
		PlateSlot->SetPadding(HoldPlateMargin);
	}

	UScaleBox* const LabelScaleBox = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass());
	LabelScaleBox->SetStretch(EStretch::ScaleToFit);
	LabelScaleBox->SetStretchDirection(EStretchDirection::DownOnly);
	Plate->SetContent(LabelScaleBox);

	UTextBlock* const Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	// No drop shadow: at 720p it lands between pixels and blurs the glyphs; the plate gives the contrast.
	Label->SetFont(FCoreStyle::GetDefaultFontStyle(LabelTypeface, LabelFontSize));
	Label->SetJustification(ETextJustify::Center);
	Label->SetAutoWrapText(false);
	LabelScaleBox->SetContent(Label);

	M_QueueStatusWidgets.Veil = Veil;
	M_QueueStatusWidgets.Plate = Plate;
	M_QueueStatusWidgets.LabelScaleBox = LabelScaleBox;
	M_QueueStatusWidgets.Label = Label;
	M_QueueStatusWidgets.bIsBuilt = true;
	return true;
}

void UW_TrainingItem::ApplyQueueStatus()
{
	const bool bHasOption = not M_TrainingItemState.ItemID.IsNone();
	const ETrainingItemQueueStatus QueueStatus = bHasOption
		                                             ? M_TrainingItemState.QueueStatus
		                                             : ETrainingItemQueueStatus::QS_Normal;
	if (QueueStatus == ETrainingItemQueueStatus::QS_Normal)
	{
		if (M_QueueStatusWidgets.bIsBuilt)
		{
			M_QueueStatusWidgets.Veil->SetVisibility(ESlateVisibility::Collapsed);
			M_QueueStatusWidgets.Plate->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}
	if (not EnsureQueueStatusWidgets())
	{
		return;
	}
	M_QueueStatusWidgets.Veil->SetVisibility(ESlateVisibility::HitTestInvisible);
	M_QueueStatusWidgets.Plate->SetVisibility(ESlateVisibility::HitTestInvisible);
	switch (QueueStatus)
	{
	case ETrainingItemQueueStatus::QS_OnHold:
		ApplyOnHoldLook();
		return;
	case ETrainingItemQueueStatus::QS_Waiting:
		ApplyWaitingLook();
		return;
	default:
		ApplyShortOfResourcesLook(M_TrainingItemState.ShortResource);
	}
}

void UW_TrainingItem::ApplyOnHoldLook()
{
	using namespace TrainingItemQueueStatusLook;
	ApplyMiddlePlateLook(NSLOCTEXT("TrainingItem", "OnHold", "ON HOLD"), HoldVeilColor);
}

void UW_TrainingItem::ApplyWaitingLook()
{
	using namespace TrainingItemQueueStatusLook;
	ApplyMiddlePlateLook(NSLOCTEXT("TrainingItem", "Waiting", "WAITING"), WaitingVeilColor);
}

void UW_TrainingItem::ApplyMiddlePlateLook(const FText& LabelText, const FLinearColor& VeilColor)
{
	using namespace TrainingItemQueueStatusLook;
	M_QueueStatusWidgets.Veil->SetColorAndOpacity(VeilColor);
	M_QueueStatusWidgets.Plate->SetBrushColor(HoldPlateColor);
	M_QueueStatusWidgets.Label->SetColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(HoldLabelAmberSRGB)));
	M_QueueStatusWidgets.Label->SetText(LabelText);
	if (UOverlaySlot* const PlateSlot = Cast<UOverlaySlot>(M_QueueStatusWidgets.Plate->Slot))
	{
		// Across the middle of the icon: the item as a whole waits.
		PlateSlot->SetVerticalAlignment(VAlign_Center);
		PlateSlot->SetPadding(HoldPlateMargin);
	}
}

void UW_TrainingItem::ApplyShortOfResourcesLook(const ERTSResourceType ShortResource)
{
	using namespace TrainingItemQueueStatusLook;
	M_QueueStatusWidgets.Veil->SetColorAndOpacity(ShortVeilColor);
	M_QueueStatusWidgets.Plate->SetBrushColor(ShortPlateColor);
	M_QueueStatusWidgets.Label->SetColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(ShortLabelOrangeSRGB)));
	M_QueueStatusWidgets.Label->SetText(GetShortResourceLabel(ShortResource));
	if (UOverlaySlot* const PlateSlot = Cast<UOverlaySlot>(M_QueueStatusWidgets.Plate->Slot))
	{
		// Along the top: the queue count in the bottom corner and the clock over the icon stay readable.
		PlateSlot->SetVerticalAlignment(VAlign_Top);
		PlateSlot->SetPadding(ShortPlateMargin);
	}
}

FText UW_TrainingItem::GetShortResourceLabel(const ERTSResourceType ShortResource)
{
	switch (ShortResource)
	{
	case ERTSResourceType::Resource_Radixite:
		return NSLOCTEXT("TrainingItem", "NoRadixite", "NO RADIXITE");
	case ERTSResourceType::Resource_Metal:
		return NSLOCTEXT("TrainingItem", "NoMetal", "NO METAL");
	case ERTSResourceType::Resource_VehicleParts:
		return NSLOCTEXT("TrainingItem", "NoVehicleParts", "NO PARTS");
	case ERTSResourceType::Resource_Fuel:
		return NSLOCTEXT("TrainingItem", "NoFuel", "NO FUEL");
	case ERTSResourceType::Resource_Ammo:
		return NSLOCTEXT("TrainingItem", "NoAmmo", "NO AMMO");
	case ERTSResourceType::Resource_Intel:
		return NSLOCTEXT("TrainingItem", "NoIntel", "NO INTEL");
	case ERTSResourceType::Blueprint_Weapon:
	case ERTSResourceType::Blueprint_Vehicle:
	case ERTSResourceType::Blueprint_Energy:
	case ERTSResourceType::Blueprint_Construction:
		return NSLOCTEXT("TrainingItem", "NoBlueprints", "NO PLANS");
	default:
		// Short words only: a longer label would be shrunk below a readable size on the small tile.
		return NSLOCTEXT("TrainingItem", "NoFunds", "NO FUNDS");
	}
}

void UW_TrainingItem::SetTrainingButtonRenderOpacity(const float NewRenderOpacity)
{
	if (M_TrainingItemButton)
	{
		M_TrainingItemButton->SetRenderOpacity(NewRenderOpacity);
	}
}


void UW_TrainingItem::StartClock(
	const float SecondsLeft,
	const int32 TotalTrainingTime,
	const bool bIsPaused)
{
	if (SecondsLeft < 0.f || TotalTrainingTime <= 0)
	{
		return;
	}

	M_ClockSecondsLeft = SecondsLeft;
	M_ClockTotalTrainingTime = TotalTrainingTime;
	bM_HasActiveClockState = SecondsLeft > 0.f;
	bM_IsClockPaused = bIsPaused;

	ApplyCooldownItemFromCachedState();
}

float UW_TrainingItem::GetClockSecondsLeftShown() const
{
	if (not GetIsValidCoolDownItem() || not M_CoolDownItem->GetWasInitialized(false))
	{
		return 0.f;
	}
	return M_CoolDownItem->GetCooldownRemaining();
}

void UW_TrainingItem::StopClock()
{
	ResetCachedCooldownState();

	if (not GetIsValidCoolDownItem())
	{
		return;
	}

	if (not M_CoolDownItem->GetWasInitialized(false))
	{
		return;
	}

	M_CoolDownItem->PauseClock(false);
	M_CoolDownItem->InstantlyResetCooldown();
}

void UW_TrainingItem::SetClockPaused(const bool bPause)
{
	bM_IsClockPaused = bPause;

	if (not bM_HasActiveClockState)
	{
		return;
	}

	if (not GetIsValidCoolDownItem())
	{
		return;
	}

	if (not M_CoolDownItem->GetWasInitialized(false))
	{
		return;
	}

	M_CoolDownItem->PauseClock(bPause);
}

void UW_TrainingItem::OnClickedTrainingItem(const bool bIsLeftClick)
{
	if (not GetIsValidTrainingUIManager())
	{
		return;
	}

	M_TrainingUIManager->OnTrainingItemClicked(M_TrainingItemState, M_Index, bIsLeftClick);
}

void UW_TrainingItem::OnHoverTrainingItem(const bool bIsHovering)
{
	if (not GetIsValidTrainingUIManager())
	{
		return;
	}

	M_TrainingUIManager->OnTrainingItemHovered(M_TrainingItemState, bIsHovering);
}

void UW_TrainingItem::OnObtainedSlateBrushFromTrainingTable(USlateBrushAsset* SlateBrushAsset)
{
	// Note; no error report as not all training items have brushes set.
	if (not IsValid(SlateBrushAsset))
	{
		ResetCooldownItemForMissingBrush();
		return;
	}

	UTexture2D* const IconTexture = GetIconTextureFromSlateBrushAsset(SlateBrushAsset);

	if (not IsValid(IconTexture))
	{
		ResetCooldownItemForMissingBrush();
		return;
	}

	M_CooldownIconTexture = IconTexture;
	ApplyCooldownItemFromCachedState();
}

void UW_TrainingItem::ResetCachedCooldownState()
{
	M_ClockSecondsLeft = 0.f;
	M_ClockTotalTrainingTime = 0;
	bM_HasActiveClockState = false;
	bM_IsClockPaused = false;
}

void UW_TrainingItem::ResetCooldownItemForMissingBrush()
{
	M_CooldownIconTexture = nullptr;
	ResetCachedCooldownState();

	if (not GetIsValidCoolDownItem())
	{
		return;
	}

	M_CoolDownItem->ClearCooldownMaterial();
}

void UW_TrainingItem::ApplyCooldownItemFromCachedState()
{
	if (not GetIsValidCoolDownItem())
	{
		return;
	}

	if (not IsValid(M_CooldownIconTexture))
	{
		return;
	}

	const int32 CooldownDurationSeconds = bM_HasActiveClockState
		                                      ? M_ClockTotalTrainingTime
		                                      : M_TrainingItemState.TotalTrainingTime;

	if (CooldownDurationSeconds <= 0)
	{
		M_CoolDownItem->ClearCooldownMaterial();
		return;
	}

	const float SecondsLeft = bM_HasActiveClockState
		                          ? M_ClockSecondsLeft
		                          : 0.0f;

	M_CoolDownItem->Init(
		TWeakObjectPtr<UObject>(this),
		M_CooldownIconTexture.Get(),
		static_cast<float>(CooldownDurationSeconds),
		false,
		bM_HasActiveClockState && bM_IsClockPaused,
		SecondsLeft);
}

UTexture2D* UW_TrainingItem::GetIconTextureFromSlateBrushAsset(USlateBrushAsset* SlateBrushAsset) const
{
	if (not IsValid(SlateBrushAsset))
	{
		return nullptr;
	}

	UObject* const BrushResource = SlateBrushAsset->Brush.GetResourceObject();

	if (not IsValid(BrushResource))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("No valid brush resource on slate brush obtained from data table."));
		return nullptr;
	}

	UTexture2D* const IconTexture = Cast<UTexture2D>(BrushResource);

	if (not IsValid(IconTexture))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Could not cast slate brush resource to UTexture2D in Training item."));
		return nullptr;
	}

	return IconTexture;
}

bool UW_TrainingItem::GetIsValidTrainingUIManager() const
{
	if (IsValid(M_TrainingUIManager))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_TrainingUIManager",
		"GetIsValidTrainingUIManager",
		this
	);

	return false;
}

bool UW_TrainingItem::GetIsValidCoolDownItem() const
{
	if (IsValid(M_CoolDownItem))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_CoolDownItem",
		"GetIsValidCoolDownItem",
		this
	);

	return false;
}

int32 UW_TrainingItem::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
                                   FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
                                   bool bParentEnabled) const
{
	const int32 MaxLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId,
	                                          InWidgetStyle, bParentEnabled);
	UTutorialHighlightSubsystem::TrackPulse(this, [this]() { return GetIsTutorialHighlighted(); });
	if (not GetIsTutorialHighlighted())
	{
		return MaxLayer;
	}
	return UTutorialHighlightSubsystem::PaintGoldPulse(M_TrainingItemButton->GetPaintSpaceGeometry(), OutDrawElements, MaxLayer);
}

bool UW_TrainingItem::GetIsTutorialHighlighted() const
{
	return M_TrainingItemButton
		&& UTutorialHighlightSubsystem::GetIsTrainingOptionHighlighted(this, M_TrainingItemState.ItemID);
}
