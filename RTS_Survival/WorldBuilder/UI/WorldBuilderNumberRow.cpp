// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderNumberRow.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderNumberTexts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderNumberRow"

namespace WorldBuilderNumberRowPrivate
{
	constexpr float RowGap = 6.f;
	constexpr float BoxGap = 10.f;
	constexpr float SignGap = 4.f;
	constexpr float BoxHeight = 30.f;
	constexpr float TimeBoxWidth = 40.f;
	constexpr float NumberBoxWidth = 64.f;
	constexpr int32 TimeDigits = 2;
	constexpr int32 NumberDigits = 6;
	const FMargin BoxPadding(5.f, 4.f);

	/** What the slider and the boxes share. They only know it weakly: a new panel throws them away at any moment. */
	struct FNumberRow : TSharedFromThis<FNumberRow>
	{
		explicit FNumberRow(const FWorldBuilderNumberSetup& InSetup)
			: Setup(InSetup)
			, Value(InSetup.Value)
		{
		}

		FWorldBuilderNumberSetup Setup;
		float Value = 0.f;
		TWeakObjectPtr<UWorldBuilderSlider> Slider;
		TWeakObjectPtr<UTextBlock> Word;
		// The minutes and the seconds, or only the first for a number.
		TWeakObjectPtr<UWorldBuilderField> FirstBox;
		TWeakObjectPtr<UWorldBuilderField> SecondBox;
		// The slider reports what the code sets too.
		bool bIsFollowing = false;

		float GetSliderMax() const { return Setup.SliderMax > 0.f ? FMath::Min(Setup.SliderMax, Setup.Max) : Setup.Max; }
		float GetSliderMin() const { return Setup.SliderMin != 0.f ? FMath::Max(Setup.SliderMin, Setup.Min) : Setup.Min; }
		int32 GetInBoxes() const { return FMath::RoundToInt32(Value * Setup.BoxScale); }

		void Show();
		void Slide(float SliderValue, bool bIsFinal);
		void TakeTyped();
		TOptional<int32> Read() const;
	};

	void SetBox(const TWeakObjectPtr<UWorldBuilderField>& Box, const FString& Text)
	{
		if (Box.IsValid() && not Box->GetText().ToString().Equals(Text))
		{
			Box->SetText(FText::FromString(Text));
		}
	}

	void FNumberRow::Show()
	{
		const int32 InBoxes = GetInBoxes();
		if (Setup.bIsTime)
		{
			SetBox(FirstBox, FString::FromInt(WorldBuilderNumberTexts::GetMinutesPart(InBoxes)));
			SetBox(SecondBox, WorldBuilderNumberTexts::FormatSecondsPart(InBoxes));
		}
		else
		{
			SetBox(FirstBox, FString::FromInt(InBoxes));
		}
		if (Word.IsValid())
		{
			Word->SetText(Setup.Word ? Setup.Word(Value) : FText());
		}
		if (Slider.IsValid())
		{
			const TGuardValue<bool> Following(bIsFollowing, true);
			Slider->SetValue(FMath::Clamp(Value, GetSliderMin(), GetSliderMax()));
		}
	}

	void FNumberRow::Slide(const float SliderValue, const bool bIsFinal)
	{
		if (bIsFollowing)
		{
			return;
		}
		const TSharedRef<FNumberRow> Keep = AsShared();
		const float Step = FMath::Max(Setup.Step, UE_KINDA_SMALL_NUMBER);
		// The least value stays reachable when it lies between two steps.
		Value = FMath::Clamp(FMath::RoundToFloat(SliderValue / Step) * Step, GetSliderMin(), GetSliderMax());
		Show();
		Setup.Action(Value, bIsFinal);
	}

	TOptional<int32> FNumberRow::Read() const
	{
		const FString First = FirstBox.IsValid() ? FirstBox->GetText().ToString() : FString();
		const FString Second = SecondBox.IsValid() ? SecondBox->GetText().ToString() : FString();
		if (Setup.bIsTime)
		{
			return WorldBuilderNumberTexts::ParseTime(First, Second);
		}
		return Setup.Min < 0.f ? WorldBuilderNumberTexts::ParseSigned(First) : WorldBuilderNumberTexts::ParseWhole(First);
	}

	void FNumberRow::TakeTyped()
	{
		const TSharedRef<FNumberRow> Keep = AsShared();
		const TOptional<int32> Typed = Read();
		const float Wanted = Typed.IsSet() ? static_cast<float>(Typed.GetValue()) / Setup.BoxScale : Value;
		const float Fitting = FMath::Clamp(Wanted, Setup.Min, Setup.Max);
		// A step of undo for nothing would confuse the player.
		const bool bIsNew = FMath::RoundToInt32(Fitting * Setup.BoxScale) != GetInBoxes();
		if (bIsNew)
		{
			Value = Fitting;
		}
		Show();
		if (bIsNew)
		{
			constexpr bool bIsFinal = true;
			Setup.Action(Value, bIsFinal);
		}
	}

	UWorldBuilderField* AddBox(const FWorldBuilderParts& Parts, UHorizontalBox& Row, const TSharedRef<FNumberRow>& Number,
	                           const float Left)
	{
		const bool bIsTime = Number->Setup.bIsTime;
		UWorldBuilderField* const Box = Parts.MakeField(FText());
		Box->WidgetStyle.SetPadding(BoxPadding);
		Box->SetJustification(ETextJustify::Center);
		Box->SetSelectAllTextWhenFocused(true);
		Box->InitAction(bIsTime ? TimeDigits : NumberDigits, [](const FText&) {}, [Number] { Number->TakeTyped(); });
		Box->InitCancel([Number] { Number->Show(); });
		UHorizontalBoxSlot* const BoxSlot = Row.AddChildToHorizontalBox(
			Parts.MakeSized(*Box, bIsTime ? TimeBoxWidth : NumberBoxWidth, BoxHeight));
		BoxSlot->SetPadding(FMargin(Left, 0.f, 0.f, 0.f));
		BoxSlot->SetVerticalAlignment(VAlign_Center);
		return Box;
	}

	void AddSign(const FWorldBuilderParts& Parts, UHorizontalBox& Row, const FText& Sign)
	{
		UHorizontalBoxSlot* const SignSlot = Row.AddChildToHorizontalBox(
			Parts.Steel().MakeText(Sign, RTSSteel::SmallSize, Parts.Skin.Bright(), true));
		SignSlot->SetPadding(FMargin(SignGap, 0.f, 0.f, 0.f));
		SignSlot->SetVerticalAlignment(VAlign_Center);
	}

	void AddBoxes(const FWorldBuilderParts& Parts, UHorizontalBox& Row, const TSharedRef<FNumberRow>& Number)
	{
		Number->FirstBox = AddBox(Parts, Row, Number, BoxGap);
		if (not Number->Setup.bIsTime)
		{
			if (not Number->Setup.Unit.IsEmpty())
			{
				AddSign(Parts, Row, Number->Setup.Unit);
			}
			return;
		}
		AddSign(Parts, Row, LOCTEXT("TimeSign", ":"));
		Number->SecondBox = AddBox(Parts, Row, Number, SignGap);
		Parts.AddTip(*Number->FirstBox, LOCTEXT("MinutesTip", "Minutes"));
		Parts.AddTip(*Number->SecondBox, LOCTEXT("SecondsTip", "Seconds"));
	}
}

UWorldBuilderField* WorldBuilderNumberRow::Add(const FWorldBuilderParts& Parts, UPanelWidget& Body, const FWorldBuilderNumberSetup& Setup)
{
	using namespace WorldBuilderNumberRowPrivate;
	const TSharedRef<FNumberRow> Number = MakeShared<FNumberRow>(Setup);
	UHorizontalBox* const Texts = Parts.Tree.ConstructWidget<UHorizontalBox>();
	UTextBlock* const Label = Parts.Steel().MakeText(Setup.Label, RTSSteel::SmallSize, Parts.Skin.Muted());
	Texts->AddChildToHorizontalBox(Label)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	UTextBlock* const Word = Parts.Steel().MakeText(FText(), RTSSteel::SmallSize, Parts.Skin.Bright(), true);
	Texts->AddChildToHorizontalBox(Word);
	Number->Word = Word;
	Parts.AddSpaced(Body, *Texts, RowGap);

	UHorizontalBox* const Row = Parts.Tree.ConstructWidget<UHorizontalBox>();
	UWidget* SizedSlider = nullptr;
	UWorldBuilderSlider* const Slider = Parts.MakeSlider(Number->GetSliderMin(), Number->GetSliderMax(), SizedSlider);
	Slider->InitAction(nullptr, nullptr, [Number](const float Value, const bool bIsFinal) { Number->Slide(Value, bIsFinal); });
	Number->Slider = Slider;
	UHorizontalBoxSlot* const SliderSlot = Row->AddChildToHorizontalBox(SizedSlider);
	SliderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	SliderSlot->SetVerticalAlignment(VAlign_Center);
	AddBoxes(Parts, *Row, Number);
	if (Setup.Calculate)
	{
		UHorizontalBoxSlot* const SignSlot = Row->AddChildToHorizontalBox(
			Parts.MakeSignButton(LOCTEXT("CalculateSign", "\u0192"), LOCTEXT("CalculateTip", "Calculate this number in the match"), Setup.Calculate));
		SignSlot->SetPadding(FMargin(SignGap, 0.f, 0.f, 0.f));
		SignSlot->SetVerticalAlignment(VAlign_Center);
	}
	Parts.AddSpaced(Body, *Row, 0.f);
	Number->Show();
	return Number->FirstBox.Get();
}

bool WorldBuilderNumberRow::GetIsTyping(UPanelWidget& Body)
{
	bool bIsTyping = false;
	UWidgetTree::ForWidgetAndChildren(&Body, [&bIsTyping](const UWidget* const Widget)
	{
		const UWorldBuilderField* const Field = Cast<UWorldBuilderField>(Widget);
		bIsTyping |= IsValid(Field) && Field->GetCanCancel() && Field->HasKeyboardFocus();
	});
	return bIsTyping;
}

#undef LOCTEXT_NAMESPACE
