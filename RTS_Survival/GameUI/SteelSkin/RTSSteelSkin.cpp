#include "RTSSteelSkin.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "Styling/CoreStyle.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/UnitVariantSelectionWidgetHelpers.h"
#include "RTS_Survival/SurvivalMode/UI/SurvivalUiStyle.h"

namespace RTSSteel
{
	constexpr auto SkinFolder =
		TEXT("/Game/RTS_Survival/Textures/GameUI/Skins/13_Frontstahl_Gunmetal/Slice/Instances/Coop");
	// The title plate is one fixed picture of this size.
	constexpr float HeaderWidth = 572.f;
	constexpr float HeaderHeight = 108.f;
	// Same numbers as coop_slice_sets.py draws the panel with.
	constexpr float PanelMargin = 84.f;
	constexpr float RivetPitch = 110.f;
	constexpr float RopePitch = 5.5f;
	constexpr float BandLeft = 32.f;
	constexpr float BandRight = 32.f;
	constexpr float BandGap = 8.f;
	constexpr int32 TitleSize = 30;
	constexpr int32 TitleSpacing = 300;
	constexpr int32 CaptionSpacing = 160;
	const FMargin HeaderPadding(24.f, 15.f, 24.f, 14.f);
	const FMargin BandMargin(62.f, 26.f, 62.f, 0.f);
	const FMargin BodyPadding(34.f, 8.f, 34.f, 34.f);
	// The stripe of a side that keeps its camo.
	const FLinearColor BareSteel = FLinearColor::FromSRGBColor(FColor(0x5a, 0x5d, 0x57));

	FSlateBrush EmptyBrush()
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::NoDrawType;
		return Brush;
	}

	FSlateBrush RoundedBrush(const FLinearColor& Fill, const FLinearColor& Outline)
	{
		constexpr float Radius = 3.f;
		constexpr float OutlineWidth = 1.f;
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Fill);
		Brush.OutlineSettings = FSlateBrushOutlineSettings(FVector4(Radius, Radius, Radius, Radius),
			FSlateColor(Outline), OutlineWidth);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		return Brush;
	}

	FSlateBrush WholeBrush(UObject* Resource)
	{
		if (not IsValid(Resource))
		{
			return EmptyBrush();
		}
		FSlateBrush Brush;
		Brush.SetResourceObject(Resource);
		Brush.DrawAs = ESlateBrushDrawType::Image;
		return Brush;
	}

	FSlateBrush SliceBrush(UMaterialInterface* Material, const FLinearColor& Tint)
	{
		if (not IsValid(Material))
		{
			return RoundedBrush(PlainFill, PlainRim);
		}
		constexpr float DefaultSize = 64.f;
		FLinearColor Size(DefaultSize, DefaultSize, 0.f, 0.f);
		Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("BrushSize")), Size);
		// The slice shader reads the element size from Slate's tiling, so ImageSize must equal its BrushSize.
		FSlateBrush Brush;
		Brush.SetResourceObject(Material);
		Brush.ImageSize = FVector2D(Size.R, Size.G);
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.Tiling = ESlateBrushTileType::Both;
		Brush.TintColor = FSlateColor(Tint);
		return Brush;
	}

	FButtonStyle ButtonLook(const FSlateBrush& Normal, const FSlateBrush& Hovered, const FSlateBrush& Pressed)
	{
		FButtonStyle Look;
		Look.SetNormal(Normal);
		Look.SetHovered(Hovered);
		Look.SetPressed(Pressed);
		Look.SetNormalPadding(FMargin(0.f));
		Look.SetPressedPadding(FMargin(0.f));
		return Look;
	}

	FButtonStyle ButtonLook(const FRTSSteelButtonSkin& Skin)
	{
		FButtonStyle Look = ButtonLook(SliceBrush(Skin.Normal), SliceBrush(Skin.Hovered), SliceBrush(Skin.Pressed));
		Look.SetDisabled(SliceBrush(Skin.Disabled));
		return Look;
	}

	FSlateFontInfo SpacedFont(const int32 Size)
	{
		return UnitVariantSelectionWidgets::MakeFont(FCoreStyle::GetDefaultFontStyle("Bold", Size), Size, CaptionSpacing);
	}

	FVector2D PanelSize(const int32 RivetGaps, const int32 RopeTurns)
	{
		return FVector2D(2.f * PanelMargin + RivetGaps * RivetPitch, 2.f * PanelMargin + RopeTurns * RopePitch);
	}
}

void FRTSSteelSkin::Load()
{
	const auto Find = [](const TCHAR* Asset)
	{
		return LoadObject<UMaterialInterface>(nullptr,
			*FString::Printf(TEXT("%s/%s.%s"), RTSSteel::SkinFolder, Asset, Asset));
	};
	StyleAsset = LoadObject<USurvivalUiStyleAsset>(nullptr,
		TEXT("/Game/RTS_Survival/SurvivalMode/UI/DA_SurvivalUiStyle.DA_SurvivalUiStyle"));
	Backdrop = LoadObject<UTexture2D>(nullptr,
		*FString::Printf(TEXT("%s/T_CoopBackdrop.T_CoopBackdrop"), RTSSteel::SkinFolder));
	CheckMark = LoadObject<UTexture2D>(nullptr,
		*FString::Printf(TEXT("%s/T_CoopCheck.T_CoopCheck"), RTSSteel::SkinFolder));
	Button = {Find(TEXT("MI9_Coop_Button_n")), Find(TEXT("MI9_Coop_Button_h")), Find(TEXT("MI9_Coop_Button_p")),
		Find(TEXT("MI9_Coop_Button_o"))};
	ConfirmButton = {Find(TEXT("MI9_Coop_Confirm_n")), Find(TEXT("MI9_Coop_Confirm_h")), Find(TEXT("MI9_Coop_Confirm_p")),
		Find(TEXT("MI9_Coop_Confirm_o"))};
	Panel = Find(TEXT("MI9_Coop_Panel"));
	Title = Find(TEXT("MI9_Coop_Title"));
	Band = Find(TEXT("MI9_Coop_Band"));
	MapFrame = Find(TEXT("MI9_Coop_MapFrame"));
	Row = Find(TEXT("MI9_Coop_Row"));
	RowOwn = Find(TEXT("MI9_Coop_RowOwn"));
	Combo = Find(TEXT("MI9_Coop_Combo_n"));
	ComboHovered = Find(TEXT("MI9_Coop_Combo_h"));
	ComboPressed = Find(TEXT("MI9_Coop_Combo_p"));
	Field = Find(TEXT("MI9_Coop_Field_n"));
	FieldFocused = Find(TEXT("MI9_Coop_Field_s"));
	Menu = Find(TEXT("MI9_Coop_Menu"));
	OptionHovered = Find(TEXT("MI9_Coop_Option_h"));
	OptionSelected = Find(TEXT("MI9_Coop_Option_s"));
	StripeChannel = Find(TEXT("MI9_Coop_StripeChannel"));
	StripeEnamel = Find(TEXT("MI9_Coop_StripeEnamel"));
	StripeShine = Find(TEXT("MI9_Coop_StripeShine"));
	StripeGlass = Find(TEXT("MI_CoopGlass_Stripe"));
	IconFrame = Find(TEXT("MI9_Coop_IconFrame"));
	IconGlass = Find(TEXT("MI_CoopGlass_Icon"));
}

const FSurvivalUiStyle* FRTSSteelSkin::Style() const
{
	return IsValid(StyleAsset) ? &StyleAsset->Style : nullptr;
}

FSlateColor FRTSSteelSkin::Bright() const
{
	return Style() ? Style()->TextColor : FSlateColor(FLinearColor::White);
}

FSlateColor FRTSSteelSkin::Muted() const
{
	return Style() ? Style()->MutedTextColor : FSlateColor(FLinearColor::Gray);
}

FSlateColor FRTSSteelSkin::Accent() const
{
	// The dull signal red of the info takeover widgets (Rotsignal), so skirmish and co-op highlight the same way.
	return FSlateColor(FLinearColor::FromSRGBColor(FColor(0xc2, 0x4a, 0x3a)));
}

FSlateColor FRTSSteelSkin::Warning() const
{
	return Style() ? Style()->WarningColor : FSlateColor(FLinearColor::Red);
}

FSlateColor FRTSSteelSkin::Accept() const
{
	return Style() ? Style()->AcceptColor : FSlateColor(FLinearColor::Green);
}

UTextBlock* FRTSSteelParts::MakeText(const FText& Text, const int32 Size, const FSlateColor& Colour, const bool bBold) const
{
	auto* const Block = Tree.ConstructWidget<UTextBlock>();
	Block->SetText(Text);
	UnitVariantSelectionWidgets::ApplyTextOnMetal(Block,
		FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size), Colour);
	return Block;
}

UImage* FRTSSteelParts::MakeImage(const FSlateBrush& Brush) const
{
	auto* const Image = Tree.ConstructWidget<UImage>();
	Image->SetBrush(Brush);
	return Image;
}

UWidget* FRTSSteelParts::MakeLayers(const TArray<UWidget*>& Layers, const FVector2D& Size) const
{
	auto* const Box = Tree.ConstructWidget<USizeBox>();
	Box->SetWidthOverride(Size.X);
	if (Size.Y > 0.f)
	{
		Box->SetHeightOverride(Size.Y);
	}
	// Decoration only: the button underneath keeps the mouse.
	Box->SetVisibility(ESlateVisibility::HitTestInvisible);
	auto* const Stack = Tree.ConstructWidget<UOverlay>();
	Box->SetContent(Stack);
	for (auto* const Layer : Layers)
	{
		auto* const LayerSlot = Stack->AddChildToOverlay(Layer);
		LayerSlot->SetHorizontalAlignment(HAlign_Fill);
		LayerSlot->SetVerticalAlignment(VAlign_Fill);
	}
	return Box;
}

UWidget* FRTSSteelParts::MakeStripe(const FLinearColor& Colour, const bool bShine) const
{
	using namespace RTSSteel;
	constexpr float CardHeight = 0.f;
	TArray<UWidget*> Layers = {MakeImage(SliceBrush(Skin.StripeChannel)),
		MakeImage(SliceBrush(Skin.StripeEnamel, Colour.A > 0.f ? Colour : BareSteel))};
	if (bShine)
	{
		Layers.Add(MakeImage(SliceBrush(Skin.StripeShine)));
	}
	Layers.Add(MakeImage(WholeBrush(Skin.StripeGlass)));
	return MakeLayers(Layers, FVector2D(StripeWidth, CardHeight));
}

UWidget* FRTSSteelParts::MakeTitlePlate(const FText& Title, UTextBlock*& OutTitle, UTextBlock*& OutSubtitle) const
{
	using namespace RTSSteel;
	auto* const Plate = Tree.ConstructWidget<USizeBox>();
	Plate->SetWidthOverride(HeaderWidth);
	Plate->SetHeightOverride(HeaderHeight);
	auto* const Steel = Tree.ConstructWidget<UBorder>();
	Steel->SetBrush(SliceBrush(Skin.Title));
	Steel->SetPadding(HeaderPadding);
	Plate->SetContent(Steel);
	auto* const Lines = Tree.ConstructWidget<UVerticalBox>();
	Steel->SetContent(Lines);
	OutTitle = MakeText(Title, TitleSize, Skin.Bright(), true);
	OutTitle->SetFont(UnitVariantSelectionWidgets::MakeFont(Skin.Style() ? Skin.Style()->HeadingFont : FSlateFontInfo(),
		TitleSize, TitleSpacing));
	Lines->AddChildToVerticalBox(OutTitle)->SetHorizontalAlignment(HAlign_Center);
	OutSubtitle = MakeText(FText(), ValueSize, Skin.Accent(), true);
	OutSubtitle->SetFont(SpacedFont(ValueSize));
	Lines->AddChildToVerticalBox(OutSubtitle)->SetHorizontalAlignment(HAlign_Center);
	return Plate;
}

UWidget* FRTSSteelParts::MakePanel(const FText& Caption, const FText& Note, const FVector2D& Size,
	UVerticalBox*& OutBody, UTextBlock** OutCaption, UTextBlock** OutNote) const
{
	using namespace RTSSteel;
	auto* const Box = Tree.ConstructWidget<USizeBox>();
	Box->SetWidthOverride(Size.X);
	Box->SetHeightOverride(Size.Y);
	auto* const Plate = Tree.ConstructWidget<UBorder>();
	Plate->SetBrush(SliceBrush(Skin.Panel));
	Plate->SetPadding(FMargin(0.f));
	Box->SetContent(Plate);
	auto* const Column = Tree.ConstructWidget<UVerticalBox>();
	Plate->SetContent(Column);
	Column->AddChildToVerticalBox(MakeBand(Caption, Note, OutCaption, OutNote))->SetPadding(BandMargin);
	OutBody = Tree.ConstructWidget<UVerticalBox>();
	auto* const BodySlot = Column->AddChildToVerticalBox(OutBody);
	BodySlot->SetPadding(BodyPadding);
	BodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	return Box;
}

UWidget* FRTSSteelParts::MakeBand(const FText& Caption, const FText& Note, UTextBlock** OutCaption,
	UTextBlock** OutNote) const
{
	using namespace RTSSteel;
	auto* const Band = Tree.ConstructWidget<USizeBox>();
	Band->SetHeightOverride(BandHeight);
	auto* const Plate = Tree.ConstructWidget<UBorder>();
	Plate->SetBrush(SliceBrush(Skin.Band));
	Plate->SetPadding(FMargin(0.f));
	Plate->SetVerticalAlignment(VAlign_Center);
	Band->SetContent(Plate);
	auto* const Line = Tree.ConstructWidget<UHorizontalBox>();
	Plate->SetContent(Line);
	auto* const Heading = MakeText(Caption, ValueSize, Skin.Bright(), true);
	Heading->SetFont(SpacedFont(ValueSize));
	auto* const HeadingSlot = Line->AddChildToHorizontalBox(Heading);
	HeadingSlot->SetVerticalAlignment(VAlign_Center);
	HeadingSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	HeadingSlot->SetPadding(FMargin(BandLeft, 0.f, BandGap, 0.f));
	auto* const Side = MakeText(Note, SmallSize, Skin.Muted());
	auto* const SideSlot = Line->AddChildToHorizontalBox(Side);
	SideSlot->SetVerticalAlignment(VAlign_Center);
	SideSlot->SetPadding(FMargin(0.f, 0.f, BandRight, 0.f));
	if (OutCaption)
	{
		*OutCaption = Heading;
	}
	if (OutNote)
	{
		*OutNote = Side;
	}
	return Band;
}

UWidget* FRTSSteelParts::MakeMapFrame(UWidget& Picture, const float PictureSize) const
{
	using namespace RTSSteel;
	auto* const Frame = Tree.ConstructWidget<UBorder>();
	Frame->SetBrush(SliceBrush(Skin.MapFrame));
	Frame->SetPadding(FMargin(MapFramePadding));
	auto* const Box = Tree.ConstructWidget<USizeBox>();
	Box->SetWidthOverride(PictureSize);
	Box->SetHeightOverride(PictureSize);
	Box->SetContent(&Picture);
	Frame->SetContent(Box);
	return Frame;
}

void FRTSHiddenMenus::Hide(UUserWidget& Screen)
{
	TArray<UUserWidget*> Shown;
	constexpr bool bTopLevelOnly = true;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&Screen, Shown, UUserWidget::StaticClass(), bTopLevelOnly);
	for (auto* const Widget : Shown)
	{
		if (Widget != &Screen && Widget->IsVisible())
		{
			M_Hidden.Add(Widget, Widget->GetVisibility());
			Widget->SetVisibility(ESlateVisibility::Hidden);
		}
	}
}

void FRTSHiddenMenus::Restore()
{
	for (const auto& Pair : M_Hidden)
	{
		if (auto* const Widget = Pair.Key.Get())
		{
			Widget->SetVisibility(Pair.Value);
		}
	}
	M_Hidden.Reset();
}
