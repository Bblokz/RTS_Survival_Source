#include "W_PauseNotice.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "RTS_Survival/GameUI/Portrait/PortraitSubtitle/SubtitleStyleDefaults.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"

namespace PauseNoticeStyle
{
	constexpr int32 TitleSize = 40;
	constexpr int32 WhoSize = 22;
	constexpr int32 HintSize = 16;
	constexpr float Centre = 0.5f;
	constexpr float LineGap = 8.f;
	// Dark enough for white text on snow, light enough to still see the units behind it.
	const FLinearColor Panel(0.f, 0.f, 0.f, 0.6f);
	const FMargin PanelPadding(56.f, 26.f);
	const FLinearColor Bright(1.f, 1.f, 1.f, 1.f);
	const FLinearColor Soft(0.82f, 0.82f, 0.78f, 1.f);
}

UW_PauseNotice::UW_PauseNotice(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	using namespace PauseNoticeStyle;
	static ConstructorHelpers::FObjectFinder<UFont> MainFont(SubtitleStyleDefaults::MainFontPath);
	static ConstructorHelpers::FObjectFinder<UFont> ReadableFont(SubtitleStyleDefaults::ReadableFontPath);
	const UObject* const TitleObject = MainFont.Succeeded() ? MainFont.Object : nullptr;
	const UObject* const LineObject = ReadableFont.Succeeded() ? ReadableFont.Object : nullptr;
	const FName LineFace(SubtitleStyleDefaults::ReadableTypeface);
	M_TitleFont = TitleObject != nullptr ? FSlateFontInfo(TitleObject, TitleSize)
		: FCoreStyle::GetDefaultFontStyle("Bold", TitleSize);
	M_WhoFont = LineObject != nullptr ? FSlateFontInfo(LineObject, WhoSize, LineFace)
		: FCoreStyle::GetDefaultFontStyle("Regular", WhoSize);
	M_HintFont = LineObject != nullptr ? FSlateFontInfo(LineObject, HintSize, LineFace)
		: FCoreStyle::GetDefaultFontStyle("Regular", HintSize);
}

UTextBlock* UW_PauseNotice::AddLine(UVerticalBox& Lines, const FSlateFontInfo& Font, const FLinearColor& Color,
	const float Gap) const
{
	auto* const Block = WidgetTree->ConstructWidget<UTextBlock>();
	Block->SetFont(Font);
	Block->SetJustification(ETextJustify::Center);
	Block->SetColorAndOpacity(FSlateColor(Color));
	Block->SetShadowColorAndOpacity(FLinearColor::Black);
	Block->SetShadowOffset(FVector2D::UnitVector);
	auto* const Placement = Lines.AddChildToVerticalBox(Block);
	Placement->SetHorizontalAlignment(HAlign_Center);
	Placement->SetPadding(FMargin(0.f, Gap, 0.f, 0.f));
	return Block;
}

void UW_PauseNotice::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	using namespace PauseNoticeStyle;
	// Clicks go through to the battlefield: orders and placements stay possible during the pause.
	SetVisibility(ESlateVisibility::HitTestInvisible);
	auto* const Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Canvas;
	auto* const Shade = WidgetTree->ConstructWidget<UBorder>();
	Shade->SetBrushColor(Panel);
	Shade->SetPadding(PanelPadding);
	auto* const Placement = Canvas->AddChildToCanvas(Shade);
	Placement->SetAnchors(FAnchors(Centre, Centre));
	Placement->SetAlignment(FVector2D(Centre, Centre));
	Placement->SetAutoSize(true);
	auto* const Lines = WidgetTree->ConstructWidget<UVerticalBox>();
	Shade->SetContent(Lines);
	auto* const Title = AddLine(*Lines, M_TitleFont, Bright, 0.f);
	Title->SetText(NSLOCTEXT("CoopPause", "Paused", "GAME PAUSED"));
	M_WhoLine = AddLine(*Lines, M_WhoFont, Bright, LineGap);
	M_HintLine = AddLine(*Lines, M_HintFont, Soft, LineGap);
}

void UW_PauseNotice::SetLines(const FText& Who, const FText& Hint)
{
	if (not GetIsValidWhoLine() || not GetIsValidHintLine())
	{
		return;
	}
	if (not M_WhoLine->GetText().EqualTo(Who))
	{
		M_WhoLine->SetText(Who);
	}
	if (not M_HintLine->GetText().EqualTo(Hint))
	{
		M_HintLine->SetText(Hint);
	}
	M_HintLine->SetVisibility(Hint.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

bool UW_PauseNotice::GetIsValidWhoLine() const
{
	if (IsValid(M_WhoLine))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_WhoLine", "GetIsValidWhoLine", this);
	return false;
}

bool UW_PauseNotice::GetIsValidHintLine() const
{
	if (IsValid(M_HintLine))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_HintLine", "GetIsValidHintLine", this);
	return false;
}
