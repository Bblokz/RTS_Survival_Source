// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_FactoryQuickAccessPanel.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "Styling/CoreStyle.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GameUI/TrainingUI/Interface/Trainer.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "W_FactoryQuickAccessButton.h"

namespace FactoryQuickAccessPanelConstants
{
	constexpr float RefreshIntervalSeconds = 0.5f;

	// The art the panel falls back to when the HUD did not set it; the HUD's training menu uses the same
	// instances, so they are always cooked.
	const TCHAR* const SliceFolder = TEXT("/Game/RTS_Survival/Textures/GameUI/Skins/13_Frontstahl_Gunmetal/Slice/Instances/");
	const TCHAR* const PanelPlateName = TEXT("MI9_RTS_T_Sidebar_TrainingPanel_128x128_u_n");
	const TCHAR* const ButtonNormalName = TEXT("MI9_Theme02_T_Btn_SceneItem_n_32x32_f_n");
	const TCHAR* const ButtonHoveredName = TEXT("MI9_Theme02_T_Btn_SceneItem_n_32x32_f_h");
	const TCHAR* const ButtonPressedName = TEXT("MI9_Theme02_T_Btn_SceneItem_p_32x32_f_p");
	// The size the slice instances were made for (their MI9_<name>_<W>x<H> name).
	const FVector2D PanelPlateSliceSize(128.f, 128.f);
	const FVector2D ButtonSliceSize(32.f, 32.f);

	// Small caps label like the mission objective plates: muted cream, wide letter spacing.
	const FLinearColor HeaderColor = FLinearColor::FromSRGBColor(FColor(0x9F, 0xA0, 0x9A));
	const FLinearColor HeaderShadowColor(0.f, 0.f, 0.f, 0.8f);
	const FVector2D HeaderShadowOffset(1.f, 1.f);
	constexpr int32 HeaderFontSize = 9;
	constexpr int32 HeaderLetterSpacing = 220;
	// sRGB #08090A groove that runs from the label to the panel's right edge.
	const FLinearColor GrooveColor(0.0024f, 0.0027f, 0.003f, 1.f);
	constexpr float GrooveHeight = 2.f;
	const FMargin GroovePadding(8.f, 0.f, 0.f, 0.f);
	const FMargin HeaderRowPadding(0.f, 0.f, 0.f, 6.f);

	// Opening slides the panel down from under the minimap panel's rim; closing pulls it back up, faster.
	constexpr float OpenDurationSeconds = 0.3f;
	constexpr float CloseDurationSeconds = 0.16f;
	constexpr float SlideDistance = 70.f;
	// Buttons pop in one after the other once the panel has mostly slid out.
	constexpr float FirstButtonDelaySeconds = 0.12f;
	constexpr float ButtonStaggerSeconds = 0.05f;
}

namespace FactoryQuickAccessPanelEasing
{
	float EaseOutCubic(const float Alpha)
	{
		const float Remaining = 1.f - Alpha;
		return 1.f - Remaining * Remaining * Remaining;
	}
}

void UW_FactoryQuickAccessPanel::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	LoadMissingLookAssets();
	BuildWidgetTree();
	if (not IsDesignTime())
	{
		// Closed until the HUD wants it and the player has a building to show.
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UW_FactoryQuickAccessPanel::NativeConstruct()
{
	Super::NativeConstruct();
	UWorld* const World = GetWorld();
	if (not IsValid(World) || IsDesignTime())
	{
		return;
	}
	// Buildings are expanded, packed up and destroyed without any selection change, so the panel polls like the
	// idle unit buttons do.
	World->GetTimerManager().SetTimer(
		M_RefreshTimerHandle, this, &UW_FactoryQuickAccessPanel::RefreshButtons,
		FactoryQuickAccessPanelConstants::RefreshIntervalSeconds, true);
}

void UW_FactoryQuickAccessPanel::NativeDestruct()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RefreshTimerHandle);
	}
	Super::NativeDestruct();
}

void UW_FactoryQuickAccessPanel::LoadMissingLookAssets()
{
	using namespace FactoryQuickAccessPanelConstants;
	auto LoadSliceIfMissing = [](TObjectPtr<UObject>& Asset, const TCHAR* const AssetName)
	{
		if (IsValid(Asset))
		{
			return;
		}
		const FString AssetPath = FString(SliceFolder) + AssetName + TEXT(".") + AssetName;
		Asset = LoadObject<UObject>(nullptr, *AssetPath);
	};
	LoadSliceIfMissing(M_PanelPlate, PanelPlateName);
	LoadSliceIfMissing(M_ButtonNormal, ButtonNormalName);
	LoadSliceIfMissing(M_ButtonHovered, ButtonHoveredName);
	LoadSliceIfMissing(M_ButtonPressed, ButtonPressedName);
}

void UW_FactoryQuickAccessPanel::BuildWidgetTree()
{
	if (not IsValid(WidgetTree) || IsValid(WidgetTree->RootWidget))
	{
		return;
	}
	USizeBox* const SizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	SizeBox->SetWidthOverride(M_PanelWidth);
	WidgetTree->RootWidget = SizeBox;

	UBorder* const Plate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Plate->SetBrush(MakeSliceBrush(M_PanelPlate, FactoryQuickAccessPanelConstants::PanelPlateSliceSize));
	Plate->SetPadding(M_PanelPadding);
	// The plate takes the clicks between the buttons, so they never fall through to the world.
	Plate->SetVisibility(ESlateVisibility::Visible);
	SizeBox->SetContent(Plate);

	UVerticalBox* const Layout = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Plate->SetContent(Layout);
	BuildHeaderRow(*Layout);

	M_ButtonBox = WidgetTree->ConstructWidget<UWrapBox>(UWrapBox::StaticClass());
	M_ButtonBox->SetInnerSlotPadding(FVector2D(M_ButtonGap, M_ButtonGap));
	Layout->AddChildToVerticalBox(M_ButtonBox);
}

void UW_FactoryQuickAccessPanel::BuildHeaderRow(UVerticalBox& Layout)
{
	using namespace FactoryQuickAccessPanelConstants;
	UHorizontalBox* const HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	HeaderRow->SetVisibility(ESlateVisibility::HitTestInvisible);
	UVerticalBoxSlot* const HeaderRowSlot = Layout.AddChildToVerticalBox(HeaderRow);
	HeaderRowSlot->SetPadding(HeaderRowPadding);

	UTextBlock* const HeaderText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	FSlateFontInfo HeaderFont = FCoreStyle::GetDefaultFontStyle("Bold", HeaderFontSize);
	HeaderFont.LetterSpacing = HeaderLetterSpacing;
	HeaderText->SetFont(HeaderFont);
	HeaderText->SetText(M_HeaderText);
	HeaderText->SetColorAndOpacity(FSlateColor(HeaderColor));
	HeaderText->SetShadowOffset(HeaderShadowOffset);
	HeaderText->SetShadowColorAndOpacity(HeaderShadowColor);
	UHorizontalBoxSlot* const TextSlot = HeaderRow->AddChildToHorizontalBox(HeaderText);
	TextSlot->SetVerticalAlignment(VAlign_Center);

	UImage* const Groove = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	Groove->SetColorAndOpacity(GrooveColor);
	Groove->SetDesiredSizeOverride(FVector2D(1.f, GrooveHeight));
	UHorizontalBoxSlot* const GrooveSlot = HeaderRow->AddChildToHorizontalBox(Groove);
	GrooveSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	GrooveSlot->SetVerticalAlignment(VAlign_Center);
	GrooveSlot->SetPadding(GroovePadding);
}

FSlateBrush UW_FactoryQuickAccessPanel::MakeSliceBrush(UObject* Resource, const FVector2D& SliceSize) const
{
	FSlateBrush Brush;
	Brush.SetResourceObject(Resource);
	Brush.ImageSize = SliceSize;
	// The slice material keeps its corners at 1:1 for any widget size, so it is drawn as an image, not a box.
	Brush.DrawAs = IsValid(Resource) ? ESlateBrushDrawType::Image : ESlateBrushDrawType::NoDrawType;
	return Brush;
}

FButtonStyle UW_FactoryQuickAccessPanel::MakeButtonStyle() const
{
	using namespace FactoryQuickAccessPanelConstants;
	FButtonStyle Style;
	Style.SetNormal(MakeSliceBrush(M_ButtonNormal, ButtonSliceSize));
	Style.SetHovered(MakeSliceBrush(IsValid(M_ButtonHovered) ? M_ButtonHovered : M_ButtonNormal, ButtonSliceSize));
	Style.SetPressed(MakeSliceBrush(IsValid(M_ButtonPressed) ? M_ButtonPressed : M_ButtonNormal, ButtonSliceSize));
	Style.SetDisabled(MakeSliceBrush(M_ButtonNormal, ButtonSliceSize));
	Style.SetNormalPadding(FMargin(0.f));
	Style.SetPressedPadding(FMargin(0.f));
	return Style;
}

void UW_FactoryQuickAccessPanel::InitFactoryQuickAccessPanel(UTrainingMenuManager* TrainingMenuManager)
{
	M_TrainingMenuManager = TrainingMenuManager;
	if (not GetIsValidTrainingMenuManager() || not GetIsValidButtonBox() || not M_Buttons.IsEmpty())
	{
		return;
	}
	UTrainingLayoutSubsystem* const TrainingLayoutSubsystem = UTrainingLayoutSubsystem::Get(this);
	if (not IsValid(TrainingLayoutSubsystem))
	{
		RTSFunctionLibrary::ReportError("No training layout subsystem to find the quick access buildings."
			"\n See UW_FactoryQuickAccessPanel::InitFactoryQuickAccessPanel.");
		return;
	}
	const FButtonStyle ButtonStyle = MakeButtonStyle();
	for (const FTrainingQuickNavEntry& QuickNavEntry : TrainingLayoutSubsystem->GetQuickNavEntries())
	{
		if (QuickNavEntry.Building == ENomadicSubtype::Nomadic_None)
		{
			continue;
		}
		UW_FactoryQuickAccessButton* const Button = CreateWidget<UW_FactoryQuickAccessButton>(
			this, UW_FactoryQuickAccessButton::StaticClass());
		if (not IsValid(Button))
		{
			continue;
		}
		FSlateBrush IconBrush;
		const bool bHasIcon = TrainingLayoutSubsystem->GetQuickNavIconBrush(QuickNavEntry, IconBrush);
		Button->InitFactoryButton(TrainingMenuManager, QuickNavEntry.Building, bHasIcon ? &IconBrush : nullptr,
		                          ButtonStyle, M_ButtonSize);
		M_ButtonBox->AddChildToWrapBox(Button);
		M_Buttons.Add(Button);
	}
	RefreshButtonStates();
}

void UW_FactoryQuickAccessPanel::SetIsWanted(const bool bIsWanted, const bool bAnimate)
{
	const bool bWasWanted = M_OpenState.bIsWanted;
	M_OpenState.bIsWanted = bIsWanted;
	if (bIsWanted && not bWasWanted && GetIsValidTrainingMenuManager())
	{
		// The buildings may have changed while the panel was not wanted and the refresh was paused.
		RefreshButtonStates();
	}
	UpdateOpenState(bAnimate);
}

void UW_FactoryQuickAccessPanel::RefreshButtons()
{
	// Nothing to keep up to date while the training menu or a description has the panel's place.
	if (not M_OpenState.bIsWanted || not GetIsValidTrainingMenuManager())
	{
		return;
	}
	RefreshButtonStates();
	UpdateOpenState(true);
}

void UW_FactoryQuickAccessPanel::RefreshButtonStates()
{
	bool bHasAvailableBuilding = false;
	for (UW_FactoryQuickAccessButton* const Button : M_Buttons)
	{
		if (not IsValid(Button))
		{
			continue;
		}
		const bool bWasJustExpanded = RefreshButton(*Button);
		bHasAvailableBuilding = bHasAvailableBuilding || Button->GetIsAvailable();
		// Only an open panel greets a new building; a panel that is about to open pops all its buttons anyway.
		if (bWasJustExpanded && M_OpenState.bIsOpen)
		{
			constexpr float NoDelay = 0.f;
			constexpr bool bFlash = true;
			Button->PlayAppearAnimation(NoDelay, bFlash);
		}
	}
	M_OpenState.bHasAvailableBuilding = bHasAvailableBuilding;
}

bool UW_FactoryQuickAccessPanel::RefreshButton(UW_FactoryQuickAccessButton& Button) const
{
	const bool bWasAvailable = Button.GetIsAvailable();
	TArray<AActor*> Buildings;
	M_TrainingMenuManager->GetTrainingBuildingsOfPlayer(Button.GetBuilding(), Buildings);
	bool bIsTraining = false;
	float FurthestTrainingProgress = 0.f;
	for (AActor* const Building : Buildings)
	{
		// GetTrainingBuildingsOfPlayer only returns trainers with a valid trainer component.
		const UTrainerComponent* const TrainerComponent = Cast<ITrainer>(Building)->GetTrainerComponent();
		float TrainingProgress = 0.f;
		if (TrainerComponent->GetActiveTrainingProgress(TrainingProgress))
		{
			bIsTraining = true;
			FurthestTrainingProgress = FMath::Max(FurthestTrainingProgress, TrainingProgress);
		}
	}
	Button.UpdateBuildingState(Buildings.Num(), bIsTraining, FurthestTrainingProgress);
	return not bWasAvailable && Button.GetIsAvailable();
}

void UW_FactoryQuickAccessPanel::UpdateOpenState(const bool bAnimate)
{
	const bool bShouldBeOpen = M_OpenState.bIsWanted && M_OpenState.bHasAvailableBuilding;
	if (bShouldBeOpen)
	{
		Open(bAnimate);
		return;
	}
	Close(bAnimate);
}

void UW_FactoryQuickAccessPanel::Open(const bool bAnimate)
{
	if (M_OpenState.bIsOpen)
	{
		return;
	}
	M_OpenState.bIsOpen = true;
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	if (not bAnimate)
	{
		M_OpenState.OpenAlpha = 1.f;
		ApplyOpenAlpha();
		return;
	}
	// A panel that was still closing slides out again from where it is.
	if (M_OpenState.OpenAlpha <= 0.f)
	{
		PlayButtonsAppearAnimation();
	}
	ApplyOpenAlpha();
}

void UW_FactoryQuickAccessPanel::Close(const bool bAnimate)
{
	const bool bIsFullyClosed = not M_OpenState.bIsOpen && M_OpenState.OpenAlpha <= 0.f;
	if (bIsFullyClosed)
	{
		return;
	}
	M_OpenState.bIsOpen = false;
	// A panel that never got to slide out has nothing to slide back.
	if (not bAnimate || M_OpenState.OpenAlpha <= 0.f)
	{
		M_OpenState.OpenAlpha = 0.f;
		ApplyOpenAlpha();
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	// No clicks on a panel that is going away.
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UW_FactoryQuickAccessPanel::PlayButtonsAppearAnimation()
{
	using namespace FactoryQuickAccessPanelConstants;
	int32 ShownButtonIndex = 0;
	for (UW_FactoryQuickAccessButton* const Button : M_Buttons)
	{
		if (not IsValid(Button) || not Button->GetIsAvailable())
		{
			continue;
		}
		const float Delay = FirstButtonDelaySeconds + ShownButtonIndex * ButtonStaggerSeconds;
		constexpr bool bFlash = false;
		Button->PlayAppearAnimation(Delay, bFlash);
		++ShownButtonIndex;
	}
}

void UW_FactoryQuickAccessPanel::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	using namespace FactoryQuickAccessPanelConstants;
	const float TargetAlpha = M_OpenState.bIsOpen ? 1.f : 0.f;
	if (M_OpenState.OpenAlpha == TargetAlpha)
	{
		return;
	}
	const float Duration = M_OpenState.bIsOpen ? OpenDurationSeconds : CloseDurationSeconds;
	const float Step = InDeltaTime / Duration;
	M_OpenState.OpenAlpha = M_OpenState.bIsOpen
		                        ? FMath::Min(M_OpenState.OpenAlpha + Step, 1.f)
		                        : FMath::Max(M_OpenState.OpenAlpha - Step, 0.f);
	ApplyOpenAlpha();
	if (not M_OpenState.bIsOpen && M_OpenState.OpenAlpha <= 0.f)
	{
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UW_FactoryQuickAccessPanel::ApplyOpenAlpha()
{
	if (M_OpenState.OpenAlpha >= 1.f)
	{
		if (not M_OpenState.bHasIdleTransform)
		{
			// Whole pixels at rest: no translation left on the open panel (Docs/UI/Skins/ShippingReadyUI.md).
			SetRenderTransform(FWidgetTransform());
			SetRenderOpacity(1.f);
			M_OpenState.bHasIdleTransform = true;
		}
		return;
	}
	const float EasedAlpha = FactoryQuickAccessPanelEasing::EaseOutCubic(M_OpenState.OpenAlpha);
	FWidgetTransform Transform;
	Transform.Translation = FVector2D(0.f, -(1.f - EasedAlpha) * FactoryQuickAccessPanelConstants::SlideDistance);
	SetRenderTransform(Transform);
	SetRenderOpacity(EasedAlpha);
	M_OpenState.bHasIdleTransform = false;
}

bool UW_FactoryQuickAccessPanel::GetIsValidTrainingMenuManager() const
{
	if (M_TrainingMenuManager.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_TrainingMenuManager",
		"GetIsValidTrainingMenuManager",
		this
	);

	return false;
}

bool UW_FactoryQuickAccessPanel::GetIsValidButtonBox() const
{
	if (IsValid(M_ButtonBox))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_ButtonBox",
		"GetIsValidButtonBox",
		this
	);

	return false;
}
