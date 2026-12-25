// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectFacts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderObjectFacts"

namespace WorldBuilderObjectFactsPrivate
{
	const TCHAR* GetTankIcon(const EWorldBuilderObjectFact Crusher)
	{
		switch (Crusher)
		{
		case EWorldBuilderObjectFact::CrushedByLight: return TEXT("FactCrushLight");
		case EWorldBuilderObjectFact::CrushedByMedium: return TEXT("FactCrushMedium");
		default: return TEXT("FactCrushHeavy");
		}
	}

	FText GetCrushText(const EWorldBuilderObjectFact Crusher)
	{
		switch (Crusher)
		{
		case EWorldBuilderObjectFact::CrushedByLight: return LOCTEXT("CrushLight", "Crushed by light, medium and heavy tanks");
		case EWorldBuilderObjectFact::CrushedByMedium: return LOCTEXT("CrushMedium", "Crushed by medium and heavy tanks");
		default: return LOCTEXT("CrushHeavy", "Crushed by heavy tanks");
		}
	}

	constexpr EWorldBuilderObjectFact DeathSounds =
		EWorldBuilderObjectFact::SoundWhenDestroyed | EWorldBuilderObjectFact::SoundWhenCrushed;

	FText GetDeathSoundText(const EWorldBuilderObjectFact Facts)
	{
		if (EnumHasAllFlags(Facts, DeathSounds))
		{
			return LOCTEXT("SoundDeath", "Sound when destroyed or crushed");
		}
		return EnumHasAnyFlags(Facts, EWorldBuilderObjectFact::SoundWhenCrushed)
			       ? LOCTEXT("SoundCrushed", "Sound when crushed") : LOCTEXT("SoundDestroyed", "Sound when destroyed");
	}
}

EWorldBuilderObjectFact WorldBuilderObjectFacts::GetLightestCrusher(const EWorldBuilderObjectFact Facts)
{
	for (const EWorldBuilderObjectFact Crusher : {
		     EWorldBuilderObjectFact::CrushedByLight, EWorldBuilderObjectFact::CrushedByMedium,
		     EWorldBuilderObjectFact::CrushedByHeavy
	     })
	{
		if (EnumHasAnyFlags(Facts, Crusher))
		{
			return Crusher;
		}
	}
	return EWorldBuilderObjectFact::None;
}

TArray<const TCHAR*, TInlineAllocator<WorldBuilderObjectFacts::MaxBadges>> WorldBuilderObjectFacts::GetBadgeIcons(
	const EWorldBuilderObjectFact Facts)
{
	TArray<const TCHAR*, TInlineAllocator<MaxBadges>> Icons;
	if (EnumHasAnyFlags(Facts, EWorldBuilderObjectFact::Destructible))
	{
		Icons.Add(TEXT("FactDestructible"));
	}
	const EWorldBuilderObjectFact Crusher = GetLightestCrusher(Facts);
	if (Crusher != EWorldBuilderObjectFact::None)
	{
		Icons.Add(WorldBuilderObjectFactsPrivate::GetTankIcon(Crusher));
	}
	if (EnumHasAnyFlags(Facts, EWorldBuilderObjectFact::GivesCover))
	{
		Icons.Add(TEXT("FactCover"));
	}
	return Icons;
}

TArray<const TCHAR*, TInlineAllocator<WorldBuilderObjectFacts::MaxSoundBadges>> WorldBuilderObjectFacts::GetSoundIcons(
	const EWorldBuilderObjectFact Facts)
{
	TArray<const TCHAR*, TInlineAllocator<MaxSoundBadges>> Icons;
	if (EnumHasAnyFlags(Facts, EWorldBuilderObjectFact::SoundLoops))
	{
		Icons.Add(TEXT("FactSoundLoop"));
	}
	if (EnumHasAnyFlags(Facts, WorldBuilderObjectFactsPrivate::DeathSounds))
	{
		Icons.Add(TEXT("FactSoundDeath"));
	}
	return Icons;
}

bool WorldBuilderObjectFacts::GetHasSound(const EWorldBuilderObjectFact Facts)
{
	return EnumHasAnyFlags(Facts, EWorldBuilderObjectFact::SoundLoops | WorldBuilderObjectFactsPrivate::DeathSounds);
}

bool WorldBuilderObjectFacts::GetIsSoundSearch(const FString& Search)
{
	const FString Wanted = Search.TrimStartAndEnd();
	TArray<FString> Words;
	// For translators: the words that a player may type, with commas between them.
	LOCTEXT("SoundSearchWords", "sound,sounds,audio").ToString().ParseIntoArray(Words, TEXT(","));
	return Words.ContainsByPredicate([&Wanted](const FString& Word)
	{
		return Word.TrimStartAndEnd().Equals(Wanted, ESearchCase::IgnoreCase);
	});
}

FText WorldBuilderObjectFacts::GetText(const EWorldBuilderObjectFact Facts)
{
	TArray<FText> Lines;
	if (EnumHasAnyFlags(Facts, EWorldBuilderObjectFact::Destructible))
	{
		Lines.Add(LOCTEXT("Destructible", "Destructible"));
	}
	const EWorldBuilderObjectFact Crusher = GetLightestCrusher(Facts);
	if (Crusher != EWorldBuilderObjectFact::None)
	{
		Lines.Add(WorldBuilderObjectFactsPrivate::GetCrushText(Crusher));
	}
	if (EnumHasAnyFlags(Facts, EWorldBuilderObjectFact::GivesCover))
	{
		Lines.Add(LOCTEXT("GivesCover", "Provides cover"));
	}
	if (EnumHasAnyFlags(Facts, EWorldBuilderObjectFact::SoundLoops))
	{
		Lines.Add(LOCTEXT("SoundLoops", "Continuous sound"));
	}
	if (EnumHasAnyFlags(Facts, WorldBuilderObjectFactsPrivate::DeathSounds))
	{
		Lines.Add(WorldBuilderObjectFactsPrivate::GetDeathSoundText(Facts));
	}
	return FText::Join(FText::FromString(LINE_TERMINATOR), Lines);
}

#undef LOCTEXT_NAMESPACE
