// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "WorldBuilderSoundList.generated.h"

class UNiagaraSystem;
class USoundBase;

/** Decides the row of the timeline that a sound goes on. */
UENUM(BlueprintType)
enum class EWorldBuilderSoundKind : uint8
{
	Voice,
	Music,
	Sound
};

/** A sound of the game that a film can use. */
USTRUCT(BlueprintType)
struct FWorldBuilderSound
{
	GENERATED_BODY()

	// Written into saved maps: never change it, also not when the name or the asset changes.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Builder")
	FString Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Builder")
	FText Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Builder")
	EWorldBuilderSoundKind Kind = EWorldBuilderSoundKind::Sound;

	// Such as Explosions or Announcer; the search finds it too.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Builder")
	FText Group;

	// More words for the search; for a voice line what it says.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Builder")
	FString Words;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Builder")
	TSoftObjectPtr<USoundBase> Sound;

	// Measured by UWorldBuilderSoundList::Measure, so that nothing has to be loaded for the list. Of a loop: once around.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "World Builder")
	float Seconds = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "World Builder")
	bool bLoops = false;

	// How loud each part is, from start to end; the loudest is 255.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "World Builder")
	TArray<uint8> Peaks;

	/** @return What WorldBuilderFilmTimeline::Trim needs: 0 for a loop. */
	float GetTrimSeconds() const { return bLoops ? 0.f : Seconds; }
};

/** The sounds that the cutting room offers. Tools/WorldBuilder/wb_sound_list.py fills it. */
UCLASS(BlueprintType)
class UWorldBuilderSoundList : public UDataAsset
{
	GENERATED_BODY()

public:
	static constexpr int32 PeakCount = 200;

	/** @return Null when the asset is missing; the cutting room then has no sounds. */
	static const UWorldBuilderSoundList* Get();
	/** @return Null when this game does not have the sound. */
	const FWorldBuilderSound* Find(const FString& Id) const;
	const TArray<FWorldBuilderSound>& GetSounds() const { return Sounds; }
	/** @param Size EWorldBuilderExplosionSize as a number. @return What the builder shows for it; null without one. */
	UNiagaraSystem* LoadExplosion(int32 Size) const;
	/** @param Size EWorldBuilderFireSize as a number. */
	UNiagaraSystem* LoadFire(int32 Size) const;

	/**
	 * @brief Editor only: fills in the length, the loop and the peaks of every sound. The script calls it after it has set the list.
	 * @return The ids of sounds that are missing or cannot be measured.
	 */
	UFUNCTION(BlueprintCallable, Category = "World Builder")
	TArray<FString> Measure();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Builder")
	TArray<FWorldBuilderSound> Sounds;

	// Small, medium, large and huge: what the match shows most for these sizes.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Builder")
	TArray<TSoftObjectPtr<UNiagaraSystem>> Explosions;

	// Small, medium and large.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Builder")
	TArray<TSoftObjectPtr<UNiagaraSystem>> Fires;

private:
	// Made at the first Find.
	mutable TMap<FString, int32> M_PlaceOfId;
};
