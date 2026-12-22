// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SubtitleTextTiming.h"

namespace SubtitleTextTimingPrivate
{
	// Two lines of the subtitle box.
	constexpr int32 MaxSentenceLength = 80;
	constexpr float SecondsPerWord = 0.3f;
	constexpr float ShortestPauseSeconds = 2.5f;
	// The portrait and its box fade in over 2 s: the words wait until they can be read.
	constexpr float LeadInSeconds = 1.5f;
	constexpr float PauseSecondsPerWord = 0.12f;

	bool GetEndsSentence(const FString& Word)
	{
		return Word.EndsWith(TEXT(".")) || Word.EndsWith(TEXT("!")) || Word.EndsWith(TEXT("?"));
	}

	/** Leaves time to read a sentence after its last word. */
	void AddPause(FCinematicTranscriptSentence& Sentence)
	{
		Sentence.Words.Last().EndSeconds += FMath::Max(ShortestPauseSeconds, Sentence.Words.Num() * PauseSecondsPerWord);
	}
}

TArray<FCinematicTranscriptSentence> SubtitleTextTiming::MakeSentences(const FString& Text)
{
	using namespace SubtitleTextTimingPrivate;
	TArray<FString> Words;
	Text.ParseIntoArrayWS(Words);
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
		Sentences.Last().Words.Add({Word, Start, Start + SecondsPerWord});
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
