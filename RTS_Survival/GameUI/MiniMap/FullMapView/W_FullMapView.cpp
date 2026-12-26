// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#include "W_FullMapView.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/DamageType.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/GlassButtons/W_GlassIconButton.h"
#include "RTS_Survival/GameUI/MiniMap/W_MiniMap.h"
#include "RTS_Survival/GameUI/MiniMap/FullMapView/TacticalMapMissionWidgetSubsystem.h"
#include "RTS_Survival/GameUI/MiniMap/FullMapView/W_TacticalMapMissionCard.h"
#include "RTS_Survival/GameUI/MiniMap/MapObjectFilters/RTSMapObjectFilterSettings.h"
#include "RTS_Survival/GameUI/MiniMap/MapObjectFilters/RTSMapObjectFilterSubsystem.h"
#include "RTS_Survival/GameUI/MiniMap/MapObjectFilters/W_MapObjectFilterToggle.h"
#include "RTS_Survival/Missions/MissionWidgets/W_Mission.h"
#include "RTS_Survival/Missions/MissionWidgets/MissionWidgetManager/W_MissionWidgetManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace FullMapViewConstants
{
	const FLinearColor BackdropColor(0.004f, 0.005f, 0.006f, 0.84f);

	// Band of the frame plate around the map; the grid labels sit in it. Matches the Custom_MapFrame slice margin
	// (80 texels at 2 texels per unit), so the map covers the plate exactly up to its raised lip.
	constexpr float FramePaddingUnits = 40.0f;
	// The map must leave room for the title above and the hint below the frame.
	constexpr float MaxScreenWidthShare = 0.9f;

	constexpr float CloseButtonSize = 46.0f;
	// The close button sits on the frame's top right corner, half over the rim.
	constexpr float CloseButtonOverhang = 14.0f;

	// The large map has far more pixels than the minimap: more, finer scratch cells keep the same look.
	constexpr float LargeMapScratchDensityScale = 2.5f;

	constexpr int32 GridCells = 8;
	constexpr float GridTickLength = 7.0f;
	constexpr float GridTickThickness = 1.0f;
	const FLinearColor GridLabelColor(0.62f, 0.9f, 1.0f, 0.92f);
	const FLinearColor GridTickColor(0.0f, 0.9f, 1.0f, 0.55f);
	constexpr int32 GridLabelFontSize = 12;

	constexpr int32 TitleFontSize = 22;
	constexpr int32 TitleLetterSpacing = 320;
	constexpr float TitleGapAboveFrame = 26.0f;
	const FLinearColor TitleColor(0.86f, 0.93f, 0.96f, 1.0f);

	constexpr int32 HintFontSize = 11;
	constexpr float HintGapBelowFrame = 18.0f;
	const FLinearColor HintColor(0.55f, 0.62f, 0.66f, 0.9f);

	constexpr int32 TextOutlineSize = 1;

	// Filter panel left of the frame; the frame shrinks on narrow screens so the panel always fits beside it.
	constexpr float FilterPanelWidth = 300.0f;
	constexpr float FilterPanelGap = 28.0f;
	constexpr float FilterPanelMinScreenMargin = 16.0f;
	constexpr float FilterPanelPadding = 14.0f;
	constexpr float FilterPanelCornerRadius = 6.0f;
	constexpr float FilterPanelOutlineWidth = 1.0f;
	constexpr float FilterToggleGap = 14.0f;
	constexpr float FilterSubtitleGap = 2.0f;
	const FLinearColor FilterPanelFill(0.012f, 0.016f, 0.02f, 0.82f);
	const FLinearColor FilterPanelOutline(0.0f, 0.9f, 1.0f, 0.28f);
	constexpr int32 FilterTitleFontSize = 13;
	constexpr int32 FilterTitleLetterSpacing = 220;

	// Mission panel right of the frame, top aligned with it; wider than the filters for the mission descriptions.
	constexpr float MissionPanelWidth = 360.0f;
	constexpr float MissionCardGap = 10.0f;
	constexpr float MissionListTopGap = 12.0f;
	constexpr float MissionScrollBarThickness = 4.0f;
	constexpr float MissionRefreshSeconds = 0.25f;

	// Wide enough that the units of the place stand inside the ring.
	constexpr float PlaceRingRadius = 36.0f;
	constexpr float PlaceRingThickness = 3.0f;
	constexpr float PlaceRingShadeThickness = 6.0f;
	constexpr int32 PlaceRingPoints = 40;
	constexpr float PlaceNameGap = 3.0f;
	constexpr int32 PlaceNameFontSize = 16;
	constexpr int32 PlaceNameOutlineSize = 2;
	const FLinearColor PlaceRingShade(0.0f, 0.0f, 0.0f, 0.6f);

	const FName CameraFrameTopParameter(TEXT("P1P2"));
	const FName CameraFrameBottomParameter(TEXT("P3P4"));
	const FName ActiveVisionParameter(TEXT("Active"));
	const FName PassiveVisionParameter(TEXT("Passive"));
	const FName TerrainParameter(TEXT("Terrain"));
}

void UW_FullMapView::InitFullMapView(UW_MiniMap* SmallMiniMap, UMainGameUI* OwningMainGameUI)
{
	M_SmallMiniMap = SmallMiniMap;
	M_MainGameUI = OwningMainGameUI;
	if (not GetIsValidSmallMiniMap() || not GetIsValidLargeMap())
	{
		return;
	}
	InitLargeMapTextures(*SmallMiniMap);
	// Same start direction as the minimap, so north points the same way in both; like the minimap, the large map
	// turns with the camera unless its class defaults say otherwise.
	M_LargeMap->SetFixedMapAngle(SmallMiniMap->GetFixedMapAngle());
	ApplyLargeMapGlass(*SmallMiniMap);
	MirrorCameraFrame();
	SetIsTacticalMapOpenForFilters(true);
	RefreshFilterToggles();
	RefreshMissionPanel();
}

void UW_FullMapView::OnFullMapViewClosed() const
{
	SetIsTacticalMapOpenForFilters(false);
}

void UW_FullMapView::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildWidgetTree();
}

void UW_FullMapView::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	FitFrameToViewport(MyGeometry.GetLocalSize());
	// The camera pawn only updates the minimap's frustum; the large map follows it.
	MirrorCameraFrame();
	TickMissionPanel(InDeltaTime);
}

FReply UW_FullMapView::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// The backdrop blocks the world: clicks next to the map must not select or command units.
	return FReply::Handled();
}

FReply UW_FullMapView::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return FReply::Handled();
}

int32 UW_FullMapView::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
                                  const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                                  const int32 LayerId, const FWidgetStyle& InWidgetStyle,
                                  const bool bParentEnabled) const
{
	const int32 MaxLayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId,
	                                            InWidgetStyle, bParentEnabled);
	const int32 PlaceLayerId = DrawPlaceMarks(AllottedGeometry, OutDrawElements, MaxLayerId + 1);
	return DrawGridCoordinates(AllottedGeometry, OutDrawElements, PlaceLayerId);
}

void UW_FullMapView::BuildWidgetTree()
{
	if (not IsValid(WidgetTree) || IsValid(WidgetTree->RootWidget))
	{
		return;
	}
	UOverlay* const RootOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("FullMapRoot"));
	WidgetTree->RootWidget = RootOverlay;
	BuildBackdrop(*RootOverlay);
	BuildFrame(*RootOverlay);
	BuildFilterPanel(*RootOverlay);
	BuildMissionPanel(*RootOverlay);
}

void UW_FullMapView::BuildBackdrop(UOverlay& RootOverlay)
{
	UImage* const Backdrop = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Backdrop"));
	Backdrop->SetColorAndOpacity(FullMapViewConstants::BackdropColor);
	UOverlaySlot* const BackdropSlot = RootOverlay.AddChildToOverlay(Backdrop);
	BackdropSlot->SetHorizontalAlignment(HAlign_Fill);
	BackdropSlot->SetVerticalAlignment(VAlign_Fill);
}

void UW_FullMapView::BuildFrame(UOverlay& RootOverlay)
{
	M_FrameSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("FrameSizeBox"));
	UOverlaySlot* const FrameSlot = RootOverlay.AddChildToOverlay(M_FrameSizeBox);
	FrameSlot->SetHorizontalAlignment(HAlign_Center);
	FrameSlot->SetVerticalAlignment(VAlign_Center);

	UOverlay* const FrameOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("FrameOverlay"));
	M_FrameSizeBox->SetContent(FrameOverlay);

	UBorder* const FrameBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("FrameBorder"));
	FrameBorder->SetBrush(MakeFrameBrush());
	FrameBorder->SetPadding(FMargin(FullMapViewConstants::FramePaddingUnits));
	UOverlaySlot* const BorderSlot = FrameOverlay->AddChildToOverlay(FrameBorder);
	BorderSlot->SetHorizontalAlignment(HAlign_Fill);
	BorderSlot->SetVerticalAlignment(VAlign_Fill);

	const TSubclassOf<UW_MiniMap> MiniMapClass = M_MiniMapClass.LoadSynchronous();
	if (not MiniMapClass)
	{
		RTSFunctionLibrary::ReportError("The full map view could not load its minimap class."
			"\n See UW_FullMapView::BuildFrame");
	}
	else
	{
		M_LargeMap = WidgetTree->ConstructWidget<UW_MiniMap>(MiniMapClass, TEXT("LargeMap"));
		M_LargeMap->SetIsTacticalMapView(true);
		M_LargeMap->OnMiniMapClicked.AddUniqueDynamic(this, &UW_FullMapView::OnLargeMapClicked);
		FrameBorder->SetContent(M_LargeMap);
	}
	BuildCloseButton(*FrameOverlay);
}

void UW_FullMapView::BuildCloseButton(UOverlay& FrameOverlay)
{
	M_CloseButton = WidgetTree->ConstructWidget<UW_GlassIconButton>(UW_GlassIconButton::StaticClass(),
	                                                                 TEXT("CloseButton"));
	M_CloseButton->SetupGlassButton(M_CloseNormalTexture.LoadSynchronous(), M_CloseHoveredTexture.LoadSynchronous(),
	                                M_ClosePressedTexture.LoadSynchronous(), FullMapViewConstants::CloseButtonSize,
	                                NSLOCTEXT("FullMapView", "CloseTooltip", "Close the map"));
	M_CloseButton->OnGlassButtonClicked.AddUObject(this, &UW_FullMapView::OnCloseClicked);
	UOverlaySlot* const CloseSlot = FrameOverlay.AddChildToOverlay(M_CloseButton);
	CloseSlot->SetHorizontalAlignment(HAlign_Right);
	CloseSlot->SetVerticalAlignment(VAlign_Top);
	const float Overhang = FullMapViewConstants::CloseButtonOverhang;
	CloseSlot->SetPadding(FMargin(0.0f, -Overhang, -Overhang, 0.0f));
}

void UW_FullMapView::BuildFilterPanel(UOverlay& RootOverlay)
{
	using namespace FullMapViewConstants;
	USizeBox* const PanelSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),
	                                                                     TEXT("FilterPanelSizeBox"));
	PanelSizeBox->SetWidthOverride(FilterPanelWidth);
	M_FilterPanel = PanelSizeBox;
	UOverlaySlot* const PanelSlot = RootOverlay.AddChildToOverlay(PanelSizeBox);
	PanelSlot->SetHorizontalAlignment(HAlign_Left);
	PanelSlot->SetVerticalAlignment(VAlign_Center);

	UBorder* const PanelBorder = CreatePanelBorder(TEXT("FilterPanel"));
	PanelSizeBox->SetContent(PanelBorder);

	UVerticalBox* const PanelBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(),
	                                                                         TEXT("FilterPanelBox"));
	PanelBorder->SetContent(PanelBox);

	PanelBox->AddChildToVerticalBox(CreatePanelTitle(TEXT("FilterTitle"),
	                                                 NSLOCTEXT("FullMapView", "FilterTitle", "MAP FILTERS")));

	UTextBlock* const SubtitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),
	                                                                         TEXT("FilterSubtitle"));
	SubtitleText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), HintFontSize));
	SubtitleText->SetColorAndOpacity(FSlateColor(HintColor));
	SubtitleText->SetText(NSLOCTEXT("FullMapView", "FilterSubtitle", "Only what you have discovered is shown"));
	SubtitleText->SetAutoWrapText(true);
	UVerticalBoxSlot* const SubtitleSlot = PanelBox->AddChildToVerticalBox(SubtitleText);
	SubtitleSlot->SetPadding(FMargin(0.0f, FilterSubtitleGap, 0.0f, 0.0f));

	AddFilterToggles(*PanelBox);
}

UBorder* UW_FullMapView::CreatePanelBorder(const FName Name) const
{
	using namespace FullMapViewConstants;
	UBorder* const PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
	FSlateRoundedBoxBrush PanelBrush(FilterPanelFill, FilterPanelCornerRadius);
	PanelBrush.OutlineSettings.Color = FilterPanelOutline;
	PanelBrush.OutlineSettings.Width = FilterPanelOutlineWidth;
	PanelBorder->SetBrush(PanelBrush);
	PanelBorder->SetPadding(FMargin(FilterPanelPadding));
	return PanelBorder;
}

UTextBlock* UW_FullMapView::CreatePanelTitle(const FName Name, const FText& Title) const
{
	using namespace FullMapViewConstants;
	UTextBlock* const TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
	FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), FilterTitleFontSize,
	                                                           FFontOutlineSettings(TextOutlineSize));
	TitleFont.LetterSpacing = FilterTitleLetterSpacing;
	TitleText->SetFont(TitleFont);
	TitleText->SetColorAndOpacity(FSlateColor(GridLabelColor));
	TitleText->SetText(Title);
	return TitleText;
}

void UW_FullMapView::BuildMissionPanel(UOverlay& RootOverlay)
{
	using namespace FullMapViewConstants;
	M_MissionPanel = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("MissionPanelSizeBox"));
	M_MissionPanel->SetWidthOverride(MissionPanelWidth);
	UOverlaySlot* const PanelSlot = RootOverlay.AddChildToOverlay(M_MissionPanel);
	PanelSlot->SetHorizontalAlignment(HAlign_Left);
	PanelSlot->SetVerticalAlignment(VAlign_Top);

	UBorder* const PanelBorder = CreatePanelBorder(TEXT("MissionPanel"));
	M_MissionPanel->SetContent(PanelBorder);
	UVerticalBox* const PanelBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(),
	                                                                         TEXT("MissionPanelBox"));
	PanelBorder->SetContent(PanelBox);

	UHorizontalBox* const HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),
	                                                                             TEXT("MissionHeaderRow"));
	PanelBox->AddChildToVerticalBox(HeaderRow);
	UHorizontalBoxSlot* const TitleSlot = HeaderRow->AddChildToHorizontalBox(
		CreatePanelTitle(TEXT("MissionPanelTitle"), NSLOCTEXT("FullMapView", "MissionTitle", "ACTIVE MISSIONS")));
	TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TitleSlot->SetVerticalAlignment(VAlign_Center);
	M_MissionCountText = CreatePanelTitle(TEXT("MissionCount"), FText::GetEmpty());
	UHorizontalBoxSlot* const CountSlot = HeaderRow->AddChildToHorizontalBox(M_MissionCountText);
	CountSlot->SetVerticalAlignment(VAlign_Center);

	UTextBlock* const SubtitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),
	                                                                         TEXT("MissionSubtitle"));
	SubtitleText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), HintFontSize));
	SubtitleText->SetColorAndOpacity(FSlateColor(HintColor));
	SubtitleText->SetText(NSLOCTEXT("FullMapView", "MissionSubtitle", "Your current objectives"));
	SubtitleText->SetAutoWrapText(true);
	PanelBox->AddChildToVerticalBox(SubtitleText)->SetPadding(FMargin(0.0f, FilterSubtitleGap, 0.0f, 0.0f));

	M_NoMissionsText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("NoMissions"));
	M_NoMissionsText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Italic"), HintFontSize + 1));
	M_NoMissionsText->SetColorAndOpacity(FSlateColor(HintColor));
	M_NoMissionsText->SetText(NSLOCTEXT("FullMapView", "NoMissions", "No active missions"));
	PanelBox->AddChildToVerticalBox(M_NoMissionsText)->SetPadding(FMargin(0.0f, MissionListTopGap, 0.0f, 0.0f));

	M_MissionScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("MissionScrollBox"));
	M_MissionScrollBox->SetScrollbarThickness(FVector2D(MissionScrollBarThickness, MissionScrollBarThickness));
	M_MissionScrollBox->SetAlwaysShowScrollbar(false);
	UVerticalBoxSlot* const ScrollSlot = PanelBox->AddChildToVerticalBox(M_MissionScrollBox);
	// Fill: when the panel hits its height cap the list shrinks and scrolls instead of overflowing the border.
	ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ScrollSlot->SetPadding(FMargin(0.0f, MissionListTopGap, 0.0f, 0.0f));

	M_MissionWidgetBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(),
	                                                               TEXT("MissionWidgetBox"));
	M_MissionWidgetBox->SetVisibility(ESlateVisibility::Collapsed);
	UScrollBoxSlot* const WidgetSlot = Cast<UScrollBoxSlot>(M_MissionScrollBox->AddChild(M_MissionWidgetBox));
	if (IsValid(WidgetSlot))
	{
		WidgetSlot->SetHorizontalAlignment(HAlign_Fill);
	}
}

void UW_FullMapView::TickMissionPanel(const float DeltaSeconds)
{
	M_SecondsUntilMissionRefresh -= DeltaSeconds;
	if (M_SecondsUntilMissionRefresh > 0.0f)
	{
		return;
	}
	RefreshMissionPanel();
}

void UW_FullMapView::RefreshMissionPanel()
{
	M_SecondsUntilMissionRefresh = FullMapViewConstants::MissionRefreshSeconds;
	if (not IsValid(M_MissionPanel) || not IsValid(M_MissionScrollBox))
	{
		return;
	}
	// Silent: maps without a mission manager simply show no missions; this runs four times a second.
	TArray<UW_Mission*> MissionWidgets;
	const UW_MissionWidgetManager* const MissionWidgetManager = M_MainGameUI.IsValid()
		                                                            ? M_MainGameUI->GetMissionManagerWidget()
		                                                            : nullptr;
	if (IsValid(MissionWidgetManager))
	{
		MissionWidgetManager->GetMissionWidgetsInUse(MissionWidgets);
	}
	for (int32 CardIndex = 0; CardIndex < MissionWidgets.Num(); ++CardIndex)
	{
		UW_TacticalMapMissionCard* const MissionCard = GetOrCreateMissionCard(CardIndex);
		if (not IsValid(MissionCard))
		{
			continue;
		}
		MissionCard->ShowMission(*MissionWidgets[CardIndex]);
		MissionCard->SetVisibility(ESlateVisibility::Visible);
	}
	for (int32 CardIndex = MissionWidgets.Num(); CardIndex < M_MissionCards.Num(); ++CardIndex)
	{
		if (IsValid(M_MissionCards[CardIndex]))
		{
			M_MissionCards[CardIndex]->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	const bool bShowsList = RefreshMissionWidget() || MissionWidgets.Num() > 0;
	const ESlateVisibility ListVisibility = bShowsList ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	if (M_MissionScrollBox->GetVisibility() != ListVisibility)
	{
		M_MissionScrollBox->SetVisibility(ListVisibility);
	}
	ShowMissionCount(MissionWidgets.Num());
}

bool UW_FullMapView::RefreshMissionWidget()
{
	const UTacticalMapMissionWidgetSubsystem* const MissionWidgets = UTacticalMapMissionWidgetSubsystem::Get(this);
	if (not IsValid(M_MissionWidgetBox) || not IsValid(MissionWidgets))
	{
		return false;
	}
	UUserWidget* const MissionWidget = MissionWidgets->GetMissionWidget();
	if (IsValid(MissionWidget) && MissionWidget->GetParent() != M_MissionWidgetBox)
	{
		M_MissionWidgetBox->ClearChildren();
		UVerticalBoxSlot* const WidgetSlot = M_MissionWidgetBox->AddChildToVerticalBox(MissionWidget);
		WidgetSlot->SetHorizontalAlignment(HAlign_Fill);
		WidgetSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, FullMapViewConstants::MissionCardGap));
	}
	const bool bIsShown = IsValid(MissionWidget) && MissionWidget->GetVisibility() != ESlateVisibility::Collapsed;
	const ESlateVisibility Wanted = bIsShown ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	if (M_MissionWidgetBox->GetVisibility() != Wanted)
	{
		M_MissionWidgetBox->SetVisibility(Wanted);
	}
	return bIsShown;
}

void UW_FullMapView::ShowMissionCount(const int32 MissionCount)
{
	if (M_ShownMissionCount == MissionCount && IsValid(M_MissionCountText)
		&& not M_MissionCountText->GetText().IsEmpty())
	{
		return;
	}
	M_ShownMissionCount = MissionCount;
	const bool bHasMissions = M_ShownMissionCount > 0;
	if (IsValid(M_MissionCountText))
	{
		M_MissionCountText->SetText(FText::AsNumber(M_ShownMissionCount));
	}
	if (IsValid(M_NoMissionsText))
	{
		M_NoMissionsText->SetVisibility(bHasMissions ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

UW_TacticalMapMissionCard* UW_FullMapView::GetOrCreateMissionCard(const int32 CardIndex)
{
	if (M_MissionCards.IsValidIndex(CardIndex))
	{
		return M_MissionCards[CardIndex];
	}
	UW_TacticalMapMissionCard* const MissionCard = WidgetTree->ConstructWidget<UW_TacticalMapMissionCard>(
		UW_TacticalMapMissionCard::StaticClass());
	MissionCard->SetupMissionCard(CardIndex);
	UScrollBoxSlot* const CardSlot = Cast<UScrollBoxSlot>(M_MissionScrollBox->AddChild(MissionCard));
	if (IsValid(CardSlot))
	{
		CardSlot->SetHorizontalAlignment(HAlign_Fill);
		CardSlot->SetPadding(FMargin(0.0f, CardIndex == 0 ? 0.0f : FullMapViewConstants::MissionCardGap, 0.0f, 0.0f));
	}
	M_MissionCards.Add(MissionCard);
	return MissionCard;
}

void UW_FullMapView::GetShownMissionCards(TArray<UW_TacticalMapMissionCard*>& OutCards) const
{
	OutCards.Reset();
	for (UW_TacticalMapMissionCard* const MissionCard : M_MissionCards)
	{
		if (IsValid(MissionCard) && MissionCard->GetVisibility() != ESlateVisibility::Collapsed)
		{
			OutCards.Add(MissionCard);
		}
	}
}

void UW_FullMapView::AddFilterToggles(UVerticalBox& PanelBox)
{
	const URTSMapObjectFilterSettings* const Settings = GetDefault<URTSMapObjectFilterSettings>();
	const TPair<ERTSMapObjectFilter, FText> FilterLabels[] = {
		{ERTSMapObjectFilter::Radixite, NSLOCTEXT("FullMapView", "FilterRadixite", "Show discovered radixite")},
		{ERTSMapObjectFilter::Metal, NSLOCTEXT("FullMapView", "FilterMetal", "Show discovered metal")},
		{
			ERTSMapObjectFilter::Scavengeables,
			NSLOCTEXT("FullMapView", "FilterScavengeables", "Show discovered scavenge objects")
		},
	};
	for (const TPair<ERTSMapObjectFilter, FText>& FilterLabel : FilterLabels)
	{
		UW_MapObjectFilterToggle* const FilterToggle = WidgetTree->ConstructWidget<UW_MapObjectFilterToggle>(
			UW_MapObjectFilterToggle::StaticClass());
		FilterToggle->SetupFilterToggle(FilterLabel.Key, FilterLabel.Value, Settings->GetLook(FilterLabel.Key).Color);
		UVerticalBoxSlot* const ToggleSlot = PanelBox.AddChildToVerticalBox(FilterToggle);
		ToggleSlot->SetPadding(FMargin(0.0f, FullMapViewConstants::FilterToggleGap, 0.0f, 0.0f));
		M_FilterToggles.Add(FilterToggle);
	}
}

void UW_FullMapView::RefreshFilterToggles() const
{
	for (UW_MapObjectFilterToggle* const FilterToggle : M_FilterToggles)
	{
		if (IsValid(FilterToggle))
		{
			FilterToggle->RefreshSelectedMode();
		}
	}
}

void UW_FullMapView::SetIsTacticalMapOpenForFilters(const bool bIsOpen) const
{
	const UWorld* const World = GetWorld();
	URTSMapObjectFilterSubsystem* const MapObjectFilters = IsValid(World)
		                                                       ? World->GetSubsystem<URTSMapObjectFilterSubsystem>()
		                                                       : nullptr;
	if (IsValid(MapObjectFilters))
	{
		MapObjectFilters->SetIsTacticalMapOpen(bIsOpen);
	}
}

FSlateBrush UW_FullMapView::MakeFrameBrush() const
{
	// Slice materials draw at their BrushSize and tile, so the corners keep their size at any frame size.
	constexpr float FrameBrushSizeUnits = 128.0f;
	FSlateBrush Brush;
	Brush.SetResourceObject(M_FrameMaterial.LoadSynchronous());
	Brush.ImageSize = FVector2D(FrameBrushSizeUnits, FrameBrushSizeUnits);
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.Tiling = ESlateBrushTileType::Both;
	Brush.Margin = FMargin(0.0f);
	return Brush;
}

void UW_FullMapView::InitLargeMapTextures(UW_MiniMap& SmallMiniMap) const
{
	UImage* const SmallMapImage = SmallMiniMap.GetIsValidMiniMapImg();
	if (not IsValid(SmallMapImage))
	{
		return;
	}
	const UMaterialInstanceDynamic* const SmallMaterial = SmallMapImage->GetDynamicMaterial();
	if (not IsValid(SmallMaterial))
	{
		return;
	}
	UTexture* ActiveVision = nullptr;
	UTexture* PassiveVision = nullptr;
	UTexture* Terrain = nullptr;
	SmallMaterial->GetTextureParameterValue(FMaterialParameterInfo(FullMapViewConstants::ActiveVisionParameter), ActiveVision);
	SmallMaterial->GetTextureParameterValue(FMaterialParameterInfo(FullMapViewConstants::PassiveVisionParameter), PassiveVision);
	SmallMaterial->GetTextureParameterValue(FMaterialParameterInfo(FullMapViewConstants::TerrainParameter), Terrain);
	M_LargeMap->InitMiniMapRTs(ActiveVision, PassiveVision, Terrain, SmallMiniMap.GetIsValidFowManager());
}

void UW_FullMapView::ApplyLargeMapGlass(const UW_MiniMap& SmallMiniMap) const
{
	FMiniMapGlassSettings GlassSettings = SmallMiniMap.GetGlassSettings();
	GlassSettings.GlassWidth = M_LargeMapGlassWidth;
	GlassSettings.ScratchDensity *= FullMapViewConstants::LargeMapScratchDensityScale;
	M_LargeMap->SetGlassSettings(GlassSettings);
}

void UW_FullMapView::FitFrameToViewport(const FVector2D& ViewportSize)
{
	if (not IsValid(M_FrameSizeBox) || ViewportSize.Equals(M_SizedForViewport))
	{
		return;
	}
	M_SizedForViewport = ViewportSize;
	using namespace FullMapViewConstants;
	// Room for the widest side panel on both sides keeps the map centred.
	const float FilterPanelReserve = 2.0f * (FMath::Max(FilterPanelWidth, MissionPanelWidth) + FilterPanelGap);
	constexpr float MinFrameSide = 200.0f;
	const float FrameSide = FMath::Max(MinFrameSide, FMath::Min(ViewportSize.Y * M_ScreenHeightShare,
	                                                            ViewportSize.X * MaxScreenWidthShare
	                                                            - FilterPanelReserve));
	M_FrameSizeBox->SetWidthOverride(FMath::RoundToFloat(FrameSide));
	M_FrameSizeBox->SetHeightOverride(FMath::RoundToFloat(FrameSide));

	UOverlaySlot* const FilterPanelSlot = IsValid(M_FilterPanel) ? Cast<UOverlaySlot>(M_FilterPanel->Slot) : nullptr;
	if (IsValid(FilterPanelSlot))
	{
		const float FrameLeft = (ViewportSize.X - FrameSide) * 0.5f;
		const float PanelLeft = FMath::Max(FilterPanelMinScreenMargin, FrameLeft - FilterPanelGap - FilterPanelWidth);
		FilterPanelSlot->SetPadding(FMargin(FMath::RoundToFloat(PanelLeft), 0.0f, 0.0f, 0.0f));
	}

	UOverlaySlot* const MissionPanelSlot = IsValid(M_MissionPanel) ? Cast<UOverlaySlot>(M_MissionPanel->Slot) : nullptr;
	if (IsValid(MissionPanelSlot))
	{
		const float FrameLeft = (ViewportSize.X - FrameSide) * 0.5f;
		const float FrameTop = (ViewportSize.Y - FrameSide) * 0.5f;
		const float PanelLeft = FMath::Min(FrameLeft + FrameSide + FilterPanelGap,
		                                   ViewportSize.X - FilterPanelMinScreenMargin - MissionPanelWidth);
		MissionPanelSlot->SetPadding(FMargin(FMath::RoundToFloat(PanelLeft), FMath::RoundToFloat(FrameTop), 0.0f,
		                                     0.0f));
		M_MissionPanel->SetMaxDesiredHeight(FMath::RoundToFloat(FrameSide));
	}
}

void UW_FullMapView::MirrorCameraFrame() const
{
	// Runs every tick: silent checks, InitFullMapView reports missing maps once when the view opens.
	if (not M_SmallMiniMap.IsValid() || not IsValid(M_LargeMap))
	{
		return;
	}
	UImage* const SmallMapImage = M_SmallMiniMap->GetIsValidMiniMapImg();
	UImage* const LargeMapImage = M_LargeMap->GetIsValidMiniMapImg();
	if (not IsValid(SmallMapImage) || not IsValid(LargeMapImage))
	{
		return;
	}
	const UMaterialInstanceDynamic* const SmallMaterial = SmallMapImage->GetDynamicMaterial();
	UMaterialInstanceDynamic* const LargeMaterial = LargeMapImage->GetDynamicMaterial();
	if (not IsValid(SmallMaterial) || not IsValid(LargeMaterial))
	{
		return;
	}
	for (const FName& ParameterName : {
		     FullMapViewConstants::CameraFrameTopParameter, FullMapViewConstants::CameraFrameBottomParameter
	     })
	{
		FLinearColor Corners;
		if (SmallMaterial->GetVectorParameterValue(FMaterialParameterInfo(ParameterName), Corners))
		{
			LargeMaterial->SetVectorParameterValue(ParameterName, Corners);
		}
	}
}

void UW_FullMapView::OnLargeMapClicked(const FVector2D LocalClickUV)
{
	if (not GetIsValidSmallMiniMap())
	{
		return;
	}
	// The camera pawn listens to the minimap; the view stays open so the camera frame can be seen moving.
	M_SmallMiniMap->OnMiniMapClicked.Broadcast(LocalClickUV);
}

void UW_FullMapView::OnCloseClicked()
{
	if (not GetIsValidMainGameUI())
	{
		SetVisibility(ESlateVisibility::Collapsed);
		OnFullMapViewClosed();
		return;
	}
	M_MainGameUI->CloseFullMapView();
}

bool UW_FullMapView::GetLargeMapLocalRect(const FGeometry& AllottedGeometry, FVector2D& OutTopLeft,
                                          FVector2D& OutSize) const
{
	if (not IsValid(M_LargeMap) || not IsValid(M_LargeMap->GetIsValidMiniMapImg()))
	{
		return false;
	}
	// The fixed frame the map turns in (its layout rect, without the camera turn and fit scale).
	const FGeometry MapGeometry = M_LargeMap->GetIsValidMiniMapImg()->GetPaintSpaceGeometry();
	const FSlateLayoutTransform MapLayout = MapGeometry.GetAccumulatedLayoutTransform();
	OutTopLeft = AllottedGeometry.AbsoluteToLocal(FVector2D(MapLayout.TransformPoint(FVector2f::ZeroVector)));
	OutSize = AllottedGeometry.AbsoluteToLocal(
		FVector2D(MapLayout.TransformPoint(FVector2f(MapGeometry.GetLocalSize())))) - OutTopLeft;
	return OutSize.X > 1.0f && OutSize.Y > 1.0f;
}

int32 UW_FullMapView::DrawGridCoordinates(const FGeometry& AllottedGeometry,
                                          FSlateWindowElementList& OutDrawElements, const int32 LayerId) const
{
	FVector2D MapTopLeft;
	FVector2D MapSize;
	if (not GetLargeMapLocalRect(AllottedGeometry, MapTopLeft, MapSize))
	{
		return LayerId;
	}
	using namespace FullMapViewConstants;
	const FSlateFontInfo LabelFont = FCoreStyle::GetDefaultFontStyle(
		TEXT("Bold"), GridLabelFontSize, FFontOutlineSettings(TextOutlineSize));
	const FVector2D MapBottomRight = MapTopLeft + MapSize;
	const FVector2D CellSize = MapSize / GridCells;
	// Labels centred in the frame band, ticks from the map edge into the band at each cell boundary.
	const float BandCenter = FramePaddingUnits * 0.5f;
	const FPaintGeometry PaintGeometry = AllottedGeometry.ToPaintGeometry();
	for (int32 CellIndex = 0; CellIndex < GridCells; ++CellIndex)
	{
		const FText ColumnLabel = FText::FromString(FString::Chr(TEXT('A') + CellIndex));
		const FText RowLabel = FText::AsNumber(CellIndex + 1);
		const float ColumnCenter = MapTopLeft.X + CellSize.X * (CellIndex + 0.5f);
		const float RowCenter = MapTopLeft.Y + CellSize.Y * (CellIndex + 0.5f);
		DrawCenteredText(AllottedGeometry, OutDrawElements, LayerId, ColumnLabel, LabelFont,
		                 FVector2D(ColumnCenter, MapTopLeft.Y - BandCenter), GridLabelColor);
		DrawCenteredText(AllottedGeometry, OutDrawElements, LayerId, ColumnLabel, LabelFont,
		                 FVector2D(ColumnCenter, MapBottomRight.Y + BandCenter), GridLabelColor);
		DrawCenteredText(AllottedGeometry, OutDrawElements, LayerId, RowLabel, LabelFont,
		                 FVector2D(MapTopLeft.X - BandCenter, RowCenter), GridLabelColor);
		DrawCenteredText(AllottedGeometry, OutDrawElements, LayerId, RowLabel, LabelFont,
		                 FVector2D(MapBottomRight.X + BandCenter, RowCenter), GridLabelColor);
		if (CellIndex == 0)
		{
			continue;
		}
		const float BoundaryX = MapTopLeft.X + CellSize.X * CellIndex;
		const float BoundaryY = MapTopLeft.Y + CellSize.Y * CellIndex;
		const TArray<TArray<FVector2f>> Ticks = {
			{FVector2f(BoundaryX, MapTopLeft.Y), FVector2f(BoundaryX, MapTopLeft.Y - GridTickLength)},
			{FVector2f(BoundaryX, MapBottomRight.Y), FVector2f(BoundaryX, MapBottomRight.Y + GridTickLength)},
			{FVector2f(MapTopLeft.X, BoundaryY), FVector2f(MapTopLeft.X - GridTickLength, BoundaryY)},
			{FVector2f(MapBottomRight.X, BoundaryY), FVector2f(MapBottomRight.X + GridTickLength, BoundaryY)},
		};
		for (const TArray<FVector2f>& Tick : Ticks)
		{
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeometry, Tick, ESlateDrawEffect::None,
			                             GridTickColor, true, GridTickThickness);
		}
	}

	FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), TitleFontSize,
	                                                           FFontOutlineSettings(TextOutlineSize));
	TitleFont.LetterSpacing = TitleLetterSpacing;
	const float FrameTop = MapTopLeft.Y - FramePaddingUnits;
	const float FrameBottom = MapBottomRight.Y + FramePaddingUnits;
	const float MapCenterX = MapTopLeft.X + MapSize.X * 0.5f;
	DrawCenteredText(AllottedGeometry, OutDrawElements, LayerId,
	                 NSLOCTEXT("FullMapView", "Title", "TACTICAL MAP"), TitleFont,
	                 FVector2D(MapCenterX, FrameTop - TitleGapAboveFrame), TitleColor);
	const FSlateFontInfo HintFont = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), HintFontSize,
	                                                                FFontOutlineSettings(TextOutlineSize));
	DrawCenteredText(AllottedGeometry, OutDrawElements, LayerId,
	                 NSLOCTEXT("FullMapView", "Hint",
	                           "Click or drag to move the camera, right-click to move the selected units"), HintFont,
	                 FVector2D(MapCenterX, FrameBottom + HintGapBelowFrame), HintColor);
	return LayerId;
}

int32 UW_FullMapView::DrawPlaceMarks(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements,
                                     const int32 LayerId) const
{
	using namespace FullMapViewConstants;
	const UTacticalMapMissionWidgetSubsystem* const MissionWidgets = UTacticalMapMissionWidgetSubsystem::Get(this);
	const UImage* const MapImage = IsValid(M_LargeMap) ? M_LargeMap->GetIsValidMiniMapImg() : nullptr;
	if (not IsValid(MissionWidgets) || not IsValid(MapImage) || MissionWidgets->GetPlaceMarks().IsEmpty())
	{
		return LayerId;
	}
	const AFowManager* const FowManager = FRTS_Statics::GetFowManager(this);
	if (not IsValid(FowManager))
	{
		return LayerId;
	}
	// Paint space, as AllottedGeometry; it holds the turn of the map too.
	const FGeometry MapGeometry = MapImage->GetPaintSpaceGeometry();
	const FSlateFontInfo NameFont = FCoreStyle::GetDefaultFontStyle(
		TEXT("Bold"), PlaceNameFontSize, FFontOutlineSettings(PlaceNameOutlineSize));
	const FPaintGeometry PaintGeometry = AllottedGeometry.ToPaintGeometry();
	for (const FTacticalMapPlaceMark& Mark : MissionWidgets->GetPlaceMarks())
	{
		FVector2D UV;
		if (not FowManager->GetMiniMapUVFromWorldLocation(Mark.Location, UV))
		{
			continue;
		}
		const FVector2D Center = FVector2D(AllottedGeometry.AbsoluteToLocal(
			MapGeometry.LocalToAbsolute(UV * FVector2D(MapGeometry.GetLocalSize()))));
		TArray<FVector2f> Ring;
		Ring.Reserve(PlaceRingPoints + 1);
		for (int32 PointIndex = 0; PointIndex <= PlaceRingPoints; ++PointIndex)
		{
			const float Angle = UE_TWO_PI * PointIndex / PlaceRingPoints;
			Ring.Add(FVector2f(Center) + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * PlaceRingRadius);
		}
		// A dark line below, so that the ring stands out on light ground too.
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, PaintGeometry, Ring, ESlateDrawEffect::None,
		                             PlaceRingShade, true, PlaceRingShadeThickness);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, PaintGeometry, Ring, ESlateDrawEffect::None,
		                             Mark.Colour, true, PlaceRingThickness);
		const float NameOffset = PlaceRingRadius + PlaceNameGap + PlaceNameFontSize * 0.5f;
		DrawCenteredText(AllottedGeometry, OutDrawElements, LayerId + 1, Mark.Name, NameFont,
		                 Center - FVector2D(0.0, NameOffset), Mark.Colour);
	}
	return LayerId + 1;
}

void UW_FullMapView::DrawCenteredText(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements,
                                      const int32 LayerId, const FText& Text, const FSlateFontInfo& FontInfo,
                                      const FVector2D& Center, const FLinearColor& Color) const
{
	if (not FSlateApplication::IsInitialized())
	{
		return;
	}
	const FSlateRenderer* const SlateRenderer = FSlateApplication::Get().GetRenderer();
	if (SlateRenderer == nullptr)
	{
		return;
	}
	const FVector2D TextSize = SlateRenderer->GetFontMeasureService()->Measure(Text, FontInfo);
	const FPaintGeometry TextGeometry = AllottedGeometry.ToPaintGeometry(
		TextSize, FSlateLayoutTransform(Center - TextSize * 0.5f));
	FSlateDrawElement::MakeText(OutDrawElements, LayerId, TextGeometry, Text, FontInfo, ESlateDrawEffect::None,
	                            Color);
}

bool UW_FullMapView::GetIsValidLargeMap() const
{
	if (IsValid(M_LargeMap))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_LargeMap", "GetIsValidLargeMap", this);
	return false;
}

bool UW_FullMapView::GetIsValidSmallMiniMap() const
{
	if (M_SmallMiniMap.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_SmallMiniMap", "GetIsValidSmallMiniMap",
	                                                            this);
	return false;
}

bool UW_FullMapView::GetIsValidMainGameUI() const
{
	if (M_MainGameUI.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_MainGameUI", "GetIsValidMainGameUI", this);
	return false;
}
