// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "PurpleDeathSoundSet.generated.h"

class USoundWave;

/**
 * Single sounds. Two groups with their own voices; in each group the least important comes first and a later one may take
 * the voice of an earlier one. The four spines of one moment stand together: Lancet, Tusk, Scythe, Quill.
 */
enum class EPurpleDeathCue : uint8
{
	// What the bodies do. The distant calls come from the speaker itself.
	DistantCall,
	WeakSpotBurst,
	Surge,
	NestDeath,
	NestBurst,
	HeartBurst,
	HeartDeath,

	// What it does to units, ruins and itself.
	FirstDanger,
	LancetHurt = FirstDanger,
	TuskHurt,
	ScytheHurt,
	QuillHurt,
	// A hit on a nest: its roots took most of it, or it has none left.
	NestShielded,
	NestWound,
	LancetDeath,
	TuskDeath,
	ScytheDeath,
	QuillDeath,
	RuinWrapped,
	VehicleFreed,
	VehicleCaught,
	LancetBreakOut,
	TuskBreakOut,
	ScytheBreakOut,
	QuillBreakOut,
	LancetStrike,
	TuskStrike,
	ScytheStrike,
	QuillStrike,
	RuinStrains,
	CordSnap,
	// The whole nest cramps when it falls below half, and below a quarter of its health.
	NestClench,
	NestClenchDeep,
	VehicleGroan,
	VehicleTaken,
	LancetWindUp,
	TuskWindUp,
	ScytheWindUp,
	QuillWindUp,
	LancetWarning,
	TuskWarning,
	ScytheWarning,
	QuillWarning,
	Count
};

/** What a spine does. Warning and WindUp end at the moment that hurts. */
enum class EPurpleDeathSpineMoment : uint8
{
	Hurt,
	Death,
	BreakOut,
	Strike,
	WindUp,
	Warning
};

/** Things that go on for a while and get a voice when they are among the nearest. */
enum class EPurpleDeathGripKind : uint8
{
	RootCord,
	EatenRuin,
	CoatedVehicle
};

struct FPurpleDeathGrip
{
	EPurpleDeathGripKind Kind = EPurpleDeathGripKind::RootCord;
	// Stays the same for the same thing on this PC.
	int32 Key = 0;
	// The nest a cord hangs on; it is heard with that nest's beat.
	FName Body;
	// At street level.
	FVector Location = FVector::ZeroVector;
	// 0 to 1: how near a ruin is to losing its next part, or a vehicle to being taken.
	float Share = 1.f;
};

namespace PurpleDeathSounds
{
	/** @param SpineKind 0 Lancet, 1 Tusk, 2 Scythe, 3 Quill. */
	RTS_SURVIVAL_API EPurpleDeathCue GetSpineCue(int32 SpineKind, EPurpleDeathSpineMoment Moment);
}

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

/** @brief A sound that comes often: other takes of it, all with the length and range of the first. */
USTRUCT(BlueprintType)
struct FPurpleDeathTakes : public FPurpleDeathSound
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Sound")
	TArray<TObjectPtr<USoundWave>> OtherTakes;

	USoundWave* GetTake(uint32 Random) const;
};

/** @brief A loop that holds a whole number of beats, so it can follow a visible pulse. */
USTRUCT(BlueprintType)
struct FPurpleDeathBeatLoop : public FPurpleDeathSound
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Sound", meta = (ClampMin = "1"))
	int32 Beats = 1;
};

/** @brief The voice of one kind of spine. Empty entries are silent. */
USTRUCT(BlueprintType)
struct FPurpleDeathSpineSounds
{
	GENERATED_BODY()

	// Under the ground; ends when the spine breaks out. As long as the bulge, for a tusk without its quiet lead.
	UPROPERTY(EditAnywhere, Category = "Sound")
	FPurpleDeathTakes Warning;

	UPROPERTY(EditAnywhere, Category = "Sound")
	FPurpleDeathTakes BreakOut;

	// Drawing back before a blow or a throw; ends at that moment. A tusk never draws back: here it is the lead of its warning.
	UPROPERTY(EditAnywhere, Category = "Sound")
	FPurpleDeathTakes WindUp;

	UPROPERTY(EditAnywhere, Category = "Sound")
	FPurpleDeathTakes Strike;

	UPROPERTY(EditAnywhere, Category = "Sound")
	FPurpleDeathTakes Hurt;

	UPROPERTY(EditAnywhere, Category = "Sound")
	FPurpleDeathTakes Death;

	const FPurpleDeathTakes& Get(EPurpleDeathSpineMoment Moment) const;
};

/**
 * @brief Spines, cords, eaten ruins, swallowed vehicles and the life of the cover. Loaded only on maps where the growth
 * has these, through the plain set.
 */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UPurpleDeathDangerSoundSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Spines")
	FPurpleDeathSpineSounds Lancet;

	UPROPERTY(EditAnywhere, Category = "Spines")
	FPurpleDeathSpineSounds Tusk;

	UPROPERTY(EditAnywhere, Category = "Spines")
	FPurpleDeathSpineSounds Scythe;

	UPROPERTY(EditAnywhere, Category = "Spines")
	FPurpleDeathSpineSounds Quill;

	// One pull for each beat of the nest.
	UPROPERTY(EditAnywhere, Category = "Cords")
	FPurpleDeathBeatLoop Cord;

	UPROPERTY(EditAnywhere, Category = "Cords")
	FPurpleDeathTakes CordSnap;

	UPROPERTY(EditAnywhere, Category = "Nest")
	FPurpleDeathTakes NestShielded;

	UPROPERTY(EditAnywhere, Category = "Nest")
	FPurpleDeathTakes NestWound;

	UPROPERTY(EditAnywhere, Category = "Nest")
	FPurpleDeathTakes NestClench;

	UPROPERTY(EditAnywhere, Category = "Nest")
	FPurpleDeathTakes NestClenchDeep;

	UPROPERTY(EditAnywhere, Category = "Ruins")
	FPurpleDeathSound RuinGnaw;

	UPROPERTY(EditAnywhere, Category = "Ruins")
	FPurpleDeathTakes RuinWrapped;

	// Ends in the crack with which the part breaks loose; the collapse sounds go on from there.
	UPROPERTY(EditAnywhere, Category = "Ruins")
	FPurpleDeathTakes RuinStrains;

	UPROPERTY(EditAnywhere, Category = "Vehicles")
	FPurpleDeathSound VehicleClimb;

	UPROPERTY(EditAnywhere, Category = "Vehicles")
	FPurpleDeathTakes VehicleCaught;

	UPROPERTY(EditAnywhere, Category = "Vehicles")
	FPurpleDeathTakes VehicleGroan;

	UPROPERTY(EditAnywhere, Category = "Vehicles")
	FPurpleDeathTakes VehicleTaken;

	UPROPERTY(EditAnywhere, Category = "Vehicles")
	FPurpleDeathTakes VehicleFreed;

	UPROPERTY(EditAnywhere, Category = "Cover")
	FPurpleDeathSound Breath;

	// From a small to a very large cover.
	UPROPERTY(EditAnywhere, Category = "Cover")
	TArray<FPurpleDeathSound> Calls;

	/** @return Null for a cue that is not in this set. */
	const FPurpleDeathTakes* FindCue(EPurpleDeathCue Cue) const;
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

	// Only loaded where the growth has spines and eats ruins and vehicles.
	UPROPERTY(EditAnywhere, Category = "Danger")
	TSoftObjectPtr<UPurpleDeathDangerSoundSet> Danger;

	const FPurpleDeathSound& GetCue(EPurpleDeathCue Cue) const;
};
