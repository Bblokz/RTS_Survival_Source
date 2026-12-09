// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/WorldCampaign/WorldMapUI/FreezeRelay/W_WorldRelayPanel.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/CardSystem/DeckBuilder/DeckBuilderWidgetHelpers.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldCampaign/FreezeChain/WorldFreezeChainManager.h"
#include "RTS_Survival/WorldCampaign/FreezeChain/WorldFreezeChainRules.h"
#include "RTS_Survival/WorldCampaign/FreezeChain/WorldFreezeChainSettings.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/BuildSites/WorldBuildSiteHelpers.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/CampaignHUD/WorldCampaignUILook.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/MapTags/WorldMapScreenProjection.h"
#include "RTS_Survival/WorldCampaign/WorldPlayer/Controller/WorldPlayerController.h"

// Layout of the relay plate, in UI units at the 1920x1080 reference. Frame numbers follow the build site plate.
namespace WorldRelayPanelLayout
{
	constexpr float FrameInset = 13.f;
	constexpr float FrameShadowMargin = 6.f;
	constexpr float BackingInset = 11.f;
	constexpr float BackingOpacity = 0.94f;

	constexpr float SidePadding = 22.f;
	constexpr float BottomPadding = 16.f;
	constexpr float ContentWidth = 300.f;
	constexpr float TitleTop = 16.f;
	constexpr float TitleHeight = 22.f;
	constexpr float StatusTop = 46.f;
	constexpr float StatusHeight = 36.f;
	constexpr float ButtonTop = StatusTop + StatusHeight + 10.f;
	constexpr float ButtonWidth = 200.f;
	constexpr float ButtonHeight = 36.f;
	const FVector2D ButtonSize(ButtonWidth, ButtonHeight);
	constexpr float PlateHeightWithButton = ButtonTop + ButtonHeight + BottomPadding;
	constexpr float PlateHeightWithoutButton = StatusTop + StatusHeight + BottomPadding;

	constexpr int32 TitleFontSize = 11;
	constexpr int32 TitleLetterSpacing = 150;
	constexpr int32 StatusFontSize = 11;
	constexpr int32 ButtonFontSize = 10;
	constexpr int32 ButtonLetterSpacing = 100;

	// Space between the plate and the relay; the relay piece is taller than a build site marker.
	constexpr float GapToRelay = 70.f;
	constexpr float ScreenMargin = 12.f;
	// The stem stops above the relay piece, so the piece stays visible.
	constexpr float StemRelayClearance = 24.f;
	constexpr float StemWidth = 2.f;
	constexpr float StemCornerInset = 30.f;
	const FVector2D StemPivot(0.5f, 0.f);

	constexpr int32 StemZOrder = 0;
	constexpr int32 BackingZOrder = 1;
	constexpr int32 PlateZOrder = 2;

	UCanvasPanelSlot* GetCanvasSlot(const UWidget* Widget)
	{
		return IsValid(Widget) ? Cast<UCanvasPanelSlot>(Widget->Slot) : nullptr;
	}

	/** Moves and sizes a widget on its canvas; only touches the slot when something changed, so a tick is cheap. */
	void SetCanvasGeometryIfChanged(const UWidget* Widget, const FVector2D& Position, const FVector2D& Size)
	{
		UCanvasPanelSlot* const CanvasSlot = GetCanvasSlot(Widget);
		if (CanvasSlot == nullptr)
		{
			return;
		}

		if (not CanvasSlot->GetPosition().Equals(Position, KINDA_SMALL_NUMBER))
		{
			CanvasSlot->SetPosition(Position);
		}
		if (not CanvasSlot->GetSize().Equals(Size, KINDA_SMALL_NUMBER))
		{
			CanvasSlot->SetSize(Size);
		}
	}
}

void UW_WorldRelayPanel::InitRelayPanel(AWorldPlayerController* WorldPlayerController, const FWorldCampaignUILook* Look)
{
	M_WorldPlayerController = WorldPlayerController;
	M_Look = Look;
	if (M_Look == nullptr || not GetIsValidWorldPlayerController())
	{
		RTSFunctionLibrary::ReportError(TEXT("UW_WorldRelayPanel::InitRelayPanel was given no look or no controller."));
		return;
	}

	M_FreezeChainManager = WorldPlayerController->GetWorldFreezeChainManager();
	if (GetIsValidFreezeChainManager())
	{
		M_FreezeChainManager->OnFreezeChainChanged.AddUniqueDynamic(this, &UW_WorldRelayPanel::HandleFreezeChainChanged);
	}

	BuildWidgetTree();
	SetVisibility(ESlateVisibility::Collapsed);
}

void UW_WorldRelayPanel::OpenForRelay(const int32 RelaySlot)
{
	if (M_Look == nullptr || not IsValid(M_Plate))
	{
		return;
	}

	M_OpenRelaySlot = RelaySlot;
	bM_IsOpen = true;
	bM_HasAnchor = false;
	RefreshContent();
	if (not bM_IsOpen)
	{
		return;
	}

	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	PlacePlate(GetCachedGeometry());
}

void UW_WorldRelayPanel::ClosePanel()
{
	bM_IsOpen = false;
	M_OpenRelaySlot = INDEX_NONE;
	SetVisibility(ESlateVisibility::Collapsed);
}

bool UW_WorldRelayPanel::GetIsCursorOverPlate() const
{
	return bM_IsOpen && IsValid(M_Plate) && M_Plate->IsHovered();
}

void UW_WorldRelayPanel::AttackForCapture()
{
	HandleAttackClicked();
}

void UW_WorldRelayPanel::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (bM_IsOpen)
	{
		PlacePlate(MyGeometry);
	}
}

void UW_WorldRelayPanel::NativeDestruct()
{
	if (M_FreezeChainManager.IsValid())
	{
		M_FreezeChainManager->OnFreezeChainChanged.RemoveDynamic(this, &UW_WorldRelayPanel::HandleFreezeChainChanged);
	}
	Super::NativeDestruct();
}

void UW_WorldRelayPanel::BuildWidgetTree()
{
	using namespace WorldRelayPanelLayout;
	if (not IsValid(WidgetTree) || IsValid(WidgetTree->RootWidget))
	{
		return;
	}

	M_RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
	M_RootCanvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = M_RootCanvas;

	M_Stem = DeckBuilderWidgets::MakeImage(*WidgetTree, FWorldCampaignUILook::MakeFlatBrush(WorldCampaignUIColors::Reach));
	DeckBuilderWidgets::PlaceOnCanvas(*M_RootCanvas, M_Stem, FVector2D::ZeroVector, FVector2D(StemWidth, GapToRelay),
	                                  StemZOrder);
	M_Stem->SetRenderTransformPivot(StemPivot);
	M_Stem->SetVisibility(ESlateVisibility::Collapsed);

	// Under the frame, so the frame's rim and bolts are drawn over its edge.
	M_PlateBacking = DeckBuilderWidgets::MakeImage(*WidgetTree, FWorldCampaignUILook::MakeFlatBrush(
		                                               WorldCampaignUIColors::PlateFill.CopyWithNewOpacity(
			                                               BackingOpacity)));
	DeckBuilderWidgets::PlaceOnCanvas(*M_RootCanvas, M_PlateBacking, FVector2D::ZeroVector, FVector2D::ZeroVector,
	                                  BackingZOrder);
	BuildWidgetTree_Plate();
}

void UW_WorldRelayPanel::BuildWidgetTree_Plate()
{
	using namespace WorldRelayPanelLayout;
	const FDeckBuilderStyle& Style = M_Look->Deck.Style;
	M_Plate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	M_Plate->SetBrush(M_Look->BoltedPanel);
	M_Plate->SetPadding(FMargin(FrameInset));
	M_Plate->SetVisibility(ESlateVisibility::Visible);
	M_Plate->OnMouseButtonDownEvent.BindUFunction(
		this, GET_FUNCTION_NAME_CHECKED(UW_WorldRelayPanel, HandlePlateMouseDown));
	DeckBuilderWidgets::PlaceOnCanvas(*M_RootCanvas, M_Plate, FVector2D::ZeroVector, FVector2D::ZeroVector, PlateZOrder);
	M_PlateCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
	M_PlateCanvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	M_Plate->SetContent(M_PlateCanvas);

	M_TitleText = DeckBuilderWidgets::MakeText(
		*WidgetTree, NSLOCTEXT("WorldRelayPanel", "Title", "COLD MORTAR"),
		DeckBuilderWidgets::MakeFont(M_Look->Deck.HeadingFont, TitleFontSize, TitleLetterSpacing), Style.TextColor);
	M_TitleText->SetJustification(ETextJustify::Center);
	DeckBuilderWidgets::PlaceOnCanvas(*M_PlateCanvas, M_TitleText, FVector2D(SidePadding, TitleTop),
	                                  FVector2D(ContentWidth, TitleHeight));

	M_StatusText = DeckBuilderWidgets::MakeText(
		*WidgetTree, FText::GetEmpty(), DeckBuilderWidgets::MakeFont(M_Look->Deck.BodyFont, StatusFontSize),
		Style.MutedTextColor);
	M_StatusText->SetAutoWrapText(true);
	M_StatusText->SetJustification(ETextJustify::Center);
	DeckBuilderWidgets::PlaceOnCanvas(*M_PlateCanvas, M_StatusText, FVector2D(SidePadding, StatusTop),
	                                  FVector2D(ContentWidth, StatusHeight));

	M_AttackButtonBox = DeckBuilderWidgets::BuildTextButton(
		*WidgetTree, NSLOCTEXT("WorldRelayPanel", "AttackButton", "ATTACK"), M_Look->Deck.Button,
		DeckBuilderWidgets::MakeFont(M_Look->Deck.HeadingFont, ButtonFontSize, ButtonLetterSpacing), Style.TextColor,
		ButtonSize, M_AttackButton, M_AttackLabel);
	M_AttackButton->OnClicked.AddDynamic(this, &UW_WorldRelayPanel::HandleAttackClicked);
	DeckBuilderWidgets::PlaceOnCanvas(*M_PlateCanvas, M_AttackButtonBox,
	                                  FVector2D(SidePadding + (ContentWidth - ButtonWidth) * 0.5f, ButtonTop), ButtonSize);
}

void UW_WorldRelayPanel::RefreshContent()
{
	using namespace WorldRelayPanelLayout;
	if (not GetIsValidFreezeChainManager() || not IsValid(M_StatusText) || not IsValid(M_AttackButtonBox))
	{
		ClosePanel();
		return;
	}

	const EWorldRelayAttackState AttackState = M_FreezeChainManager->GetRelayAttackState(M_OpenRelaySlot);
	if (AttackState == EWorldRelayAttackState::NotBuilt)
	{
		// The relay this plate was opened for is gone (a loaded campaign, a shorter chain).
		ClosePanel();
		return;
	}

	const bool bCanAttack = AttackState == EWorldRelayAttackState::CanAttack;
	M_StatusText->SetText(GetStatusText(AttackState, M_FreezeChainManager->GetFreezeChainSnapshot()));
	M_AttackButtonBox->SetVisibility(bCanAttack ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	M_PlateSize = FVector2D(ContentWidth + SidePadding * 2.f,
	                        bCanAttack ? PlateHeightWithButton : PlateHeightWithoutButton)
		+ FVector2D(FrameInset * 2.f);
}

FText UW_WorldRelayPanel::GetStatusText(const EWorldRelayAttackState AttackState,
                                        const FWorldFreezeChainSnapshot& Snapshot) const
{
	switch (AttackState)
	{
	case EWorldRelayAttackState::Destroyed:
		return FText::Format(
			NSLOCTEXT("WorldRelayPanel", "Destroyed", "Destroyed. Rebuild: {0} of {1} left to pay."),
			FText::AsNumber(Snapshot.RelayRebuildDebt),
			FText::AsNumber(UWorldFreezeChainSettings::Get()->RelayRebuildCost));
	case EWorldRelayAttackState::CutOff:
		return NSLOCTEXT("WorldRelayPanel", "CutOff", "Cut off from the Ural Shield. Silent until the chain is whole.");
	case EWorldRelayAttackState::OutOfReach:
		return NSLOCTEXT("WorldRelayPanel", "OutOfReach", "Out of reach. Take a place at either end of this road.");
	default:
		return FText::Format(NSLOCTEXT("WorldRelayPanel", "CanAttack", "Relay {0} of {1}. In reach."),
		                     FText::AsNumber(M_OpenRelaySlot + 1), FText::AsNumber(Snapshot.RelaysBuilt));
	}
}

void UW_WorldRelayPanel::PlacePlate(const FGeometry& MyGeometry)
{
	using namespace WorldRelayPanelLayout;
	const FVector2D ViewSize = MyGeometry.GetLocalSize();
	FVector RelayLocation;
	// Before the first layout the geometry is empty; the next tick places the plate.
	if (GetCanvasSlot(M_Plate) == nullptr || ViewSize.X <= 0.f || ViewSize.Y <= 0.f || not M_FreezeChainManager.IsValid()
		|| not M_FreezeChainManager->TryGetRelayLocation(M_OpenRelaySlot, RelayLocation))
	{
		return;
	}

	bM_HasAnchor = WorldMapScreenProjection::ProjectWorldToWidgetLocal(
		M_WorldPlayerController.Get(), this, MyGeometry, RelayLocation, M_AnchorPosition);
	const FVector2D WantedTopLeft = bM_HasAnchor
		                                ? WorldBuildSiteHelpers::GetPanelTopLeft(
			                                M_AnchorPosition, M_PlateSize, ViewSize, GapToRelay, ScreenMargin,
			                                WorldMapScreenProjection::CampaignTopBarHeight)
		                                : (ViewSize - M_PlateSize) * 0.5;
	// On whole units, so the plate's texts stay sharp while it follows the relay.
	const FVector2D PlateTopLeft(FMath::RoundToDouble(WantedTopLeft.X), FMath::RoundToDouble(WantedTopLeft.Y));
	SetCanvasGeometryIfChanged(M_Plate, PlateTopLeft, M_PlateSize);
	const FVector2D BackingMargin(BackingInset);
	SetCanvasGeometryIfChanged(M_PlateBacking, PlateTopLeft + BackingMargin, M_PlateSize - BackingMargin * 2.);
	PlaceStem(PlateTopLeft);
}

void UW_WorldRelayPanel::PlaceStem(const FVector2D& PlateTopLeft)
{
	using namespace WorldRelayPanelLayout;
	UCanvasPanelSlot* const StemSlot = GetCanvasSlot(M_Stem);
	if (StemSlot == nullptr)
	{
		return;
	}

	// Hung from the rim you see, not from the plate's box, or the frame's shadow would leave a gap.
	const FVector2D FrameMargin(FrameShadowMargin);
	const FWorldBuildSiteStem Stem = bM_HasAnchor
		                                 ? WorldBuildSiteHelpers::GetStemPlacement(
			                                 M_AnchorPosition, PlateTopLeft + FrameMargin,
			                                 M_PlateSize - FrameMargin * 2., StemCornerInset, StemRelayClearance)
		                                 : FWorldBuildSiteStem();
	M_Stem->SetVisibility(Stem.bIsShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (not Stem.bIsShown)
	{
		return;
	}

	StemSlot->SetPosition(Stem.Start - FVector2D(StemWidth * 0.5f, 0.f));
	StemSlot->SetSize(FVector2D(StemWidth, Stem.Length));
	M_Stem->SetRenderTransformAngle(Stem.AngleDegrees);
}

void UW_WorldRelayPanel::HandleAttackClicked()
{
	if (not bM_IsOpen || not GetIsValidWorldPlayerController())
	{
		return;
	}

	// The launch saves the campaign and opens the mission level; the panel goes with the map.
	const int32 RelaySlot = M_OpenRelaySlot;
	ClosePanel();
	M_WorldPlayerController->LaunchOperationAgainstRelay(RelaySlot);
}

void UW_WorldRelayPanel::HandleFreezeChainChanged(const FWorldFreezeChainSnapshot& /*Snapshot*/)
{
	if (bM_IsOpen)
	{
		RefreshContent();
	}
}

FEventReply UW_WorldRelayPanel::HandlePlateMouseDown(FGeometry /*MyGeometry*/, const FPointerEvent& /*MouseEvent*/)
{
	return FEventReply(true);
}

bool UW_WorldRelayPanel::GetIsValidWorldPlayerController() const
{
	if (M_WorldPlayerController.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, TEXT("M_WorldPlayerController"), TEXT("UW_WorldRelayPanel::GetIsValidWorldPlayerController"), this);
	return false;
}

bool UW_WorldRelayPanel::GetIsValidFreezeChainManager() const
{
	if (M_FreezeChainManager.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, TEXT("M_FreezeChainManager"), TEXT("UW_WorldRelayPanel::GetIsValidFreezeChainManager"), this);
	return false;
}
