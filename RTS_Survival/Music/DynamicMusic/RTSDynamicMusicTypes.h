// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Music/RTSMusicTypes.h"
#include "RTSDynamicMusicTypes.generated.h"

// Ordered from calm to intense; the dynamic battle music compares states to tell escalating from calming down.
UENUM(BlueprintType)
enum class ERTSDynamicMusicState : uint8
{
	NoCombat,
	// No combat for a long time (Project Settings > Game > Dynamic Battle Music > Long No Combat After Seconds).
	LongNoCombat,
	Combat,
	IntenseCombat,
};

/**
 * @brief The music categories the dynamic battle music plays per battle state. Set per map on the mission manager.
 * A state left empty there plays no music, so only the map ambience is heard; a profile with every state empty
 * uses the defaults from Project Settings > Game > Dynamic Battle Music.
 */
USTRUCT(BlueprintType)
struct FRTSDynamicMusicProfile
{
	GENERATED_BODY()

	// Played while nothing fights. One category is picked from the list each time the state starts. Empty: no music,
	// only the map ambience.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dynamic Music")
	TArray<ERTSMusicType> NoCombatMusicTypes;

	// Fades in after a long time without combat; one track plays, then the no combat state (its music or silence)
	// returns and the wait starts again. Empty: the state is skipped.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dynamic Music")
	TArray<ERTSMusicType> LongNoCombatMusicTypes;

	// Played during combat (tension). Empty: no music.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dynamic Music")
	TArray<ERTSMusicType> CombatMusicTypes;

	// Played during very intense combat (action). Empty: no music.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dynamic Music")
	TArray<ERTSMusicType> IntenseCombatMusicTypes;

	// True when no state names a category (None entries do not count): the project defaults apply.
	bool GetIsEmpty() const
	{
		const auto HasCategory = [](const TArray<ERTSMusicType>& MusicTypes)
		{
			return MusicTypes.ContainsByPredicate([](const ERTSMusicType MusicType)
			{
				return MusicType != ERTSMusicType::None;
			});
		};
		return not HasCategory(NoCombatMusicTypes) && not HasCategory(LongNoCombatMusicTypes)
			&& not HasCategory(CombatMusicTypes) && not HasCategory(IntenseCombatMusicTypes);
	}

	const TArray<ERTSMusicType>& GetMusicTypesForState(const ERTSDynamicMusicState State) const
	{
		switch (State)
		{
		case ERTSDynamicMusicState::LongNoCombat:
			return LongNoCombatMusicTypes;
		case ERTSDynamicMusicState::Combat:
			return CombatMusicTypes;
		case ERTSDynamicMusicState::IntenseCombat:
			return IntenseCombatMusicTypes;
		default:
			return NoCombatMusicTypes;
		}
	}

	TArray<ERTSMusicType>& GetMusicTypesForState(const ERTSDynamicMusicState State)
	{
		const FRTSDynamicMusicProfile* const ConstThis = this;
		return const_cast<TArray<ERTSMusicType>&>(ConstThis->GetMusicTypesForState(State));
	}
};
