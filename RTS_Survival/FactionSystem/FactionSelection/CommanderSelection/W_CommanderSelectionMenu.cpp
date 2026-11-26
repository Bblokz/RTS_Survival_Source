// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_CommanderSelectionMenu.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/AssetManager.h"
#include "Engine/DataTable.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "RTS_Survival/FactionSystem/FactionSelection/FactionPlayerController.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/UnitVariantSelectionWidgetHelpers.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/GlobalAbilitySetDataAsset.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "W_CommanderAbilityRow.h"
#include "W_CommanderSelectionEntry.h"

// 1920x1080 reference; the rects follow the worn steel mockup the owner picked (A2, 2026-11-26,
// Saved/CommanderUIDesigns/build_commander_a2.py), whose art FCommanderSelectionLook draws at these sizes.
namespace CommanderSelectionLayout
{
	constexpr float ScreenMargin = 40.f;
	constexpr float EdgeShadeWidth = 640.f;
	constexpr float HeaderTop = 25.f;
	const FVector2D HeaderSize(500.f, 76.f);
	const FMargin HeaderPadding(40.f, 4.f, 40.f, 8.f);
	constexpr float PanelTop = 120.f;
	const FVector2D CommanderPanelSize(392.f, 848.f);
	const FVector2D KitPanelSize(480.f, 848.f);
	// The panel art has its engraved header rule at 60 and the recessed list well from 74 to 824.
	constexpr float PanelHeaderHeight = 60.f;
	const FMargin PanelTitlePadding(30.f, 26.f, 0.f, 0.f);
	const FMargin PanelHintPadding(0.f, 33.f, 30.f, 0.f);
	// Rows sit 8 units inside the recessed well (24 in from the panel sides, 74 down).
	const FMargin CommanderListPadding(32.f, 82.f, 32.f, 24.f);
	const FMargin AbilityColumnPadding(32.f, 82.f, 26.f, 24.f);
	// Twelve 55 unit entries with this spacing (726 units) fit the 742 unit list without a scroll bar.
	constexpr float EntrySpacing = 6.f;
	constexpr float AbilityRowSpacing = 6.f;
	constexpr float ScrollBarThickness = 6.f;
	// The centre column sits between the two side columns: (432 + 1400) / 2 is 44 left of the screen centre.
	constexpr float CentreColumnOffsetX = -44.f;
	const FVector2D PortraitSize(432.f, 540.f);
	// The steel frame art reaches 18 units past the portrait on every side.
	constexpr float PortraitFrameReach = 18.f;
	constexpr float DescriptionTop = PanelTop + 540.f + 16.f;
	// Header, side panels, portrait and description hang from the vertical centre (at 1080 high exactly where their
	// top offsets put them), so a taller screen shares its extra height above and below them; the buttons keep to the
	// bottom corners.
	constexpr float ColumnAnchorY = 0.5f;
	constexpr float DescriptionWidth = 620.f;
	const FVector2D NamePlateSize(500.f, 60.f);
	const FMargin NamePlatePadding(40.f, 0.f, 40.f, 4.f);
	constexpr float DescriptionWellWidth = 580.f;
	constexpr float NameToDescriptionGap = 6.f;
	const FMargin DescriptionWellPadding(22.f, 10.f, 22.f, 12.f);
	const FVector2D BackButtonSize(240.f, 52.f);
	const FVector2D ConfirmButtonSize(280.f, 52.f);
	constexpr int32 TitleFontSize = 28;
	constexpr int32 TitleLetterSpacing = 300;
	constexpr int32 PanelTitleFontSize = 18;
	constexpr int32 PanelTitleLetterSpacing = 200;
	constexpr int32 PanelHintFontSize = 10;
	constexpr int32 PanelHintLetterSpacing = 150;
	constexpr int32 CommanderNameFontSize = 26;
	constexpr int32 CommanderNameLetterSpacing = 200;
	constexpr int32 CommanderDescriptionFontSize = 16;
	constexpr int32 PortraitPendingFontSize = 18;

	/** Canvas offset from the centre line of a column widget whose top sits at TopAt1080 on a 1080 high screen. */
	float GetColumnOffsetY(const float TopAt1080)
	{
		return TopAt1080 - MenuDesignFrameLayout::DesignSize.Y * ColumnAnchorY;
	}
}

void UW_CommanderSelectionMenu::NativeOnInitialized()
{
	// Keyboard focus stays on the screen itself (its buttons never take it), for the arrow key navigation.
	SetIsFocusable(true);
	Super::NativeOnInitialized();
	BuildLook();
	BuildWidgetTree();
	ApplyStyle();
}

void UW_CommanderSelectionMenu::BuildLook()
{
	TArray<FString> MissingTextures;
	M_Look.Build(MissingTextures);
	if (not MissingTextures.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"The commander selection is missing art (import it with Source/Tools/CommanderSelectionUI/"
			"run_import_commander_ui_art.ps1); those parts draw as dark plates:\n"
			+ FString::Join(MissingTextures, TEXT("\n")) + "\nAt function: UW_CommanderSelectionMenu::BuildLook");
	}
}

void UW_CommanderSelectionMenu::NativeDestruct()
{
	if (M_PortraitLoadHandle.IsValid())
	{
		M_PortraitLoadHandle->CancelHandle();
		M_PortraitLoadHandle.Reset();
	}
	Super::NativeDestruct();
}

void UW_CommanderSelectionMenu::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	M_DesignFrame.UpdateFrame(MyGeometry);
}

void UW_CommanderSelectionMenu::BuildWidgetTree()
{
	if (not IsValid(WidgetTree) || IsValid(WidgetTree->RootWidget))
	{
		return;
	}
	UCanvasPanel* const ScreenCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
	WidgetTree->RootWidget = ScreenCanvas;
	UCanvasPanel* const RootCanvas = M_DesignFrame.BuildFrame(*WidgetTree, *ScreenCanvas);
	if (not IsValid(RootCanvas))
	{
		return;
	}
	BuildEdgeShades(RootCanvas);
	BuildHeader(RootCanvas);
	BuildCommanderPanel(RootCanvas);
	BuildKitPanel(RootCanvas);
	BuildPortrait(RootCanvas);
	BuildDescription(RootCanvas);
	BuildButtons(RootCanvas);
}

void UW_CommanderSelectionMenu::BuildEdgeShades(UCanvasPanel* RootCanvas)
{
	using namespace CommanderSelectionLayout;
	M_EdgeShadeLeft = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	M_EdgeShadeLeft->SetVisibility(ESlateVisibility::HitTestInvisible);
	UCanvasPanelSlot* const LeftSlot = RootCanvas->AddChildToCanvas(M_EdgeShadeLeft);
	LeftSlot->SetAnchors(FAnchors(0.f, 0.f, 0.f, 1.f));
	LeftSlot->SetOffsets(FMargin(0.f, 0.f, EdgeShadeWidth, 0.f));

	M_EdgeShadeRight = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	M_EdgeShadeRight->SetVisibility(ESlateVisibility::HitTestInvisible);
	UCanvasPanelSlot* const RightSlot = RootCanvas->AddChildToCanvas(M_EdgeShadeRight);
	RightSlot->SetAnchors(FAnchors(1.f, 0.f, 1.f, 1.f));
	RightSlot->SetOffsets(FMargin(-EdgeShadeWidth, 0.f, EdgeShadeWidth, 0.f));
}

void UW_CommanderSelectionMenu::BuildHeader(UCanvasPanel* RootCanvas)
{
	using namespace CommanderSelectionLayout;
	M_HeaderPlate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	M_HeaderPlate->SetPadding(HeaderPadding);
	M_HeaderPlate->SetHorizontalAlignment(HAlign_Center);
	M_HeaderPlate->SetVerticalAlignment(VAlign_Center);
	UCanvasPanelSlot* const HeaderSlot = RootCanvas->AddChildToCanvas(M_HeaderPlate);
	HeaderSlot->SetAnchors(FAnchors(0.5f, ColumnAnchorY));
	HeaderSlot->SetAlignment(FVector2D(0.5f, 0.f));
	HeaderSlot->SetPosition(FVector2D(0.f, GetColumnOffsetY(HeaderTop)));
	HeaderSlot->SetSize(HeaderSize);

	M_TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	M_TitleText->SetText(NSLOCTEXT("CommanderSelection", "Title", "COMMANDER"));
	M_HeaderPlate->SetContent(M_TitleText);
}

UOverlay* UW_CommanderSelectionMenu::BuildSidePanel(UCanvasPanel* RootCanvas, const FVector2D& PanelSize,
                                                    UCanvasPanelSlot*& OutPanelSlot,
                                                    TObjectPtr<UTextBlock>& OutTitleText,
                                                    TObjectPtr<UBorder>& OutPanelPlate)
{
	using namespace CommanderSelectionLayout;
	USizeBox* const PanelBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	PanelBox->SetWidthOverride(PanelSize.X);
	PanelBox->SetHeightOverride(PanelSize.Y);
	OutPanelSlot = RootCanvas->AddChildToCanvas(PanelBox);
	OutPanelSlot->SetAutoSize(true);

	OutPanelPlate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	OutPanelPlate->SetPadding(FMargin(0.f));
	PanelBox->SetContent(OutPanelPlate);
	UOverlay* const PanelOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	OutPanelPlate->SetContent(PanelOverlay);

	USizeBox* const HeaderStrip = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	HeaderStrip->SetHeightOverride(PanelHeaderHeight);
	UOverlaySlot* const StripSlot = PanelOverlay->AddChildToOverlay(HeaderStrip);
	StripSlot->SetHorizontalAlignment(HAlign_Fill);
	StripSlot->SetVerticalAlignment(VAlign_Top);
	UHorizontalBox* const HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	HeaderStrip->SetContent(HeaderRow);

	OutTitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	UHorizontalBoxSlot* const TitleSlot = HeaderRow->AddChildToHorizontalBox(OutTitleText);
	TitleSlot->SetVerticalAlignment(VAlign_Top);
	TitleSlot->SetPadding(PanelTitlePadding);
	TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	return PanelOverlay;
}

void UW_CommanderSelectionMenu::BuildCommanderPanel(UCanvasPanel* RootCanvas)
{
	using namespace CommanderSelectionLayout;
	UCanvasPanelSlot* PanelSlot = nullptr;
	UOverlay* const PanelOverlay = BuildSidePanel(RootCanvas, CommanderPanelSize, PanelSlot, M_CommanderPanelTitle,
	                                              M_CommanderPanel);
	PanelSlot->SetAnchors(FAnchors(0.f, ColumnAnchorY));
	PanelSlot->SetPosition(FVector2D(ScreenMargin, GetColumnOffsetY(PanelTop)));
	M_CommanderPanelTitle->SetText(NSLOCTEXT("CommanderSelection", "CommandersTitle", "COMMANDERS"));

	M_CommanderList = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
	UOverlaySlot* const ListSlot = PanelOverlay->AddChildToOverlay(M_CommanderList);
	ListSlot->SetHorizontalAlignment(HAlign_Fill);
	ListSlot->SetVerticalAlignment(VAlign_Fill);
	ListSlot->SetPadding(CommanderListPadding);
}

void UW_CommanderSelectionMenu::BuildKitPanel(UCanvasPanel* RootCanvas)
{
	using namespace CommanderSelectionLayout;
	UCanvasPanelSlot* PanelSlot = nullptr;
	UOverlay* const PanelOverlay = BuildSidePanel(RootCanvas, KitPanelSize, PanelSlot, M_KitPanelTitle, M_KitPanel);
	PanelSlot->SetAnchors(FAnchors(1.f, ColumnAnchorY));
	PanelSlot->SetAlignment(FVector2D(1.f, 0.f));
	PanelSlot->SetPosition(FVector2D(-ScreenMargin, GetColumnOffsetY(PanelTop)));
	M_KitPanelTitle->SetText(NSLOCTEXT("CommanderSelection", "KitTitle", "GLOBAL ABILITIES"));
	if (UHorizontalBox* const HeaderRow = Cast<UHorizontalBox>(M_KitPanelTitle->GetParent()))
	{
		M_KitPanelHint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		M_KitPanelHint->SetText(NSLOCTEXT("CommanderSelection", "KitHint", "CLICK TO PREVIEW"));
		UHorizontalBoxSlot* const HintSlot = HeaderRow->AddChildToHorizontalBox(M_KitPanelHint);
		HintSlot->SetVerticalAlignment(VAlign_Top);
		HintSlot->SetPadding(PanelHintPadding);
	}

	// Its scroll bar only shows once long descriptions need more than the panel's height.
	M_AbilityScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
	UOverlaySlot* const ScrollSlot = PanelOverlay->AddChildToOverlay(M_AbilityScrollBox);
	ScrollSlot->SetHorizontalAlignment(HAlign_Fill);
	ScrollSlot->SetVerticalAlignment(VAlign_Fill);
	ScrollSlot->SetPadding(AbilityColumnPadding);
	M_AbilityColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	M_AbilityScrollBox->AddChild(M_AbilityColumn);
}

void UW_CommanderSelectionMenu::BuildPortrait(UCanvasPanel* RootCanvas)
{
	using namespace CommanderSelectionLayout;
	// The box holds the frame art, which reaches PortraitFrameReach past the portrait on every side.
	USizeBox* const PortraitBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	PortraitBox->SetWidthOverride(PortraitSize.X + 2.f * PortraitFrameReach);
	PortraitBox->SetHeightOverride(PortraitSize.Y + 2.f * PortraitFrameReach);
	PortraitBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	UCanvasPanelSlot* const PortraitSlot = RootCanvas->AddChildToCanvas(PortraitBox);
	PortraitSlot->SetAnchors(FAnchors(0.5f, ColumnAnchorY));
	PortraitSlot->SetAlignment(FVector2D(0.5f, 0.f));
	PortraitSlot->SetPosition(FVector2D(CentreColumnOffsetX, GetColumnOffsetY(PanelTop - PortraitFrameReach)));
	PortraitSlot->SetAutoSize(true);

	UOverlay* const PortraitOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	PortraitBox->SetContent(PortraitOverlay);
	const auto AddLayer = [PortraitOverlay](UWidget* Layer, const float Inset)
	{
		UOverlaySlot* const LayerSlot = PortraitOverlay->AddChildToOverlay(Layer);
		LayerSlot->SetHorizontalAlignment(HAlign_Fill);
		LayerSlot->SetVerticalAlignment(VAlign_Fill);
		LayerSlot->SetPadding(FMargin(Inset));
	};
	M_PortraitImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	M_PortraitImage->SetVisibility(ESlateVisibility::Hidden);
	AddLayer(M_PortraitImage, PortraitFrameReach);
	M_PortraitShade = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	AddLayer(M_PortraitShade, PortraitFrameReach);
	M_PortraitFrame = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	AddLayer(M_PortraitFrame, 0.f);
	M_PortraitPendingText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	M_PortraitPendingText->SetText(NSLOCTEXT("CommanderSelection", "PortraitPending", "PORTRAIT PENDING"));
	UOverlaySlot* const PendingSlot = PortraitOverlay->AddChildToOverlay(M_PortraitPendingText);
	PendingSlot->SetHorizontalAlignment(HAlign_Center);
	PendingSlot->SetVerticalAlignment(VAlign_Center);
}

void UW_CommanderSelectionMenu::BuildDescription(UCanvasPanel* RootCanvas)
{
	using namespace CommanderSelectionLayout;
	USizeBox* const DescriptionBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	DescriptionBox->SetWidthOverride(DescriptionWidth);
	DescriptionBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	UCanvasPanelSlot* const DescriptionSlot = RootCanvas->AddChildToCanvas(DescriptionBox);
	DescriptionSlot->SetAnchors(FAnchors(0.5f, ColumnAnchorY));
	DescriptionSlot->SetAlignment(FVector2D(0.5f, 0.f));
	DescriptionSlot->SetPosition(FVector2D(CentreColumnOffsetX, GetColumnOffsetY(DescriptionTop)));
	DescriptionSlot->SetAutoSize(true);
	UVerticalBox* const DescriptionColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	DescriptionBox->SetContent(DescriptionColumn);

	// Bolted name plate, then the commander's description in a recessed well under it.
	USizeBox* const NameBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	NameBox->SetWidthOverride(NamePlateSize.X);
	NameBox->SetHeightOverride(NamePlateSize.Y);
	DescriptionColumn->AddChildToVerticalBox(NameBox)->SetHorizontalAlignment(HAlign_Center);
	M_NamePlate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	M_NamePlate->SetPadding(NamePlatePadding);
	M_NamePlate->SetHorizontalAlignment(HAlign_Center);
	M_NamePlate->SetVerticalAlignment(VAlign_Center);
	NameBox->SetContent(M_NamePlate);
	M_CommanderNameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	M_CommanderNameText->SetJustification(ETextJustify::Center);
	M_NamePlate->SetContent(M_CommanderNameText);

	USizeBox* const WellBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	WellBox->SetWidthOverride(DescriptionWellWidth);
	UVerticalBoxSlot* const WellSlot = DescriptionColumn->AddChildToVerticalBox(WellBox);
	WellSlot->SetHorizontalAlignment(HAlign_Center);
	WellSlot->SetPadding(FMargin(0.f, NameToDescriptionGap, 0.f, 0.f));
	M_DescriptionPlate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	M_DescriptionPlate->SetPadding(DescriptionWellPadding);
	WellBox->SetContent(M_DescriptionPlate);
	M_CommanderDescriptionText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	M_CommanderDescriptionText->SetAutoWrapText(true);
	M_CommanderDescriptionText->SetJustification(ETextJustify::Center);
	M_DescriptionPlate->SetContent(M_CommanderDescriptionText);
}

void UW_CommanderSelectionMenu::BuildButtons(UCanvasPanel* RootCanvas)
{
	using namespace CommanderSelectionLayout;
	UWidget* const BackBox = UnitVariantSelectionWidgets::BuildTextButton(
		*WidgetTree, M_Style, NSLOCTEXT("CommanderSelection", "Back", "BACK"), M_Look.BackButton, BackButtonSize,
		M_BackButton);
	M_BackButton->OnClicked.AddDynamic(this, &UW_CommanderSelectionMenu::OnBackClicked);
	UCanvasPanelSlot* const BackSlot = RootCanvas->AddChildToCanvas(BackBox);
	BackSlot->SetAnchors(FAnchors(0.f, 1.f));
	BackSlot->SetAlignment(FVector2D(0.f, 1.f));
	BackSlot->SetPosition(FVector2D(ScreenMargin, -ScreenMargin));
	BackSlot->SetAutoSize(true);

	UWidget* const ConfirmBox = UnitVariantSelectionWidgets::BuildTextButton(
		*WidgetTree, M_Style, NSLOCTEXT("CommanderSelection", "Confirm", "CONFIRM"), M_Look.ConfirmButton,
		ConfirmButtonSize, M_ConfirmButton);
	M_ConfirmButton->OnClicked.AddDynamic(this, &UW_CommanderSelectionMenu::OnConfirmClicked);
	UCanvasPanelSlot* const ConfirmSlot = RootCanvas->AddChildToCanvas(ConfirmBox);
	ConfirmSlot->SetAnchors(FAnchors(1.f, 1.f));
	ConfirmSlot->SetAlignment(FVector2D(1.f, 1.f));
	ConfirmSlot->SetPosition(FVector2D(-ScreenMargin, -ScreenMargin));
	ConfirmSlot->SetAutoSize(true);
}

void UW_CommanderSelectionMenu::ApplyStyle()
{
	using namespace CommanderSelectionLayout;
	if (not IsValid(M_HeaderPlate) || not IsValid(M_CommanderPanel) || not IsValid(M_KitPanel)
		|| not IsValid(M_PortraitFrame) || not IsValid(M_NamePlate) || not GetIsValidPortraitImage())
	{
		return;
	}
	M_EdgeShadeLeft->SetBrush(M_Style.EdgeShade);
	FSlateBrush MirroredEdgeShade = M_Style.EdgeShade;
	MirroredEdgeShade.Mirroring = ESlateBrushMirrorType::Horizontal;
	M_EdgeShadeRight->SetBrush(MirroredEdgeShade);
	M_HeaderPlate->SetBrush(M_Look.TitlePlate);
	M_CommanderPanel->SetBrush(M_Look.CommanderPanel);
	M_KitPanel->SetBrush(M_Look.KitPanel);
	M_PortraitFrame->SetBrush(M_Look.PortraitFrame);
	M_PortraitShade->SetBrush(M_Look.PortraitShade);
	M_NamePlate->SetBrush(M_Look.NamePlate);
	M_DescriptionPlate->SetBrush(M_Look.DescriptionWell);
	for (UScrollBox* const ScrollBox : {M_CommanderList.Get(), M_AbilityScrollBox.Get()})
	{
		if (not IsValid(ScrollBox))
		{
			continue;
		}
		ScrollBox->SetWidgetBarStyle(M_Look.ScrollBar);
		ScrollBox->SetScrollbarThickness(FVector2D(ScrollBarThickness, ScrollBarThickness));
	}
	ApplyTextStyle();
}

void UW_CommanderSelectionMenu::ApplyTextStyle()
{
	using namespace CommanderSelectionLayout;
	using namespace UnitVariantSelectionWidgets;
	const FSlateFontInfo PanelTitleFont = MakeFont(M_Style.HeadingFont, PanelTitleFontSize, PanelTitleLetterSpacing);
	const FSlateColor PanelTitleColor(CommanderSelectionColors::PanelTitle);
	ApplyTextOnMetal(M_TitleText, MakeFont(M_Style.HeadingFont, TitleFontSize, TitleLetterSpacing), M_Style.TextColor);
	ApplyTextOnMetal(M_CommanderPanelTitle, PanelTitleFont, PanelTitleColor);
	ApplyTextOnMetal(M_KitPanelTitle, PanelTitleFont, PanelTitleColor);
	if (IsValid(M_KitPanelHint))
	{
		ApplyTextOnMetal(M_KitPanelHint, MakeFont(M_Style.HeadingFont, PanelHintFontSize, PanelHintLetterSpacing),
		                 FSlateColor(CommanderSelectionColors::HintText));
	}
	ApplyTextOnMetal(M_PortraitPendingText, MakeFont(M_Style.HeadingFont, PortraitPendingFontSize,
	                                                 PanelTitleLetterSpacing), M_Style.MutedTextColor);
	ApplyTextOnMetal(M_CommanderNameText, MakeFont(M_Style.HeadingFont, CommanderNameFontSize,
	                                               CommanderNameLetterSpacing), M_Style.TextColor);
	ApplyTextOnMetal(M_CommanderDescriptionText, MakeFont(M_Style.BodyFont, CommanderDescriptionFontSize),
	                 FSlateColor(CommanderSelectionColors::CommanderDescription));
}

void UW_CommanderSelectionMenu::InitCommanderSelection(AFactionPlayerController* FactionPlayerController,
                                                       const ERTSCommander CurrentCommander)
{
	M_FactionPlayerController = FactionPlayerController;
	LoadAbilityData();
	M_Commanders = CommanderSelectionData::BuildCommanderEntries(M_AbilityDataAsset);
	if (M_Commanders.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"The commander selection found no commanders in UCommanderSettings (DefaultGame.ini)."
			"\nAt function: UW_CommanderSelectionMenu::InitCommanderSelection");
	}
	PopulateEntries();
	LoadPortraits();
	if (not SelectCommander(CurrentCommander))
	{
		SelectEntry(0);
	}
}

void UW_CommanderSelectionMenu::LoadAbilityData()
{
	const URTSGlobalAbilitySettings* const GlobalAbilitySettings = GetDefault<URTSGlobalAbilitySettings>();
	if (IsValid(GlobalAbilitySettings))
	{
		M_AbilityDataAsset = GlobalAbilitySettings->GlobalAbilityDataAsset.LoadSynchronous();
	}
	if (not IsValid(M_AbilityDataAsset))
	{
		RTSFunctionLibrary::ReportError(
			"The commander selection could not load the global ability data asset (GlobalAbilitySettings); every "
			"ability shows as a placeholder.\nAt function: UW_CommanderSelectionMenu::LoadAbilityData");
	}
	M_RichTextStyle = M_Style.AbilityRichTextStyle.LoadSynchronous();
}

void UW_CommanderSelectionMenu::PopulateEntries()
{
	using namespace CommanderSelectionLayout;
	if (not IsValid(M_CommanderList))
	{
		return;
	}
	M_CommanderList->ClearChildren();
	M_Entries.Reset();
	for (int32 CommanderIndex = 0; CommanderIndex < M_Commanders.Num(); ++CommanderIndex)
	{
		UW_CommanderSelectionEntry* const Entry = CreateWidget<UW_CommanderSelectionEntry>(
			this, UW_CommanderSelectionEntry::StaticClass());
		if (not IsValid(Entry))
		{
			continue;
		}
		Entry->SetupEntry(this, CommanderIndex, M_Style, M_Look, M_Commanders[CommanderIndex]);
		if (UScrollBoxSlot* const EntrySlot = Cast<UScrollBoxSlot>(M_CommanderList->AddChild(Entry)))
		{
			EntrySlot->SetPadding(FMargin(0.f, 0.f, 0.f, EntrySpacing));
		}
		M_Entries.Add(Entry);
	}
}

void UW_CommanderSelectionMenu::LoadPortraits()
{
	M_LoadedPortraits.Init(nullptr, M_Commanders.Num());
	TArray<FSoftObjectPath> PortraitPaths;
	for (const FCommanderSelectionEntryData& Commander : M_Commanders)
	{
		if (not Commander.Portrait.IsNull())
		{
			PortraitPaths.AddUnique(Commander.Portrait.ToSoftObjectPath());
		}
	}
	if (PortraitPaths.IsEmpty())
	{
		RefreshPortrait();
		return;
	}
	TWeakObjectPtr<UW_CommanderSelectionMenu> WeakThis(this);
	M_PortraitLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		PortraitPaths, FStreamableDelegate::CreateLambda([WeakThis]()
		{
			if (WeakThis.IsValid())
			{
				WeakThis->HandlePortraitsLoaded();
			}
		}));
}

void UW_CommanderSelectionMenu::HandlePortraitsLoaded()
{
	for (int32 CommanderIndex = 0; CommanderIndex < M_Commanders.Num(); ++CommanderIndex)
	{
		UTexture2D* const Portrait = M_Commanders[CommanderIndex].Portrait.Get();
		M_LoadedPortraits[CommanderIndex] = Portrait;
		if (M_Entries.IsValidIndex(CommanderIndex) && IsValid(M_Entries[CommanderIndex]))
		{
			M_Entries[CommanderIndex]->SetPortrait(Portrait);
		}
	}
	M_PortraitLoadHandle.Reset();
	RefreshPortrait();
}

void UW_CommanderSelectionMenu::HandleCommanderEntryClicked(const int32 EntryIndex)
{
	SelectEntry(EntryIndex);
}

bool UW_CommanderSelectionMenu::SelectCommander(const ERTSCommander Commander)
{
	const int32 EntryIndex = M_Commanders.IndexOfByPredicate([Commander](const FCommanderSelectionEntryData& Entry)
	{
		return Entry.Commander == Commander;
	});
	if (EntryIndex == INDEX_NONE)
	{
		return false;
	}
	SelectEntry(EntryIndex);
	return true;
}

ERTSCommander UW_CommanderSelectionMenu::GetSelectedCommander() const
{
	if (not M_Commanders.IsValidIndex(M_SelectedIndex))
	{
		return ERTSCommander::NoCommander;
	}
	return M_Commanders[M_SelectedIndex].Commander;
}

void UW_CommanderSelectionMenu::SelectEntry(const int32 EntryIndex)
{
	if (not M_Commanders.IsValidIndex(EntryIndex))
	{
		return;
	}
	M_SelectedIndex = EntryIndex;
	for (int32 Index = 0; Index < M_Entries.Num(); ++Index)
	{
		if (IsValid(M_Entries[Index]))
		{
			M_Entries[Index]->SetIsSelected(Index == EntryIndex);
		}
	}
	if (M_Entries.IsValidIndex(EntryIndex) && IsValid(M_CommanderList))
	{
		M_CommanderList->ScrollWidgetIntoView(M_Entries[EntryIndex], false);
	}
	const FCommanderSelectionEntryData& Commander = M_Commanders[EntryIndex];
	M_CommanderNameText->SetText(Commander.Title.ToUpper());
	M_CommanderDescriptionText->SetText(Commander.Description);
	RefreshPortrait();
	RebuildAbilityRows();
}

void UW_CommanderSelectionMenu::RefreshPortrait()
{
	if (not GetIsValidPortraitImage() || not M_LoadedPortraits.IsValidIndex(M_SelectedIndex))
	{
		return;
	}
	UTexture2D* const Portrait = M_LoadedPortraits[M_SelectedIndex];
	const bool bHasPortrait = IsValid(Portrait);
	if (bHasPortrait)
	{
		M_PortraitImage->SetBrushFromTexture(Portrait);
	}
	// An empty brush would draw Slate's default white box.
	M_PortraitImage->SetVisibility(bHasPortrait ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	// While the async load runs the frame stays empty instead of flashing the pending label.
	const bool bIsStillLoading = M_PortraitLoadHandle.IsValid() && M_PortraitLoadHandle->IsLoadingInProgress();
	M_PortraitPendingText->SetVisibility(bHasPortrait || bIsStillLoading
		                                     ? ESlateVisibility::Collapsed
		                                     : ESlateVisibility::HitTestInvisible);
}

void UW_CommanderSelectionMenu::RebuildAbilityRows()
{
	using namespace CommanderSelectionLayout;
	if (not GetIsValidAbilityColumn() || not M_Commanders.IsValidIndex(M_SelectedIndex))
	{
		return;
	}
	M_AbilityColumn->ClearChildren();
	const TArray<FCommanderSelectionAbilitySlot>& AbilitySlots = M_Commanders[M_SelectedIndex].AbilitySlots;
	for (int32 SlotIndex = 0; SlotIndex < AbilitySlots.Num(); ++SlotIndex)
	{
		UW_CommanderAbilityRow* const AbilityRow = CreateWidget<UW_CommanderAbilityRow>(
			this, UW_CommanderAbilityRow::StaticClass());
		if (not IsValid(AbilityRow))
		{
			continue;
		}
		AbilityRow->SetupRow(this, SlotIndex, M_Style, M_Look, M_RichTextStyle, AbilitySlots[SlotIndex]);
		const float BottomSpacing = SlotIndex + 1 < AbilitySlots.Num() ? AbilityRowSpacing : 0.f;
		M_AbilityColumn->AddChildToVerticalBox(AbilityRow)->SetPadding(FMargin(0.f, 0.f, 0.f, BottomSpacing));
	}
}

UW_CommanderAbilityRow* UW_CommanderSelectionMenu::GetAbilityRow(const int32 SlotIndex) const
{
	if (not IsValid(M_AbilityColumn) || SlotIndex < 0 || SlotIndex >= M_AbilityColumn->GetChildrenCount())
	{
		return nullptr;
	}
	return Cast<UW_CommanderAbilityRow>(M_AbilityColumn->GetChildAt(SlotIndex));
}

void UW_CommanderSelectionMenu::HandleAbilityRowClicked(const int32 SlotIndex)
{
	(void)PreviewAbilitySlot(SlotIndex);
}

bool UW_CommanderSelectionMenu::PreviewAbilitySlot(const int32 SlotIndex)
{
	if (not M_Commanders.IsValidIndex(M_SelectedIndex))
	{
		return false;
	}
	const TArray<FCommanderSelectionAbilitySlot>& AbilitySlots = M_Commanders[M_SelectedIndex].AbilitySlots;
	if (not AbilitySlots.IsValidIndex(SlotIndex) || not AbilitySlots[SlotIndex].bHasTemplate
		|| not GetIsValidFactionPlayerController())
	{
		return false;
	}
	return M_FactionPlayerController->HandleAbilityPreviewRequested(AbilitySlots[SlotIndex]);
}

FReply UW_CommanderSelectionMenu::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (HandleNavigationKey(InKeyEvent.GetKey()))
	{
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

bool UW_CommanderSelectionMenu::HandleNavigationKey(const FKey& Key)
{
	const auto IsAnyOf = [&Key](const std::initializer_list<FKey> Keys)
	{
		for (const FKey& Candidate : Keys)
		{
			if (Candidate == Key)
			{
				return true;
			}
		}
		return false;
	};
	if (IsAnyOf({EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up}))
	{
		SelectAdjacentEntry(-1);
		return true;
	}
	if (IsAnyOf({EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down}))
	{
		SelectAdjacentEntry(1);
		return true;
	}
	if (IsAnyOf({EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_Special_Right}))
	{
		OnConfirmClicked();
		return true;
	}
	if (IsAnyOf({EKeys::Escape, EKeys::Gamepad_FaceButton_Right}))
	{
		OnBackClicked();
		return true;
	}
	return false;
}

void UW_CommanderSelectionMenu::SelectAdjacentEntry(const int32 Step)
{
	if (M_Commanders.IsEmpty())
	{
		return;
	}
	const int32 CurrentIndex = M_Commanders.IsValidIndex(M_SelectedIndex) ? M_SelectedIndex : 0;
	SelectEntry(FMath::Clamp(CurrentIndex + Step, 0, M_Commanders.Num() - 1));
}

void UW_CommanderSelectionMenu::ConfirmSelection()
{
	OnConfirmClicked();
}

void UW_CommanderSelectionMenu::OnConfirmClicked()
{
	const ERTSCommander SelectedCommander = GetSelectedCommander();
	if (SelectedCommander == ERTSCommander::NoCommander || not GetIsValidFactionPlayerController())
	{
		return;
	}
	M_FactionPlayerController->HandleCommanderSelectionConfirmed(SelectedCommander);
}

void UW_CommanderSelectionMenu::OnBackClicked()
{
	if (not GetIsValidFactionPlayerController())
	{
		return;
	}
	M_FactionPlayerController->HandleCommanderSelectionBack();
}

bool UW_CommanderSelectionMenu::GetIsValidFactionPlayerController() const
{
	if (M_FactionPlayerController.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_FactionPlayerController",
	                                                             "GetIsValidFactionPlayerController", this);
	return false;
}

bool UW_CommanderSelectionMenu::GetIsValidAbilityColumn() const
{
	if (IsValid(M_AbilityColumn))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_AbilityColumn", "GetIsValidAbilityColumn",
	                                                             this);
	return false;
}

bool UW_CommanderSelectionMenu::GetIsValidPortraitImage() const
{
	if (IsValid(M_PortraitImage))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_PortraitImage", "GetIsValidPortraitImage",
	                                                             this);
	return false;
}
