// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderControls.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTextCut.h"

namespace WorldBuilderControlsPrivate
{
	constexpr float RowGap = 6.f;
	constexpr float HeadingGap = 14.f;
	constexpr float ButtonGap = 4.f;
	constexpr float SliderHeight = 26.f;
	constexpr float SliderBarHeight = 6.f;
	constexpr float SliderThumb = 18.f;
	constexpr float CheckSize = 20.f;
	const FMargin ButtonTextPadding(12.f, 9.f);
	const FMargin TilePadding(6.f);

	constexpr float ToolPicture = 48.f;
	constexpr float ToolButtonSize = 52.f;
	constexpr float ToolTileHeight = 82.f;
	constexpr float ToolTilePictureTop = 5.f;
	constexpr int32 ToolTileTextSize = 12;
	constexpr float SmallPicture = 28.f;
	constexpr float SmallPictureGap = 8.f;
	constexpr float PictureTextHeight = 44.f;
	constexpr float SignWidth = 40.f;
	constexpr float DropdownHeight = 47.f;

	const FLinearColor ActiveRim(1.f, 0.72f, 0.1f);
	const FLinearColor HoverRim(0.7f, 0.7f, 0.65f);
	const FLinearColor HoverFill(0.06f, 0.065f, 0.07f, 0.95f);
	const FLinearColor ActiveFill(0.045f, 0.038f, 0.022f, 0.95f);
	const FLinearColor ActiveHoverFill(0.09f, 0.078f, 0.045f, 0.95f);
	const FLinearColor RestTint(0.92f, 0.92f, 0.92f);
	const FLinearColor PressedTint(0.75f, 0.75f, 0.75f);
	const FLinearColor DisabledTint(0.45f, 0.45f, 0.45f, 0.35f);

	/** Lays a widget on the lower left corner of a picture. */
	UWidget* MakeCovered(UWidgetTree& Tree, UWidget& Picture, UWidget& OnPicture)
	{
		constexpr float EdgeGap = 1.f;
		UOverlay* const Layers = Tree.ConstructWidget<UOverlay>();
		UOverlaySlot* const PictureSlot = Layers->AddChildToOverlay(&Picture);
		PictureSlot->SetHorizontalAlignment(HAlign_Fill);
		PictureSlot->SetVerticalAlignment(VAlign_Fill);
		UOverlaySlot* const TopSlot = Layers->AddChildToOverlay(&OnPicture);
		TopSlot->SetHorizontalAlignment(HAlign_Left);
		TopSlot->SetVerticalAlignment(VAlign_Bottom);
		TopSlot->SetPadding(FMargin(EdgeGap));
		return Layers;
	}

	/** One unit is less than a pixel at 720p, too thin to show which button is the active one. */
	FSlateBrush MakeActiveBrush(const FLinearColor& Fill)
	{
		constexpr float ActiveRimWidth = 2.f;
		FSlateBrush Brush = RTSSteel::RoundedBrush(Fill, ActiveRim);
		Brush.OutlineSettings.Width = ActiveRimWidth;
		return Brush;
	}

	FSliderStyle MakeSliderStyle()
	{
		FSlateBrush Bar = RTSSteel::RoundedBrush(RTSSteel::PlainFill, RTSSteel::PlainRim);
		Bar.ImageSize = FVector2D(SliderBarHeight);
		FSlateBrush Thumb = RTSSteel::RoundedBrush(FLinearColor(0.55f, 0.53f, 0.46f), FLinearColor(0.08f, 0.08f, 0.07f));
		Thumb.ImageSize = FVector2D(SliderThumb * 0.6f, SliderThumb);
		FSlateBrush HoveredThumb = Thumb;
		HoveredThumb.TintColor = FSlateColor(FLinearColor(0.9f, 0.85f, 0.7f));
		return FSliderStyle()
			.SetNormalBarImage(Bar).SetHoveredBarImage(Bar).SetDisabledBarImage(Bar)
			.SetNormalThumbImage(Thumb).SetHoveredThumbImage(HoveredThumb).SetDisabledThumbImage(Thumb)
			.SetBarThickness(SliderBarHeight);
	}

	/** The look of a text field in the panels. */
	void StyleField(FEditableTextBoxStyle& Style, const FRTSSteelSkin& Skin)
	{
		Style.SetBackgroundImageNormal(RTSSteel::RoundedBrush(RTSSteel::PlainFill, RTSSteel::PlainRim));
		Style.SetBackgroundImageHovered(RTSSteel::RoundedBrush(RTSSteel::PlainFill, FLinearColor(0.7f, 0.7f, 0.65f)));
		Style.SetBackgroundImageFocused(RTSSteel::RoundedBrush(RTSSteel::PlainFill, FLinearColor(1.f, 0.72f, 0.1f)));
		Style.SetPadding(FMargin(RTSSteel::FieldTextLeft, 8.f));
		Style.SetForegroundColor(Skin.Bright());
		Style.SetFocusedForegroundColor(Skin.Bright());
		Style.TextStyle.SetFont(FCoreStyle::GetDefaultFontStyle("Regular", RTSSteel::ValueSize));
		Style.TextStyle.SetColorAndOpacity(Skin.Bright());
	}
}

UWorldBuilderButton::UWorldBuilderButton(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InitIsFocusable(false);
}

void UWorldBuilderButton::InitAction(TFunction<void()> Action)
{
	M_Action = MoveTemp(Action);
	OnClicked.AddUniqueDynamic(this, &UWorldBuilderButton::HandleClicked);
}

void UWorldBuilderButton::HandleClicked()
{
	if (M_Action)
	{
		// The action can rebuild the panel that owns this button.
		const TFunction<void()> Action = M_Action;
		Action();
	}
}

void UWorldBuilderPictureButton::InitLook(const bool bHasFrame)
{
	bM_HasFrame = bHasFrame;
	OnHovered.AddUniqueDynamic(this, &UWorldBuilderPictureButton::HandleHovered);
	OnUnhovered.AddUniqueDynamic(this, &UWorldBuilderPictureButton::HandleUnhovered);
	OnPressed.AddUniqueDynamic(this, &UWorldBuilderPictureButton::HandlePressed);
	OnReleased.AddUniqueDynamic(this, &UWorldBuilderPictureButton::HandleReleased);
}

void UWorldBuilderPictureButton::ShowState(const bool bIsActive, const bool bCanClick)
{
	using namespace WorldBuilderControlsPrivate;
	bM_IsActive = bIsActive;
	const FSlateBrush Rest = bM_HasFrame ? RTSSteel::RoundedBrush(RTSSteel::PlainFill, RTSSteel::PlainRim)
		                         : RTSSteel::EmptyBrush();
	const FSlateBrush Pressed = RTSSteel::RoundedBrush(RTSSteel::PlainFill, HoverRim);
	FButtonStyle Look = bIsActive
		                    ? RTSSteel::ButtonLook(MakeActiveBrush(ActiveFill), MakeActiveBrush(ActiveHoverFill), Pressed)
		                    : RTSSteel::ButtonLook(Rest, RTSSteel::RoundedBrush(HoverFill, HoverRim), Pressed);
	Look.SetDisabled(RTSSteel::EmptyBrush());
	SetStyle(Look);
	SetIsEnabled(bCanClick);
	SetColorAndOpacity(not bCanClick ? DisabledTint : bIsActive || IsHovered() ? FLinearColor::White : RestTint);
}

void UWorldBuilderPictureButton::HandleHovered()
{
	SetColorAndOpacity(FLinearColor::White);
}

void UWorldBuilderPictureButton::HandleUnhovered()
{
	using namespace WorldBuilderControlsPrivate;
	if (GetIsEnabled())
	{
		SetColorAndOpacity(bM_IsActive ? FLinearColor::White : RestTint);
	}
}

void UWorldBuilderPictureButton::HandlePressed()
{
	SetColorAndOpacity(WorldBuilderControlsPrivate::PressedTint);
}

void UWorldBuilderPictureButton::HandleReleased()
{
	SetColorAndOpacity(FLinearColor::White);
}

void UWorldBuilderSlider::InitAction(UTextBlock* ValueText, TFunction<FText(float)> Format,
                                     TFunction<void(float, bool)> Action)
{
	M_ValueText = ValueText;
	M_Format = MoveTemp(Format);
	M_Action = MoveTemp(Action);
	OnValueChanged.AddUniqueDynamic(this, &UWorldBuilderSlider::HandleChanged);
	OnMouseCaptureEnd.AddUniqueDynamic(this, &UWorldBuilderSlider::HandleReleased);
}

void UWorldBuilderSlider::HandleChanged(const float NewValue)
{
	if (IsValid(M_ValueText))
	{
		M_ValueText->SetText(M_Format(NewValue));
	}
	M_Action(NewValue, false);
}

void UWorldBuilderSlider::HandleReleased()
{
	M_Action(GetValue(), true);
}

void UWorldBuilderField::InitAction(const int32 MaxLength, TFunction<void(const FText&)> Changed,
                                    TFunction<void()> Committed)
{
	M_MaxLength = MaxLength;
	M_Changed = MoveTemp(Changed);
	M_Committed = MoveTemp(Committed);
	OnTextChanged.AddUniqueDynamic(this, &UWorldBuilderField::HandleChanged);
	OnTextCommitted.AddUniqueDynamic(this, &UWorldBuilderField::HandleCommitted);
}

void UWorldBuilderField::HandleChanged(const FText& NewText)
{
	const FString Full = NewText.ToString();
	if (Full.Len() > M_MaxLength)
	{
		SetText(FText::FromString(WorldBuilderTextCut::Left(Full, M_MaxLength)));
	}
	M_Changed(FText::FromString(WorldBuilderTextCut::Left(Full, M_MaxLength)));
}

void UWorldBuilderField::HandleCommitted(const FText& NewText, const ETextCommit::Type CommitMethod)
{
	const bool bIsDone = CommitMethod == ETextCommit::OnEnter || CommitMethod == ETextCommit::OnUserMovedFocus;
	if (bIsDone && M_Committed)
	{
		M_Committed();
	}
	else if (not bIsDone && M_Cancelled)
	{
		M_Cancelled();
	}
}

void UWorldBuilderTextArea::InitAction(const int32 MaxLength, TFunction<void(const FText&)> Changed,
                                       TFunction<void()> Committed)
{
	M_MaxLength = MaxLength;
	M_Changed = MoveTemp(Changed);
	M_Committed = MoveTemp(Committed);
	OnTextChanged.AddUniqueDynamic(this, &UWorldBuilderTextArea::HandleChanged);
	OnTextCommitted.AddUniqueDynamic(this, &UWorldBuilderTextArea::HandleCommitted);
}

void UWorldBuilderTextArea::HandleChanged(const FText& NewText)
{
	const FString Full = NewText.ToString();
	if (Full.Len() > M_MaxLength)
	{
		SetText(FText::FromString(WorldBuilderTextCut::Left(Full, M_MaxLength)));
	}
	M_Changed(FText::FromString(WorldBuilderTextCut::Left(Full, M_MaxLength)));
}

void UWorldBuilderTextArea::HandleCommitted(const FText& NewText, const ETextCommit::Type CommitMethod)
{
	if (CommitMethod != ETextCommit::OnCleared && M_Committed)
	{
		M_Committed();
	}
}

UWorldBuilderButton* FWorldBuilderParts::MakeButton(const FText& Label, const bool bActive, TFunction<void()> Action,
                                                    const bool bEnabled) const
{
	UWorldBuilderButton* const Button = Tree.ConstructWidget<UWorldBuilderButton>();
	Button->SetStyle(RTSSteel::ButtonLook(bActive ? Skin.ConfirmButton : Skin.Button));
	UTextBlock* const Text = Steel().MakeText(Label, RTSSteel::SmallSize, bEnabled ? Skin.Bright() : Skin.Muted(), true);
	Text->SetJustification(ETextJustify::Center);
	Button->SetContent(Text);
	if (UButtonSlot* TextSlot = Cast<UButtonSlot>(Text->Slot))
	{
		TextSlot->SetPadding(WorldBuilderControlsPrivate::ButtonTextPadding);
		TextSlot->SetHorizontalAlignment(HAlign_Center);
		TextSlot->SetVerticalAlignment(VAlign_Center);
	}
	Button->SetIsEnabled(bEnabled);
	Button->InitAction(MoveTemp(Action));
	return Button;
}

UWorldBuilderButton* FWorldBuilderParts::MakeTile(const FText& Label, UTexture2D* Picture, const float PictureSize,
                                                  const bool bActive, TFunction<void()> Action,
                                                  const int32 NameLines, UWidget* const OnPicture) const
{
	using namespace WorldBuilderControlsPrivate;
	UWorldBuilderButton* const Button = Tree.ConstructWidget<UWorldBuilderButton>();
	const FSlateBrush Normal = bActive ? MakeActiveBrush(RTSSteel::PlainFill)
		                           : RTSSteel::RoundedBrush(RTSSteel::PlainFill, RTSSteel::PlainRim);
	const FSlateBrush Hovered = bActive ? MakeActiveBrush(HoverFill) : RTSSteel::RoundedBrush(HoverFill, HoverRim);
	Button->SetStyle(RTSSteel::ButtonLook(Normal, Hovered, Hovered));
	UVerticalBox* const Column = Tree.ConstructWidget<UVerticalBox>();
	USizeBox* const PictureBox = Tree.ConstructWidget<USizeBox>();
	PictureBox->SetWidthOverride(PictureSize);
	PictureBox->SetHeightOverride(PictureSize);
	UImage* const Image = Steel().MakeImage(Picture ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
	PictureBox->SetContent(IsValid(OnPicture) ? MakeCovered(Tree, *Image, *OnPicture) : Image);
	Column->AddChildToVerticalBox(PictureBox)->SetHorizontalAlignment(HAlign_Center);
	constexpr int32 TileTextSize = 11;
	UTextBlock* const Name = Steel().MakeText(Label, TileTextSize, bActive ? Skin.Bright() : Skin.Muted());
	Name->SetAutoWrapText(true);
	Name->SetJustification(ETextJustify::Center);
	USizeBox* const NameBox = Tree.ConstructWidget<USizeBox>();
	constexpr float NameLineHeight = 16.f;
	NameBox->SetWidthOverride(PictureSize);
	NameBox->SetHeightOverride(NameLineHeight * NameLines);
	NameBox->SetContent(Name);
	Column->AddChildToVerticalBox(NameBox)->SetHorizontalAlignment(HAlign_Center);
	Button->SetContent(Column);
	if (UButtonSlot* ColumnSlot = Cast<UButtonSlot>(Column->Slot))
	{
		ColumnSlot->SetPadding(WorldBuilderControlsPrivate::TilePadding);
	}
	AddTip(*Button, Label);
	Button->InitAction(MoveTemp(Action));
	return Button;
}

UTextBlock* FWorldBuilderParts::AddTip(UWidget& Owner, const FText& Text) const
{
	constexpr float WrapWidth = 360.f;
	const FMargin Padding(12.f, 7.f);
	FLinearColor Fill = RTSSteel::PlainFill;
	Fill.A = 1.f;
	UBorder* const Plate = Tree.ConstructWidget<UBorder>();
	Plate->SetBrush(RTSSteel::RoundedBrush(Fill, WorldBuilderControlsPrivate::HoverRim));
	Plate->SetPadding(Padding);
	UTextBlock* const Line = Steel().MakeText(Text, RTSSteel::SmallSize, Skin.Bright());
	Line->SetWrapTextAt(WrapWidth);
	Plate->SetContent(Line);
	Owner.SetToolTip(Plate);
	return Line;
}

UWidget* FWorldBuilderParts::MakeSized(UWidget& Content, const float Width, const float Height) const
{
	USizeBox* const Box = Tree.ConstructWidget<USizeBox>();
	if (Width > 0.f)
	{
		Box->SetWidthOverride(Width);
	}
	if (Height > 0.f)
	{
		Box->SetHeightOverride(Height);
	}
	Box->SetContent(&Content);
	return Box;
}

UWorldBuilderPictureButton* FWorldBuilderParts::MakePictureButton(const FText& Tooltip, UTexture2D* Picture,
                                                                  const bool bHasFrame, TFunction<void()> Action,
                                                                  UTextBlock** OutTip) const
{
	using namespace WorldBuilderControlsPrivate;
	UWorldBuilderPictureButton* const Button = Tree.ConstructWidget<UWorldBuilderPictureButton>();
	Button->InitLook(bHasFrame);
	UWidget* const Image = Steel().MakeImage(Picture ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
	UWidget* const Sized = MakeSized(*Image, ToolPicture, ToolPicture);
	Button->SetContent(Sized);
	if (UButtonSlot* PictureSlot = Cast<UButtonSlot>(Sized->Slot))
	{
		PictureSlot->SetPadding(FMargin((ToolButtonSize - ToolPicture) * 0.5f));
		PictureSlot->SetHorizontalAlignment(HAlign_Center);
		PictureSlot->SetVerticalAlignment(VAlign_Center);
	}
	UTextBlock* const Tip = AddTip(*Button, Tooltip);
	if (OutTip)
	{
		*OutTip = Tip;
	}
	Button->ShowState(false, true);
	Button->InitAction(MoveTemp(Action));
	return Button;
}

UWidget* FWorldBuilderParts::MakeBadged(UWidget& Button, UImage*& OutBadge) const
{
	// 16 pixels at 1280x720.
	constexpr float BadgeSize = 24.f;
	UOverlay* const Layers = Tree.ConstructWidget<UOverlay>();
	Layers->AddChildToOverlay(&Button);
	OutBadge = Steel().MakeImage(RTSSteel::EmptyBrush());
	UOverlaySlot* const BadgeSlot = Layers->AddChildToOverlay(MakeSized(*OutBadge, BadgeSize, BadgeSize));
	BadgeSlot->SetHorizontalAlignment(HAlign_Right);
	BadgeSlot->SetVerticalAlignment(VAlign_Bottom);
	// The button under it takes the mouse.
	OutBadge->SetVisibility(ESlateVisibility::Hidden);
	BadgeSlot->Content->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Layers;
}

UWorldBuilderButton* FWorldBuilderParts::MakeToolTile(const FText& Label, UTexture2D* Picture, const bool bActive,
                                                      TFunction<void()> Action) const
{
	using namespace WorldBuilderControlsPrivate;
	UWorldBuilderPictureButton* const Button = Tree.ConstructWidget<UWorldBuilderPictureButton>();
	constexpr bool bHasFrame = true;
	constexpr bool bCanClick = true;
	Button->InitLook(bHasFrame);
	Button->ShowState(bActive, bCanClick);
	UVerticalBox* const Column = Tree.ConstructWidget<UVerticalBox>();
	UWidget* const Image = Steel().MakeImage(Picture ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
	UVerticalBoxSlot* const PictureSlot = Column->AddChildToVerticalBox(MakeSized(*Image, ToolPicture, ToolPicture));
	PictureSlot->SetHorizontalAlignment(HAlign_Center);
	PictureSlot->SetPadding(FMargin(0.f, ToolTilePictureTop, 0.f, 0.f));
	UTextBlock* const Name = Steel().MakeText(Label, ToolTileTextSize, bActive ? Skin.Bright() : Skin.Muted());
	Name->SetJustification(ETextJustify::Center);
	Column->AddChildToVerticalBox(Name)->SetHorizontalAlignment(HAlign_Center);
	UWidget* const Sized = MakeSized(*Column, 0.f, ToolTileHeight);
	Button->SetContent(Sized);
	if (UButtonSlot* ColumnSlot = Cast<UButtonSlot>(Sized->Slot))
	{
		ColumnSlot->SetPadding(FMargin(0.f));
	}
	Button->InitAction(MoveTemp(Action));
	return Button;
}

UWorldBuilderButton* FWorldBuilderParts::MakePictureTextButton(const FText& Label, UTexture2D* Picture, const bool bActive,
                                                               TFunction<void()> Action) const
{
	using namespace WorldBuilderControlsPrivate;
	UWorldBuilderButton* const Button = Tree.ConstructWidget<UWorldBuilderButton>();
	Button->SetStyle(RTSSteel::ButtonLook(bActive ? Skin.ConfirmButton : Skin.Button));
	UHorizontalBox* const Row = Tree.ConstructWidget<UHorizontalBox>();
	UWidget* const Image = Steel().MakeImage(Picture ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
	Row->AddChildToHorizontalBox(MakeSized(*Image, SmallPicture, SmallPicture))->SetVerticalAlignment(VAlign_Center);
	UHorizontalBoxSlot* const TextSlot = Row->AddChildToHorizontalBox(
		Steel().MakeText(Label, RTSSteel::SmallSize, Skin.Bright(), true));
	TextSlot->SetVerticalAlignment(VAlign_Center);
	TextSlot->SetPadding(FMargin(SmallPictureGap, 0.f, 0.f, 0.f));
	UWidget* const Sized = MakeSized(*Row, 0.f, PictureTextHeight);
	Button->SetContent(Sized);
	if (UButtonSlot* RowSlot = Cast<UButtonSlot>(Sized->Slot))
	{
		RowSlot->SetPadding(FMargin(0.f));
		RowSlot->SetHorizontalAlignment(HAlign_Center);
		RowSlot->SetVerticalAlignment(VAlign_Center);
	}
	Button->InitAction(MoveTemp(Action));
	return Button;
}

UWorldBuilderButton* FWorldBuilderParts::MakeSignButton(const FText& Sign, const FText& Tooltip, TFunction<void()> Action,
                                                        const bool bActive) const
{
	using namespace WorldBuilderControlsPrivate;
	UWorldBuilderPictureButton* const Button = Tree.ConstructWidget<UWorldBuilderPictureButton>();
	constexpr bool bHasFrame = true;
	constexpr bool bCanClick = true;
	Button->InitLook(bHasFrame);
	Button->ShowState(bActive, bCanClick);
	UTextBlock* const Text = Steel().MakeText(Sign, RTSSteel::SmallSize, Skin.Bright(), true);
	Text->SetJustification(ETextJustify::Center);
	UBorder* const Middle = Tree.ConstructWidget<UBorder>();
	Middle->SetBrush(RTSSteel::EmptyBrush());
	Middle->SetHorizontalAlignment(HAlign_Center);
	Middle->SetVerticalAlignment(VAlign_Center);
	Middle->SetContent(Text);
	UWidget* const Sized = MakeSized(*Middle, SignWidth, SignButtonHeight);
	Button->SetContent(Sized);
	if (UButtonSlot* TextSlot = Cast<UButtonSlot>(Sized->Slot))
	{
		TextSlot->SetPadding(FMargin(0.f));
	}
	AddTip(*Button, Tooltip);
	Button->InitAction(MoveTemp(Action));
	return Button;
}

UWorldBuilderButton* FWorldBuilderParts::MakeDropdown(const FText& Label, TFunction<void()> Action,
                                                      const TOptional<FLinearColor>& Color) const
{
	using namespace WorldBuilderControlsPrivate;
	UWorldBuilderButton* const Button = Tree.ConstructWidget<UWorldBuilderButton>();
	Button->SetStyle(RTSSteel::ButtonLook(RTSSteel::SliceBrush(Skin.Combo), RTSSteel::SliceBrush(Skin.ComboHovered),
	                                      RTSSteel::SliceBrush(Skin.ComboPressed)));
	UTextBlock* const Text = Steel().MakeText(Label, RTSSteel::SmallSize, Color.IsSet() ? FSlateColor(*Color) : Skin.Bright(), true);
	Text->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Text->SetClipping(EWidgetClipping::ClipToBounds);
	UWidget* const Sized = MakeSized(*Text, 0.f, DropdownHeight);
	if (USizeBoxSlot* const HeightSlot = Cast<USizeBoxSlot>(Text->Slot))
	{
		HeightSlot->SetVerticalAlignment(VAlign_Center);
	}
	Button->SetContent(Sized);
	if (UButtonSlot* TextSlot = Cast<UButtonSlot>(Sized->Slot))
	{
		TextSlot->SetPadding(FMargin(RTSSteel::FieldTextLeft, 0.f, RTSSteel::FieldTextRight, 0.f));
		TextSlot->SetHorizontalAlignment(HAlign_Fill);
		TextSlot->SetVerticalAlignment(VAlign_Fill);
	}
	Button->InitAction(MoveTemp(Action));
	return Button;
}

UWorldBuilderField* FWorldBuilderParts::MakeField(const FText& Text) const
{
	UWorldBuilderField* const Field = Tree.ConstructWidget<UWorldBuilderField>();
	WorldBuilderControlsPrivate::StyleField(Field->WidgetStyle, Skin);
	Field->SetText(Text);
	return Field;
}

UWorldBuilderTextArea* FWorldBuilderParts::MakeTextArea(const FText& Text, const FText& Hint) const
{
	UWorldBuilderTextArea* const Area = Tree.ConstructWidget<UWorldBuilderTextArea>();
	WorldBuilderControlsPrivate::StyleField(Area->WidgetStyle, Skin);
	Area->SetAutoWrapText(true);
	Area->SetHintText(Hint);
	Area->SetText(Text);
	return Area;
}

void FWorldBuilderParts::AddSpaced(UPanelWidget& Parent, UWidget& Child, const float Top) const
{
	const FMargin Padding(0.f, Top, 0.f, 0.f);
	UPanelSlot* const ChildSlot = Parent.AddChild(&Child);
	if (UVerticalBoxSlot* VerticalSlot = Cast<UVerticalBoxSlot>(ChildSlot))
	{
		VerticalSlot->SetPadding(Padding);
		return;
	}
	if (UScrollBoxSlot* ScrollSlot = Cast<UScrollBoxSlot>(ChildSlot))
	{
		ScrollSlot->SetPadding(Padding);
	}
}

UTextBlock* FWorldBuilderParts::AddHeading(UPanelWidget& Parent, const FText& Text, const bool bWarning) const
{
	UTextBlock* const Heading = Steel().MakeText(Text, RTSSteel::ValueSize, bWarning ? Skin.Warning() : Skin.Bright(), true);
	AddSpaced(Parent, *Heading, WorldBuilderControlsPrivate::HeadingGap);
	return Heading;
}

void FWorldBuilderParts::AddNote(UPanelWidget& Parent, const FText& Text, const bool bWarning) const
{
	UTextBlock* const Note = Steel().MakeText(Text, RTSSteel::SmallSize, bWarning ? Skin.Warning() : Skin.Muted());
	Note->SetAutoWrapText(true);
	AddSpaced(Parent, *Note, WorldBuilderControlsPrivate::RowGap);
}

void FWorldBuilderParts::AddSlider(UPanelWidget& Parent, const FWorldBuilderSliderSetup& Setup) const
{
	UHorizontalBox* const Texts = Tree.ConstructWidget<UHorizontalBox>();
	UTextBlock* const Label = Steel().MakeText(Setup.Label, RTSSteel::SmallSize, Skin.Muted());
	Texts->AddChildToHorizontalBox(Label)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	UTextBlock* const Value = Steel().MakeText(Setup.Format(Setup.Value), RTSSteel::SmallSize, Skin.Bright(), true);
	Texts->AddChildToHorizontalBox(Value);
	AddSpaced(Parent, *Texts, WorldBuilderControlsPrivate::RowGap);

	UWidget* Sized = nullptr;
	UWorldBuilderSlider* const Slider = MakeSlider(Setup.Min, Setup.Max, Sized);
	Slider->SetValue(Setup.Value);
	Slider->InitAction(Value, Setup.Format, Setup.Action);
	AddSpaced(Parent, *Sized, 0.f);
}

UWorldBuilderSlider* FWorldBuilderParts::MakeSlider(const float Min, const float Max, UWidget*& OutSized) const
{
	UWorldBuilderSlider* const Slider = Tree.ConstructWidget<UWorldBuilderSlider>();
	Slider->SetWidgetStyle(WorldBuilderControlsPrivate::MakeSliderStyle());
	Slider->IsFocusable = false;
	Slider->SetMinValue(Min);
	Slider->SetMaxValue(Max);
	OutSized = MakeSized(*Slider, 0.f, WorldBuilderControlsPrivate::SliderHeight);
	return Slider;
}

void FWorldBuilderParts::AddCheck(UPanelWidget& Parent, const FText& Label, const bool bIsOn,
                                  TFunction<void()> Toggle, const FText& Tip) const
{
	using namespace WorldBuilderControlsPrivate;
	UHorizontalBox* const Row = Tree.ConstructWidget<UHorizontalBox>();
	USizeBox* const Box = Tree.ConstructWidget<USizeBox>();
	Box->SetWidthOverride(CheckSize);
	Box->SetHeightOverride(CheckSize);
	const FLinearColor Fill = bIsOn ? FLinearColor(1.f, 0.72f, 0.1f) : RTSSteel::PlainFill;
	Box->SetContent(Steel().MakeImage(RTSSteel::RoundedBrush(Fill, FLinearColor(0.7f, 0.7f, 0.65f))));
	Row->AddChildToHorizontalBox(Box)->SetVerticalAlignment(VAlign_Center);
	UHorizontalBoxSlot* const TextSlot = Row->AddChildToHorizontalBox(
		Steel().MakeText(Label, RTSSteel::SmallSize, Skin.Bright()));
	TextSlot->SetPadding(FMargin(HeadingGap, 0.f, 0.f, 0.f));
	TextSlot->SetVerticalAlignment(VAlign_Center);

	UWorldBuilderButton* const Button = Tree.ConstructWidget<UWorldBuilderButton>();
	Button->SetStyle(RTSSteel::ButtonLook(RTSSteel::EmptyBrush(), RTSSteel::EmptyBrush(), RTSSteel::EmptyBrush()));
	Button->SetContent(Row);
	if (UButtonSlot* RowSlot = Cast<UButtonSlot>(Row->Slot))
	{
		RowSlot->SetHorizontalAlignment(HAlign_Left);
		RowSlot->SetPadding(FMargin(0.f, ButtonGap));
	}
	Button->InitAction(MoveTemp(Toggle));
	if (not Tip.IsEmpty())
	{
		AddTip(*Button, Tip);
	}
	AddSpaced(Parent, *Button, RowGap);
}

void FWorldBuilderParts::AddButtonRow(UPanelWidget& Parent, const TArray<UWorldBuilderButton*>& Buttons) const
{
	using namespace WorldBuilderControlsPrivate;
	UHorizontalBox* const Row = Tree.ConstructWidget<UHorizontalBox>();
	for (UWorldBuilderButton* Button : Buttons)
	{
		UHorizontalBoxSlot* const ButtonSlot = Row->AddChildToHorizontalBox(Button);
		ButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ButtonSlot->SetPadding(FMargin(ButtonGap * 0.5f, 0.f));
	}
	AddSpaced(Parent, *Row, RowGap);
}
