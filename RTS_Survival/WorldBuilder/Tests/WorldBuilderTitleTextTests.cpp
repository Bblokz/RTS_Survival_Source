// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/Overlay.h"
#include "Components/RichTextBlock.h"
#include "Components/ScaleBox.h"
#include "Components/VerticalBox.h"
#include "Framework/Text/RichTextMarkupProcessing.h"
#include "RTS_Survival/WorldBuilder/Play/W_WorldBuilderFilmTitles.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTitleText.h"

namespace WorldBuilderTitleTextTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 First = 0;
	constexpr int32 Second = 1;
	constexpr int32 TwoTitles = 2;
	constexpr int32 NoLetters = 0;
	constexpr int32 OneLetter = 1;
	constexpr int32 ThreeLetters = 3;
	constexpr float Start = 0.f;
	constexpr float HalfSecond = 0.5f;
	constexpr float OneSecond = 1.f;
	constexpr float AfterTitle = 10.f;
	constexpr TCHAR Shield[] = TEXT("\U0001F6E1\uFE0F");

	struct FParsedTitle
	{
		FString Text;
		FString Ink;
		TArray<FString> Rows;
	};

	void AddParsedRun(FParsedTitle& Title, const FString& Output, const FTextRunParseResults& Run)
	{
		const FTextRange& Range = Run.Name.IsEmpty() ? Run.OriginalRange : Run.ContentRange;
		const FString Content = Output.Mid(Range.BeginIndex, Range.EndIndex - Range.BeginIndex);
		Title.Text += Content;
		Title.Rows.Add(Run.Name);
		if (not Run.Name.EndsWith(TEXT("Hidden"), ESearchCase::CaseSensitive))
		{
			Title.Ink += Content;
		}
	}

	FParsedTitle Parse(const FString& Rich)
	{
		FParsedTitle Title;
		TArray<FTextLineParseResults> Lines;
		FString Output;
		FDefaultRichTextMarkupParser::GetStaticInstance()->Process(Lines, Rich, Output);
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			if (Index > 0)
			{
				Title.Text.AppendChar(TEXT('\n'));
				Title.Ink.AppendChar(TEXT('\n'));
			}
			for (const FTextRunParseResults& Run : Lines[Index].Runs)
			{
				AddParsedRun(Title, Output, Run);
			}
		}
		return Title;
	}

	FParsedTitle Render(const FString& Text, const int32 Shown = INDEX_NONE)
	{
		return Parse(WorldBuilderTitleText::MakeRich(Text, TEXT("Large"), Shown));
	}

	FWorldBuilderFilmClip MakeClip(const FString& Text, const EWorldBuilderTitlePreset Preset = EWorldBuilderTitlePreset::Large)
	{
		FWorldBuilderFilmClip Clip;
		Clip.Text = Text;
		Clip.Preset = Preset;
		return Clip;
	}

	UW_WorldBuilderFilmTitles& MakeWidget()
	{
		UW_WorldBuilderFilmTitles* const Titles = NewObject<UW_WorldBuilderFilmTitles>(GetTransientPackage());
		Titles->Initialize();
		return *Titles;
	}

	URichTextBlock* FindText(const UW_WorldBuilderFilmTitles& Widget, const FString& Text)
	{
		URichTextBlock* Found = nullptr;
		Widget.WidgetTree->ForEachWidget([&Found, &Text](UWidget* const Part)
		{
			URichTextBlock* const Rich = Cast<URichTextBlock>(Part);
			if (not IsValid(Rich))
			{
				return;
			}
			if (Parse(Rich->GetText().ToString()).Text.Equals(Text, ESearchCase::CaseSensitive))
			{
				Found = Rich;
			}
		});
		return Found;
	}

	const UOverlay* FindBottomLayer(const UWidget* Widget)
	{
		for (const UWidget* Parent = Widget->GetParent(); IsValid(Parent); Parent = Parent->GetParent())
		{
			if (const UOverlay* const Layer = Cast<UOverlay>(Parent))
			{
				return Layer;
			}
		}
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitleLiteralMarkupTest, "RTS.WorldBuilder.TitleLiteralMarkup",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitleLiteralMarkupTest::RunTest(const FString&)
{
	const FString Typed = TEXT(R"(</> <Text_Bad> &amp; &lt; &gt; &quot; "On the bridge" 'Now')");
	const auto Title = WorldBuilderTitleTextTestsPrivate::Render(Typed);
	TestTrue(TEXT("Slate displays the raw punctuation and entity names"), Title.Text.Equals(Typed, ESearchCase::CaseSensitive));
	TestTrue(TEXT("The input cannot introduce a new style"), Title.Rows == TArray<FString>({TEXT("Large")}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitleAccentTest, "RTS.WorldBuilder.TitleAccent",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitleAccentTest::RunTest(const FString&)
{
	const auto Title = WorldBuilderTitleTextTestsPrivate::Render(TEXT("Hold *the\nline* *"));
	TestTrue(TEXT("The paired stars disappear and the last star stays"),
	         Title.Text.Equals(TEXT("Hold the\nline *"), ESearchCase::CaseSensitive));
	TestTrue(TEXT("The accent holds across the break"),
	         Title.Rows == TArray<FString>({TEXT("Large"), TEXT("LargeAccent"), TEXT("LargeAccent"), TEXT("Large")}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitleBlankTextTest, "RTS.WorldBuilder.TitleBlankText",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitleBlankTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderTitleTextTestsPrivate;
	TestTrue(TEXT("Empty text stays empty"), Render(TEXT("")).Text.IsEmpty());
	TestTrue(TEXT("Spaces stay in place"), Render(TEXT("   ")).Text.Equals(TEXT("   "), ESearchCase::CaseSensitive));
	TestTrue(TEXT("A blank line stays blank"), Render(TEXT("A\r\n\r\nB")).Text.Equals(TEXT("A\n\nB"), ESearchCase::CaseSensitive));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitleLongWordTest, "RTS.WorldBuilder.TitleLongWord",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitleLongWordTest::RunTest(const FString&)
{
	const FString Word = FString::ChrN(WorldBuilderFilmLimits::MaxTextLength, TEXT('X'));
	const auto Title = WorldBuilderTitleTextTestsPrivate::Render(Word);
	TestTrue(TEXT("Slate receives every character of a maximum-length word"), Title.Text.Equals(Word, ESearchCase::CaseSensitive));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitleCountLettersTest, "RTS.WorldBuilder.TitleCountLetters",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitleCountLettersTest::RunTest(const FString&)
{
	using namespace WorldBuilderTitleTextTestsPrivate;
	const FString Text = FString(TEXT("*")) + Shield + TEXT("*\n *");
	TestEqual(TEXT("An emoji, a space and a literal star each take one step"), WorldBuilderTitleText::CountLetters(Text), ThreeLetters);
	TestEqual(TEXT("An empty title has nothing to type"), WorldBuilderTitleText::CountLetters(TEXT("")), NoLetters);
	TestEqual(TEXT("A title can reach the character limit"),
	          WorldBuilderTitleText::CountLetters(FString::ChrN(WorldBuilderFilmLimits::MaxTextLength, TEXT('x'))),
	          WorldBuilderFilmLimits::MaxTextLength);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitleHiddenLettersTest, "RTS.WorldBuilder.TitleHiddenLetters",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitleHiddenLettersTest::RunTest(const FString&)
{
	using namespace WorldBuilderTitleTextTestsPrivate;
	const FString Text = FString(TEXT("*")) + Shield + TEXT("b* &");
	const FParsedTitle FirstLetter = Render(Text, OneLetter);
	TestTrue(TEXT("The reveal paints the whole emoji"), FirstLetter.Ink.Equals(Shield, ESearchCase::CaseSensitive));
	TestTrue(TEXT("The layout still receives the text in the hidden runs"),
	         FirstLetter.Text.Equals(FString(Shield) + TEXT("b &"), ESearchCase::CaseSensitive));
	TestTrue(TEXT("The hidden accent has its own style"),
	         FirstLetter.Rows == TArray<FString>({TEXT("LargeAccent"), TEXT("LargeAccentHidden"), TEXT("LargeHidden")}));
	TestTrue(TEXT("Zero letters paints nothing"), Render(Text, NoLetters).Ink.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitleTypingSpeedTest, "RTS.WorldBuilder.TitleTypingSpeed",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitleTypingSpeedTest::RunTest(const FString&)
{
	using namespace WorldBuilderTitleTextTestsPrivate;
	constexpr int32 LettersInHalfSecond = 14;
	const FWorldBuilderFilmClip Clip = MakeClip(TEXT("Advance to the far bank on signal."), EWorldBuilderTitlePreset::Order);
	TestEqual(TEXT("No letters have appeared at the start"), WorldBuilderTitleText::GetShownLetters(Clip, Clip.Text, Start), NoLetters);
	TestEqual(TEXT("An order types at 28 letters per second"),
	          WorldBuilderTitleText::GetShownLetters(Clip, Clip.Text, HalfSecond), LettersInHalfSecond);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitleTypingDeadlineTest, "RTS.WorldBuilder.TitleTypingDeadline",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitleTypingDeadlineTest::RunTest(const FString&)
{
	using namespace WorldBuilderTitleTextTestsPrivate;
	constexpr float DeadlineFraction = 0.6f;
	const FString Word = FString::ChrN(WorldBuilderFilmLimits::MaxTextLength, TEXT('X'));
	FWorldBuilderFilmClip Clip = MakeClip(Word, EWorldBuilderTitlePreset::Order);
	Clip.Seconds = WorldBuilderFilmLimits::MinClipSeconds;
	const float Deadline = Clip.GetEnd() * DeadlineFraction;
	TestTrue(TEXT("A long order starts typing even in the shortest clip"),
	         WorldBuilderTitleText::GetShownLetters(Clip, Clip.Text, Deadline * HalfSecond) > NoLetters);
	TestEqual(TEXT("All letters are shown after 60 percent of the clip"),
	          WorldBuilderTitleText::GetShownLetters(Clip, Clip.Text, Deadline), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitleInvalidClockTest, "RTS.WorldBuilder.TitleInvalidClock",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitleInvalidClockTest::RunTest(const FString&)
{
	using namespace WorldBuilderTitleTextTestsPrivate;
	FWorldBuilderFilmClip Clip = MakeClip(TEXT("Hold"), EWorldBuilderTitlePreset::Order);
	TestEqual(TEXT("NaN cannot reveal characters"),
	          WorldBuilderTitleText::GetShownLetters(Clip, Clip.Text, std::numeric_limits<float>::quiet_NaN()), NoLetters);
	TestEqual(TEXT("Infinity cannot reveal characters"),
	          WorldBuilderTitleText::GetShownLetters(Clip, Clip.Text, std::numeric_limits<float>::infinity()), NoLetters);
	Clip.Seconds = std::numeric_limits<float>::infinity();
	TestEqual(TEXT("An invalid duration cannot reveal characters"),
	          WorldBuilderTitleText::GetShownLetters(Clip, Clip.Text, OneSecond), NoLetters);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitleStaticTextTest, "RTS.WorldBuilder.TitleStaticText",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitleStaticTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderTitleTextTestsPrivate;
	const FWorldBuilderFilmClip Clip = MakeClip(TEXT("Hold"), EWorldBuilderTitlePreset::Warning);
	TestEqual(TEXT("A warning reads all at once"), WorldBuilderTitleText::GetShownLetters(Clip, Clip.Text, Start), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitlesSeekTest, "RTS.WorldBuilder.TitlesSeek",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitlesSeekTest::RunTest(const FString&)
{
	using namespace WorldBuilderTitleTextTestsPrivate;
	UW_WorldBuilderFilmTitles& Widget = MakeWidget();
	TArray<FWorldBuilderFilmClip> Clips = {MakeClip(TEXT("Bridge")), MakeClip(TEXT("19:30"))};
	Widget.ShowAt(Clips, HalfSecond);
	TestEqual(TEXT("Overlapping titles both appear"), Widget.GetShownCount(), TwoTitles);
	Widget.ShowAt(Clips, AfterTitle);
	TestEqual(TEXT("Expired titles are gone"), Widget.GetShownCount(), 0);
	Widget.ShowAt(Clips, HalfSecond);
	TestEqual(TEXT("Seeking backward restores them"), Widget.GetShownCount(), TwoTitles);
	Clips.Pop();
	Widget.ShowAt(Clips, HalfSecond);
	TestEqual(TEXT("Deleting a clip removes its old title"), Widget.GetShownCount(), 1);
	Widget.ShowAt({}, HalfSecond);
	TestEqual(TEXT("An empty film has no stale titles"), Widget.GetShownCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitlesLiveTextTest, "RTS.WorldBuilder.TitlesLiveText",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitlesLiveTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderTitleTextTestsPrivate;
	UW_WorldBuilderFilmTitles& Widget = MakeWidget();
	TArray<FWorldBuilderFilmClip> Clips = {MakeClip(TEXT("bridge"))};
	Widget.ShowAt(Clips, HalfSecond);
	URichTextBlock* const Original = FindText(Widget, TEXT("bridge"));
	if (not TestNotNull(TEXT("The title is in the preview"), Original))
	{
		return false;
	}
	Clips[First].Text = TEXT("Bridge");
	Widget.ShowAt(Clips, HalfSecond);
	TestTrue(TEXT("Changing only the capitalization updates the existing title"), FindText(Widget, TEXT("Bridge")) == Original);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitlesLayerTest, "RTS.WorldBuilder.TitlesLayer",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitlesLayerTest::RunTest(const FString&)
{
	using namespace WorldBuilderTitleTextTestsPrivate;
	UW_WorldBuilderFilmTitles& Widget = MakeWidget();
	FWorldBuilderFilmClip Fade;
	Fade.Track = EWorldBuilderFilmTrack::World;
	Fade.Effect = EWorldBuilderFilmEffect::FadeOut;
	Fade.Seconds = OneSecond;
	Widget.ShowAt({Fade, MakeClip(TEXT("To be continued"))}, HalfSecond);
	const UCanvasPanel* const Root = Cast<UCanvasPanel>(Widget.WidgetTree->RootWidget.Get());
	if (not TestNotNull(TEXT("The overlay has picture and title layers"), Root))
	{
		return false;
	}
	const UBorder* const Black = Cast<UBorder>(Root->GetChildAt(First));
	if (not TestNotNull(TEXT("The black layer is behind the titles"), Black))
	{
		return false;
	}
	TestNotNull(TEXT("The titles scale in the front layer"), Cast<UScaleBox>(Root->GetChildAt(Second)));
	TestEqual(TEXT("Black follows the film fade"), Black->GetRenderOpacity(), HalfSecond);
	Widget.HideAll();
	TestTrue(TEXT("Closing the film takes black off the picture"), Black->GetVisibility() == ESlateVisibility::Collapsed);
	TestEqual(TEXT("Closing the film clears its titles"), Widget.GetShownCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitlesDateTypingTest, "RTS.WorldBuilder.TitlesDateTyping",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitlesDateTypingTest::RunTest(const FString&)
{
	using namespace WorldBuilderTitleTextTestsPrivate;
	UW_WorldBuilderFilmTitles& Widget = MakeWidget();
	FWorldBuilderFilmClip Clip = MakeClip(TEXT("The Bridge"), EWorldBuilderTitlePreset::PlaceAndDate);
	Clip.SecondText = TEXT("19:30");
	Widget.ShowAt({Clip}, Start);
	const URichTextBlock* const Place = FindText(Widget, Clip.Text);
	const URichTextBlock* const Date = FindText(Widget, Clip.SecondText);
	if (not TestNotNull(TEXT("The place is present"), Place) || not TestNotNull(TEXT("The date is present"), Date))
	{
		return false;
	}
	TestTrue(TEXT("The place already reads in full"), Parse(Place->GetText().ToString()).Ink.Equals(Clip.Text, ESearchCase::CaseSensitive));
	TestTrue(TEXT("The date begins invisible"), Parse(Date->GetText().ToString()).Ink.IsEmpty());
	Widget.ShowAt({Clip}, HalfSecond);
	TestTrue(TEXT("The date becomes readable"), Parse(Date->GetText().ToString()).Ink.Equals(Clip.SecondText, ESearchCase::CaseSensitive));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitlesSubtitlePositionTest, "RTS.WorldBuilder.TitlesSubtitlePosition",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitlesSubtitlePositionTest::RunTest(const FString&)
{
	using namespace WorldBuilderTitleTextTestsPrivate;
	UW_WorldBuilderFilmTitles& Widget = MakeWidget();
	const FWorldBuilderFilmClip Caption = MakeClip(TEXT("The Bridge"), EWorldBuilderTitlePreset::Caption);
	const FWorldBuilderFilmClip Subtitle = MakeClip(TEXT("Take cover."), EWorldBuilderTitlePreset::Subtitle);
	Widget.ShowAt({Caption, Subtitle}, HalfSecond);
	const URichTextBlock* const CaptionText = FindText(Widget, Caption.Text);
	const URichTextBlock* const SubtitleText = FindText(Widget, Subtitle.Text);
	if (not TestNotNull(TEXT("The caption is on screen"), CaptionText) || not TestNotNull(TEXT("The subtitle is on screen"), SubtitleText))
	{
		return false;
	}
	const UOverlay* const CaptionLayer = FindBottomLayer(CaptionText);
	const UOverlay* const SubtitleLayer = FindBottomLayer(SubtitleText);
	if (not TestNotNull(TEXT("The caption has a row"), CaptionLayer) || not TestNotNull(TEXT("The subtitle has a row"), SubtitleLayer))
	{
		return false;
	}
	const UVerticalBox* const Rows = Cast<UVerticalBox>(CaptionLayer->GetParent());
	if (not TestNotNull(TEXT("The caption lives in the bottom column"), Rows))
	{
		return false;
	}
	TestTrue(TEXT("Dialogue sits above the caption even if the caption wraps"),
	         Rows->GetChildAt(First) == SubtitleLayer && Rows->GetChildAt(Second) == CaptionLayer);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTitlesBadPresetTest, "RTS.WorldBuilder.TitlesBadPreset",
	WorldBuilderTitleTextTestsPrivate::Flags)

bool FWorldBuilderTitlesBadPresetTest::RunTest(const FString&)
{
	using namespace WorldBuilderTitleTextTestsPrivate;
	UW_WorldBuilderFilmTitles& Widget = MakeWidget();
	const FWorldBuilderFilmClip Invalid = MakeClip(TEXT("Invalid"), EWorldBuilderTitlePreset::Count);
	Widget.ShowAt({Invalid, MakeClip(TEXT("Valid"))}, HalfSecond);
	TestEqual(TEXT("An unknown preset leaves the valid title on screen"), Widget.GetShownCount(), 1);
	return true;
}

#endif
