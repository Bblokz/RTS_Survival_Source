// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_DivisionEntryTimerPanel.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Styling/CoreStyle.h"
#include "UObject/UObjectIterator.h"
#include "RTS_Survival/Missions/DivisionEntry/MissionDivisionEntryDirector.h"
#include "RTS_Survival/Missions/MissionWidgets/W_MissionTimer.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace DivisionEntryTimerPanelConstants
{
	constexpr float DirectorLookupIntervalSeconds = 1.f;
	constexpr float RefreshIntervalSeconds = 0.25f;
	// How long ARRIVED stays up (world seconds, so a pause holds it) before the panel slides away.
	constexpr float ArrivedLingerSeconds = 4.f;
	// From here on the countdown turns to the warning colour.
	constexpr int32 UrgentCountdownSeconds = 30;
	constexpr int32 SecondsPerMinute = 60;

	// The minimap panel's own plate (HudTopPanel in MainGameUI_HUD, which references this instance, so it is cooked).
	const TCHAR* const PlatePath = TEXT("/Game/RTS_Survival/Textures/GameUI/Skins/13_Frontstahl_Gunmetal/Slice/"
		"Instances/MI9_RTS_T_Sidebar_TopPanel_128x128_u_n.MI9_RTS_T_Sidebar_TopPanel_128x128_u_n");
	// The size the slice instance was made for (its MI9_<name>_<W>x<H> name).
	const FVector2D PlateSliceSize(128.f, 128.f);
	// Same width as the minimap, so the two read as a pair.
	constexpr float PanelWidth = 236.f;
	// The plate's rims and corner screws (screw centres 19 / 8 units in, radius ~8; left rail 25, bottom rail 25),
	// see Docs/UI/Skins/ShippingReadyUI.md and the minimap plate clearance notes.
	const FMargin PlatePadding(28.f, 12.f, 20.f, 27.f);

	// Cream text of the survival / placement panels (sRGB #ECE8DC), as on the factory quick access panel.
	const FLinearColor TextColor = FLinearColor::FromSRGBColor(FColor(0xEC, 0xE8, 0xDC));
	const FLinearColor DimTextColor = FLinearColor::FromSRGBColor(FColor(0xB4, 0xAF, 0xA2));
	// Hostile red-orange for the header and the last seconds; enemy forces, not the player's gold accent.
	const FLinearColor WarningColor = FLinearColor::FromSRGBColor(FColor(0xE0, 0x6A, 0x4A));
	// sRGB #08090A: the dark groove of the mission objective plates.
	const FLinearColor GrooveColor(0.0024f, 0.0027f, 0.003f, 0.9f);
	const FLinearColor TextShadowColor(0.f, 0.f, 0.f, 0.85f);
	const FVector2D TextShadowOffset(1.f, 1.f);

	// Roboto from the engine's default font; sizes stay >= 10 so they read at 1280x720 (HUD DPI ~0.67).
	const FName HeaderTypeface(TEXT("BoldCondensed"));
	const FName NameTypeface(TEXT("Bold"));
	const FName DetailTypeface(TEXT("Regular"));
	const FName CountdownTypeface(TEXT("Bold"));
	constexpr int32 HeaderFontSize = 10;
	constexpr int32 HeaderLetterSpacing = 60;
	constexpr int32 NameFontSize = 13;
	constexpr int32 DetailFontSize = 10;
	constexpr int32 CountdownFontSize = 22;
	constexpr int32 StateFontSize = 18;
	constexpr int32 MoreWaitingFontSize = 10;
	const FMargin HeaderPadding(0.f, 0.f, 0.f, 3.f);
	const FMargin NamePadding(0.f, 4.f, 0.f, 0.f);
	const FMargin DetailPadding(0.f, 1.f, 0.f, 0.f);
	const FMargin CountdownRowPadding(0.f, 2.f, 0.f, 0.f);
	constexpr float DividerHeight = 2.f;

	// The panel's right edge tucks this far under the minimap plate: its art starts ~5 units inside its slot.
	constexpr float TuckUnderPlate = 7.f;
	// Without the plate widget: the plate's left edge lies this far left of the minimap's (energy tube between).
	constexpr float PlateLeftOfMiniMap = 61.f;
	// Without the minimap widget: top edge below the plate's top.
	constexpr float FallbackTopBelowPlate = 30.f;
	// Mission timers sit in the plate's header band (y 4..34 of a top anchored HUD, ui_hud_parts.py); the panel's
	// top never goes above this, so even a timer label wider than the plate cannot reach it.
	constexpr float MissionTimerBandBottom = 40.f;
	// Screen gap kept under a mission timer that overlaps anyway (timer moved in its Blueprint).
	constexpr float MissionTimerClearanceGap = 6.f;
	// Largest downward shift (UI units) taken for a mission timer; a timer plate is ~30 units high.
	constexpr float MaxMissionTimerClearance = 120.f;
	// Under the plate (z 100 in MainGameUI_HUD), so the panel can hide behind it.
	constexpr int32 ZOrderBelowPlate = 1;
	constexpr int32 FallbackZOrderBelowMiniMap = 2;

	// Opening slides the whole panel out from behind the plate's left edge; closing pulls it back in, faster.
	constexpr float OpenDurationSeconds = 0.35f;
	constexpr float CloseDurationSeconds = 0.22f;
	constexpr float SlideDistance = PanelWidth;
}

namespace DivisionEntryTimerPanelEasing
{
	float EaseOutCubic(const float Alpha)
	{
		const float Remaining = 1.f - Alpha;
		return 1.f - Remaining * Remaining * Remaining;
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------------------------------------------------

void UW_DivisionEntryTimerPanel::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildWidgetTree();
	if (not IsDesignTime())
	{
		// Closed until the director has a division counting down.
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UW_DivisionEntryTimerPanel::NativeConstruct()
{
	Super::NativeConstruct();
	if (IsDesignTime())
	{
		return;
	}
	StartDirectorLookup();
}

void UW_DivisionEntryTimerPanel::NativeDestruct()
{
	UnbindFromDirector();
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_DirectorLookupTimerHandle);
		World->GetTimerManager().ClearTimer(M_RefreshTimerHandle);
	}
	Super::NativeDestruct();
}

// ---------------------------------------------------------------------------------------------------------------------
// Widget tree
// ---------------------------------------------------------------------------------------------------------------------

void UW_DivisionEntryTimerPanel::BuildWidgetTree()
{
	using namespace DivisionEntryTimerPanelConstants;
	if (not IsValid(WidgetTree) || IsValid(WidgetTree->RootWidget))
	{
		return;
	}
	USizeBox* const SizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	SizeBox->SetWidthOverride(PanelWidth);
	WidgetTree->RootWidget = SizeBox;

	UBorder* const Plate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Plate->SetBrush(MakePlateBrush());
	Plate->SetPadding(PlatePadding);
	// The plate takes clicks like the minimap plate, so they never fall through to units behind it.
	Plate->SetVisibility(ESlateVisibility::Visible);
	SizeBox->SetContent(Plate);

	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Plate->SetContent(Column);

	M_HeaderText = AddTextLine(*Column, HeaderTypeface, HeaderFontSize, WarningColor, HeaderPadding);
	FSlateFontInfo HeaderFont = FCoreStyle::GetDefaultFontStyle(HeaderTypeface, HeaderFontSize);
	HeaderFont.LetterSpacing = HeaderLetterSpacing;
	M_HeaderText->SetFont(HeaderFont);
	AddDivider(*Column);
	M_DivisionNameText = AddTextLine(*Column, NameTypeface, NameFontSize, TextColor, NamePadding);
	M_EntryLabelText = AddTextLine(*Column, DetailTypeface, DetailFontSize, DimTextColor, DetailPadding);
	AddCountdownRow(*Column);
}

UTextBlock* UW_DivisionEntryTimerPanel::AddTextLine(UVerticalBox& Column, const FName Typeface, const int32 FontSize,
                                                    const FLinearColor& Color, const FMargin& LinePadding)
{
	using namespace DivisionEntryTimerPanelConstants;
	UTextBlock* const TextBlock = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	TextBlock->SetFont(FCoreStyle::GetDefaultFontStyle(Typeface, FontSize));
	TextBlock->SetColorAndOpacity(FSlateColor(Color));
	TextBlock->SetShadowColorAndOpacity(TextShadowColor);
	TextBlock->SetShadowOffset(TextShadowOffset);
	// Long division names and entry labels end in "..." instead of pushing the panel wider.
	TextBlock->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	TextBlock->SetClipping(EWidgetClipping::ClipToBounds);
	UVerticalBoxSlot* const LineSlot = Column.AddChildToVerticalBox(TextBlock);
	LineSlot->SetPadding(LinePadding);
	LineSlot->SetHorizontalAlignment(HAlign_Fill);
	return TextBlock;
}

void UW_DivisionEntryTimerPanel::AddDivider(UVerticalBox& Column)
{
	using namespace DivisionEntryTimerPanelConstants;
	UImage* const Divider = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	FSlateBrush DividerBrush;
	DividerBrush.ImageSize = FVector2D(DividerHeight, DividerHeight);
	// No resource: Slate fills the brush with its white texture, tinted to the groove colour.
	DividerBrush.DrawAs = ESlateBrushDrawType::Image;
	DividerBrush.TintColor = FSlateColor(GrooveColor);
	Divider->SetBrush(DividerBrush);
	UVerticalBoxSlot* const DividerSlot = Column.AddChildToVerticalBox(Divider);
	DividerSlot->SetHorizontalAlignment(HAlign_Fill);
}

void UW_DivisionEntryTimerPanel::AddCountdownRow(UVerticalBox& Column)
{
	using namespace DivisionEntryTimerPanelConstants;
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UVerticalBoxSlot* const RowSlot = Column.AddChildToVerticalBox(Row);
	RowSlot->SetPadding(CountdownRowPadding);
	RowSlot->SetHorizontalAlignment(HAlign_Fill);

	M_CountdownText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	M_CountdownText->SetFont(FCoreStyle::GetDefaultFontStyle(CountdownTypeface, CountdownFontSize));
	M_CountdownText->SetColorAndOpacity(FSlateColor(TextColor));
	M_CountdownText->SetShadowColorAndOpacity(TextShadowColor);
	M_CountdownText->SetShadowOffset(TextShadowOffset);
	UHorizontalBoxSlot* const CountdownSlot = Row->AddChildToHorizontalBox(M_CountdownText);
	CountdownSlot->SetVerticalAlignment(VAlign_Bottom);

	USpacer* const Spacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
	UHorizontalBoxSlot* const SpacerSlot = Row->AddChildToHorizontalBox(Spacer);
	SpacerSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	M_MoreWaitingText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	M_MoreWaitingText->SetFont(FCoreStyle::GetDefaultFontStyle(HeaderTypeface, MoreWaitingFontSize));
	M_MoreWaitingText->SetColorAndOpacity(FSlateColor(DimTextColor));
	M_MoreWaitingText->SetShadowColorAndOpacity(TextShadowColor);
	M_MoreWaitingText->SetShadowOffset(TextShadowOffset);
	UHorizontalBoxSlot* const MoreSlot = Row->AddChildToHorizontalBox(M_MoreWaitingText);
	// Sits on the countdown's baseline side, under the plate's right rim.
	MoreSlot->SetVerticalAlignment(VAlign_Bottom);
}

FSlateBrush UW_DivisionEntryTimerPanel::MakePlateBrush() const
{
	using namespace DivisionEntryTimerPanelConstants;
	UObject* const PlateMaterial = LoadObject<UObject>(nullptr, PlatePath);
	if (not IsValid(PlateMaterial))
	{
		RTSFunctionLibrary::ReportError(FString("The division timer panel could not load its plate ") + PlatePath +
			"\n See UW_DivisionEntryTimerPanel::MakePlateBrush");
	}
	FSlateBrush Brush;
	Brush.SetResourceObject(PlateMaterial);
	// The slice material keeps its corners at 1:1 for any widget size: it measures the widget as UV tiling times
	// its BrushSize, so the brush must tile both ways at the size the instance was made for, drawn as an image.
	Brush.ImageSize = PlateSliceSize;
	Brush.Tiling = ESlateBrushTileType::Both;
	Brush.DrawAs = IsValid(PlateMaterial) ? ESlateBrushDrawType::Image : ESlateBrushDrawType::NoDrawType;
	return Brush;
}

// ---------------------------------------------------------------------------------------------------------------------
// Placement
// ---------------------------------------------------------------------------------------------------------------------

UCanvasPanelSlot* UW_DivisionEntryTimerPanel::GetCanvasSlotOnCanvas(const UWidget* Widget, const UPanelWidget* Canvas)
{
	if (not IsValid(Widget) || not IsValid(Canvas))
	{
		return nullptr;
	}
	UCanvasPanelSlot* const CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot);
	if (not CanvasSlot || CanvasSlot->Parent.Get() != Canvas)
	{
		return nullptr;
	}
	// Edges are only computable from point anchors; a stretched slot's offsets are margins, not a position.
	const FAnchors Anchors = CanvasSlot->GetAnchors();
	if (Anchors.IsStretchedHorizontal() || Anchors.IsStretchedVertical())
	{
		return nullptr;
	}
	return CanvasSlot;
}

void UW_DivisionEntryTimerPanel::PlaceBesideMiniMapPanel(const UWidget* MiniMapPanelPlate, const UWidget* MiniMap)
{
	using namespace DivisionEntryTimerPanelConstants;
	UCanvasPanelSlot* const OwnSlot = Cast<UCanvasPanelSlot>(Slot);
	if (not OwnSlot)
	{
		RTSFunctionLibrary::ReportError("The division timer panel must be on a canvas before it is placed."
			"\n See UW_DivisionEntryTimerPanel::PlaceBesideMiniMapPanel");
		return;
	}
	const UPanelWidget* const Canvas = OwnSlot->Parent.Get();
	const UCanvasPanelSlot* const PlateSlot = GetCanvasSlotOnCanvas(MiniMapPanelPlate, Canvas);
	const UCanvasPanelSlot* const MiniMapSlot = GetCanvasSlotOnCanvas(MiniMap, Canvas);
	const UCanvasPanelSlot* const EdgeSlot = PlateSlot ? PlateSlot : MiniMapSlot;
	if (not EdgeSlot)
	{
		RTSFunctionLibrary::ReportError("The division timer panel found neither the minimap plate nor the minimap "
			"on its canvas (with point anchors), so it cannot attach to the minimap panel."
			"\n See UW_DivisionEntryTimerPanel::PlaceBesideMiniMapPanel");
		return;
	}
	// The left edge in the anchor's offset space: position minus the part of the size the alignment puts left of it.
	const float EdgeLeft = EdgeSlot->GetPosition().X - EdgeSlot->GetAlignment().X * EdgeSlot->GetSize().X;
	const float PanelRight = PlateSlot ? EdgeLeft + TuckUnderPlate : EdgeLeft - PlateLeftOfMiniMap + TuckUnderPlate;

	// Same anchor as the plate, right edge pinned to it: stays attached at every resolution and DPI scale.
	OwnSlot->SetAnchors(EdgeSlot->GetAnchors());
	OwnSlot->SetAlignment(FVector2D(1.f, 0.f));
	OwnSlot->SetAutoSize(true);
	OwnSlot->SetPosition(FVector2D(PanelRight, GetPanelTopOnCanvas(*EdgeSlot, MiniMapSlot)));
	OwnSlot->SetZOrder(PlateSlot
		                   ? PlateSlot->GetZOrder() - ZOrderBelowPlate
		                   : MiniMapSlot->GetZOrder() - FallbackZOrderBelowMiniMap);
	bM_IsPlacedBesideMiniMap = true;
}

float UW_DivisionEntryTimerPanel::GetPanelTopOnCanvas(const UCanvasPanelSlot& EdgeSlot,
                                                      const UCanvasPanelSlot* MiniMapSlot) const
{
	using namespace DivisionEntryTimerPanelConstants;
	const FAnchors EdgeAnchors = EdgeSlot.GetAnchors();
	float Top = EdgeSlot.GetPosition().Y - EdgeSlot.GetAlignment().Y * EdgeSlot.GetSize().Y + FallbackTopBelowPlate;
	// The minimap's top only means the same thing when it hangs from the same anchor.
	if (MiniMapSlot && MiniMapSlot->GetAnchors().Minimum == EdgeAnchors.Minimum)
	{
		Top = MiniMapSlot->GetPosition().Y - MiniMapSlot->GetAlignment().Y * MiniMapSlot->GetSize().Y;
	}
	const bool bIsTopAnchored = FMath::IsNearlyZero(EdgeAnchors.Minimum.Y);
	if (bIsTopAnchored)
	{
		// Mission timers hang from the top of the screen over the plate; stay below their band.
		Top = FMath::Max(Top, MissionTimerBandBottom);
	}
	return FMath::RoundToFloat(Top);
}

// ---------------------------------------------------------------------------------------------------------------------
// Director
// ---------------------------------------------------------------------------------------------------------------------

void UW_DivisionEntryTimerPanel::StartDirectorLookup()
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	World->GetTimerManager().ClearTimer(M_RefreshTimerHandle);
	TryFindDirector();
	if (GetHasFoundDirector())
	{
		return;
	}
	// The mission manager initialises the director in its BeginPlay, which may come after the HUD is built.
	World->GetTimerManager().SetTimer(
		M_DirectorLookupTimerHandle, this, &UW_DivisionEntryTimerPanel::TryFindDirector,
		DivisionEntryTimerPanelConstants::DirectorLookupIntervalSeconds, true);
}

void UW_DivisionEntryTimerPanel::TryFindDirector()
{
	UMissionDivisionEntryDirector* const Director = UMissionDivisionEntryDirector::Get(this);
	if (not IsValid(Director))
	{
		return;
	}
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	World->GetTimerManager().ClearTimer(M_DirectorLookupTimerHandle);
	BindToDirector(*Director);
	World->GetTimerManager().SetTimer(
		M_RefreshTimerHandle, this, &UW_DivisionEntryTimerPanel::RefreshPanel,
		DivisionEntryTimerPanelConstants::RefreshIntervalSeconds, true);
	RefreshPanel();
}

void UW_DivisionEntryTimerPanel::BindToDirector(UMissionDivisionEntryDirector& Director)
{
	UnbindFromDirector();
	M_Director = &Director;
	// AddUObject: the binding is dropped by itself should this panel be collected first.
	M_ArrivalsChangedHandle = Director.OnArrivalsChanged.AddUObject(
		this, &UW_DivisionEntryTimerPanel::OnDivisionArrivalsChanged);
}

void UW_DivisionEntryTimerPanel::UnbindFromDirector()
{
	if (GetHasFoundDirector() && M_ArrivalsChangedHandle.IsValid())
	{
		M_Director->OnArrivalsChanged.Remove(M_ArrivalsChangedHandle);
	}
	M_ArrivalsChangedHandle.Reset();
	M_Director.Reset();
}

void UW_DivisionEntryTimerPanel::OnDivisionArrivalsChanged()
{
	RefreshPanel();
}

// ---------------------------------------------------------------------------------------------------------------------
// Refresh
// ---------------------------------------------------------------------------------------------------------------------

void UW_DivisionEntryTimerPanel::RefreshPanel()
{
	if (not GetHasFoundDirector())
	{
		// The mission manager went away (level teardown or a replaced manager): hide and look again.
		UnbindFromDirector();
		Close(false);
		StartDirectorLookup();
		return;
	}
	// Unplaced, the panel would sit at the canvas origin over the objective list; PlaceBesideMiniMapPanel reported it.
	if (not bM_IsPlacedBesideMiniMap)
	{
		Close(false);
		return;
	}
	const UMissionDivisionEntryDirector& Director = *M_Director.Get();
	int32 ArrivalIndex = INDEX_NONE;
	const EDivisionTimerPanelMode NewMode = DecidePanelMode(Director, ArrivalIndex);
	const TArray<FMissionDivisionArrival>& Arrivals = Director.GetArrivals();
	if (NewMode == EDivisionTimerPanelMode::Hidden || not Arrivals.IsValidIndex(ArrivalIndex))
	{
		Close(true);
		return;
	}
	if (NewMode == EDivisionTimerPanelMode::Countdown)
	{
		ShowCountdown(Director, ArrivalIndex);
	}
	else
	{
		ShowArrivalState(Arrivals[ArrivalIndex], NewMode);
	}
	Open();
	UpdateMissionTimerClearance();
}

EDivisionTimerPanelMode UW_DivisionEntryTimerPanel::DecidePanelMode(const UMissionDivisionEntryDirector& Director,
                                                                    int32& OutArrivalIndex)
{
	OutArrivalIndex = INDEX_NONE;
	const TArray<FMissionDivisionArrival>& Arrivals = Director.GetArrivals();
	// Only the countdown needs a running clock; an arrival the panel counted down for is followed to its end even
	// should the director stop the clock once the last division is due.
	const int32 NextWaitingIndex = Director.GetIsClockRunning() ? Director.GetNextWaitingArrivalIndex() : INDEX_NONE;
	if (Arrivals.IsValidIndex(NextWaitingIndex))
	{
		if (M_ArrivalTracking.ShownArrivalIndex != NextWaitingIndex)
		{
			M_ArrivalTracking.ShownArrivalIndex = NextWaitingIndex;
			M_ArrivalTracking.ArrivedSinceWorldSeconds = -1.f;
			M_ArrivalTracking.LastShownCountdownSeconds = INDEX_NONE;
		}
		OutArrivalIndex = NextWaitingIndex;
		return EDivisionTimerPanelMode::Countdown;
	}
	// Nothing waits any more: follow the division the panel counted down for until it has arrived.
	if (not Arrivals.IsValidIndex(M_ArrivalTracking.ShownArrivalIndex))
	{
		return EDivisionTimerPanelMode::Hidden;
	}
	OutArrivalIndex = M_ArrivalTracking.ShownArrivalIndex;
	return DecideModeOfShownArrival(Arrivals[OutArrivalIndex]);
}

EDivisionTimerPanelMode UW_DivisionEntryTimerPanel::DecideModeOfShownArrival(const FMissionDivisionArrival& ShownArrival)
{
	switch (ShownArrival.Status)
	{
	case EMissionDivisionArrivalStatus::Entering:
		return EDivisionTimerPanelMode::Arriving;
	case EMissionDivisionArrivalStatus::Arrived:
		break;
	case EMissionDivisionArrivalStatus::Waiting:
	case EMissionDivisionArrivalStatus::Failed:
	default:
		return EDivisionTimerPanelMode::Hidden;
	}
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return EDivisionTimerPanelMode::Hidden;
	}
	const float NowSeconds = World->GetTimeSeconds();
	if (M_ArrivalTracking.ArrivedSinceWorldSeconds < 0.f)
	{
		M_ArrivalTracking.ArrivedSinceWorldSeconds = NowSeconds;
	}
	const bool bIsLingerOver = NowSeconds - M_ArrivalTracking.ArrivedSinceWorldSeconds
		> DivisionEntryTimerPanelConstants::ArrivedLingerSeconds;
	return bIsLingerOver ? EDivisionTimerPanelMode::Hidden : EDivisionTimerPanelMode::Arrived;
}

void UW_DivisionEntryTimerPanel::ShowCountdown(const UMissionDivisionEntryDirector& Director, const int32 ArrivalIndex)
{
	using namespace DivisionEntryTimerPanelConstants;
	if (not GetIsValidPanelTexts())
	{
		return;
	}
	const TArray<FMissionDivisionArrival>& Arrivals = Director.GetArrivals();
	if (not Arrivals.IsValidIndex(ArrivalIndex))
	{
		return;
	}
	SetDivisionTexts(Arrivals[ArrivalIndex]);
	M_HeaderText->SetText(NSLOCTEXT("DivisionEntryTimer", "Inbound", "ENEMY DIVISION INBOUND"));

	// -1 only before the clock starts; the panel is hidden then, but never show a negative time.
	const float SecondsUntilArrival = FMath::Max(0.f, Director.GetSecondsUntilArrival(ArrivalIndex));
	const int32 WholeSeconds = FMath::CeilToInt(SecondsUntilArrival);
	if (WholeSeconds != M_ArrivalTracking.LastShownCountdownSeconds)
	{
		M_ArrivalTracking.LastShownCountdownSeconds = WholeSeconds;
		M_CountdownText->SetFont(FCoreStyle::GetDefaultFontStyle(CountdownTypeface, CountdownFontSize));
		M_CountdownText->SetText(FormatCountdown(WholeSeconds));
		const bool bIsUrgent = WholeSeconds <= UrgentCountdownSeconds;
		M_CountdownText->SetColorAndOpacity(FSlateColor(bIsUrgent ? WarningColor : TextColor));
	}

	const int32 OtherWaitingCount = Director.GetWaitingArrivalCount() - 1;
	if (OtherWaitingCount <= 0)
	{
		M_MoreWaitingText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	M_MoreWaitingText->SetText(FText::Format(
		NSLOCTEXT("DivisionEntryTimer", "MoreWaiting", "+{0} more"), FText::AsNumber(OtherWaitingCount)));
	M_MoreWaitingText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UW_DivisionEntryTimerPanel::ShowArrivalState(const FMissionDivisionArrival& Arrival,
                                                  const EDivisionTimerPanelMode Mode)
{
	using namespace DivisionEntryTimerPanelConstants;
	if (not GetIsValidPanelTexts())
	{
		return;
	}
	SetDivisionTexts(Arrival);
	M_HeaderText->SetText(NSLOCTEXT("DivisionEntryTimer", "Header", "ENEMY DIVISION"));
	const bool bIsArriving = Mode == EDivisionTimerPanelMode::Arriving;
	M_CountdownText->SetFont(FCoreStyle::GetDefaultFontStyle(CountdownTypeface, StateFontSize));
	M_CountdownText->SetText(bIsArriving
		                         ? NSLOCTEXT("DivisionEntryTimer", "Arriving", "ARRIVING")
		                         : NSLOCTEXT("DivisionEntryTimer", "Arrived", "ARRIVED"));
	M_CountdownText->SetColorAndOpacity(FSlateColor(WarningColor));
	// The countdown text was replaced; write it again should a countdown follow.
	M_ArrivalTracking.LastShownCountdownSeconds = INDEX_NONE;
	M_MoreWaitingText->SetVisibility(ESlateVisibility::Collapsed);
}

void UW_DivisionEntryTimerPanel::SetDivisionTexts(const FMissionDivisionArrival& Arrival) const
{
	M_DivisionNameText->SetText(Arrival.Division.GetDisplayNameOrTypeName());
	if (Arrival.EntryLabel.IsEmpty())
	{
		M_EntryLabelText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	M_EntryLabelText->SetText(FText::Format(
		NSLOCTEXT("DivisionEntryTimer", "EntryLabel", "Entering at {0}"), Arrival.EntryLabel));
	M_EntryLabelText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

FText UW_DivisionEntryTimerPanel::FormatCountdown(const int32 WholeSeconds)
{
	using namespace DivisionEntryTimerPanelConstants;
	const int32 Minutes = WholeSeconds / SecondsPerMinute;
	const int32 Seconds = WholeSeconds % SecondsPerMinute;
	return FText::FromString(FString::Printf(TEXT("%d:%02d"), Minutes, Seconds));
}

// ---------------------------------------------------------------------------------------------------------------------
// Slide animation
// ---------------------------------------------------------------------------------------------------------------------

void UW_DivisionEntryTimerPanel::Open()
{
	if (M_OpenState.bIsOpen)
	{
		return;
	}
	M_OpenState.bIsOpen = true;
	// A panel that was still closing slides out again from where it is (NativeTick runs the tween).
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ApplyOpenAlpha();
}

void UW_DivisionEntryTimerPanel::Close(const bool bAnimate)
{
	const bool bIsFullyClosed = not M_OpenState.bIsOpen && M_OpenState.OpenAlpha <= 0.f;
	if (bIsFullyClosed)
	{
		return;
	}
	M_OpenState.bIsOpen = false;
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

void UW_DivisionEntryTimerPanel::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	using namespace DivisionEntryTimerPanelConstants;
	const float TargetAlpha = M_OpenState.bIsOpen ? 1.f : 0.f;
	if (M_OpenState.OpenAlpha == TargetAlpha)
	{
		return;
	}
	// Real delta time: UI ticks while the game is paused, so a pause never freezes the panel half way out.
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

void UW_DivisionEntryTimerPanel::ApplyOpenAlpha()
{
	if (M_OpenState.OpenAlpha >= 1.f)
	{
		if (M_OpenState.bHasRestingTransform)
		{
			return;
		}
		// Whole pixels at rest: only the (pixel-rounded) timer clearance stays (Docs/UI/Skins/ShippingReadyUI.md).
		FWidgetTransform RestingTransform;
		RestingTransform.Translation = FVector2D(0.f, M_MissionTimerClearanceOffset);
		SetRenderTransform(RestingTransform);
		SetRenderOpacity(1.f);
		M_OpenState.bHasRestingTransform = true;
		return;
	}
	const float EasedAlpha = DivisionEntryTimerPanelEasing::EaseOutCubic(M_OpenState.OpenAlpha);
	FWidgetTransform Transform;
	// Positive X: towards and under the minimap plate, whose left edge the panel's right edge is tucked under.
	Transform.Translation = FVector2D((1.f - EasedAlpha) * DivisionEntryTimerPanelConstants::SlideDistance,
	                                  M_MissionTimerClearanceOffset);
	SetRenderTransform(Transform);
	SetRenderOpacity(EasedAlpha);
	M_OpenState.bHasRestingTransform = false;
}

// ---------------------------------------------------------------------------------------------------------------------
// Mission timer clearance
// ---------------------------------------------------------------------------------------------------------------------

void UW_DivisionEntryTimerPanel::UpdateMissionTimerClearance()
{
	using namespace DivisionEntryTimerPanelConstants;
	const FGeometry& PanelGeometry = GetCachedGeometry();
	const float LayoutScale = PanelGeometry.GetAccumulatedLayoutTransform().GetScale();
	const FVector2D LocalSize = PanelGeometry.GetLocalSize();
	// Not laid out yet (first refresh after opening); the next refresh has geometry.
	if (LocalSize.IsNearlyZero() || LayoutScale <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	// Layout rect: where the panel rests, without the slide or clearance translation. The slide path itself lies
	// behind the opaque minimap plate, so only the resting place has to stay clear.
	const FSlateRect PanelRect = PanelGeometry.GetLayoutBoundingRect();
	const float TimerBottom = GetOverlappingMissionTimerBottom(PanelRect);
	float NewOffset = 0.f;
	if (TimerBottom >= 0.f)
	{
		const float ScreenShift = FMath::CeilToFloat(TimerBottom + MissionTimerClearanceGap * LayoutScale
			- PanelRect.Top);
		NewOffset = ScreenShift / LayoutScale;
	}
	// A larger shift means a timer part that is not a timer plate (e.g. a full screen wrapper): ignore it rather
	// than push the panel off screen; the clamp below the timer band in PlaceBesideMiniMapPanel still holds.
	if (NewOffset > MaxMissionTimerClearance)
	{
		NewOffset = 0.f;
	}
	if (FMath::IsNearlyEqual(NewOffset, M_MissionTimerClearanceOffset))
	{
		return;
	}
	M_MissionTimerClearanceOffset = NewOffset;
	M_OpenState.bHasRestingTransform = false;
	ApplyOpenAlpha();
}

float UW_DivisionEntryTimerPanel::GetOverlappingMissionTimerBottom(const FSlateRect& PanelRect) const
{
	const UWorld* const World = GetWorld();
	float LowestBottom = -1.f;
	for (TObjectIterator<UW_MissionTimer> TimerIterator; TimerIterator; ++TimerIterator)
	{
		const UW_MissionTimer* const MissionTimer = *TimerIterator;
		if (not IsValid(MissionTimer) || MissionTimer->GetWorld() != World || not MissionTimer->IsInViewport()
			|| not MissionTimer->IsVisible())
		{
			continue;
		}
		LowestBottom = FMath::Max(LowestBottom, GetMissionTimerOverlapBottom(*MissionTimer, PanelRect));
	}
	return LowestBottom;
}

float UW_DivisionEntryTimerPanel::GetMissionTimerOverlapBottom(const UW_MissionTimer& MissionTimer,
                                                               const FSlateRect& PanelRect)
{
	float LowestBottom = -1.f;
	// The timer's root is a full screen canvas; what it draws are the root's children (the timer plate).
	const UPanelWidget* const TimerRoot = Cast<UPanelWidget>(MissionTimer.GetRootWidget());
	if (not IsValid(TimerRoot))
	{
		return LowestBottom;
	}
	for (int32 ChildIndex = 0; ChildIndex < TimerRoot->GetChildrenCount(); ++ChildIndex)
	{
		const UWidget* const TimerPart = TimerRoot->GetChildAt(ChildIndex);
		if (not IsValid(TimerPart) || not TimerPart->IsVisible())
		{
			continue;
		}
		const FSlateRect TimerRect = TimerPart->GetCachedGeometry().GetRenderBoundingRect();
		if (FSlateRect::DoRectanglesIntersect(PanelRect, TimerRect))
		{
			LowestBottom = FMath::Max(LowestBottom, TimerRect.Bottom);
		}
	}
	return LowestBottom;
}

bool UW_DivisionEntryTimerPanel::GetIsValidPanelTexts() const
{
	struct FNamedPanelText
	{
		const UTextBlock* TextBlock;
		const TCHAR* VariableName;
	};
	const FNamedPanelText PanelTexts[] = {
		{M_HeaderText.Get(), TEXT("M_HeaderText")},
		{M_DivisionNameText.Get(), TEXT("M_DivisionNameText")},
		{M_EntryLabelText.Get(), TEXT("M_EntryLabelText")},
		{M_CountdownText.Get(), TEXT("M_CountdownText")},
		{M_MoreWaitingText.Get(), TEXT("M_MoreWaitingText")}
	};
	for (const FNamedPanelText& PanelText : PanelTexts)
	{
		if (IsValid(PanelText.TextBlock))
		{
			continue;
		}
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this,
			PanelText.VariableName,
			"GetIsValidPanelTexts",
			this
		);
		return false;
	}
	return true;
}
