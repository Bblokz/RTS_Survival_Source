// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_WorldBuilderFilmTitles.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/RichTextBlock.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "ProtoRichTextBlock.h"
#include "RTS_Survival/GameUI/Portrait/PortraitSubtitle/SubtitleStyleDefaults.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Styling/CoreStyle.h"
#include "WorldBuilderTitleText.h"

namespace WorldBuilderFilmTitlesPrivate
{
	using EPreset = EWorldBuilderTitlePreset;

	constexpr float DesignWidth = 1920.f;
	constexpr float DesignHeight = 1080.f;
	constexpr float LetterboxFraction = 0.1f;
	constexpr float LetterboxInset = DesignHeight * LetterboxFraction;
	constexpr float SafeWidthMidpoint = DesignWidth * 0.5f;
	constexpr float SafeHeight = DesignHeight - LetterboxInset * 2.f;
	constexpr float SafeHeightMidpoint = SafeHeight * 0.5f;
	constexpr float EdgeInset = 28.f;
	constexpr float LeftInset = 96.f;
	constexpr float LineGap = 8.f;
	constexpr float CaptionGap = 14.f;
	constexpr float ShortRule = 88.f;
	constexpr float LongRule = 148.f;
	constexpr float RuleThickness = 2.f;
	constexpr float StrongRuleThickness = 4.f;
	constexpr int32 DisplayFontThreshold = 24;
	constexpr int32 NoOutline = 0;
	constexpr int32 BodyOutline = 1;
	constexpr int32 DisplayOutline = 2;
	constexpr int32 DatePlateIndex = 1;
	constexpr float QuoteFallbackSkew = 0.18f;
	constexpr TCHAR GameTextTable[] =
		TEXT("/Game/RTS_Survival/Blueprints/GameUI/WeaponUI/AmmoButtonWidgets/DT_RichText.DT_RichText");
	constexpr TCHAR TakeoverTextTable[] =
		TEXT("/Game/RTS_Survival/Blueprints/GameUI/InfoTakeover/DT_InfoTakeoverTitleText.DT_InfoTakeoverTitleText");

	const FVector2D SoftShadow(1.5, 1.5);
	const FLinearColor Shadow(0.01f, 0.015f, 0.02f, 0.9f);
	const FLinearColor Steel(0.77f, 0.85f, 0.88f, 1.f);
	const FLinearColor Paper(0.95f, 0.93f, 0.86f, 1.f);
	const FLinearColor Signal(0.39f, 0.82f, 0.88f, 1.f);
	const FLinearColor Brass(0.95f, 0.72f, 0.42f, 1.f);
	const FLinearColor Danger(1.f, 0.27f, 0.22f, 1.f);
	const FLinearColor DangerAccent(1.f, 0.68f, 0.50f, 1.f);
	const FLinearColor OrderPlate(0.016f, 0.022f, 0.026f, 0.92f);
	const FMargin PlatePadding(22.f, 12.f);

	struct FPartLook
	{
		const TCHAR* Source = nullptr;
		int32 Size = 0;
		int32 Tracking = 0;
		int32 Outline = 0;
		float Width = 0.f;
		FLinearColor Ink = FLinearColor::White;
		FLinearColor Accent = Signal;
	};

	struct FPresetLook
	{
		const TCHAR* Name;
		FPartLook Main;
		FPartLook Second;
	};

	const FPartLook CaptionLook = {TEXT("Text_Title"), 34, 160, DisplayOutline, 1120.f, Paper, Brass};
	const FPartLook LargeLook = {TEXT("Text_Title"), 74, 95, DisplayOutline, 1392.f, Paper, Brass};
	const FPartLook LargeSecondLook = {TEXT("Text_SubTitle"), 30, 115, BodyOutline, 1100.f, Steel};
	const FPartLook ChapterLook = {TEXT("Text_Title"), 58, 135, DisplayOutline, 1280.f, Paper, Signal};
	const FPartLook ChapterSecondLook = {TEXT("Text_SubTitle"), 22, 185, BodyOutline, 1000.f, Brass};
	const FPartLook PlaceLook = {TEXT("Text_Title"), 46, 190, DisplayOutline, 1260.f, Steel, Signal};
	const FPartLook DateLook = {TEXT("Text_SubTitle"), 22, 35, NoOutline, 520.f, Steel};
	const FPartLook SubtitleLook = {TEXT("Text_SubTitle"), 23, 0, BodyOutline, 1060.f, Paper};
	const FPartLook SpeakerLook = {TEXT("Text_SubTitle"), 19, 70, BodyOutline, 1060.f, Signal, Brass};
	const FPartLook OrderLook = {TEXT("Text_Metal"), 23, 25, NoOutline, 640.f, Paper, Brass};
	const FPartLook WarningLook = {TEXT("Text_BadTitle"), 61, 85, DisplayOutline, 1240.f, Danger, DangerAccent};
	const FPartLook QuoteLook = {TEXT("Text_Cursive"), 42, 0, BodyOutline, 1160.f, Paper, Brass};
	const FPartLook AttributionLook = {TEXT("Text_SubTitle"), 22, 75, BodyOutline, 920.f, Steel, Brass};

	const FPresetLook Looks[] =
	{
		{TEXT("Caption"), CaptionLook, FPartLook()},
		{TEXT("Large"), LargeLook, LargeSecondLook},
		{TEXT("Chapter"), ChapterLook, ChapterSecondLook},
		{TEXT("PlaceAndDate"), PlaceLook, DateLook},
		{TEXT("Subtitle"), SubtitleLook, SpeakerLook},
		{TEXT("Order"), OrderLook, FPartLook()},
		{TEXT("Warning"), WarningLook, FPartLook()},
		{TEXT("Quote"), QuoteLook, AttributionLook}
	};
	static_assert(UE_ARRAY_COUNT(Looks) == static_cast<uint8>(EPreset::Count));

	struct FStyleSources
	{
		const UDataTable* Game;
		const UDataTable* Takeover;
		const UFont* MainFont;
		const UFont* ReadableFont;
	};

	template <typename RowType>
	const FTextBlockStyle* FindTextStyle(const UDataTable* Table, const FName RowName)
	{
		if (not IsValid(Table))
		{
			return nullptr;
		}
		const UScriptStruct* const Struct = Table->GetRowStruct();
		if (not IsValid(Struct) || not Struct->IsChildOf(RowType::StaticStruct()))
		{
			return nullptr;
		}
		const RowType* const Row = Table->FindRow<RowType>(RowName, TEXT("Film title styles"), false);
		return Row != nullptr ? &Row->TextStyle : nullptr;
	}

	FSlateFontInfo MakeFont(const FPartLook& Look, const FStyleSources& Sources, const FTextBlockStyle* Source)
	{
		const float Size = static_cast<float>(Look.Size);
		if (Look.Size < DisplayFontThreshold)
		{
			return IsValid(Sources.ReadableFont)
				? FSlateFontInfo(Sources.ReadableFont, Size, FName(SubtitleStyleDefaults::ReadableTypeface))
				: FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), Size);
		}
		if (Source != nullptr && IsValid(Source->Font.FontObject.Get()))
		{
			return Source->Font;
		}
		return IsValid(Sources.MainFont)
			? FSlateFontInfo(Sources.MainFont, Size)
			: FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), Size);
	}

	FRichTextStyleRow MakeRow(const FStyleSources& Sources, const FPartLook& Look, const FName RowName, const FLinearColor& Ink)
	{
		const FTextBlockStyle* Source = FindTextStyle<FRichTextStyleRow>(Sources.Game, RowName);
		if (Source == nullptr)
		{
			Source = FindTextStyle<FProtoRichTextStyleRow>(Sources.Takeover, RowName);
		}
		FRichTextStyleRow Row;
		Row.TextStyle = Source != nullptr ? *Source : FCoreStyle::Get().GetWidgetStyle<FTextBlockStyle>(TEXT("NormalText"));
		Row.TextStyle.SetFont(MakeFont(Look, Sources, Source));
		Row.TextStyle.Font.Size = static_cast<float>(Look.Size);
		Row.TextStyle.Font.LetterSpacing = Look.Tracking;
		Row.TextStyle.Font.FontMaterial = nullptr;
		Row.TextStyle.Font.OutlineSettings = FFontOutlineSettings(Look.Outline, Shadow);
		if (Source == nullptr && RowName == FName(TEXT("Text_Cursive")))
		{
			Row.TextStyle.Font.SkewAmount = QuoteFallbackSkew;
		}
		Row.TextStyle.SetColorAndOpacity(Ink);
		// The typing plates give contrast without adding measured width at each reveal boundary.
		Row.TextStyle.SetShadowOffset(Look.Outline == NoOutline ? FVector2D::ZeroVector : SoftShadow);
		Row.TextStyle.SetShadowColorAndOpacity(Look.Outline == NoOutline ? FLinearColor::Transparent : Shadow);
		Row.TextStyle.SetStrikeBrush(FSlateNoResource());
		Row.TextStyle.SetUnderlineBrush(FSlateNoResource());
		return Row;
	}

	void AddHiddenRow(UDataTable& Table, const FString& Name, FRichTextStyleRow Row)
	{
		// Slate includes outline and shadow extents in its measurements even when their ink is clear.
		Row.TextStyle.SetColorAndOpacity(FLinearColor::Transparent);
		Row.TextStyle.SetShadowColorAndOpacity(FLinearColor::Transparent);
		Row.TextStyle.Font.OutlineSettings.OutlineColor = FLinearColor::Transparent;
		Table.AddRow(FName(*(Name + TEXT("Hidden"))), Row);
	}

	void AddPartRows(UDataTable& Table, const FStyleSources& Sources, const FString& Name, const FPartLook& Look)
	{
		const FRichTextStyleRow Main = MakeRow(Sources, Look, FName(Look.Source), Look.Ink);
		const FString AccentName = Name + TEXT("Accent");
		FRichTextStyleRow Accent = MakeRow(Sources, Look, TEXT("Text_Accent"), Look.Accent);
		Accent.TextStyle.SetFont(Main.TextStyle.Font);
		Table.AddRow(FName(*Name), Main);
		Table.AddRow(FName(*AccentName), Accent);
		AddHiddenRow(Table, Name, Main);
		AddHiddenRow(Table, AccentName, Accent);
	}

	const FPresetLook& GetLook(const EPreset Preset)
	{
		return Looks[static_cast<uint8>(Preset)];
	}

	bool IsTitle(const FWorldBuilderFilmClip& Clip)
	{
		if (Clip.Track != EWorldBuilderFilmTrack::Title || Clip.Preset >= EPreset::Count)
		{
			return false;
		}
		return not Clip.Text.IsEmpty() || (GetLook(Clip.Preset).Second.Source != nullptr && not Clip.SecondText.IsEmpty());
	}

	void FillCanvas(UCanvasPanel& Canvas, UWidget& Widget, const FMargin& Inset)
	{
		UCanvasPanelSlot* const Slot = Canvas.AddChildToCanvas(&Widget);
		Slot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		Slot->SetOffsets(Inset);
	}

	void Place(UCanvasPanel& Canvas, UWidget& Widget, const FVector2D& Position, const FVector2D& Alignment)
	{
		UCanvasPanelSlot* const Slot = Canvas.AddChildToCanvas(&Widget);
		Slot->SetAutoSize(true);
		Slot->SetPosition(Position);
		Slot->SetAlignment(Alignment);
	}

	URichTextBlock* MakeText(UWidgetTree& Tree, UDataTable& Styles, const FPartLook& Look, const FString& Name,
	                        const ETextJustify::Type Justification)
	{
		URichTextBlock* const Text = Tree.ConstructWidget<URichTextBlock>();
		Text->SetTextStyleSet(&Styles);
		const FRichTextStyleRow* const Row = Styles.FindRow<FRichTextStyleRow>(FName(*Name), TEXT("Film title text"), false);
		if (Row != nullptr)
		{
			Text->SetDefaultTextStyle(Row->TextStyle);
		}
		Text->SetWrapTextAt(Look.Width);
		Text->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
		Text->SetJustification(Justification);
		return Text;
	}

	USizeBox* MakeRule(UWidgetTree& Tree, const float Width, const float Height, const FLinearColor& Color)
	{
		USizeBox* const Rule = Tree.ConstructWidget<USizeBox>();
		if (Width > 0.f)
		{
			Rule->SetWidthOverride(Width);
		}
		if (Height > 0.f)
		{
			Rule->SetHeightOverride(Height);
		}
		UImage* const Line = Tree.ConstructWidget<UImage>();
		Line->SetColorAndOpacity(Color);
		Rule->SetContent(Line);
		return Rule;
	}

	UWidget* MakeSteelPlate(UWidgetTree& Tree, UWidget& Content)
	{
		UBorder* const Plate = Tree.ConstructWidget<UBorder>();
		Plate->SetBrush(SubtitleStyleDefaults::MakePanelBrush());
		Plate->SetPadding(PlatePadding);
		Plate->SetContent(&Content);
		return Plate;
	}

	UWidget* MakeFieldPlate(UWidgetTree& Tree, UWidget& Text, const FLinearColor& Color)
	{
		UHorizontalBox* const Row = Tree.ConstructWidget<UHorizontalBox>();
		Row->AddChildToHorizontalBox(MakeRule(Tree, StrongRuleThickness, 0.f, Color))->SetVerticalAlignment(VAlign_Fill);
		Row->AddChildToHorizontalBox(&Text)->SetPadding(PlatePadding);
		UBorder* const Plate = Tree.ConstructWidget<UBorder>();
		Plate->SetPadding(FMargin(0.f));
		Plate->SetBrush(FSlateColorBrush(OrderPlate));
		Plate->SetContent(Row);
		return Plate;
	}

	UWidget* MakeCaption(UWidgetTree& Tree, URichTextBlock& Text)
	{
		UHorizontalBox* const Row = Tree.ConstructWidget<UHorizontalBox>();
		Row->AddChildToHorizontalBox(MakeRule(Tree, ShortRule, RuleThickness, Brass))->SetVerticalAlignment(VAlign_Center);
		UHorizontalBoxSlot* const TextSlot = Row->AddChildToHorizontalBox(&Text);
		TextSlot->SetVerticalAlignment(VAlign_Center);
		TextSlot->SetPadding(FMargin(CaptionGap, 0.f));
		Row->AddChildToHorizontalBox(MakeRule(Tree, ShortRule, RuleThickness, Brass))->SetVerticalAlignment(VAlign_Center);
		return Row;
	}

	void AddLine(UVerticalBox& Column, UWidget* Line, const float TopGap, const EHorizontalAlignment Alignment = HAlign_Center)
	{
		if (not IsValid(Line))
		{
			return;
		}
		UVerticalBoxSlot* const Slot = Column.AddChildToVerticalBox(Line);
		Slot->SetPadding(FMargin(0.f, TopGap, 0.f, 0.f));
		Slot->SetHorizontalAlignment(Alignment);
	}

	UWidget* MakePlaceAndDate(UWidgetTree& Tree, const FWorldBuilderShownTitle& Title)
	{
		UCanvasPanel* const Split = Tree.ConstructWidget<UCanvasPanel>();
		UVerticalBox* const PlaceColumn = Tree.ConstructWidget<UVerticalBox>();
		AddLine(*PlaceColumn, Title.Text, 0.f);
		AddLine(*PlaceColumn, MakeRule(Tree, LongRule, RuleThickness, Signal), LineGap);
		Place(*Split, *PlaceColumn, FVector2D(SafeWidthMidpoint, EdgeInset), FVector2D(0.5, 0.0));
		UWidget* const Date = MakeFieldPlate(Tree, *Title.SecondText, Signal);
		Place(*Split, *Date, FVector2D(LeftInset, SafeHeight - EdgeInset), FVector2D(0.0, 1.0));
		return Split;
	}

	UWidget* MakeCenterTitle(UWidgetTree& Tree, const FWorldBuilderShownTitle& Title, const EPreset Preset)
	{
		UVerticalBox* const Column = Tree.ConstructWidget<UVerticalBox>();
		switch (Preset)
		{
		case EPreset::Chapter:
			AddLine(*Column, Title.SecondText, 0.f);
			AddLine(*Column, MakeRule(Tree, LongRule, RuleThickness, Brass), LineGap);
			break;
		case EPreset::Warning:
			AddLine(*Column, MakeRule(Tree, LongRule, StrongRuleThickness, Danger), 0.f);
			break;
		default:
			break;
		}
		AddLine(*Column, Title.Text, LineGap);
		if (Preset == EPreset::Large || Preset == EPreset::Quote)
		{
			const FLinearColor& Color = Preset == EPreset::Quote ? Steel : Brass;
			AddLine(*Column, MakeRule(Tree, ShortRule, RuleThickness, Color), LineGap);
			AddLine(*Column, Title.SecondText, LineGap);
		}
		return Column;
	}

	UWidget* MakeSubtitle(UWidgetTree& Tree, const FWorldBuilderShownTitle& Title)
	{
		UVerticalBox* const Column = Tree.ConstructWidget<UVerticalBox>();
		AddLine(*Column, Title.SecondText, 0.f, HAlign_Left);
		AddLine(*Column, Title.Text, 0.f, HAlign_Left);
		return MakeSteelPlate(Tree, *Column);
	}

	UWidget* MakeRoot(UWidgetTree& Tree, const FWorldBuilderShownTitle& Title, const EPreset Preset)
	{
		switch (Preset)
		{
		case EPreset::Caption: return MakeCaption(Tree, *Title.Text);
		case EPreset::Subtitle: return MakeSubtitle(Tree, Title);
		case EPreset::Order: return MakeFieldPlate(Tree, *Title.Text, Brass);
		case EPreset::PlaceAndDate: return MakePlaceAndDate(Tree, Title);
		default: return MakeCenterTitle(Tree, Title, Preset);
		}
	}

	void UpdateLine(URichTextBlock& Block, const FString& Style, const FString& Text, FString& PreviousText,
	                const int32 Shown, int32& PreviousShown)
	{
		const bool bTextChanged = not Text.Equals(PreviousText, ESearchCase::CaseSensitive);
		if (Shown == PreviousShown && not bTextChanged)
		{
			return;
		}
		const FString Rich = WorldBuilderTitleText::MakeRich(Text, Style, Shown);
		Block.SetText(FText::AsCultureInvariant(Rich));
		PreviousShown = Shown;
		if (bTextChanged)
		{
			PreviousText = Text;
		}
	}

	void SetLineVisibility(UWidget& Line, const FString& Text)
	{
		const ESlateVisibility Visibility = Text.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible;
		if (Line.GetVisibility() != Visibility)
		{
			Line.SetVisibility(Visibility);
		}
	}

	void AddBottomTitle(UOverlay& Layer, UWidget& Title)
	{
		UOverlaySlot* const Slot = Layer.AddChildToOverlay(&Title);
		Slot->SetHorizontalAlignment(HAlign_Center);
		Slot->SetVerticalAlignment(VAlign_Bottom);
	}
}

void UW_WorldBuilderFilmTitles::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildTree();
}

TSharedRef<SWidget> UW_WorldBuilderFilmTitles::RebuildWidget()
{
	BuildTree();
	return Super::RebuildWidget();
}

void UW_WorldBuilderFilmTitles::MakeStyles()
{
	using namespace WorldBuilderFilmTitlesPrivate;
	const FStyleSources Sources =
	{
		LoadObject<UDataTable>(nullptr, GameTextTable, nullptr, LOAD_NoWarn | LOAD_Quiet),
		LoadObject<UDataTable>(nullptr, TakeoverTextTable, nullptr, LOAD_NoWarn | LOAD_Quiet),
		LoadObject<UFont>(nullptr, SubtitleStyleDefaults::MainFontPath, nullptr, LOAD_NoWarn | LOAD_Quiet),
		LoadObject<UFont>(nullptr, SubtitleStyleDefaults::ReadableFontPath, nullptr, LOAD_NoWarn | LOAD_Quiet)
	};
	M_Styles = NewObject<UDataTable>(this, NAME_None, RF_Transient);
	M_Styles->RowStruct = FRichTextStyleRow::StaticStruct();
	for (const FPresetLook& Look : Looks)
	{
		AddPartRows(*M_Styles, Sources, Look.Name, Look.Main);
		if (Look.Second.Source != nullptr)
		{
			AddPartRows(*M_Styles, Sources, FString(Look.Name) + TEXT("Second"), Look.Second);
		}
	}
}

void UW_WorldBuilderFilmTitles::BuildTree()
{
	using namespace WorldBuilderFilmTitlesPrivate;
	if (not IsValid(WidgetTree) || WidgetTree->RootWidget != nullptr)
	{
		return;
	}
	MakeStyles();
	UCanvasPanel* const Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	M_Black = WidgetTree->ConstructWidget<UBorder>();
	M_Black->SetBrush(FSlateColorBrush(FLinearColor::Black));
	M_Black->SetPadding(FMargin(0.f));
	SetBlack(0.f);
	FillCanvas(*Root, *M_Black, FMargin(0.f));

	UScaleBox* const Scale = WidgetTree->ConstructWidget<UScaleBox>();
	Scale->SetStretch(EStretch::ScaleToFit);
	FillCanvas(*Root, *Scale, FMargin(0.f));
	USizeBox* const Design = WidgetTree->ConstructWidget<USizeBox>();
	Design->SetWidthOverride(DesignWidth);
	Design->SetHeightOverride(DesignHeight);
	Scale->SetContent(Design);

	UCanvasPanel* const Frame = WidgetTree->ConstructWidget<UCanvasPanel>();
	Design->SetContent(Frame);
	M_Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	M_Canvas->SetClipping(EWidgetClipping::ClipToBoundsAlways);
	FillCanvas(*Frame, *M_Canvas, FMargin(0.f, LetterboxInset, 0.f, LetterboxInset));
	BuildBottomRows();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UW_WorldBuilderFilmTitles::BuildBottomRows()
{
	using namespace WorldBuilderFilmTitlesPrivate;
	UVerticalBox* const Bottom = WidgetTree->ConstructWidget<UVerticalBox>();
	M_Subtitles = WidgetTree->ConstructWidget<UOverlay>();
	M_Captions = WidgetTree->ConstructWidget<UOverlay>();
	AddLine(*Bottom, M_Subtitles, 0.f);
	AddLine(*Bottom, M_Captions, CaptionGap);
	// A wrapped caption can grow upward without covering the dialogue above it.
	Place(*M_Canvas, *Bottom, FVector2D(SafeWidthMidpoint, SafeHeight - EdgeInset), FVector2D(0.5, 1.0));
}

bool UW_WorldBuilderFilmTitles::GetIsValidLayers() const
{
	if (IsValid(M_Canvas) && IsValid(M_Black) && IsValid(M_Subtitles) && IsValid(M_Captions) && IsValid(M_Styles))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, TEXT("M_Canvas, M_Black, M_Subtitles, M_Captions or M_Styles"), TEXT("GetIsValidLayers"), this);
	return false;
}

void UW_WorldBuilderFilmTitles::SetBlack(const float Opacity) const
{
	const ESlateVisibility BlackVisibility = Opacity > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	if (M_Black->GetVisibility() != BlackVisibility)
	{
		M_Black->SetVisibility(BlackVisibility);
	}
	if (M_Black->GetRenderOpacity() != Opacity)
	{
		M_Black->SetRenderOpacity(Opacity);
	}
}

void UW_WorldBuilderFilmTitles::ShowAt(const TArray<FWorldBuilderFilmClip>& Clips, const float Seconds)
{
	if (not FMath::IsFinite(Seconds))
	{
		HideAll();
		return;
	}
	BuildTree();
	if (not GetIsValidLayers())
	{
		return;
	}
	SetBlack(WorldBuilderFilmClips::GetBlackAt(Clips, Seconds));
	RemoveInactiveTitles(Clips, Seconds);
	for (int32 Index = 0; Index < Clips.Num(); ++Index)
	{
		const FWorldBuilderFilmClip& Clip = Clips[Index];
		if (not WorldBuilderFilmTitlesPrivate::IsTitle(Clip))
		{
			continue;
		}
		const float Opacity = WorldBuilderFilmClips::GetShown(Clip, Seconds);
		if (Opacity > 0.f)
		{
			ShowTitle(Index, Clip, Seconds, Opacity);
		}
	}
}

void UW_WorldBuilderFilmTitles::HideAll()
{
	if (not IsValid(WidgetTree) || WidgetTree->RootWidget == nullptr)
	{
		return;
	}
	if (not GetIsValidLayers())
	{
		return;
	}
	SetBlack(0.f);
	for (const TPair<int32, FWorldBuilderShownTitle>& Entry : M_Titles)
	{
		Entry.Value.Root->RemoveFromParent();
	}
	M_Titles.Reset();
}

void UW_WorldBuilderFilmTitles::RemoveInactiveTitles(const TArray<FWorldBuilderFilmClip>& Clips, const float Seconds)
{
	using namespace WorldBuilderFilmTitlesPrivate;
	for (auto Entry = M_Titles.CreateIterator(); Entry; ++Entry)
	{
		const FWorldBuilderFilmClip* const Clip = Clips.IsValidIndex(Entry.Key()) ? &Clips[Entry.Key()] : nullptr;
		if (Clip != nullptr && IsTitle(*Clip) && Clip->Preset == Entry.Value().Clip.Preset &&
		    WorldBuilderFilmClips::GetShown(*Clip, Seconds) > 0.f)
		{
			continue;
		}
		Entry.Value().Root->RemoveFromParent();
		Entry.RemoveCurrent();
	}
}

void UW_WorldBuilderFilmTitles::ShowTitle(const int32 Index, const FWorldBuilderFilmClip& Clip, const float Seconds, const float Opacity)
{
	FWorldBuilderShownTitle* Title = M_Titles.Find(Index);
	if (Title == nullptr)
	{
		Title = &M_Titles.Add(Index, MakeTitle(Clip));
		MountTitle(*Title->Root, Clip.Preset);
	}
	if (Title->Root->GetRenderOpacity() != Opacity)
	{
		Title->Root->SetRenderOpacity(Opacity);
	}
	UpdateTitle(*Title, Clip, Seconds);
}

FWorldBuilderShownTitle UW_WorldBuilderFilmTitles::MakeTitle(const FWorldBuilderFilmClip& Clip)
{
	using namespace WorldBuilderFilmTitlesPrivate;
	const FPresetLook& Look = GetLook(Clip.Preset);
	const bool bLeft = Clip.Preset == EPreset::Order || Clip.Preset == EPreset::Subtitle;
	FWorldBuilderShownTitle Title;
	Title.Text = MakeText(*WidgetTree, *M_Styles, Look.Main, Look.Name, bLeft ? ETextJustify::Left : ETextJustify::Center);
	if (Look.Second.Source != nullptr)
	{
		const bool bSecondLeft = bLeft || Clip.Preset == EPreset::PlaceAndDate;
		Title.SecondText = MakeText(*WidgetTree, *M_Styles, Look.Second, FString(Look.Name) + TEXT("Second"),
		                           bSecondLeft ? ETextJustify::Left : ETextJustify::Center);
	}
	Title.Root = MakeRoot(*WidgetTree, Title, Clip.Preset);
	return Title;
}

void UW_WorldBuilderFilmTitles::MountTitle(UWidget& Root, const EWorldBuilderTitlePreset Preset) const
{
	using namespace WorldBuilderFilmTitlesPrivate;
	switch (Preset)
	{
	case EPreset::Caption:
		AddBottomTitle(*M_Captions, Root);
		return;
	case EPreset::Subtitle:
		AddBottomTitle(*M_Subtitles, Root);
		return;
	case EPreset::PlaceAndDate:
		FillCanvas(*M_Canvas, Root, FMargin(0.f));
		return;
	case EPreset::Order:
		Place(*M_Canvas, Root, FVector2D(LeftInset, SafeHeightMidpoint), FVector2D(0.0, 0.5));
		return;
	default:
		Place(*M_Canvas, Root, FVector2D(SafeWidthMidpoint, SafeHeightMidpoint), FVector2D(0.5, 0.5));
	}
}

void UW_WorldBuilderFilmTitles::UpdateTitle(FWorldBuilderShownTitle& Title, const FWorldBuilderFilmClip& Clip, const float Seconds) const
{
	using namespace WorldBuilderFilmTitlesPrivate;
	const FString Style = GetLook(Clip.Preset).Name;
	const int32 MainLetters = Clip.Preset == EPreset::Order
		? WorldBuilderTitleText::GetShownLetters(Clip, Clip.Text, Seconds) : INDEX_NONE;
	SetLineVisibility(*Title.Text, Clip.Text);
	UpdateLine(*Title.Text, Style, Clip.Text, Title.Clip.Text, MainLetters, Title.Letters);
	Title.Clip.Preset = Clip.Preset;

	URichTextBlock* const Second = Title.SecondText;
	if (not IsValid(Second))
	{
		return;
	}
	const UCanvasPanel* const Split = Clip.Preset == EPreset::PlaceAndDate ? Cast<UCanvasPanel>(Title.Root.Get()) : nullptr;
	UWidget* const DatePlate = IsValid(Split) ? Split->GetChildAt(DatePlateIndex) : nullptr;
	UWidget& SecondLine = IsValid(DatePlate) ? *DatePlate : *Second;
	SetLineVisibility(SecondLine, Clip.SecondText);
	const int32 SecondLetters = Clip.Preset == EPreset::PlaceAndDate
		? WorldBuilderTitleText::GetShownLetters(Clip, Clip.SecondText, Seconds) : INDEX_NONE;
	UpdateLine(*Second, Style + TEXT("Second"), Clip.SecondText, Title.Clip.SecondText, SecondLetters, Title.SecondLetters);
}
