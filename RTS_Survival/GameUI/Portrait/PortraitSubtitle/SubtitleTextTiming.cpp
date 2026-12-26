// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SubtitleTextTiming.h"

#include "Containers/StringConv.h"

namespace SubtitleTextTimingPrivate
{
	// Two lines of the subtitle box.
	constexpr int32 MaxSentenceLength = 80;
	constexpr float SecondsPerWord = 0.3f;
	constexpr float ShortestPauseSeconds = 2.5f;
	// The portrait and its box fade in over 2 s: the words wait until they can be read.
	constexpr float LeadInSeconds = 1.5f;
	constexpr float PauseSecondsPerWord = 0.12f;

	/** @return Whether it is a full stop, exclamation mark or question mark of Chinese and Japanese. */
	bool GetIsWideStop(const TCHAR Sign)
	{
		return Sign == TEXT('\u3002') || Sign == TEXT('\uFF01') || Sign == TEXT('\uFF1F');
	}

	/** @return Whether it is a quotation mark or bracket of Chinese and Japanese that closes, which belongs to the sentence before it. */
	bool GetIsWideClose(const TCHAR Sign)
	{
		return Sign == TEXT('\u300D') || Sign == TEXT('\u300F') || Sign == TEXT('\uFF09') || Sign == TEXT('\u201D');
	}

	bool GetEndsSentence(const FString& Word)
	{
		if (Word.EndsWith(TEXT(".")) || Word.EndsWith(TEXT("!")) || Word.EndsWith(TEXT("?")))
		{
			return true;
		}
		int32 Last = Word.Len() - 1;
		while (Last > 0 && GetIsWideClose(Word[Last]))
		{
			--Last;
		}
		return Last >= 0 && GetIsWideStop(Word[Last]);
	}

	/** @return The signs up to the end of the first Chinese or Japanese sentence, or all of them. */
	int32 GetSentenceLength(const FString& Word)
	{
		int32 Length = 0;
		while (Length < Word.Len() && not GetIsWideStop(Word[Length]))
		{
			++Length;
		}
		while (Length < Word.Len() && (GetIsWideStop(Word[Length]) || GetIsWideClose(Word[Length])))
		{
			++Length;
		}
		return Length;
	}

	/** Leaves time to read a sentence after its last word. */
	void AddPause(FCinematicTranscriptSentence& Sentence)
	{
		const float Words = (Sentence.Words.Last().EndSeconds - Sentence.Words[0].StartSeconds) / SecondsPerWord;
		Sentence.Words.Last().EndSeconds += FMath::Max(ShortestPauseSeconds, Words * PauseSecondsPerWord);
	}

	/** @return How many words it takes to read: Chinese and Japanese have no spaces, so there a whole sentence comes as one. */
	int32 CountWords(const FString& Word)
	{
		constexpr int32 LongestWord = 24;
		constexpr int32 SignsPerWord = 4;
		// The first sign of Chinese and Japanese, about.
		constexpr uint32 FirstWideSign = 0x2E80;
		int32 WideSigns = 0;
		for (const TCHAR Sign : Word)
		{
			WideSigns += static_cast<uint32>(Sign) >= FirstWideSign ? 1 : 0;
		}
		const int32 LongPart = FMath::Max(Word.Len() - WideSigns - LongestWord, 0);
		return FMath::Max(1, FMath::DivideAndRoundUp(WideSigns + LongPart, SignsPerWord));
	}

	/** Adds a word without spaces, cut where it does not fit the box, never through a sign of two characters. */
	void AddPieces(FString Word, TArray<FString>& Words)
	{
		while (Word.Len() > MaxSentenceLength)
		{
			const bool bCutsSign = StringConv::IsHighSurrogate(Word[MaxSentenceLength - 1]);
			const int32 Length = bCutsSign ? MaxSentenceLength - 1 : MaxSentenceLength;
			Words.Add(Word.Left(Length));
			Word.RightChopInline(Length);
		}
		Words.Add(MoveTemp(Word));
	}

	/** @return The words. Chinese and Japanese sentences are one each, and what does not fit the box is cut into pieces. */
	TArray<FString> ListWords(const FString& Text)
	{
		TArray<FString> Whole;
		Text.ParseIntoArrayWS(Whole);
		TArray<FString> Words;
		for (FString& Word : Whole)
		{
			while (not Word.IsEmpty())
			{
				const int32 Length = GetSentenceLength(Word);
				AddPieces(Word.Left(Length), Words);
				Word.RightChopInline(Length);
			}
		}
		return Words;
	}
}

TArray<FCinematicTranscriptSentence> SubtitleTextTiming::MakeSentences(const FString& Text)
{
	using namespace SubtitleTextTimingPrivate;
	const TArray<FString> Words = ListWords(Text);
	TArray<FCinematicTranscriptSentence> Sentences;
	int32 Length = 0;
	bool bStartsSentence = true;
	for (const FString& Word : Words)
	{
		bStartsSentence |= Length + 1 + Word.Len() > MaxSentenceLength;
		float Start = LeadInSeconds;
		if (not Sentences.IsEmpty())
		{
			if (bStartsSentence)
			{
				AddPause(Sentences.Last());
			}
			Start = Sentences.Last().Words.Last().EndSeconds;
		}
		if (bStartsSentence)
		{
			Sentences.AddDefaulted();
			Length = 0;
		}
		Sentences.Last().Words.Add({Word, Start, Start + SecondsPerWord * CountWords(Word)});
		Length += Word.Len() + 1;
		bStartsSentence = GetEndsSentence(Word);
	}
	if (not Sentences.IsEmpty())
	{
		AddPause(Sentences.Last());
	}
	return Sentences;
}

float SubtitleTextTiming::GetSeconds(const TArray<FCinematicTranscriptSentence>& Sentences)
{
	return Sentences.IsEmpty() ? 0.f : Sentences.Last().Words.Last().EndSeconds;
}
