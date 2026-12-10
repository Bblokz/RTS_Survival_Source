// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_SkirmishSetupMenu.h"

#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Styling/CoreStyle.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/UnitVariantSelectionWidgetHelpers.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/SurvivalMode/UI/SurvivalUiStyle.h"

#define LOCTEXT_NAMESPACE "SkirmishSetupMenu"

namespace SkirmishSetupMenuLayout
{
	const TCHAR* StyleAssetPath = TEXT("/Game/RTS_Survival/SurvivalMode/UI/DA_SurvivalUiStyle.DA_SurvivalUiStyle");
	// Holo-glass materials and instances (Source/Tools/SkirmishLobby/skirmish_glass_assets.py).
	const TCHAR* GlassFolder = TEXT("/Game/RTS_Survival/Skirmish/UI");
	// Sizes on the 1920x1080 layout; the DPI curve scales them (about 0.67 at 1280x720).
	constexpr float ColumnGap = 24.f;
	constexpr float SectionGap = 16.f;
	constexpr float HeaderWidth = 560.f;
	constexpr float HeaderHeight = 92.f;
	constexpr float MapColumnWidth = 300.f;
	constexpr float MapCardHeight = 78.f;
	constexpr float PreviewColumnWidth = 600.f;
	constexpr float PreviewSize = 504.f;
	// Steel bezel of the map frame: its screws and cyan brackets stay visible round the map.
	constexpr float MapFramePadding = 32.f;
	constexpr float PlayersColumnWidth = 840.f;
	// Caption band at the top of the Frontstahl panel art (cyan tick on the left, cyan line under it).
	constexpr float BandHeight = 50.f;
	constexpr float BandCaptionLeft = 30.f;
	constexpr float BandCountRight = 22.f;
	const FMargin PanelContentPadding(16.f, 10.f, 16.f, 22.f);
	constexpr float GlassBlurStrength = 10.f;
	constexpr float GlassCornerRadius = 4.f;
	constexpr int32 TitleLetterSpacing = 300;
	constexpr int32 SectionLetterSpacing = 160;
	constexpr float MarkerSize = 38.f;
	constexpr float PingScale = 2.6f;
	// Player table: one line per player, the same column widths in the caption line and every row.
	constexpr float DotColumnWidth = 30.f;
	constexpr float PlayerColumnWidth = 100.f;
	constexpr float SideColumnWidth = 158.f;
	constexpr float PersonalityColumnWidth = 132.f;
	constexpr float FocusColumnWidth = 140.f;
	constexpr float TeamColumnWidth = 60.f;
	constexpr float StartColumnWidth = 136.f;
	constexpr float CellSpacing = 4.f;
	constexpr float RowGap = 6.f;
	const FMargin RowPadding(12.f, 7.f, 8.f, 7.f);
	constexpr float FieldHeight = 34.f;
	constexpr float FieldTextLeft = 10.f;
	constexpr float FieldArrowSize = 12.f;
	const FMargin FieldArrowPadding(6.f, 0.f, 9.f, 0.f);
	constexpr int32 FieldFontSize = 15;
	constexpr int32 CaptionLetterSpacing = 60;
	// Dropdown popup: option list, and the description box beside it for kinds that have descriptions.
	constexpr float DropdownMinListWidth = 150.f;
	constexpr float DropdownDescriptionWidth = 270.f;
	constexpr float DropdownScreenMargin = 8.f;
	constexpr float DropdownFieldGap = 2.f;
	const FMargin DropdownPadding(5.f, 6.f, 5.f, 6.f);
	const FMargin DropdownOptionPadding(12.f, 6.f, 14.f, 6.f);
	const FMargin DropdownDescriptionPadding(14.f, 10.f, 14.f, 12.f);
	constexpr int32 DropdownCatcherZ = 50;
	constexpr int32 DropdownPopupZ = 51;
	// Frames to wait for a field's geometry before giving up on its popup.
	constexpr int32 DropdownMaxWaitFrames = 10;
	const TCHAR* ComboFolder = TEXT("/Game/RTS_Survival/Textures/GameUI/Skins/13_Frontstahl_Gunmetal/Slice/Instances");
	constexpr float BackButtonWidth = 240.f;
	constexpr float ConfirmButtonWidth = 280.f;
	constexpr float ButtonHeight = 48.f;
	constexpr int32 TitleFontSize = 30;
	constexpr int32 MatchFontSize = 15;
	constexpr int32 SectionFontSize = 15;
	constexpr int32 CardTitleFontSize = 18;
	constexpr int32 ValueFontSize = 16;
	// Smallest text on the screen: about 9.4 px at 720p.
	constexpr int32 SmallFontSize = 14;
	constexpr int32 MarkerFontSize = 18;
	constexpr float DotSize = 26.f;
	constexpr int32 DotFontSize = 14;

	const FLinearColor RowColor(0.f, 0.f, 0.f, 0.38f);
	const FLinearColor ClosedRowColor(0.f, 0.f, 0.f, 0.18f);
	const FLinearColor RowHoverColor(1.f, 1.f, 1.f, 0.05f);
	const FLinearColor DescriptionFillColor(0.005f, 0.02f, 0.028f, 0.92f);
	const FLinearColor DescriptionOutlineColor(0.25f, 0.94f, 1.f, 0.35f);
	const FLinearColor EmptyMarkerColor(0.16f, 0.17f, 0.18f, 0.92f);
	const FLinearColor PreviewBackColor(0.01f, 0.012f, 0.014f, 1.f);
	const FLinearColor FallbackPanelColor(0.02f, 0.025f, 0.03f, 0.95f);
	const FLinearColor ShadeColor(0.f, 0.01f, 0.015f, 0.32f);
	const FLinearColor PlateColor(0.01f, 0.03f, 0.04f, 0.8f);
	const FLinearColor UnderlineColor(0.25f, 0.94f, 1.f, 0.5f);

	FSlateBrush MakeNoDrawBrush()
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::NoDrawType;
		return Brush;
	}

	FSlateBrush MakeRoundedBrush(const FLinearColor& Fill, const FLinearColor& Outline, const float Radius,
	                             const float OutlineWidth)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Fill);
		Brush.OutlineSettings = FSlateBrushOutlineSettings(FVector4(Radius, Radius, Radius, Radius),
		                                                   FSlateColor(Outline), OutlineWidth);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		return Brush;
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
	if (not IsValid(M_StyleAsset))
	{
		M_StyleAsset = LoadObject<USurvivalUiStyleAsset>(nullptr, SkirmishSetupMenuLayout::StyleAssetPath);
	}
	LoadGlassMaterials();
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
	SetIsFocusable(true);
	SetKeyboardFocus();
	Refresh();
}

const FSurvivalUiStyle* UW_SkirmishSetupMenu::GetStyle() const
{
	return IsValid(M_StyleAsset) ? &M_StyleAsset->Style : nullptr;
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
                                           const bool bBold, const bool bHeading)
{
	UTextBlock* Block = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Block->SetText(Text);
	const FSurvivalUiStyle* Style = GetStyle();
	// Only the big title uses the skin's display face; everything else is plain Roboto (small-UI rule).
	const FSlateFontInfo Font = bHeading && Style
		                            ? UnitVariantSelectionWidgets::MakeFont(Style->HeadingFont, Size, 60)
		                            : FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	UnitVariantSelectionWidgets::ApplyTextOnMetal(Block, Font, Color);
	return Block;
}

void UW_SkirmishSetupMenu::LoadGlassMaterials()
{
	using namespace SkirmishSetupMenuLayout;
	const auto Load = [](const TCHAR* Name) -> UMaterialInterface*
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), GlassFolder, Name, Name));
	};
	M_GlassPanel = Load(TEXT("MI_SkGlass_Panel"));
	M_GlassHeader = Load(TEXT("MI_SkGlass_Header"));
	M_GlassMapFrame = Load(TEXT("MI_SkGlass_MapFrame"));
	M_GlassRow = Load(TEXT("MI_SkGlass_Row"));
	M_GlassRowSelected = Load(TEXT("MI_SkGlass_RowSelected"));
	M_GlassCard = Load(TEXT("MI_SkGlass_Card"));
	M_GlassCardSelected = Load(TEXT("MI_SkGlass_CardSelected"));
	M_HoloMap = Load(TEXT("M_UI_HoloMap"));
	M_HoloPing = Load(TEXT("M_UI_HoloPing"));

	const auto LoadCombo = [](const TCHAR* Name) -> UMaterialInterface*
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), ComboFolder, Name, Name));
	};
	M_ComboMaterials.Normal = LoadCombo(TEXT("MI9_Custom_SettingsCombo_n_96x32_u_n"));
	M_ComboMaterials.Hovered = LoadCombo(TEXT("MI9_Custom_SettingsCombo_h_96x32_u_h"));
	M_ComboMaterials.Pressed = LoadCombo(TEXT("MI9_Custom_SettingsCombo_p_96x32_u_p"));
	M_ComboMaterials.Arrow = LoadCombo(TEXT("MI9_Custom_SettingsComboArrow_12x12_u_n"));
	M_ComboMaterials.Menu = LoadCombo(TEXT("MI9_Custom_SettingsComboMenu_56x56_u_n"));
	M_ComboMaterials.RowHovered = LoadCombo(TEXT("MI9_Custom_SettingsComboRow_h_48x24_u_h"));
	M_ComboMaterials.RowSelected = LoadCombo(TEXT("MI9_Custom_SettingsComboRow_s_48x24_u_n"));
}

FSlateBrush UW_SkirmishSetupMenu::MakeGlassBrush(UMaterialInterface* Material, const FLinearColor& Glow,
                                                 const float SheenOffset, const bool bHover)
{
	using namespace SkirmishSetupMenuLayout;
	if (not IsValid(Material))
	{
		return MakeRoundedBrush(FallbackPanelColor, FLinearColor(0.25f, 0.94f, 1.f, 0.45f), 4.f, 1.f);
	}
	FLinearColor BrushSize(100.f, 100.f, 0.f, 0.f);
	Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("BrushSize")), BrushSize);
	UObject* Resource = Material;
	if (Glow.A > 0.f || SheenOffset >= 0.f || bHover)
	{
		UMaterialInstanceDynamic* Dynamic = UMaterialInstanceDynamic::Create(Material, this);
		if (Glow.A > 0.f)
		{
			Dynamic->SetVectorParameterValue(TEXT("GlowColor"), Glow);
		}
		if (SheenOffset >= 0.f)
		{
			Dynamic->SetScalarParameterValue(TEXT("SheenOffset"), SheenOffset);
		}
		if (bHover)
		{
			FLinearColor Fx(0.6f, 0.f, 0.f, 0.f);
			Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Fx")), Fx);
			Fx.G = 1.f;
			Dynamic->SetVectorParameterValue(TEXT("Fx"), Fx);
		}
		Resource = Dynamic;
	}
	// The slice shader takes the element size from Slate's tiling: ImageSize must equal its BrushSize.
	FSlateBrush Brush;
	Brush.SetResourceObject(Resource);
	Brush.ImageSize = FVector2D(BrushSize.R, BrushSize.G);
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.Tiling = ESlateBrushTileType::Both;
	return Brush;
}

UWidget* UW_SkirmishSetupMenu::WrapInGlass(UWidget* Content, UMaterialInterface* Material, const FMargin& GlassPadding,
                                           const float SheenOffset)
{
	using namespace SkirmishSetupMenuLayout;
	UBackgroundBlur* Blur = WidgetTree->ConstructWidget<UBackgroundBlur>(UBackgroundBlur::StaticClass());
	Blur->SetBlurStrength(GlassBlurStrength);
	Blur->SetApplyAlphaToBlur(true);
	Blur->SetCornerRadius(FVector4(GlassCornerRadius, GlassCornerRadius, GlassCornerRadius, GlassCornerRadius));
	Blur->SetPadding(FMargin(0.f));
	Blur->SetHorizontalAlignment(HAlign_Fill);
	Blur->SetVerticalAlignment(VAlign_Fill);
	UBorder* Glass = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Glass->SetBrush(MakeGlassBrush(Material, FLinearColor::Transparent, SheenOffset));
	Glass->SetPadding(GlassPadding);
	Glass->SetContent(Content);
	Blur->SetContent(Glass);
	return Blur;
}

UWidget* UW_SkirmishSetupMenu::BuildSectionHeader(const FText& Caption, UTextBlock*& OutCaption, UTextBlock*& OutCount)
{
	using namespace SkirmishSetupMenuLayout;
	const FSurvivalUiStyle* Style = GetStyle();
	USizeBox* Band = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Band->SetHeightOverride(BandHeight);
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Band->SetContent(Line);
	OutCaption = MakeText(Caption, SectionFontSize, Style ? Style->TextColor : FSlateColor(FLinearColor::White));
	OutCaption->SetFont(UnitVariantSelectionWidgets::MakeFont(FCoreStyle::GetDefaultFontStyle("Bold", SectionFontSize),
	                                                          SectionFontSize, SectionLetterSpacing));
	UHorizontalBoxSlot* CaptionSlot = Line->AddChildToHorizontalBox(OutCaption);
	CaptionSlot->SetVerticalAlignment(VAlign_Center);
	CaptionSlot->SetPadding(FMargin(BandCaptionLeft, 0.f, 8.f, 0.f));
	USpacer* Spacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
	Line->AddChildToHorizontalBox(Spacer)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	OutCount = MakeText(FText::GetEmpty(), SmallFontSize, Style ? Style->MutedTextColor : FSlateColor(FLinearColor::Gray),
	                    false);
	OutCount->SetFont(UnitVariantSelectionWidgets::MakeFont(FCoreStyle::GetDefaultFontStyle("Regular", SmallFontSize),
	                                                        SmallFontSize, SectionLetterSpacing));
	UHorizontalBoxSlot* CountSlot = Line->AddChildToHorizontalBox(OutCount);
	CountSlot->SetVerticalAlignment(VAlign_Center);
	CountSlot->SetPadding(FMargin(0.f, 0.f, BandCountRight, 0.f));
	return Band;
}

// ------------------------------------------------------------------------------------------------ Tree

void UW_SkirmishSetupMenu::BuildTree()
{
	using namespace SkirmishSetupMenuLayout;
	if (not WidgetTree)
	{
		return;
	}
	const FSurvivalUiStyle* Style = GetStyle();
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;
	M_Root = Root;

	// A light shade only: the glass panels need the battle behind them to show through their blur.
	UBorder* Shade = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Shade"));
	if (Style && IsValid(Style->ScreenShade.GetResourceObject()))
	{
		Shade->SetBrush(Style->ScreenShade);
	}
	else
	{
		Shade->SetBrushColor(ShadeColor);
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
	BodySlot->SetPadding(FMargin(0.f, SectionGap, 0.f, 0.f));
	// Fill: the three panels share the height of the tallest.
	Body->AddChildToHorizontalBox(BuildMapColumn())->SetPadding(FMargin(0.f, 0.f, ColumnGap, 0.f));
	Body->AddChildToHorizontalBox(BuildPreviewColumn())->SetPadding(FMargin(0.f, 0.f, ColumnGap, 0.f));
	Body->AddChildToHorizontalBox(BuildPlayersColumn());

	Column->AddChildToVerticalBox(BuildFooter())->SetPadding(FMargin(0.f, SectionGap, 0.f, 0.f));
}

UWidget* UW_SkirmishSetupMenu::BuildHeader()
{
	using namespace SkirmishSetupMenuLayout;
	const FSurvivalUiStyle* Style = GetStyle();
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("Header"));
	Box->SetWidthOverride(HeaderWidth);
	Box->SetHeightOverride(HeaderHeight);
	UVerticalBox* Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UTextBlock* Title = MakeText(LOCTEXT("Title", "SKIRMISH"), TitleFontSize,
	                             Style ? Style->TextColor : FSlateColor(FLinearColor::White), true, true);
	Title->SetFont(UnitVariantSelectionWidgets::MakeFont(Style ? Style->HeadingFont : FSlateFontInfo(), TitleFontSize,
	                                                     TitleLetterSpacing));
	Lines->AddChildToVerticalBox(Title)->SetHorizontalAlignment(HAlign_Center);
	M_MatchLabel = MakeText(FText::GetEmpty(), MatchFontSize, Style ? Style->AccentColor : FSlateColor(FLinearColor::White));
	M_MatchLabel->SetFont(UnitVariantSelectionWidgets::MakeFont(FCoreStyle::GetDefaultFontStyle("Bold", MatchFontSize),
	                                                            MatchFontSize, SectionLetterSpacing));
	Lines->AddChildToVerticalBox(M_MatchLabel)->SetHorizontalAlignment(HAlign_Center);
	// The plate's lower edge is chamfered; the two lines sit in its upper part like the variant screen's header.
	Box->SetContent(WrapInGlass(Lines, M_GlassHeader, FMargin(24.f, 8.f, 24.f, 24.f), 0.4f));
	return Box;
}

UWidget* UW_SkirmishSetupMenu::BuildMapColumn()
{
	using namespace SkirmishSetupMenuLayout;
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("MapColumn"));
	Box->SetWidthOverride(MapColumnWidth);
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UTextBlock* Caption = nullptr;
	UTextBlock* Count = nullptr;
	Column->AddChildToVerticalBox(BuildSectionHeader(LOCTEXT("MapsHeading", "MAP"), Caption, Count));
	M_MapCountText = Count;
	M_MapList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MapList"));
	Column->AddChildToVerticalBox(M_MapList)->SetPadding(PanelContentPadding);
	Box->SetContent(WrapInGlass(Column, M_GlassPanel, FMargin(0.f), 0.0f));
	return Box;
}

UWidget* UW_SkirmishSetupMenu::BuildPreviewColumn()
{
	using namespace SkirmishSetupMenuLayout;
	const FSurvivalUiStyle* Style = GetStyle();
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PreviewColumn"));
	Box->SetWidthOverride(PreviewColumnWidth);
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UTextBlock* TitleText = nullptr;
	UTextBlock* CountText = nullptr;
	Column->AddChildToVerticalBox(BuildSectionHeader(FText::GetEmpty(), TitleText, CountText));
	M_MapTitle = TitleText;
	M_PreviewCountText = CountText;

	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Column->AddChildToVerticalBox(Content)->SetPadding(PanelContentPadding);

	// The screwed Frontstahl map frame round the projected map.
	UBorder* Frame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PreviewFrame"));
	Frame->SetBrush(MakeGlassBrush(M_GlassMapFrame, FLinearColor::Transparent, 0.2f));
	Frame->SetPadding(FMargin(MapFramePadding));
	USizeBox* PreviewBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PreviewBox"));
	PreviewBox->SetWidthOverride(PreviewSize);
	PreviewBox->SetHeightOverride(PreviewSize);
	Frame->SetContent(PreviewBox);
	M_PreviewCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("PreviewCanvas"));
	PreviewBox->SetContent(M_PreviewCanvas);
	Content->AddChildToVerticalBox(Frame)->SetHorizontalAlignment(HAlign_Center);

	M_MapDescription = MakeText(FText::GetEmpty(), SmallFontSize,
	                            Style ? Style->MutedTextColor : FSlateColor(FLinearColor::Gray), false);
	M_MapDescription->SetAutoWrapText(true);
	Content->AddChildToVerticalBox(M_MapDescription)->SetPadding(FMargin(4.f, 10.f, 4.f, 0.f));
	Box->SetContent(WrapInGlass(Column, M_GlassPanel, FMargin(0.f), 0.33f));
	return Box;
}

UWidget* UW_SkirmishSetupMenu::BuildPlayersColumn()
{
	using namespace SkirmishSetupMenuLayout;
	const FSurvivalUiStyle* Style = GetStyle();
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PlayersColumn"));
	Box->SetWidthOverride(PlayersColumnWidth);
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UTextBlock* Caption = nullptr;
	UTextBlock* Count = nullptr;
	// The band's count stays empty here: the table shows who plays.
	Column->AddChildToVerticalBox(BuildSectionHeader(LOCTEXT("PlayersHeading", "PLAYERS"), Caption, Count));
	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UVerticalBoxSlot* ContentSlot = Column->AddChildToVerticalBox(Content);
	ContentSlot->SetPadding(PanelContentPadding);
	ContentSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	// Captions line up with the row cells: same left inset as the rows' content.
	Content->AddChildToVerticalBox(BuildColumnCaptions())->SetPadding(FMargin(RowPadding.Left, 0.f, RowPadding.Right, 4.f));
	M_Rows = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Rows"));
	Content->AddChildToVerticalBox(M_Rows);
	USpacer* Spacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
	Content->AddChildToVerticalBox(Spacer)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	UTextBlock* Hint = MakeText(LOCTEXT("Hint", "Click a player's row, then a marker on the map to start there. Players "
	                                    "on the same team are allies."),
	                            SmallFontSize, Style ? Style->MutedTextColor : FSlateColor(FLinearColor::Gray), false);
	Hint->SetAutoWrapText(true);
	Content->AddChildToVerticalBox(Hint)->SetPadding(FMargin(4.f, 8.f, 4.f, 0.f));
	Box->SetContent(WrapInGlass(Column, M_GlassPanel, FMargin(0.f), 0.66f));
	return Box;
}

UWidget* UW_SkirmishSetupMenu::BuildFooter()
{
	using namespace SkirmishSetupMenuLayout;
	const FSurvivalUiStyle* Style = GetStyle();
	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Footer"));
	Footer->AddChildToHorizontalBox(BuildTextButton(LOCTEXT("Back", "BACK"), ESkirmishSetupAction::Back, false))
	      ->SetVerticalAlignment(VAlign_Center);
	M_ErrorText = MakeText(FText::GetEmpty(), ValueFontSize, Style ? Style->WarningColor : FSlateColor(FLinearColor::Red));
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
	const FSurvivalUiStyle* Style = GetStyle();
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetWidthOverride(bConfirm ? ConfirmButtonWidth : BackButtonWidth);
	Box->SetHeightOverride(ButtonHeight);
	USkirmishSetupButton* Button = WidgetTree->ConstructWidget<USkirmishSetupButton>(USkirmishSetupButton::StaticClass());
	const FButtonStyle* ButtonStyle = Style ? (bConfirm ? &Style->ConfirmButton : &Style->BackButton) : nullptr;
	if (ButtonStyle && IsValid(ButtonStyle->Normal.GetResourceObject()))
	{
		Button->SetStyle(*ButtonStyle);
	}
	Button->InitSetupButton(this, Action, INDEX_NONE, 0);
	Box->SetContent(Button);
	UTextBlock* Text = MakeText(Label, UnitVariantSelectionWidgets::ButtonFontSize,
	                            Style ? Style->TextColor : FSlateColor(FLinearColor::White));
	Button->SetContent(Text);
	if (UButtonSlot* TextSlot = Cast<UButtonSlot>(Text->Slot))
	{
		TextSlot->SetPadding(UnitVariantSelectionWidgets::ButtonTextPadding);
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
	const FSurvivalUiStyle* Style = GetStyle();
	M_MapList->ClearChildren();
	const int32 Selected = GetSelectedMapIndex();
	if (IsValid(M_MapCountText))
	{
		M_MapCountText->SetText(FText::Format(LOCTEXT("MapCount", "{0} {0}|plural(one=MAP,other=MAPS)"), M_Maps.Num()));
	}
	for (int32 Index = 0; Index < M_Maps.Num(); ++Index)
	{
		const USkirmishMapDefinition* Map = M_Maps[Index];
		if (not IsValid(Map))
		{
			continue;
		}
		const bool bSelected = Index == Selected;
		USizeBox* CardBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		CardBox->SetWidthOverride(MapColumnWidth - PanelContentPadding.Left - PanelContentPadding.Right);
		CardBox->SetMinDesiredHeight(MapCardHeight);
		USkirmishSetupButton* Card = WidgetTree->ConstructWidget<USkirmishSetupButton>(USkirmishSetupButton::StaticClass());
		UMaterialInterface* CardMaterial = bSelected ? M_GlassCardSelected : M_GlassCard;
		FButtonStyle CardStyle;
		CardStyle.SetNormal(MakeGlassBrush(CardMaterial));
		CardStyle.SetHovered(MakeGlassBrush(CardMaterial, FLinearColor::Transparent, -1.f, true));
		CardStyle.SetPressed(MakeGlassBrush(CardMaterial, FLinearColor::Transparent, -1.f, true));
		CardStyle.SetNormalPadding(FMargin(0.f));
		CardStyle.SetPressedPadding(FMargin(0.f));
		Card->SetStyle(CardStyle);
		Card->InitSetupButton(this, ESkirmishSetupAction::SelectMap, Index, 0);
		CardBox->SetContent(Card);
		UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Card->SetContent(Content);
		if (UButtonSlot* ContentSlot = Cast<UButtonSlot>(Content->Slot))
		{
			ContentSlot->SetHorizontalAlignment(HAlign_Fill);
			ContentSlot->SetVerticalAlignment(VAlign_Center);
		}
		const FSlateColor TitleColor = bSelected
			                               ? (Style ? Style->AccentColor : FSlateColor(FLinearColor::White))
			                               : (Style ? Style->TextColor : FSlateColor(FLinearColor::White));
		// Text starts right of the cyan selection bar of the entry art.
		Content->AddChildToVerticalBox(MakeText(Map->DisplayName, CardTitleFontSize, TitleColor))
		       ->SetPadding(FMargin(26.f, 0.f, 34.f, 0.f));
		const FText Players = FText::Format(LOCTEXT("MapPlayers", "{0} players  -  {1}"), Map->GetMaxPlayers(),
		                                    Map->GetSupportsTeams()
			                                    ? LOCTEXT("TeamsYes", "free for all or teams")
			                                    : LOCTEXT("TeamsNo", "duel"));
		UTextBlock* PlayersText = MakeText(Players, SmallFontSize,
		                                   Style ? Style->MutedTextColor : FSlateColor(FLinearColor::Gray), false);
		PlayersText->SetAutoWrapText(true);
		Content->AddChildToVerticalBox(PlayersText)->SetPadding(FMargin(26.f, 2.f, 34.f, 0.f));
		M_MapList->AddChildToVerticalBox(CardBox)->SetPadding(FMargin(0.f, Index == 0 ? 0.f : 10.f, 0.f, 0.f));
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
		UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		if (IsValid(M_HoloMap))
		{
			// The map as a cyan table projection: scan lines, a moving scan bar, grid and corner brackets.
			UMaterialInstanceDynamic* Holo = UMaterialInstanceDynamic::Create(M_HoloMap, this);
			Holo->SetTextureParameterValue(TEXT("Preview"), Texture);
			Holo->SetVectorParameterValue(TEXT("SizeUnits"), FLinearColor(Size.X, Size.Y, 0.f, 0.f));
			Image->SetBrushFromMaterial(Holo);
		}
		else
		{
			Image->SetBrushFromTexture(Texture, false);
		}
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
	if (bTaken && IsValid(M_HoloPing))
	{
		// Expanding ring in the player's colour under the marker; phases differ so the pings do not pulse together.
		UMaterialInstanceDynamic* Ping = UMaterialInstanceDynamic::Create(M_HoloPing, this);
		Ping->SetVectorParameterValue(TEXT("Color"), SkirmishSetup::GetSlotColor(SlotIndex));
		Ping->SetScalarParameterValue(TEXT("Phase"), StartPosition * 0.37f);
		UImage* PingImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		PingImage->SetBrushFromMaterial(Ping);
		PingImage->SetVisibility(ESlateVisibility::HitTestInvisible);
		UCanvasPanelSlot* PingSlot = M_PreviewCanvas->AddChildToCanvas(PingImage);
		PingSlot->SetSize(FVector2D(MarkerSize * PingScale, MarkerSize * PingScale));
		PingSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PingSlot->SetPosition(Centre);
		PingSlot->SetZOrder(1);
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
	Plate->SetBrush(MakeRoundedBrush(PlateColor, bTaken
		                                             ? SkirmishSetup::GetSlotColor(SlotIndex) * FLinearColor(1.f, 1.f, 1.f, 0.85f)
		                                             : UnderlineColor, 2.f, 1.f));
	Plate->SetPadding(FMargin(8.f, 2.f));
	Plate->SetVisibility(ESlateVisibility::HitTestInvisible);
	Plate->SetContent(MakeText(PlateText, SmallFontSize, FSlateColor(bTaken
		                                                                  ? SkirmishSetup::GetSlotColor(SlotIndex) * 0.35f + FLinearColor(0.65f, 0.65f, 0.65f, 0.65f)
		                                                                  : FLinearColor(0.85f, 0.85f, 0.82f, 1.f))));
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
	const FSurvivalUiStyle* Style = GetStyle();
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ColumnCaptions"));
	const auto AddCaption = [&](const FText& Caption, const float Width)
	{
		UTextBlock* Text = MakeText(Caption, SmallFontSize, Style ? Style->MutedTextColor : FSlateColor(FLinearColor::Gray));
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
	AddCaption(FText::GetEmpty(), DotColumnWidth);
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
	USkirmishSetupButton* Row = WidgetTree->ConstructWidget<USkirmishSetupButton>(USkirmishSetupButton::StaticClass(), RowName);
	Row->SetStyle(MakeRowStyle(SlotIndex));
	Row->InitSetupButton(this, ESkirmishSetupAction::SelectSlot, SlotIndex, 0);
	Row->SetToolTipText(LOCTEXT("RowTip", "Select this player, then click a marker on the map."));
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Row->SetContent(Line);
	if (UButtonSlot* LineSlot = Cast<UButtonSlot>(Line->Slot))
	{
		LineSlot->SetPadding(RowPadding);
		LineSlot->SetHorizontalAlignment(HAlign_Fill);
		LineSlot->SetVerticalAlignment(VAlign_Center);
	}
	AddCell(Line, BuildSlotDot(SlotIndex), DotColumnWidth);
	AddSlotCells(Line, SlotIndex);
	return Row;
}

FButtonStyle UW_SkirmishSetupMenu::MakeRowStyle(const int32 SlotIndex)
{
	using namespace SkirmishSetupMenuLayout;
	const bool bSelected = SlotIndex == M_SelectedSlot;
	const bool bOpen = M_Setup.Slots[SlotIndex].GetIsOccupied();
	const FLinearColor SlotColor = SkirmishSetup::GetSlotColor(SlotIndex);
	FButtonStyle Style;
	Style.SetNormalPadding(FMargin(0.f));
	Style.SetPressedPadding(FMargin(0.f));
	UMaterialInterface* Material = bSelected ? M_GlassRowSelected : M_GlassRow;
	if (not IsValid(Material))
	{
		const FSlateBrush Plain = MakeRoundedBrush(bOpen ? RowColor : ClosedRowColor,
		                                           bSelected ? SlotColor : FLinearColor(1.f, 1.f, 1.f, 0.08f), 4.f,
		                                           bSelected ? 2.f : 1.f);
		Style.SetNormal(Plain);
		Style.SetHovered(MakeRoundedBrush(RowHoverColor, SlotColor, 4.f, 1.f));
		Style.SetPressed(Plain);
		return Style;
	}
	// Team colour glows in from the left of open rows.
	const FLinearColor Glow(SlotColor.R, SlotColor.G, SlotColor.B, bOpen ? (bSelected ? 0.42f : 0.3f) : 0.f);
	Style.SetNormal(MakeGlassBrush(Material, Glow));
	Style.SetHovered(MakeGlassBrush(Material, Glow, -1.f, true));
	Style.SetPressed(MakeGlassBrush(Material, Glow, -1.f, true));
	return Style;
}

UWidget* UW_SkirmishSetupMenu::BuildSlotDot(const int32 SlotIndex)
{
	using namespace SkirmishSetupMenuLayout;
	const bool bOpen = M_Setup.Slots[SlotIndex].GetIsOccupied();
	const FLinearColor SlotColor = SkirmishSetup::GetSlotColor(SlotIndex);
	USizeBox* Dot = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Dot->SetWidthOverride(DotSize);
	Dot->SetHeightOverride(DotSize);
	UBorder* Fill = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Fill->SetBrush(MakeRoundedBrush(bOpen ? SlotColor : SlotColor * 0.35f,
	                                bOpen ? FLinearColor(1.f, 1.f, 1.f, 0.85f) : FLinearColor::Transparent,
	                                DotSize * 0.5f, 1.5f));
	Fill->SetHorizontalAlignment(HAlign_Center);
	Fill->SetVerticalAlignment(VAlign_Center);
	Fill->SetPadding(FMargin(0.f));
	Fill->SetContent(MakeText(FText::AsNumber(SlotIndex + 1), DotFontSize, FSlateColor(FLinearColor::White)));
	Dot->SetContent(Fill);
	return Dot;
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
	AddCell(Line, bAI
		              ? BuildDropdownField(ESkirmishSetupAction::SetFaction, SlotIndex,
		                                   SkirmishSetup::GetAIFactionName(SlotSetup.AIFaction))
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
	const FSurvivalUiStyle* Style = GetStyle();
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetHeightOverride(FieldHeight);
	const FName FieldName = MakeUniqueObjectName(WidgetTree, USkirmishSetupButton::StaticClass(),
	                                             *FString::Printf(TEXT("SkDd_%s_S%d"), GetDropdownKindName(Kind), SlotIndex));
	USkirmishSetupButton* Field = WidgetTree->ConstructWidget<USkirmishSetupButton>(USkirmishSetupButton::StaticClass(), FieldName);
	FButtonStyle FieldStyle;
	FieldStyle.SetNormal(MakeGlassBrush(M_ComboMaterials.Normal));
	FieldStyle.SetHovered(MakeGlassBrush(M_ComboMaterials.Hovered));
	FieldStyle.SetPressed(MakeGlassBrush(M_ComboMaterials.Pressed));
	FieldStyle.SetNormalPadding(FMargin(0.f));
	FieldStyle.SetPressedPadding(FMargin(0.f));
	Field->SetStyle(FieldStyle);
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
	UTextBlock* ValueText = MakeText(Value, FieldFontSize, Style ? Style->TextColor : FSlateColor(FLinearColor::White), false);
	ValueText->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	UHorizontalBoxSlot* TextSlot = Line->AddChildToHorizontalBox(ValueText);
	TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TextSlot->SetVerticalAlignment(VAlign_Center);
	TextSlot->SetPadding(FMargin(FieldTextLeft, 0.f, 0.f, 0.f));
	USizeBox* ArrowBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ArrowBox->SetWidthOverride(FieldArrowSize);
	ArrowBox->SetHeightOverride(FieldArrowSize);
	UImage* Arrow = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	if (IsValid(M_ComboMaterials.Arrow))
	{
		Arrow->SetBrush(MakeGlassBrush(M_ComboMaterials.Arrow));
	}
	else
	{
		Arrow->SetBrush(MakeRoundedBrush(UnderlineColor, FLinearColor::Transparent, 2.f, 0.f));
	}
	ArrowBox->SetContent(Arrow);
	UHorizontalBoxSlot* ArrowSlot = Line->AddChildToHorizontalBox(ArrowBox);
	ArrowSlot->SetVerticalAlignment(VAlign_Center);
	ArrowSlot->SetPadding(FieldArrowPadding);

	M_DropdownFields.Add(MakeDropdownKey(Kind, SlotIndex), Box);
	return Box;
}

UWidget* UW_SkirmishSetupMenu::BuildFixedCell(const FText& Value, const bool bBright)
{
	using namespace SkirmishSetupMenuLayout;
	const FSurvivalUiStyle* Style = GetStyle();
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetHeightOverride(FieldHeight);
	UTextBlock* Text = MakeText(Value, FieldFontSize, bBright
		                                                  ? (Style ? Style->TextColor : FSlateColor(FLinearColor::White))
		                                                  : (Style ? Style->MutedTextColor : FSlateColor(FLinearColor::Gray)),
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
	case ESkirmishSetupAction::SetFaction: return static_cast<int32>(SlotSetup.AIFaction);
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
	Popup->SetBrush(MakeGlassBrush(M_ComboMaterials.Menu));
	Popup->SetPadding(DropdownPadding);
	UHorizontalBox* Columns = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Popup->SetContent(Columns);
	Columns->AddChildToHorizontalBox(BuildDropdownList(Options, Current, FMath::Max<double>(DropdownMinListWidth,
		                                                   FieldBottomRight.X - FieldTopLeft.X)));
	if (bHasDescriptions)
	{
		UHorizontalBoxSlot* DescriptionSlot = Columns->AddChildToHorizontalBox(BuildDropdownDescription());
		DescriptionSlot->SetVerticalAlignment(VAlign_Fill);
		DescriptionSlot->SetPadding(FMargin(6.f, 0.f, 0.f, 0.f));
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
	FButtonStyle CatcherStyle;
	CatcherStyle.SetNormal(MakeNoDrawBrush());
	CatcherStyle.SetHovered(MakeNoDrawBrush());
	CatcherStyle.SetPressed(MakeNoDrawBrush());
	Catcher->SetStyle(CatcherStyle);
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
	const FSurvivalUiStyle* Style = GetStyle();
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
		FButtonStyle EntryStyle;
		EntryStyle.SetNormal(bCurrent ? MakeGlassBrush(M_ComboMaterials.RowSelected) : MakeNoDrawBrush());
		EntryStyle.SetHovered(MakeGlassBrush(M_ComboMaterials.RowHovered));
		EntryStyle.SetPressed(MakeGlassBrush(M_ComboMaterials.RowHovered));
		EntryStyle.SetNormalPadding(FMargin(0.f));
		EntryStyle.SetPressedPadding(FMargin(0.f));
		Entry->SetStyle(EntryStyle);
		Entry->InitSetupButton(this, M_Dropdown.Kind, M_Dropdown.SlotIndex, Option.Value);
		UTextBlock* Text = MakeText(Option.Name, FieldFontSize, bCurrent
			                                                        ? (Style ? Style->AccentColor : FSlateColor(FLinearColor::White))
			                                                        : (Style ? Style->TextColor : FSlateColor(FLinearColor::White)),
		                            bCurrent);
		Entry->SetContent(Text);
		if (UButtonSlot* TextSlot = Cast<UButtonSlot>(Text->Slot))
		{
			TextSlot->SetPadding(DropdownOptionPadding);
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
	const FSurvivalUiStyle* Style = GetStyle();
	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetWidthOverride(DropdownDescriptionWidth);
	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), MakeUniqueObjectName(WidgetTree, UBorder::StaticClass(), TEXT("SkDdDescription")));
	Panel->SetBrush(MakeRoundedBrush(DescriptionFillColor, DescriptionOutlineColor, 3.f, 1.f));
	Panel->SetPadding(DropdownDescriptionPadding);
	Panel->SetVerticalAlignment(VAlign_Top);
	Box->SetContent(Panel);
	UVerticalBox* Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Panel->SetContent(Lines);
	M_DropdownTitle = MakeText(FText::GetEmpty(), ValueFontSize, Style ? Style->AccentColor : FSlateColor(FLinearColor::White));
	Lines->AddChildToVerticalBox(M_DropdownTitle);
	M_DropdownBody = MakeText(FText::GetEmpty(), SmallFontSize, Style ? Style->TextColor : FSlateColor(FLinearColor::White),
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
