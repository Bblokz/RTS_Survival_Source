// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 21: the repair of messages without spaces. Long ones are cut and timed now; short ones and the ends of sentences are not.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/GameUI/Portrait/PortraitSubtitle/SubtitleTextTiming.h"

namespace WorldBuilderAttack21SubtitlePrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr TCHAR Bridge = static_cast<TCHAR>(0x6865);
	constexpr TCHAR FullStop = static_cast<TCHAR>(0x3002);

	/** @return A Chinese sentence without its full stop. */
	FString MakeSigns(const int32 Count)
	{
		return FString::ChrN(Count, Bridge);
	}

	float GetSeconds(const FString& Message)
	{
		return SubtitleTextTiming::GetSeconds(SubtitleTextTiming::MakeSentences(Message));
	}
}

/**
 * A Chinese message of 20 signs is a whole sentence of about ten words. It stays on the screen as long as "Yes.", because only what is longer
 * than 24 signs counts as more than one word; with one sign more it suddenly stays 1.5 s longer.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack21ShortTest, "RTS.WorldBuilder.Attack21.ShortMessageWithoutSpaces",
	WorldBuilderAttack21SubtitlePrivate::Flags)

bool FWorldBuilderAttack21ShortTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack21SubtitlePrivate;
	constexpr int32 SentenceSigns = 20;
	constexpr int32 LongestMessage = 60;
	// Of one word in English, and a bit for the rounding.
	constexpr float WordSeconds = 0.31f;
	const float Sentence = GetSeconds(MakeSigns(SentenceSigns));
	const float Word = GetSeconds(TEXT("Yes."));
	TestTrue(FString::Printf(TEXT("A Chinese sentence of %d signs stays %.1f s, expected longer than the %.1f s of \"Yes.\""), SentenceSigns,
	                         Sentence, Word), Sentence > Word + UE_KINDA_SMALL_NUMBER);
	float LargestStep = 0.f;
	int32 AtSigns = 0;
	for (int32 Signs = 2; Signs <= LongestMessage; ++Signs)
	{
		const float Step = GetSeconds(MakeSigns(Signs)) - GetSeconds(MakeSigns(Signs - 1));
		AtSigns = Step > LargestStep ? Signs : AtSigns;
		LargestStep = FMath::Max(LargestStep, Step);
	}
	TestTrue(FString::Printf(TEXT("One sign more adds at most the time of one word (0.3 s), but sign %d adds %.1f s"), AtSigns, LargestStep),
	         LargestStep <= WordSeconds);
	return true;
}

/**
 * Two Chinese sentences of 50 signs. Each fits the box of 80 signs, and in English each sentence gets a piece of its own. The Chinese full stop
 * does not end a sentence here, so the first piece ends in the middle of the second sentence and the player reads that in two halves.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack21FullStopTest, "RTS.WorldBuilder.Attack21.ChineseSentencesStayWhole",
	WorldBuilderAttack21SubtitlePrivate::Flags)

bool FWorldBuilderAttack21FullStopTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack21SubtitlePrivate;
	constexpr int32 Signs = 49;
	FString Sentence = MakeSigns(Signs);
	Sentence.AppendChar(FullStop);
	const TArray<FCinematicTranscriptSentence> Pieces = SubtitleTextTiming::MakeSentences(Sentence + Sentence);
	TestEqual(TEXT("Pieces of two Chinese sentences that each fit the box"), Pieces.Num(), 2);
	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		const FString Shown = FString::JoinBy(Pieces[Index].Words, TEXT(""), &FCinematicTranscriptWord::Text);
		const bool bIsWhole = not Shown.IsEmpty() && Shown[Shown.Len() - 1] == FullStop && Shown.Len() == Sentence.Len();
		TestTrue(FString::Printf(TEXT("Piece %d is one whole sentence of %d signs; it has %d"), Index + 1, Sentence.Len(), Shown.Len()), bIsWhole);
	}
	return true;
}

#endif
