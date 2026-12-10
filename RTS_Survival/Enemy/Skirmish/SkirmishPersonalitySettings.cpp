// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishPersonalitySettings.h"

#include "SkirmishDecisionTree.h"

const FSkirmishPersonalityOption* USkirmishPersonalitySettings::PickOption(const ESkirmishPersonality Personality,
                                                                         const int32 ForcedIndex,
                                                                         int32& OutIndex) const
{
	OutIndex = INDEX_NONE;
	const FSkirmishPersonalityOptions* const Entry = Personalities.Find(Personality);
	if (not Entry)
	{
		return nullptr;
	}
	OutIndex = PickWeightedIndex(Entry->Options, ForcedIndex);
	return Entry->Options.IsValidIndex(OutIndex) ? &Entry->Options[OutIndex] : nullptr;
}

int32 USkirmishPersonalitySettings::GetOptionCount(const ESkirmishPersonality Personality) const
{
	const FSkirmishPersonalityOptions* const Entry = Personalities.Find(Personality);
	return Entry ? Entry->Options.Num() : 0;
}

void USkirmishPersonalitySettings::ResetToDefaultOptions()
{
	Modify();
	Personalities.Reset();
	const UEnum* const PersonalityEnum = StaticEnum<ESkirmishPersonality>();
	// NumEnums includes the generated _MAX entry.
	for (int32 EnumIndex = 0; EnumIndex < PersonalityEnum->NumEnums() - 1; ++EnumIndex)
	{
		const auto Personality = static_cast<ESkirmishPersonality>(PersonalityEnum->GetValueByIndex(EnumIndex));
		Personalities.Add(Personality).Options = SkirmishDecisionTree::BuildDefaultOptions(*this, Personality);
	}
	MarkPackageDirty();
}

int32 USkirmishPersonalitySettings::PickWeightedIndex(const TArray<FSkirmishPersonalityOption>& Options,
                                                      const int32 ForcedIndex)
{
	if (Options.IsValidIndex(ForcedIndex))
	{
		return ForcedIndex;
	}
	float TotalWeight = 0.f;
	for (const FSkirmishPersonalityOption& Option : Options)
	{
		TotalWeight += FMath::Max(0.f, Option.Weight);
	}
	if (TotalWeight <= 0.f)
	{
		return INDEX_NONE;
	}
	// A fresh roll every match: the campaign generation seed stays the same for a whole campaign.
	float Roll = FMath::FRand() * TotalWeight;
	for (int32 Index = 0; Index < Options.Num(); ++Index)
	{
		const float Weight = FMath::Max(0.f, Options[Index].Weight);
		if (Weight <= 0.f)
		{
			continue;
		}
		if (Roll < Weight)
		{
			return Index;
		}
		Roll -= Weight;
	}
	// Float rounding left the roll at the very end: the last usable option.
	for (int32 Index = Options.Num() - 1; Index >= 0; --Index)
	{
		if (Options[Index].Weight > 0.f)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}
