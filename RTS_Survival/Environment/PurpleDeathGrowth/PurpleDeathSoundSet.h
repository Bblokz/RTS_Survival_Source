// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "PurpleDeathSoundSet.generated.h"

class USoundWave;

/** Single sounds, the least important first: a later one may take the voice of an earlier one. */
enum class EPurpleDeathCue : uint8
{
	WeakSpotBurst,
	Surge,
	NestDeath,
	NestBurst,
	HeartBurst,
	HeartDeath
};

USTRUCT(BlueprintType)
struct FPurpleDeathSound
{
	GENERATED_BODY()

	// Its attenuation decides how far it is heard; further away it takes no voice.
	UPROPERTY(EditAnywhere, Category = "Sound")
	TObjectPtr<USoundWave> Sound = nullptr;

	UPROPERTY(EditAnywhere, Category = "Sound", meta = (ClampMin = "0", ClampMax = "4"))
	float Volume = 1.f;

	// Where it comes from, above the street.
	UPROPERTY(EditAnywhere, Category = "Sound")
	float HeightCm = 200.f;
};

/** @brief A loop that holds a whole number of beats, so it can follow a visible pulse. */
USTRUCT(BlueprintType)
struct FPurpleDeathBeatLoop : public FPurpleDeathSound
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Sound", meta = (ClampMin = "1"))
	int32 Beats = 1;
};

/** @brief Every sound of the Purple Death. Project Settings, Game, RTS Purple Death says which set is used. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UPurpleDeathSoundSet : public UDataAsset
{
	GENERATED_BODY()

public:
	// One beat for each swell of the body.
	UPROPERTY(EditAnywhere, Category = "Loops")
	FPurpleDeathBeatLoop NestBeat;

	UPROPERTY(EditAnywhere, Category = "Loops")
	FPurpleDeathBeatLoop HeartBeat;

	// One beat for each shock of the ground.
	UPROPERTY(EditAnywhere, Category = "Loops")
	FPurpleDeathBeatLoop Warning;

	// Where the cover creeps on.
	UPROPERTY(EditAnywhere, Category = "Loops")
	FPurpleDeathSound Crawl;

	UPROPERTY(EditAnywhere, Category = "Single sounds")
	FPurpleDeathSound NestBurst;

	UPROPERTY(EditAnywhere, Category = "Single sounds")
	FPurpleDeathSound HeartBurst;

	UPROPERTY(EditAnywhere, Category = "Single sounds")
	FPurpleDeathSound Surge;

	UPROPERTY(EditAnywhere, Category = "Single sounds")
	FPurpleDeathSound WeakSpotBurst;

	UPROPERTY(EditAnywhere, Category = "Single sounds")
	FPurpleDeathSound NestDeath;

	UPROPERTY(EditAnywhere, Category = "Single sounds")
	FPurpleDeathSound HeartDeath;

	const FPurpleDeathSound& GetCue(EPurpleDeathCue Cue) const;
};
