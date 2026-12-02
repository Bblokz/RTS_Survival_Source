// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Math/Interval.h"

#include "RTSAmbienceDataAsset.generated.h"

class USoundBase;

/**
 * Loose ambient sounds that share one frequency: every SecondsBetweenSounds one of Sounds is picked at random and
 * played once (a wind howl, a distant crow). The same sound is not picked twice in a row.
 */
USTRUCT(BlueprintType)
struct FRTSAmbienceOneShotGroup
{
	GENERATED_BODY()

	/** Only shown in logs and validation messages. */
	UPROPERTY(EditAnywhere, Category = "One Shots")
	FName GroupName = NAME_None;

	/** Sounds must end by themselves: a sound set to loop is reported and never played. */
	UPROPERTY(EditAnywhere, Category = "One Shots")
	TArray<TObjectPtr<USoundBase>> Sounds;

	/** Seconds between two sounds of this group (start to start), picked at random between Min and Max; a turn is
	 * skipped while the previous sound still plays. Min = Max gives a fixed frequency (sounds mechanical). The first
	 * sound comes after a random part of this time. */
	UPROPERTY(EditAnywhere, Category = "One Shots", meta = (ClampMin = "1.0"))
	FFloatInterval SecondsBetweenSounds = FFloatInterval(40.f, 90.f);

	/** Volume per sound, picked at random between Min and Max. */
	UPROPERTY(EditAnywhere, Category = "One Shots", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	FFloatInterval Volume = FFloatInterval(0.7f, 1.f);

	/** Pitch per sound, picked at random between Min and Max. */
	UPROPERTY(EditAnywhere, Category = "One Shots", meta = (ClampMin = "0.4", ClampMax = "2.0"))
	FFloatInterval Pitch = FFloatInterval(0.95f, 1.05f);
};

/**
 * @brief The ambience of one level type: a looping bed and loose sounds, played by URTSAmbienceSubsystem.
 * One asset per ERTSAmbienceType, assigned in Project Settings > Game > RTS Audio Settings > Ambience By Type; the
 * mission manager of a map picks the type. Keep the assets in /Game/RTS_Survival/Sounds/Ambience (always cooked).
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API URTSAmbienceDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	// ------------------------------- Bed ------------------------------- //

	/** The continuous ambience. Track 1 plays, crossfades into track 2 and so on; after the last track it starts again
	 * with track 1. One track: a looping asset loops seamlessly, a non-looping one crossfades into itself.
	 * Several tracks: use non-looping assets. A looping wave plays one pass; a looping cue never ends (reported). */
	UPROPERTY(EditAnywhere, Category = "Bed")
	TArray<TObjectPtr<USoundBase>> BedTracks;

	UPROPERTY(EditAnywhere, Category = "Bed", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float BedVolume = 1.f;

	/** Seconds the end of one track overlaps the start of the next; capped at 45% of the shorter track. */
	UPROPERTY(EditAnywhere, Category = "Bed", meta = (ClampMin = "0.1"))
	float BedCrossfadeSeconds = 6.f;

	/** Seconds the bed takes to fade in when the mission starts. */
	UPROPERTY(EditAnywhere, Category = "Bed", meta = (ClampMin = "0.0"))
	float BedFadeInSeconds = 4.f;

	// ------------------------------- One shots ------------------------------- //

	/** Every group runs on its own clock. */
	UPROPERTY(EditAnywhere, Category = "One Shots")
	TArray<FRTSAmbienceOneShotGroup> OneShotGroups;

	/** Loose sounds of all groups together that may play at the same moment; a group whose turn comes while this many
	 * play waits for its next turn. */
	UPROPERTY(EditAnywhere, Category = "One Shots", meta = (ClampMin = "1", ClampMax = "8"))
	int32 MaxSimultaneousOneShots = 2;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
