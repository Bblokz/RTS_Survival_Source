// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_SkirmishSetupMenu.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/UnitVariantSelectionWidgetHelpers.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/LobbyProfile/W_LobbyProfile.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/SurvivalMode/UI/SurvivalUiStyle.h"

#define LOCTEXT_NAMESPACE "SkirmishSetupMenu"

namespace SkirmishSetupMenuLayout
{
	// Sizes on the 1920x1080 layout; the DPI curve scales them (about 0.67 at 1280x720).
	constexpr float ColumnGap = 12.f;
	// Panel sizes as rivet gaps across and rope turns down (RTSSteel::PanelSize): 278, 608 and 938 wide.
	constexpr int32 MapsGaps = 1;
	constexpr int32 PreviewGaps = 4;
	constexpr int32 PlayersGaps = 7;
	constexpr int32 PanelTurns = 100;
	constexpr float MapCardHeight = 78.f;
	constexpr float MapCardGap = 8.f;
	const FMargin MapCardPadding(16.f, 8.f, 14.f, 8.f);
	constexpr float PreviewSize = RTSSteel::MapPictureSize;
	constexpr int32 SectionLetterSpacing = 160;
	constexpr float MarkerSize = 38.f;
	// Player table: one line per player, the same column widths in the caption line and every row.
	constexpr float NumberColumnWidth = 22.f;
	constexpr float PlayerColumnWidth = 96.f;
	constexpr float SideColumnWidth = 168.f;
	constexpr float PersonalityColumnWidth = 138.f;
	constexpr float FocusColumnWidth = 168.f;
	constexpr float TeamColumnWidth = 64.f;
	constexpr float StartColumnWidth = 142.f;
	constexpr float CellSpacing = 4.f;
	constexpr float RowHeight = 62.f;
	constexpr float RowGap = 8.f;
	const FMargin RowPadding(9.f, 9.f, 6.f, 9.f);
	constexpr float StripeGap = 4.f;
	constexpr float FieldTextLeft = 7.f;
	// The arrow drawn into the field starts here, counted from the right.
	constexpr float FieldTextRight = 30.f;
	constexpr int32 FieldFontSize = 14;
	constexpr int32 CaptionLetterSpacing = 60;
	// Dropdown popup: option list, and the description box beside it for kinds that have descriptions.
	constexpr float DropdownMinListWidth = 150.f;
	constexpr float DropdownDescriptionWidth = 270.f;
	constexpr float DropdownScreenMargin = 8.f;
	constexpr float DropdownFieldGap = 2.f;
	constexpr float DropdownDividerGap = 8.f;
	constexpr int32 DropdownFontSize = 15;
	constexpr int32 DropdownCatcherZ = 50;
	constexpr int32 DropdownPopupZ = 51;
	// Frames to wait for a field's geometry before giving up on its popup.
	constexpr int32 DropdownMaxWaitFrames = 10;
	constexpr float ButtonWidth = 246.f;
	constexpr int32 CardTitleFontSize = 18;
	constexpr int32 ValueFontSize = 16;
	// Smallest text on the screen: about 9.4 px at 720p.
	constexpr int32 SmallFontSize = 14;
	constexpr int32 MarkerFontSize = 18;

	const FLinearColor EmptyMarkerColor(0.16f, 0.17f, 0.18f, 0.92f);
	// Steel parts without a hovered picture rest a little darker and light up to their own colour.
	const FLinearColor RestTint(0.8f, 0.8f, 0.8f, 1.f);
	const FLinearColor ClosedTint(0.55f, 0.55f, 0.55f, 1.f);

	FSlateBrush MakeRoundedBrush(const FLinearColor& Fill, const FLinearColor& Outline, const float Radius,
	                             const float OutlineWidth)
	{
		FSlateBrush Brush = RTSSteel::RoundedBrush(Fill, Outline);
		Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
		Brush.OutlineSettings.Width = OutlineWidth;
		return Brush;
	}

	/** @brief Style of a steel card that is itself the button: brighter under the mouse. */
	FButtonStyle MakeCardStyle(UMaterialInterface* Material, const FLinearColor& Rest)
	{
		return RTSSteel::ButtonLook(RTSSteel::SliceBrush(Material, Rest), RTSSteel::SliceBrush(Material),
		                            RTSSteel::SliceBrush(Material, RestTint));
	}

	FButtonStyle MakeMarkerStyle(const FLinearColor& Fill, const bool bSelected)
	{
		const FLinearColor Outline = bSelected ? FLinearColor::White : FLinearColor(0.f, 0.f, 0.f, 0.85f);
		const float Width = bSelected ? 3.f : 2.f;
		const float Radius = MarkerSize * 0.5f;
		FButtonStyle Style;
		Style.SetNormal(MakeRoundedBrush(Fill, Outline, Radius, Width));
		Style.SetHovered(MakeRoundedBrush(Fill * 1.25f, FLinearColor::White, Radius, Width));
		Style.SetPressed(MakeRoundedBrush(Fill * 0.8f, FLinearColor::White, Radius, Width));
		Style.SetNormalPadding(FMargin(0.f));
		Style.SetPressedPadding(FMargin(0.f));
		return Style;
	}
}

// ------------------------------------------------------------------------------------------------ Button

USkirmishSetupButton::USkirmishSetupButton(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Lobby buttons never take keyboard focus, so the menu keeps Escape.
	InitIsFocusable(false);
}

void USkirmishSetupButton::InitSetupButton(UW_SkirmishSetupMenu* Menu, const ESkirmishSetupAction Action,
                                           const int32 Index, const int32 Delta)
{
	M_Menu = Menu;
	M_Action = Action;
	M_Index = Index;
	M_Delta = Delta;
	OnClicked.AddDynamic(this, &USkirmishSetupButton::HandleClicked);
	OnHovered.AddDynamic(this, &USkirmishSetupButton::HandleHovered);
}

void USkirmishSetupButton::HandleClicked()
{
	if (M_Menu.IsValid())
	{
		M_Menu->HandleAction(M_Action, M_Index, M_Delta);
	}
}

void USkirmishSetupButton::HandleHovered()
{
	if (M_Menu.IsValid())
	{
		M_Menu->HandleHover(M_Action, M_Index, M_Delta);
	}
}

// ------------------------------------------------------------------------------------------------ Setup

void UW_SkirmishSetupMenu::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	M_Skin.Load();
	BuildTree();
}

void UW_SkirmishSetupMenu::InitSetupMenu(const TArray<USkirmishMapDefinition*>& Maps,
                                         const FSkirmishMatchSetup& StartSetup)
{
	M_Maps.Reset();
	for (USkirmishMapDefinition* Map : Maps)
	{
		M_Maps.Add(Map);
	}
	M_Setup = StartSetup;
	if (GetSelectedMapIndex() == INDEX_NONE && not M_Maps.IsEmpty())
	{
		M_Setup = M_Maps[0]->MakeDefaultSetup();
	}
	M_SelectedSlot = FMath::Max(M_Setup.GetHumanSlotIndex(), 0);
	M_HiddenMenus.Hide(*this);
	SetIsFocusable(true);
	SetKeyboardFocus();
	Refresh();
}

void UW_SkirmishSetupMenu::NativeDestruct()
{
	M_HiddenMenus.Restore();
	Super::NativeDestruct();
}

FRTSSteelParts UW_SkirmishSetupMenu::Parts() const
{
	return FRTSSteelParts{*WidgetTree, M_Skin};
}

int32 UW_SkirmishSetupMenu::GetSelectedMapIndex() const
{
	for (int32 Index = 0; Index < M_Maps.Num(); ++Index)
	{
		if (M_Maps[Index] && M_Maps[Index] == M_Setup.MapDefinition.Get())
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

const USkirmishMapDefinition* UW_SkirmishSetupMenu::GetSelectedMap() const
{
	const int32 Index = GetSelectedMapIndex();
	return M_Maps.IsValidIndex(Index) ? M_Maps[Index].Get() : nullptr;
}

UTextBlock* UW_SkirmishSetupMenu::MakeText(const FText& Text, const int32 Size, const FSlateColor& Color,
                                           const bool bBold)
{
	return Parts().MakeText(Text, Size, Color, bBold);
}

// ------------------------------------------------------------------------------------------------ Tree

void UW_SkirmishSetupMenu::BuildTree()
{
	using namespace SkirmishSetupMenuLayout;
	if (not WidgetTree)
	{
		return;
	}
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;
	M_Root = Root;

	// A light shade only: the menu battle stays visible round the steel.
	UBorder* Shade = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Shade"));
	const FSurvivalUiStyle* Style = M_Skin.Style();
	if (Style && IsValid(Style->ScreenShade.GetResourceObject()))
	{
		Shade->SetBrush(Style->ScreenShade);
	}
	else
	{
		Shade->SetBrushColor(RTSSteel::MenuShade);
	}
	UCanvasPanelSlot* ShadeSlot = Root->AddChildToCanvas(Shade);
	ShadeSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	ShadeSlot->SetOffsets(FMargin(0.f));

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Column"));
	UCanvasPanelSlot* ColumnSlot = Root->AddChildToCanvas(Column);
	ColumnSlot->SetAnchors(FAnchors(0.5f, 0.5f));
	ColumnSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	ColumnSlot->SetAutoSize(true);

	Column->AddChildToVerticalBox(BuildHeader())->SetHorizontalAlignment(HAlign_Center);

	UHorizontalBox* Body = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Body"));
	UVerticalBoxSlot* BodySlot = Column->AddChildToVerticalBox(Body);
	BodySlot->SetPadding(FMargin(0.f, RTSSteel::SectionGap, 0.f, 0.f));
	Body->AddChildToHorizontalBox(BuildMapColumn())->SetPadding(FMargin(0.f, 0.f, ColumnGap, 0.f));
	Body->AddChildToHorizontalBox(BuildPreviewColumn())->SetPadding(FMargin(0.f, 0.f, ColumnGap, 0.f));
	Body->AddChildToHorizontalBox(BuildPlayersColumn());

	Column->AddChildToVerticalBox(BuildFooter())->SetPadding(FMargin(0.f, RTSSteel::SectionGap, 0.f, 0.f));
}

UWidget* UW_SkirmishSetupMenu::BuildHeader()
{
	UTextBlock* Subtitle = nullptr;
	UWidget* Plate = Parts().MakeTitlePlate(LOCTEXT("Title", "SKIRMISH"), Subtitle);
	M_MatchLabel = Subtitle;
	return Plate;
}

UWidget* UW_SkirmishSetupMenu::BuildMapColumn()
{
	using namespace SkirmishSetupMenuLayout;
	UVerticalBox* Body = nullptr;
	UWidget* Panel = Parts().MakePanel(LOCTEXT("MapsHeading", "MAPS"), FText::GetEmpty(),
	                                   RTSSteel::PanelSize(MapsGaps, PanelTurns), Body);
	M_MapList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MapList"));
	Body->AddChildToVerticalBox(M_MapList);
	return Panel;
}

UWidget* UW_SkirmishSetupMenu::BuildPreviewColumn()
{
	using namespace SkirmishSetupMenuLayout;
	UVerticalBox* Body = nullptr;
	UTextBlock* TitleText = nullptr;
	UTextBlock* CountText = nullptr;
	UWidget* Panel = Parts().MakePanel(FText::GetEmpty(), FText::GetEmpty(), RTSSteel::PanelSize(PreviewGaps, PanelTurns),
	                                   Body, &TitleText, &CountText);
	M_MapTitle = TitleText;
	M_PreviewCountText = CountText;
	M_PreviewCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("PreviewCanvas"));
	Body->AddChildToVerticalBox(Parts().MakeMapFrame(*M_PreviewCanvas))->SetHorizontalAlignment(HAlign_Center);
	M_MapDescription = MakeText(FText::GetEmpty(), SmallFontSize, M_Skin.Muted(), false);
	M_MapDescription->SetAutoWrapText(true);
	Body->AddChildToVerticalBox(M_MapDescription)->SetPadding(FMargin(8.f, 4.f, 8.f, 0.f));
	return Panel;
}

UWidget* UW_SkirmishSetupMenu::BuildPlayersColumn()
{
	using namespace SkirmishSetupMenuLayout;
	UVerticalBox* Body = nullptr;
	UWidget* Panel = Parts().MakePanel(LOCTEXT("PlayersHeading", "PLAYERS"), FText::GetEmpty(),
	                                   RTSSteel::PanelSize(PlayersGaps, PanelTurns), Body);
	// Captions line up with the row cells: same left inset as the rows' content.
	Body->AddChildToVerticalBox(BuildColumnCaptions())->SetPadding(FMargin(RowPadding.Left, 2.f, RowPadding.Right, 4.f));
	M_Rows = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Rows"));
	Body->AddChildToVerticalBox(M_Rows);
	USpacer* Spacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
	Body->AddChildToVerticalBox(Spacer)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	UTextBlock* Hint = MakeText(LOCTEXT("Hint", "Click a player's row, then a marker on the map to start there. Players "
	                                    "on the same team are allies."),
	                            SmallFontSize, M_Skin.Muted(), false);
	Hint->SetAutoWrapText(true);
	Body->AddChildToVerticalBox(Hint)->SetPadding(FMargin(12.f, 8.f, 12.f, 6.f));
	return Panel;
}

UWidget* UW_SkirmishSetupMenu::BuildFooter()
{
	using namespace SkirmishSetupMenuLayout;
	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Footer"));
	Footer->AddChildToHorizontalBox(BuildTextButton(LOCTEXT("Back", "BACK"), ESkirmishSetupAction::Back, false))
	      ->SetVerticalAlignment(VAlign_Center);
	constexpr float ButtonGap = 8.f;
	UHorizontalBoxSlot* ProfileSlot = Footer->AddChildToHorizontalBox(
		BuildTextButton(LOCTEXT("EditProfile", "EDIT PROFILE"), ESkirmishSetupAction::Profile, false));
	ProfileSlot->SetVerticalAlignment(VAlign_Center);
	ProfileSlot->SetPadding(FMargin(ButtonGap, 0.f, 0.f, 0.f));
	M_ErrorText = MakeText(FText::GetEmpty(), ValueFontSize, M_Skin.Warning());
	M_ErrorText->SetJustification(ETextJustify::Center);
	UHorizontalBoxSlot* ErrorSlot = Footer->AddChildToHorizontalBox(M_ErrorText);
	ErrorSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ErrorSlot->SetVerticalAlignment(VAlign_Center);
	ErrorSlot->SetPadding(FMargin(16.f, 0.f));
	USkirmishSetupButton* Continue = nullptr;
	Footer->AddChildToHorizontalBox(BuildTextButton(LOCTEXT("Continue", "CONTINUE"), ESkirmishSetupAction::Continue,
	                                                true, &Continue))
	      ->SetVerticalAlignment(VAlign_Center);
	M_ContinueButton = Continue;
	return Footer;
}

UWidget* UW_SkirmishSetupMenu::BuildTextButton(const FText& Label, const ESkirmishSetupAction Action,
                                               const bool bConfirm, USkirmishSetupButton** OutButton)
{
	using namespace SkirmishSetupMenuLayout;
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetWidthOverride(ButtonWidth);
	Box->SetHeightOverride(RTSSteel::ButtonHeight);
	USkirmishSetupButton* Button = WidgetTree->ConstructWidget<USkirmishSetupButton>(USkirmishSetupButton::StaticClass());
	Button->SetStyle(RTSSteel::ButtonLook(bConfirm ? M_Skin.ConfirmButton : M_Skin.Button));
	Button->InitSetupButton(this, Action, INDEX_NONE, 0);
	Box->SetContent(Button);
	UTextBlock* Text = MakeText(Label, UnitVariantSelectionWidgets::ButtonFontSize,
	                            M_Skin.Bright());
	Button->SetContent(Text);
	if (UButtonSlot* TextSlot = Cast<UButtonSlot>(Text->Slot))
	{
		TextSlot->SetPadding(RTSSteel::ButtonPadding);
		TextSlot->SetHorizontalAlignment(HAlign_Center);
		TextSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (OutButton)
	{
		*OutButton = Button;
	}
	return Box;
}

// ------------------------------------------------------------------------------------------------ Refresh

void UW_SkirmishSetupMenu::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (bM_NeedsRefresh)
	{
		// Rebuilt a frame after the click, never inside the clicked button's own event.
		bM_NeedsRefresh = false;
		CloseDropdown();
		Refresh();
		return;
	}
	TickDropdown();
}

void UW_SkirmishSetupMenu::TickDropdown()
{
	using namespace SkirmishSetupMenuLayout;
	if (M_Dropdown.bM_PendingClose)
	{
		CloseDropdown();
		return;
	}
	if (not M_Dropdown.bM_PendingOpen)
	{
		return;
	}
	// The field already stands on screen (opening rebuilds nothing), so its geometry is known; wait if it is not yet.
	if (TryBuildDropdownPopup())
	{
		M_Dropdown.bM_PendingOpen = false;
		return;
	}
	if (++M_Dropdown.M_WaitedFrames > DropdownMaxWaitFrames)
	{
		CloseDropdown();
	}
}

void UW_SkirmishSetupMenu::Refresh()
{
	RefreshMapList();
	RefreshPreview();
	RefreshRows();
	RefreshFooter();
}

void UW_SkirmishSetupMenu::RefreshMapList()
{
	using namespace SkirmishSetupMenuLayout;
	if (not IsValid(M_MapList))
	{
		return;
	}
	M_MapList->ClearChildren();
	const int32 Selected = GetSelectedMapIndex();
	for (int32 Index = 0; Index < M_Maps.Num(); ++Index)
	{
		const USkirmishMapDefinition* Map = M_Maps[Index];
		if (not IsValid(Map))
		{
			continue;
		}
		const bool bSelected = Index == Selected;
		USizeBox* CardBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		CardBox->SetMinDesiredHeight(MapCardHeight);
		USkirmishSetupButton* Card = WidgetTree->ConstructWidget<USkirmishSetupButton>(USkirmishSetupButton::StaticClass());
		Card->SetStyle(MakeCardStyle(bSelected ? M_Skin.RowOwn : M_Skin.Row, RestTint));
		Card->InitSetupButton(this, ESkirmishSetupAction::SelectMap, Index, 0);
		CardBox->SetContent(Card);
		UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Card->SetContent(Content);
		if (UButtonSlot* ContentSlot = Cast<UButtonSlot>(Content->Slot))
		{
			ContentSlot->SetPadding(MapCardPadding);
			ContentSlot->SetHorizontalAlignment(HAlign_Fill);
			ContentSlot->SetVerticalAlignment(VAlign_Center);
		}
		UTextBlock* MapName = MakeText(Map->DisplayName, CardTitleFontSize, bSelected ? M_Skin.Accent() : M_Skin.Bright());
		MapName->SetAutoWrapText(true);
		Content->AddChildToVerticalBox(MapName);
		const FText Players = FText::Format(LOCTEXT("MapPlayers", "{0} players  -  {1}"), Map->GetMaxPlayers(),
		                                    Map->GetSupportsTeams()
			                                    ? LOCTEXT("TeamsYes", "free for all or teams")
			                                    : LOCTEXT("TeamsNo", "duel"));
		UTextBlock* PlayersText = MakeText(Players, SmallFontSize,
		                                   M_Skin.Muted(), false);
		PlayersText->SetAutoWrapText(true);
		Content->AddChildToVerticalBox(PlayersText)->SetPadding(FMargin(0.f, 2.f, 0.f, 0.f));
		M_MapList->AddChildToVerticalBox(CardBox)->SetPadding(FMargin(0.f, Index == 0 ? 0.f : MapCardGap, 0.f, 0.f));
	}
}

void UW_SkirmishSetupMenu::RefreshPreview()
{
	using namespace SkirmishSetupMenuLayout;
	if (not IsValid(M_PreviewCanvas))
	{
		return;
	}
	M_PreviewCanvas->ClearChildren();
	const USkirmishMapDefinition* Map = GetSelectedMap();
	if (not Map)
	{
		return;
	}
	const FVector2D Size(PreviewSize, PreviewSize);
	if (UTexture2D* Texture = Map->PreviewImage.LoadSynchronous())
	{
		UImage* Image = Parts().MakeImage(RTSSteel::WholeBrush(Texture));
		UCanvasPanelSlot* ImageSlot = M_PreviewCanvas->AddChildToCanvas(Image);
		ImageSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		ImageSlot->SetOffsets(FMargin(0.f));
	}
	for (int32 Position = 0; Position < Map->GetMaxPlayers(); ++Position)
	{
		BuildStartMarker(Position, Size);
	}
	if (IsValid(M_MapTitle))
	{
		M_MapTitle->SetText(Map->DisplayName);
	}
	if (IsValid(M_MapDescription))
	{
		M_MapDescription->SetText(Map->Description);
	}
	if (IsValid(M_PreviewCountText))
	{
		M_PreviewCountText->SetText(FText::Format(LOCTEXT("PreviewCount", "{0} PLAYERS"), Map->GetMaxPlayers()));
	}
}

UWidget* UW_SkirmishSetupMenu::BuildStartMarker(const int32 StartPosition, const FVector2D& PreviewSize)
{
	using namespace SkirmishSetupMenuLayout;
	const USkirmishMapDefinition* Map = GetSelectedMap();
	const FSkirmishStartPosition& Start = Map->StartPositions[StartPosition];
	const FVector2D Centre = Map->WorldToPreviewUV(Start.Location) * PreviewSize;
	const int32 SlotIndex = GetSlotOnStart(StartPosition);
	const bool bTaken = SlotIndex != INDEX_NONE;

	USizeBox* MarkerBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	MarkerBox->SetWidthOverride(MarkerSize);
	MarkerBox->SetHeightOverride(MarkerSize);
	USkirmishSetupButton* Marker = WidgetTree->ConstructWidget<USkirmishSetupButton>(USkirmishSetupButton::StaticClass());
	Marker->SetStyle(MakeMarkerStyle(bTaken ? SkirmishSetup::GetSlotColor(SlotIndex) : EmptyMarkerColor,
	                                 bTaken && SlotIndex == M_SelectedSlot));
	Marker->InitSetupButton(this, ESkirmishSetupAction::ClickStartMarker, StartPosition, 0);
	Marker->SetToolTipText(FText::Format(LOCTEXT("MarkerTip", "{0}: click to start the selected player here."),
	                                     Start.DisplayName));
	MarkerBox->SetContent(Marker);
	UTextBlock* Number = MakeText(bTaken ? FText::AsNumber(SlotIndex + 1) : LOCTEXT("FreeMarker", "+"), MarkerFontSize,
	                              FSlateColor(FLinearColor::White));
	Number->SetJustification(ETextJustify::Center);
	Marker->SetContent(Number);
	if (UButtonSlot* NumberSlot = Cast<UButtonSlot>(Number->Slot))
	{
		NumberSlot->SetHorizontalAlignment(HAlign_Center);
		NumberSlot->SetVerticalAlignment(VAlign_Center);
		NumberSlot->SetPadding(FMargin(0.f));
	}
	UCanvasPanelSlot* MarkerSlot = M_PreviewCanvas->AddChildToCanvas(MarkerBox);
	MarkerSlot->SetAutoSize(true);
	MarkerSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	MarkerSlot->SetPosition(Centre);
	MarkerSlot->SetZOrder(2);

	// Name plate under the marker: who starts here, or the position's name while it is free.
	const FText PlateText = bTaken
		                        ? FText::Format(LOCTEXT("PlateTaken", "{0}  -  {1}"), GetSlotName(SlotIndex), Start.DisplayName)
		                        : Start.DisplayName;
	UBorder* Plate = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Plate->SetBrush(RTSSteel::RoundedBrush(RTSSteel::PlainFill, bTaken ? SkirmishSetup::GetSlotColor(SlotIndex)
		                                                                    : RTSSteel::PlainRim));
	Plate->SetPadding(FMargin(8.f, 2.f));
	Plate->SetVisibility(ESlateVisibility::HitTestInvisible);
	Plate->SetContent(MakeText(PlateText, SmallFontSize, bTaken ? M_Skin.Bright() : M_Skin.Muted()));
	UCanvasPanelSlot* PlateSlot = M_PreviewCanvas->AddChildToCanvas(Plate);
	PlateSlot->SetAutoSize(true);
	// Plates of markers on the lower half go above the marker, so they never leave the picture.
	const bool bPlateAbove = Centre.Y > PreviewSize.Y * 0.5;
	PlateSlot->SetAlignment(FVector2D(0.5f, bPlateAbove ? 1.f : 0.f));
	PlateSlot->SetPosition(Centre + FVector2D(0.0, bPlateAbove ? -(MarkerSize * 0.5 + 4.0) : MarkerSize * 0.5 + 4.0));
	PlateSlot->SetZOrder(1);
	return MarkerBox;
}

void UW_SkirmishSetupMenu::RefreshRows()
{
	using namespace SkirmishSetupMenuLayout;
	if (not IsValid(M_Rows))
	{
		return;
	}
	M_Rows->ClearChildren();
	M_DropdownFields.Reset();
	for (int32 SlotIndex = 0; SlotIndex < M_Setup.Slots.Num(); ++SlotIndex)
	{
		M_Rows->AddChildToVerticalBox(BuildSlotRow(SlotIndex))->SetPadding(FMargin(0.f, SlotIndex == 0 ? 0.f : RowGap, 0.f, 0.f));
	}
}

UWidget* UW_SkirmishSetupMenu::BuildColumnCaptions()
{
	using namespace SkirmishSetupMenuLayout;
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ColumnCaptions"));
	const auto AddCaption = [&](const FText& Caption, const float Width)
	{
		UTextBlock* Text = MakeText(Caption, SmallFontSize, M_Skin.Muted());
		Text->SetFont(UnitVariantSelectionWidgets::MakeFont(FCoreStyle::GetDefaultFontStyle("Bold", SmallFontSize),
		                                                    SmallFontSize, CaptionLetterSpacing));
		USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Box->SetWidthOverride(Width);
		Box->SetContent(Text);
		if (USizeBoxSlot* TextSlot = Cast<USizeBoxSlot>(Text->Slot))
		{
			TextSlot->SetPadding(FMargin(FieldTextLeft, 0.f, 0.f, 0.f));
		}
		Line->AddChildToHorizontalBox(Box)->SetPadding(FMargin(0.f, 0.f, CellSpacing, 0.f));
	};
	AddCaption(FText::GetEmpty(), RTSSteel::StripeWidth + StripeGap - CellSpacing);
	AddCaption(FText::GetEmpty(), NumberColumnWidth);
	AddCaption(LOCTEXT("ColPlayer", "PLAYER"), PlayerColumnWidth);
	AddCaption(LOCTEXT("ColSide", "SIDE"), SideColumnWidth);
	AddCaption(LOCTEXT("ColPersonality", "PERSONALITY"), PersonalityColumnWidth);
	AddCaption(LOCTEXT("ColFocus", "BUILD FOCUS"), FocusColumnWidth);
	AddCaption(LOCTEXT("ColTeam", "TEAM"), TeamColumnWidth);
	AddCaption(LOCTEXT("ColStart", "START"), StartColumnWidth);
	return Line;
}

UWidget* UW_SkirmishSetupMenu::BuildSlotRow(const int32 SlotIndex)
{
	using namespace SkirmishSetupMenuLayout;
	// The row is the button and the cells are its content: clicks on a cell that is no field bubble up to the row.
	const FName RowName = MakeUniqueObjectName(WidgetTree, USkirmishSetupButton::StaticClass(),
	                                           *FString::Printf(TEXT("SkRow_S%d"), SlotIndex));
	USizeBox* RowBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	RowBox->SetHeightOverride(RowHeight);
	USkirmishSetupButton* Row = WidgetTree->ConstructWidget<USkirmishSetupButton>(USkirmishSetupButton::StaticClass(), RowName);
	RowBox->SetContent(Row);
	const bool bOpen = M_Setup.Slots[SlotIndex].GetIsOccupied();
	Row->SetStyle(MakeCardStyle(SlotIndex == M_SelectedSlot ? M_Skin.RowOwn : M_Skin.Row, bOpen ? RestTint : ClosedTint));
	Row->InitSetupButton(this, ESkirmishSetupAction::SelectSlot, SlotIndex, 0);
	Row->SetToolTipText(LOCTEXT("RowTip", "Select this player, then click a marker on the map."));
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Row->SetContent(Line);
	if (UButtonSlot* LineSlot = Cast<UButtonSlot>(Line->Slot))
	{
		LineSlot->SetPadding(RowPadding);
		LineSlot->SetHorizontalAlignment(HAlign_Fill);
		LineSlot->SetVerticalAlignment(VAlign_Fill);
	}
	// The player's colour as on the map marker; a closed slot leaves the stripe bare steel.
	constexpr bool bShine = false;
	UHorizontalBoxSlot* StripeSlot = Line->AddChildToHorizontalBox(
		Parts().MakeStripe(bOpen ? SkirmishSetup::GetSlotColor(SlotIndex) : FLinearColor::Transparent, bShine));
	StripeSlot->SetVerticalAlignment(VAlign_Fill);
	StripeSlot->SetPadding(FMargin(0.f, 0.f, StripeGap, 0.f));
	UTextBlock* Number = MakeText(FText::AsNumber(SlotIndex + 1), ValueFontSize, bOpen ? M_Skin.Bright() : M_Skin.Muted());
	Number->SetJustification(ETextJustify::Center);
	AddCell(Line, Number, NumberColumnWidth);
	AddSlotCells(Line, SlotIndex);
	return RowBox;
}

void UW_SkirmishSetupMenu::AddSlotCells(UHorizontalBox* Line, const int32 SlotIndex)
{
	using namespace SkirmishSetupMenuLayout;
	const USkirmishMapDefinition* Map = GetSelectedMap();
	const FSkirmishSlotSetup& SlotSetup = M_Setup.Slots[SlotIndex];
	const bool bAI = SlotSetup.Occupant == ESkirmishSlotOccupant::AI;
	const bool bOpen = SlotSetup.GetIsOccupied();
	const bool bTeams = Map && Map->GetSupportsTeams();
	const FText None = LOCTEXT("NoValue", "-");

	AddCell(Line, SlotSetup.Occupant == ESkirmishSlotOccupant::Human
		              ? BuildFixedCell(SkirmishSetup::GetOccupantName(SlotSetup.Occupant), true)
		              : BuildDropdownField(ESkirmishSetupAction::SetOccupant, SlotIndex,
		                                   SkirmishSetup::GetOccupantName(SlotSetup.Occupant)), PlayerColumnWidth);
	AddCell(Line, bOpen
		              ? BuildDropdownField(ESkirmishSetupAction::SetFaction, SlotIndex,
		                                   bAI ? SkirmishSetup::GetAIFactionName(SlotSetup.AIFaction)
		                                       : SkirmishSetup::GetHumanSideName(SlotSetup.bHumanUsesShieldRails))
		              : BuildFixedCell(None, false), SideColumnWidth);
	AddCell(Line, bAI
		              ? BuildDropdownField(ESkirmishSetupAction::SetPersonality, SlotIndex,
		                                   SkirmishSetup::GetPersonalityName(SlotSetup.Personality))
		              : BuildFixedCell(None, false), PersonalityColumnWidth);
	AddCell(Line, bAI
		              ? BuildDropdownField(ESkirmishSetupAction::SetFocus, SlotIndex,
		                                   SkirmishSetup::GetBuildFocusName(SlotSetup.BuildFocus))
		              : BuildFixedCell(None, false), FocusColumnWidth);
	AddCell(Line, bOpen && bTeams
		              ? BuildDropdownField(ESkirmishSetupAction::SetTeam, SlotIndex, SkirmishSetup::GetTeamName(SlotSetup.Team))
		              : BuildFixedCell(None, false), TeamColumnWidth);
	AddCell(Line, bOpen
		              ? BuildDropdownField(ESkirmishSetupAction::SetStart, SlotIndex, GetStartName(SlotSetup.StartPosition))
		              : BuildFixedCell(None, false), StartColumnWidth);
}

void UW_SkirmishSetupMenu::AddCell(UHorizontalBox* Line, UWidget* Content, const float Width)
{
	using namespace SkirmishSetupMenuLayout;
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetWidthOverride(Width);
	Box->SetContent(Content);
	UHorizontalBoxSlot* CellSlot = Line->AddChildToHorizontalBox(Box);
	CellSlot->SetPadding(FMargin(0.f, 0.f, CellSpacing, 0.f));
	CellSlot->SetVerticalAlignment(VAlign_Center);
}

UWidget* UW_SkirmishSetupMenu::BuildDropdownField(const ESkirmishSetupAction Kind, const int32 SlotIndex,
                                                  const FText& Value)
{
	using namespace SkirmishSetupMenuLayout;
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetHeightOverride(RTSSteel::FieldHeight);
	const FName FieldName = MakeUniqueObjectName(WidgetTree, USkirmishSetupButton::StaticClass(),
	                                             *FString::Printf(TEXT("SkDd_%s_S%d"), GetDropdownKindName(Kind), SlotIndex));
	USkirmishSetupButton* Field = WidgetTree->ConstructWidget<USkirmishSetupButton>(USkirmishSetupButton::StaticClass(), FieldName);
	Field->SetStyle(RTSSteel::ButtonLook(RTSSteel::SliceBrush(M_Skin.Combo), RTSSteel::SliceBrush(M_Skin.ComboHovered),
	                                     RTSSteel::SliceBrush(M_Skin.ComboPressed)));
	Field->InitSetupButton(this, ESkirmishSetupAction::OpenDropdown, SlotIndex, static_cast<int32>(Kind));
	Box->SetContent(Field);

	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Field->SetContent(Line);
	if (UButtonSlot* LineSlot = Cast<UButtonSlot>(Line->Slot))
	{
		LineSlot->SetPadding(FMargin(0.f));
		LineSlot->SetHorizontalAlignment(HAlign_Fill);
		LineSlot->SetVerticalAlignment(VAlign_Center);
	}
	UTextBlock* ValueText = MakeText(Value, FieldFontSize, M_Skin.Bright(), false);
	ValueText->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	UHorizontalBoxSlot* TextSlot = Line->AddChildToHorizontalBox(ValueText);
	TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TextSlot->SetVerticalAlignment(VAlign_Center);
	TextSlot->SetPadding(FMargin(FieldTextLeft, 0.f, FieldTextRight, 0.f));

	M_DropdownFields.Add(MakeDropdownKey(Kind, SlotIndex), Box);
	return Box;
}

UWidget* UW_SkirmishSetupMenu::BuildFixedCell(const FText& Value, const bool bBright)
{
	using namespace SkirmishSetupMenuLayout;
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetHeightOverride(RTSSteel::FieldHeight);
	UTextBlock* Text = MakeText(Value, FieldFontSize, bBright
		                                                  ? M_Skin.Bright()
		                                                  : M_Skin.Muted(),
	                            bBright);
	Text->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Box->SetContent(Text);
	if (USizeBoxSlot* TextSlot = Cast<USizeBoxSlot>(Text->Slot))
	{
		TextSlot->SetPadding(FMargin(FieldTextLeft, 0.f, 0.f, 0.f));
		TextSlot->SetVerticalAlignment(VAlign_Center);
		TextSlot->SetHorizontalAlignment(HAlign_Left);
	}
	return Box;
}

// ------------------------------------------------------------------------------------------------ Dropdowns

int32 UW_SkirmishSetupMenu::MakeDropdownKey(const ESkirmishSetupAction Kind, const int32 SlotIndex)
{
	constexpr int32 KindStride = 256;
	return static_cast<int32>(Kind) * KindStride + SlotIndex;
}

const TCHAR* UW_SkirmishSetupMenu::GetDropdownKindName(const ESkirmishSetupAction Kind)
{
	switch (Kind)
	{
	case ESkirmishSetupAction::SetOccupant: return TEXT("Player");
	case ESkirmishSetupAction::SetTeam: return TEXT("Team");
	case ESkirmishSetupAction::SetStart: return TEXT("Start");
	case ESkirmishSetupAction::SetFaction: return TEXT("Side");
	case ESkirmishSetupAction::SetPersonality: return TEXT("Personality");
	case ESkirmishSetupAction::SetFocus: return TEXT("Focus");
	default: return TEXT("Other");
	}
}

bool UW_SkirmishSetupMenu::GetIsDropdownKind(const ESkirmishSetupAction Action)
{
	return Action == ESkirmishSetupAction::SetOccupant || Action == ESkirmishSetupAction::SetTeam ||
		Action == ESkirmishSetupAction::SetStart || Action == ESkirmishSetupAction::SetFaction ||
		Action == ESkirmishSetupAction::SetPersonality || Action == ESkirmishSetupAction::SetFocus;
}

void UW_SkirmishSetupMenu::GetDropdownOptions(const ESkirmishSetupAction Kind, const int32 SlotIndex,
                                              TArray<FSkirmishDropdownOption>& OutOptions) const
{
	const USkirmishMapDefinition* Map = GetSelectedMap();
	const int32 MaxPlayers = Map ? Map->GetMaxPlayers() : 0;
	switch (Kind)
	{
	case ESkirmishSetupAction::SetOccupant:
		OutOptions.Add({static_cast<int32>(ESkirmishSlotOccupant::AI), SkirmishSetup::GetOccupantName(ESkirmishSlotOccupant::AI)});
		OutOptions.Add({static_cast<int32>(ESkirmishSlotOccupant::Closed), SkirmishSetup::GetOccupantName(ESkirmishSlotOccupant::Closed)});
		break;
	case ESkirmishSetupAction::SetTeam:
		for (int32 Team = 0; Team <= MaxPlayers; ++Team)
		{
			OutOptions.Add({Team, SkirmishSetup::GetTeamName(Team)});
		}
		break;
	case ESkirmishSetupAction::SetStart:
		for (int32 Position = INDEX_NONE; Position < MaxPlayers; ++Position)
		{
			OutOptions.Add({Position, GetStartName(Position)});
		}
		break;
	case ESkirmishSetupAction::SetFaction:
		if (M_Setup.Slots.IsValidIndex(SlotIndex) && M_Setup.Slots[SlotIndex].Occupant == ESkirmishSlotOccupant::Human)
		{
			for (const bool bUsesRails : {false, true})
			{
				OutOptions.Add({bUsesRails ? 1 : 0, SkirmishSetup::GetHumanSideName(bUsesRails),
				                SkirmishSetup::GetHumanSideDescription(bUsesRails)});
			}
			break;
		}
		for (int32 Value = 0; Value <= static_cast<int32>(ESkirmishAIFaction::Random); ++Value)
		{
			const ESkirmishAIFaction Faction = static_cast<ESkirmishAIFaction>(Value);
			OutOptions.Add({Value, SkirmishSetup::GetAIFactionName(Faction), SkirmishSetup::GetAIFactionDescription(Faction)});
		}
		break;
	case ESkirmishSetupAction::SetPersonality:
		for (int32 Value = 0; Value <= static_cast<int32>(ESkirmishPersonality::Steamroller); ++Value)
		{
			const ESkirmishPersonality Personality = static_cast<ESkirmishPersonality>(Value);
			OutOptions.Add({Value, SkirmishSetup::GetPersonalityName(Personality),
			                SkirmishSetup::GetPersonalityDescription(Personality)});
		}
		break;
	case ESkirmishSetupAction::SetFocus:
		for (int32 Value = 0; Value <= static_cast<int32>(ESkirmishBuildFocus::Turtle); ++Value)
		{
			const ESkirmishBuildFocus Focus = static_cast<ESkirmishBuildFocus>(Value);
			OutOptions.Add({Value, SkirmishSetup::GetBuildFocusName(Focus), SkirmishSetup::GetBuildFocusDescription(Focus)});
		}
		break;
	default:
		break;
	}
}

int32 UW_SkirmishSetupMenu::GetDropdownValue(const ESkirmishSetupAction Kind, const int32 SlotIndex) const
{
	if (not M_Setup.Slots.IsValidIndex(SlotIndex))
	{
		return INDEX_NONE;
	}
	const FSkirmishSlotSetup& SlotSetup = M_Setup.Slots[SlotIndex];
	switch (Kind)
	{
	case ESkirmishSetupAction::SetOccupant: return static_cast<int32>(SlotSetup.Occupant);
	case ESkirmishSetupAction::SetTeam: return SlotSetup.Team;
	case ESkirmishSetupAction::SetStart: return SlotSetup.StartPosition;
	case ESkirmishSetupAction::SetFaction:
		return SlotSetup.Occupant == ESkirmishSlotOccupant::Human
			       ? (SlotSetup.bHumanUsesShieldRails ? 1 : 0)
			       : static_cast<int32>(SlotSetup.AIFaction);
	case ESkirmishSetupAction::SetPersonality: return static_cast<int32>(SlotSetup.Personality);
	case ESkirmishSetupAction::SetFocus: return static_cast<int32>(SlotSetup.BuildFocus);
	default: return INDEX_NONE;
	}
}

bool UW_SkirmishSetupMenu::TryBuildDropdownPopup()
{
	using namespace SkirmishSetupMenuLayout;
	const UWidget* Field = M_DropdownFields.FindRef(MakeDropdownKey(M_Dropdown.Kind, M_Dropdown.SlotIndex));
	if (not IsValid(Field) || not IsValid(M_Root))
	{
		return false;
	}
	const FGeometry& FieldGeometry = Field->GetCachedGeometry();
	const FGeometry& RootGeometry = M_Root->GetCachedGeometry();
	if (FieldGeometry.GetLocalSize().IsNearlyZero() || RootGeometry.GetLocalSize().IsNearlyZero())
	{
		return false;
	}
	const FVector2D FieldTopLeft = RootGeometry.AbsoluteToLocal(FieldGeometry.GetAbsolutePosition());
	const FVector2D FieldBottomRight = RootGeometry.AbsoluteToLocal(FieldGeometry.LocalToAbsolute(FieldGeometry.GetLocalSize()));

	TArray<FSkirmishDropdownOption> Options;
	GetDropdownOptions(M_Dropdown.Kind, M_Dropdown.SlotIndex, Options);
	if (Options.IsEmpty())
	{
		return false;
	}
	const int32 Current = GetDropdownValue(M_Dropdown.Kind, M_Dropdown.SlotIndex);
	const bool bHasDescriptions = not Options[0].Description.IsEmpty();

	M_DropdownCatcher = BuildDropdownCatcher();
	UBorder* Popup = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), MakeUniqueObjectName(WidgetTree, UBorder::StaticClass(), TEXT("SkDdPopup")));
	Popup->SetBrush(RTSSteel::SliceBrush(M_Skin.Menu));
	Popup->SetPadding(RTSSteel::PopupPadding);
	UHorizontalBox* Columns = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Popup->SetContent(Columns);
	Columns->AddChildToHorizontalBox(BuildDropdownList(Options, Current, FMath::Max<double>(DropdownMinListWidth,
		                                                   FieldBottomRight.X - FieldTopLeft.X)));
	if (bHasDescriptions)
	{
		USizeBox* Divider = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Divider->SetWidthOverride(RTSSteel::DividerWidth);
		Divider->SetContent(Parts().MakeImage(RTSSteel::RoundedBrush(RTSSteel::DividerColour, RTSSteel::DividerColour)));
		Columns->AddChildToHorizontalBox(Divider)->SetPadding(FMargin(DropdownDividerGap, 0.f));
		UHorizontalBoxSlot* DescriptionSlot = Columns->AddChildToHorizontalBox(BuildDropdownDescription());
		DescriptionSlot->SetVerticalAlignment(VAlign_Fill);
		ShowDropdownDescription(Current);
	}
	M_DropdownPopup = Popup;
	PlaceDropdownPopup(Popup, FieldTopLeft, FieldBottomRight);
	return true;
}

UWidget* UW_SkirmishSetupMenu::BuildDropdownCatcher()
{
	using namespace SkirmishSetupMenuLayout;
	// Full-screen and invisible: a click outside the popup closes it and changes nothing.
	USkirmishSetupButton* Catcher = WidgetTree->ConstructWidget<USkirmishSetupButton>(
		USkirmishSetupButton::StaticClass(),
		MakeUniqueObjectName(WidgetTree, USkirmishSetupButton::StaticClass(), TEXT("SkDdCatcher")));
	Catcher->SetStyle(RTSSteel::ButtonLook(RTSSteel::EmptyBrush(), RTSSteel::EmptyBrush(), RTSSteel::EmptyBrush()));
	Catcher->InitSetupButton(this, ESkirmishSetupAction::CloseDropdown, INDEX_NONE, 0);
	UCanvasPanelSlot* CatcherSlot = M_Root->AddChildToCanvas(Catcher);
	CatcherSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	CatcherSlot->SetOffsets(FMargin(0.f));
	CatcherSlot->SetZOrder(DropdownCatcherZ);
	return Catcher;
}

UWidget* UW_SkirmishSetupMenu::BuildDropdownList(const TArray<FSkirmishDropdownOption>& Options, const int32 Current,
                                                 const float MinWidth)
{
	using namespace SkirmishSetupMenuLayout;
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetMinDesiredWidth(MinWidth);
	UVerticalBox* List = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Box->SetContent(List);
	const FString BaseName = FString::Printf(TEXT("SkOpt_%s_S%d"), GetDropdownKindName(M_Dropdown.Kind), M_Dropdown.SlotIndex);
	for (const FSkirmishDropdownOption& Option : Options)
	{
		const bool bCurrent = Option.Value == Current;
		USkirmishSetupButton* Entry = WidgetTree->ConstructWidget<USkirmishSetupButton>(
			USkirmishSetupButton::StaticClass(),
			MakeUniqueObjectName(WidgetTree, USkirmishSetupButton::StaticClass(), *BaseName));
		const FSlateBrush Hovered = RTSSteel::SliceBrush(M_Skin.OptionHovered);
		Entry->SetStyle(RTSSteel::ButtonLook(bCurrent ? RTSSteel::SliceBrush(M_Skin.OptionSelected) : RTSSteel::EmptyBrush(),
		                                     Hovered, Hovered));
		Entry->InitSetupButton(this, M_Dropdown.Kind, M_Dropdown.SlotIndex, Option.Value);
		UTextBlock* Text = MakeText(Option.Name, DropdownFontSize, bCurrent
			                                                        ? M_Skin.Accent()
			                                                        : M_Skin.Bright(),
		                            bCurrent);
		Entry->SetContent(Text);
		if (UButtonSlot* TextSlot = Cast<UButtonSlot>(Text->Slot))
		{
			TextSlot->SetPadding(RTSSteel::OptionPadding);
			TextSlot->SetHorizontalAlignment(HAlign_Left);
			TextSlot->SetVerticalAlignment(VAlign_Center);
		}
		List->AddChildToVerticalBox(Entry);
	}
	return Box;
}

UWidget* UW_SkirmishSetupMenu::BuildDropdownDescription()
{
	using namespace SkirmishSetupMenuLayout;
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetWidthOverride(DropdownDescriptionWidth);
	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), MakeUniqueObjectName(WidgetTree, UBorder::StaticClass(), TEXT("SkDdDescription")));
	Panel->SetBrush(RTSSteel::EmptyBrush());
	Panel->SetPadding(FMargin(0.f));
	Panel->SetVerticalAlignment(VAlign_Top);
	Box->SetContent(Panel);
	UVerticalBox* Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Panel->SetContent(Lines);
	M_DropdownTitle = MakeText(FText::GetEmpty(), ValueFontSize, M_Skin.Accent());
	Lines->AddChildToVerticalBox(M_DropdownTitle);
	M_DropdownBody = MakeText(FText::GetEmpty(), SmallFontSize, M_Skin.Bright(),
	                          false);
	M_DropdownBody->SetAutoWrapText(true);
	Lines->AddChildToVerticalBox(M_DropdownBody)->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	return Box;
}

void UW_SkirmishSetupMenu::PlaceDropdownPopup(UWidget* Popup, const FVector2D& FieldTopLeft,
                                              const FVector2D& FieldBottomRight)
{
	using namespace SkirmishSetupMenuLayout;
	UCanvasPanelSlot* PopupSlot = M_Root->AddChildToCanvas(Popup);
	PopupSlot->SetAutoSize(true);
	PopupSlot->SetZOrder(DropdownPopupZ);
	Popup->ForceLayoutPrepass();
	const FVector2D PopupSize = Popup->GetDesiredSize();
	const FVector2D RootSize = M_Root->GetCachedGeometry().GetLocalSize();
	const double MaxX = FMath::Max<double>(DropdownScreenMargin, RootSize.X - PopupSize.X - DropdownScreenMargin);
	const double X = FMath::Clamp<double>(FieldTopLeft.X, DropdownScreenMargin, MaxX);
	double Y = FieldBottomRight.Y + DropdownFieldGap;
	if (Y + PopupSize.Y > RootSize.Y - DropdownScreenMargin)
	{
		Y = FMath::Max<double>(DropdownScreenMargin, FieldTopLeft.Y - DropdownFieldGap - PopupSize.Y);
	}
	PopupSlot->SetPosition(FVector2D(X, Y));
}

void UW_SkirmishSetupMenu::ShowDropdownDescription(const int32 Value)
{
	if (not IsValid(M_DropdownTitle) || not IsValid(M_DropdownBody))
	{
		return;
	}
	TArray<FSkirmishDropdownOption> Options;
	GetDropdownOptions(M_Dropdown.Kind, M_Dropdown.SlotIndex, Options);
	const FSkirmishDropdownOption* Option = Options.FindByPredicate([Value](const FSkirmishDropdownOption& Candidate)
	{
		return Candidate.Value == Value;
	});
	if (not Option)
	{
		return;
	}
	M_DropdownTitle->SetText(Option->Name);
	M_DropdownBody->SetText(Option->Description);
}

void UW_SkirmishSetupMenu::CloseDropdown()
{
	if (IsValid(M_DropdownCatcher))
	{
		M_DropdownCatcher->RemoveFromParent();
	}
	if (IsValid(M_DropdownPopup))
	{
		M_DropdownPopup->RemoveFromParent();
	}
	M_DropdownCatcher = nullptr;
	M_DropdownPopup = nullptr;
	M_DropdownTitle = nullptr;
	M_DropdownBody = nullptr;
	M_Dropdown = FSkirmishLobbyDropdownState();
}

void UW_SkirmishSetupMenu::ApplyDropdownChoice(const ESkirmishSetupAction Kind, const int32 SlotIndex, const int32 Value)
{
	FSkirmishSlotSetup& SlotSetup = M_Setup.Slots[SlotIndex];
	switch (Kind)
	{
	case ESkirmishSetupAction::SetOccupant:
		SetOccupant(SlotIndex, static_cast<ESkirmishSlotOccupant>(Value));
		break;
	case ESkirmishSetupAction::SetTeam:
		SetTeam(SlotIndex, Value);
		break;
	case ESkirmishSetupAction::SetStart:
		SetStart(SlotIndex, Value);
		break;
	case ESkirmishSetupAction::SetFaction:
		if (SlotSetup.Occupant == ESkirmishSlotOccupant::Human)
		{
			SlotSetup.bHumanUsesShieldRails = Value == 1;
			break;
		}
		SlotSetup.AIFaction = static_cast<ESkirmishAIFaction>(FMath::Clamp(Value, 0, static_cast<int32>(ESkirmishAIFaction::Random)));
		break;
	case ESkirmishSetupAction::SetPersonality:
		SlotSetup.Personality = static_cast<ESkirmishPersonality>(
			FMath::Clamp(Value, 0, static_cast<int32>(ESkirmishPersonality::Steamroller)));
		break;
	case ESkirmishSetupAction::SetFocus:
		SlotSetup.BuildFocus = static_cast<ESkirmishBuildFocus>(FMath::Clamp(Value, 0, static_cast<int32>(ESkirmishBuildFocus::Turtle)));
		break;
	default:
		break;
	}
}

void UW_SkirmishSetupMenu::RefreshFooter()
{
	const USkirmishMapDefinition* Map = GetSelectedMap();
	TArray<FSkirmishResolvedPlayer> Players;
	FText Error;
	const bool bValid = Map && M_Setup.Resolve(Map->StartPositions.Num(), Players, Error);
	if (IsValid(M_ErrorText))
	{
		M_ErrorText->SetText(bValid ? FText::GetEmpty() : Error);
	}
	if (IsValid(M_ContinueButton))
	{
		M_ContinueButton->SetIsEnabled(bValid);
		if (UTextBlock* ContinueText = Cast<UTextBlock>(M_ContinueButton->GetContent()))
		{
			ContinueText->SetColorAndOpacity(bValid ? M_Skin.Bright() : M_Skin.Muted());
		}
	}
	if (IsValid(M_MatchLabel))
	{
		M_MatchLabel->SetText(bValid
			                      ? FText::Format(LOCTEXT("MatchLabel", "{0}  \u00B7  {1}"),
			                                      FSkirmishMatchSetup::GetMatchLabel(Players), Map->DisplayName)
			                      : (Map ? Map->DisplayName : FText::GetEmpty()));
	}
}

// ------------------------------------------------------------------------------------------------ Actions

void UW_SkirmishSetupMenu::HandleAction(const ESkirmishSetupAction Action, const int32 Index, const int32 Delta)
{
	const bool bSlotAction = Action == ESkirmishSetupAction::SelectSlot || Action == ESkirmishSetupAction::OpenDropdown ||
		GetIsDropdownKind(Action);
	if (bSlotAction && not M_Setup.Slots.IsValidIndex(Index))
	{
		return;
	}
	switch (Action)
	{
	case ESkirmishSetupAction::SelectMap:
		SelectMap(Index);
		break;
	case ESkirmishSetupAction::SelectSlot:
		M_SelectedSlot = Index;
		break;
	case ESkirmishSetupAction::OpenDropdown:
		OpenDropdown(static_cast<ESkirmishSetupAction>(Delta), Index);
		return;
	case ESkirmishSetupAction::CloseDropdown:
		M_Dropdown.bM_PendingClose = true;
		return;
	case ESkirmishSetupAction::ClickStartMarker:
		ClickStartMarker(Index);
		break;
	case ESkirmishSetupAction::Back:
		CloseMenu();
		return;
	case ESkirmishSetupAction::Profile:
		UW_LobbyProfile::Show(GetOwningPlayer(), this);
		return;
	case ESkirmishSetupAction::Continue:
		TryContinue();
		return;
	default:
		ApplyDropdownChoice(Action, Index, Delta);
		break;
	}
	bM_NeedsRefresh = true;
}

void UW_SkirmishSetupMenu::HandleHover(const ESkirmishSetupAction Action, const int32 Index, const int32 Delta)
{
	if (not M_Dropdown.GetIsActive() || Action != M_Dropdown.Kind || Index != M_Dropdown.SlotIndex)
	{
		return;
	}
	ShowDropdownDescription(Delta);
}

void UW_SkirmishSetupMenu::OpenDropdown(const ESkirmishSetupAction Kind, const int32 SlotIndex)
{
	if (not GetIsDropdownKind(Kind))
	{
		return;
	}
	CloseDropdown();
	M_Dropdown.Kind = Kind;
	M_Dropdown.SlotIndex = SlotIndex;
	M_Dropdown.bM_PendingOpen = true;
}

void UW_SkirmishSetupMenu::ClickStartMarker(const int32 StartPosition)
{
	if (not M_Setup.Slots.IsValidIndex(M_SelectedSlot) || not M_Setup.Slots[M_SelectedSlot].GetIsOccupied())
	{
		return;
	}
	// Clicking the selected player's own marker sets it back to random.
	AssignStart(M_SelectedSlot, M_Setup.Slots[M_SelectedSlot].StartPosition == StartPosition ? INDEX_NONE : StartPosition);
}

void UW_SkirmishSetupMenu::SelectMap(const int32 MapIndex)
{
	if (not M_Maps.IsValidIndex(MapIndex) || MapIndex == GetSelectedMapIndex())
	{
		return;
	}
	// Keep who plays and how the AIs are set; start positions and teams follow the new map's size.
	const FSkirmishMatchSetup Old = M_Setup;
	M_Setup = M_Maps[MapIndex]->MakeDefaultSetup();
	for (int32 Index = 0; Index < M_Setup.Slots.Num() && Index < Old.Slots.Num(); ++Index)
	{
		FSkirmishSlotSetup& SlotSetup = M_Setup.Slots[Index];
		const FSkirmishSlotSetup& Before = Old.Slots[Index];
		SlotSetup.Occupant = Before.Occupant;
		SlotSetup.AIFaction = Before.AIFaction;
		SlotSetup.Personality = Before.Personality;
		SlotSetup.BuildFocus = Before.BuildFocus;
		SlotSetup.Team = M_Maps[MapIndex]->GetSupportsTeams() ? Before.Team : 0;
	}
	if (M_Setup.GetHumanSlotIndex() == INDEX_NONE && not M_Setup.Slots.IsEmpty())
	{
		M_Setup.Slots[0].Occupant = ESkirmishSlotOccupant::Human;
	}
	M_SelectedSlot = FMath::Max(M_Setup.GetHumanSlotIndex(), 0);
}

void UW_SkirmishSetupMenu::SetOccupant(const int32 SlotIndex, const ESkirmishSlotOccupant Occupant)
{
	FSkirmishSlotSetup& SlotSetup = M_Setup.Slots[SlotIndex];
	// The human's slot stays the human's; AI slots switch between AI and closed.
	if (SlotSetup.Occupant == ESkirmishSlotOccupant::Human || Occupant == ESkirmishSlotOccupant::Human)
	{
		return;
	}
	SlotSetup.Occupant = Occupant;
	if (SlotSetup.Occupant == ESkirmishSlotOccupant::Closed)
	{
		SlotSetup.StartPosition = INDEX_NONE;
		SlotSetup.Team = 0;
	}
}

void UW_SkirmishSetupMenu::SetTeam(const int32 SlotIndex, const int32 Team)
{
	const USkirmishMapDefinition* Map = GetSelectedMap();
	if (not Map || not Map->GetSupportsTeams())
	{
		return;
	}
	M_Setup.Slots[SlotIndex].Team = FMath::Clamp(Team, 0, Map->GetMaxPlayers());
}

void UW_SkirmishSetupMenu::SetStart(const int32 SlotIndex, const int32 StartPosition)
{
	const USkirmishMapDefinition* Map = GetSelectedMap();
	if (not Map || StartPosition < INDEX_NONE || StartPosition >= Map->GetMaxPlayers())
	{
		return;
	}
	AssignStart(SlotIndex, StartPosition);
}

void UW_SkirmishSetupMenu::AssignStart(const int32 SlotIndex, const int32 StartPosition)
{
	if (not M_Setup.Slots.IsValidIndex(SlotIndex))
	{
		return;
	}
	const int32 OldPosition = M_Setup.Slots[SlotIndex].StartPosition;
	if (StartPosition != INDEX_NONE)
	{
		const int32 Holder = GetSlotOnStart(StartPosition);
		if (Holder != INDEX_NONE && Holder != SlotIndex)
		{
			M_Setup.Slots[Holder].StartPosition = OldPosition;
		}
	}
	M_Setup.Slots[SlotIndex].StartPosition = StartPosition;
}

void UW_SkirmishSetupMenu::TryContinue()
{
	if (USkirmishLauncher::LaunchSkirmish(this, M_Setup))
	{
		RemoveFromParent();
	}
	else
	{
		bM_NeedsRefresh = true;
	}
}

void UW_SkirmishSetupMenu::CloseMenu()
{
	RemoveFromParent();
}

FReply UW_SkirmishSetupMenu::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape && M_Dropdown.GetIsActive())
	{
		// Escape closes an open dropdown first, the lobby only when none is open.
		CloseDropdown();
		return FReply::Handled();
	}
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		CloseMenu();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

// ------------------------------------------------------------------------------------------------ Names

FText UW_SkirmishSetupMenu::GetStartName(const int32 StartPosition) const
{
	const USkirmishMapDefinition* Map = GetSelectedMap();
	if (not Map || not Map->StartPositions.IsValidIndex(StartPosition))
	{
		return LOCTEXT("RandomStart", "Random");
	}
	return Map->StartPositions[StartPosition].DisplayName;
}

FText UW_SkirmishSetupMenu::GetSlotName(const int32 SlotIndex) const
{
	const FSkirmishSlotSetup& SlotSetup = M_Setup.Slots[SlotIndex];
	if (SlotSetup.Occupant == ESkirmishSlotOccupant::Human)
	{
		return FText::Format(LOCTEXT("SlotYou", "{0}  You"), SlotIndex + 1);
	}
	if (SlotSetup.Occupant == ESkirmishSlotOccupant::Closed)
	{
		return FText::Format(LOCTEXT("SlotClosed", "{0}  Closed"), SlotIndex + 1);
	}
	return FText::Format(LOCTEXT("SlotAI", "{0}  AI"), SlotIndex + 1);
}

int32 UW_SkirmishSetupMenu::GetSlotOnStart(const int32 StartPosition) const
{
	if (StartPosition == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	return M_Setup.Slots.IndexOfByPredicate([StartPosition](const FSkirmishSlotSetup& SlotSetup)
	{
		return SlotSetup.GetIsOccupied() && SlotSetup.StartPosition == StartPosition;
	});
}

#undef LOCTEXT_NAMESPACE
