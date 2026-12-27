// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTitleText.h"

#include "Internationalization/BreakIterator.h"
#include "Misc/Char.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTitleText"

namespace WorldBuilderTitleTextPrivate
{
	constexpr double LettersPerSecond = 28.0;
	constexpr double TypingFraction = 0.6;

	struct FTitleCharacters
	{
		FString Text;
		TBitArray<> Accents;
	};

	FTitleCharacters ReadCharacters(const FString& Text)
	{
		FTitleCharacters Characters;
		Characters.Text.Reserve(Text.Len());
		Characters.Accents.Reserve(Text.Len());
		int32 AccentEnd = INDEX_NONE;
		for (int32 Index = 0; Index < Text.Len(); ++Index)
		{
			const TCHAR Character = Text[Index];
			if (Index == AccentEnd)
			{
				AccentEnd = INDEX_NONE;
				continue;
			}
			const int32 ClosingStar = Character == TEXT('*') && Index + 1 < Text.Len()
				? Text.Find(TEXT("*"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Index + 1) : INDEX_NONE;
			if (ClosingStar != INDEX_NONE)
			{
				AccentEnd = ClosingStar;
				continue;
			}
			Characters.Text.AppendChar(Character);
			Characters.Accents.Add(AccentEnd != INDEX_NONE);
		}
		return Characters;
	}

	void AppendRun(FString& Rich, const FString& Text, const FString& Style, const int32 Begin, const int32 End)
	{
		if (Begin == End)
		{
			return;
		}
		FString Escaped = Text.Mid(Begin, End - Begin);
		// Slate decodes once, so an ampersand the player typed must be escaped first.
		Escaped.ReplaceInline(TEXT("&"), TEXT("&amp;"), ESearchCase::CaseSensitive);
		Escaped.ReplaceInline(TEXT("<"), TEXT("&lt;"), ESearchCase::CaseSensitive);
		Escaped.ReplaceInline(TEXT(">"), TEXT("&gt;"), ESearchCase::CaseSensitive);
		Escaped.ReplaceInline(TEXT("\""), TEXT("&quot;"), ESearchCase::CaseSensitive);
		Rich += TEXT("<") + Style + TEXT(">") + Escaped + TEXT("</>");
	}

	enum class ERun : uint8
	{
		Normal,
		Accent,
		Hidden,
		AccentHidden
	};

	FString GetRow(const FString& Style, const ERun Run)
	{
		switch (Run)
		{
		case ERun::Accent: return Style + TEXT("Accent");
		case ERun::Hidden: return Style + TEXT("Hidden");
		case ERun::AccentHidden: return Style + TEXT("AccentHidden");
		default: return Style;
		}
	}

	ERun GetRun(const bool bAccent, const bool bHidden)
	{
		if (bHidden)
		{
			return bAccent ? ERun::AccentHidden : ERun::Hidden;
		}
		return bAccent ? ERun::Accent : ERun::Normal;
	}
}

FText WorldBuilderTitleText::GetSecondLabel(const EWorldBuilderTitlePreset Preset)
{
	switch (Preset)
	{
	case EWorldBuilderTitlePreset::Large: return LOCTEXT("SubtitleLine", "Subtitle");
	case EWorldBuilderTitlePreset::Chapter: return LOCTEXT("ChapterLine", "Chapter label");
	case EWorldBuilderTitlePreset::PlaceAndDate: return LOCTEXT("DateLine", "Date");
	case EWorldBuilderTitlePreset::Subtitle: return LOCTEXT("SpeakerLine", "Speaker");
	case EWorldBuilderTitlePreset::Quote: return LOCTEXT("AttributionLine", "Attribution");
	default: return FText::GetEmpty();
	}
}

bool WorldBuilderTitleText::GetTypes(const EWorldBuilderTitlePreset Preset)
{
	return Preset == EWorldBuilderTitlePreset::PlaceAndDate || Preset == EWorldBuilderTitlePreset::Order;
}

FString WorldBuilderTitleText::MakeRich(const FString& Text, const FString& Style, const int32 ShownLetters)
{
	using namespace WorldBuilderTitleTextPrivate;
	const FTitleCharacters Characters = ReadCharacters(Text);
	if (Characters.Text.IsEmpty())
	{
		return FString();
	}
	const TSharedRef<IBreakIterator> Iterator = FBreakIterator::CreateCharacterBoundaryIterator();
	Iterator->SetStringRef(Characters.Text);
	int32 Begin = Iterator->ResetToBeginning();
	int32 RunBegin = Begin;
	int32 Letter = 0;
	ERun Run = ERun::Normal;
	FString Rich;
	for (int32 End = Iterator->MoveToNext(); End != INDEX_NONE; End = Iterator->MoveToNext())
	{
		if (FChar::IsLinebreak(Characters.Text[Begin]))
		{
			AppendRun(Rich, Characters.Text, GetRow(Style, Run), RunBegin, Begin);
			Rich.AppendChars(*Characters.Text + Begin, End - Begin);
			RunBegin = End;
			Begin = End;
			continue;
		}
		const bool bHidden = ShownLetters != INDEX_NONE && Letter >= ShownLetters;
		const ERun NextRun = GetRun(Characters.Accents[Begin], bHidden);
		if (NextRun != Run)
		{
			AppendRun(Rich, Characters.Text, GetRow(Style, Run), RunBegin, Begin);
			RunBegin = Begin;
			Run = NextRun;
		}
		++Letter;
		Begin = End;
	}
	AppendRun(Rich, Characters.Text, GetRow(Style, Run), RunBegin, Begin);
	return Rich;
}

int32 WorldBuilderTitleText::CountLetters(const FString& Text)
{
	const FString Characters = WorldBuilderTitleTextPrivate::ReadCharacters(Text).Text;
	if (Characters.IsEmpty())
	{
		return 0;
	}
	const TSharedRef<IBreakIterator> Iterator = FBreakIterator::CreateCharacterBoundaryIterator();
	Iterator->SetStringRef(Characters);
	int32 Begin = Iterator->ResetToBeginning();
	int32 Letters = 0;
	for (int32 End = Iterator->MoveToNext(); End != INDEX_NONE; End = Iterator->MoveToNext())
	{
		Letters += FChar::IsLinebreak(Characters[Begin]) ? 0 : 1;
		Begin = End;
	}
	return Letters;
}

int32 WorldBuilderTitleText::GetShownLetters(const FWorldBuilderFilmClip& Clip, const FString& Text, const float Seconds)
{
	using namespace WorldBuilderTitleTextPrivate;
	if (not GetTypes(Clip.Preset) || Text.IsEmpty())
	{
		return INDEX_NONE;
	}
	if (not FMath::IsFinite(Seconds) || not FMath::IsFinite(Clip.Start) || not FMath::IsFinite(Clip.Seconds) || Clip.Seconds <= 0.f)
	{
		return 0;
	}
	// Behind a cut the words go on where they were.
	const double Before = FMath::IsFinite(Clip.SoundOffset) ? FMath::Max(Clip.SoundOffset, 0.f) : 0.0;
	const double Elapsed = static_cast<double>(Seconds) - Clip.Start + Before;
	const double LatestFinish = (Before + Clip.Seconds) * TypingFraction;
	if (Elapsed >= LatestFinish || Elapsed * LettersPerSecond >= Text.Len())
	{
		return INDEX_NONE;
	}
	const int32 Letters = CountLetters(Text);
	if (Letters == 0)
	{
		return INDEX_NONE;
	}
	if (Elapsed <= 0.0)
	{
		return 0;
	}
	const double TypingSeconds = FMath::Min(LatestFinish, Letters / LettersPerSecond);
	if (Elapsed >= TypingSeconds)
	{
		return INDEX_NONE;
	}
	return FMath::Min(Letters - 1, FMath::FloorToInt32((Elapsed / TypingSeconds) * Letters));
}

#undef LOCTEXT_NAMESPACE
