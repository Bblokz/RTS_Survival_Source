// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "PurpleDeathGrowthSettings.generated.h"

enum class ERTSGameDifficulty : uint8;
class UNiagaraSystem;
class UPurpleDeathSoundSet;

/** @brief Toughness of the growth on one difficulty. Hits are direct hits of the Panzer IV (KwK 40, 221 damage). */
USTRUCT()
struct FPurpleDeathDifficulty
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Config, Category = "Hits", meta = (ClampMin = "1"))
	float NestHits = 10.f;

	UPROPERTY(EditAnywhere, Config, Category = "Hits", meta = (ClampMin = "1"))
	float WeakSpotHits = 5.f;

	UPROPERTY(EditAnywhere, Config, Category = "Hits", meta = (ClampMin = "1"))
	float HeartHits = 30.f;

	UPROPERTY(EditAnywhere, Config, Category = "Hits", meta = (ClampMin = "1"))
	float BoilHits = 2.f;

	// How long a shell hole stays open before it closes from its edges.
	UPROPERTY(EditAnywhere, Config, Category = "Holes", meta = (ClampMin = "0", ClampMax = "25"))
	float HoleSeconds = 12.f;

	UPROPERTY(EditAnywhere, Config, Category = "Units", meta = (ClampMin = "0"))
	float UnitDamageMlt = 1.f;
};

/** @brief Balance of the Purple Death (Project Settings, Game, RTS Purple Death). */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Purple Death"))
class RTS_SURVIVAL_API UPurpleDeathGrowthSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPurpleDeathGrowthSettings();

	static const UPurpleDeathGrowthSettings& Get() { return *GetDefault<UPurpleDeathGrowthSettings>(); }
	const FPurpleDeathDifficulty& GetDifficulty(ERTSGameDifficulty Difficulty) const;
	/** @brief Health that falls to exactly this many reference hits, whatever the rounding. */
	static float HitsToHealth(float Hits);

	UPROPERTY(EditAnywhere, Config, Category = "Difficulty")
	FPurpleDeathDifficulty NewToRTS;

	UPROPERTY(EditAnywhere, Config, Category = "Difficulty")
	FPurpleDeathDifficulty Normal;

	UPROPERTY(EditAnywhere, Config, Category = "Difficulty")
	FPurpleDeathDifficulty Hard;

	UPROPERTY(EditAnywhere, Config, Category = "Difficulty")
	FPurpleDeathDifficulty Brutal;

	// Stone dust when a nest or the heart breaks through, smaller when the heart surges.
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	TSoftObjectPtr<UNiagaraSystem> BurstDust = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke_Large.NS_DestructionSmoke_Large")));

	// Empty: the growth is silent.
	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	TSoftObjectPtr<UPurpleDeathSoundSet> Sounds;

	// A basic soldier in full growth lives this long, not counting the softer first two seconds.
	UPROPERTY(EditAnywhere, Config, Category = "Units", meta = (ClampMin = "0.5"))
	float SecondsToKillInfantry = 5.f;

	// The growth keeps eating for this long after a unit left it.
	UPROPERTY(EditAnywhere, Config, Category = "Units", meta = (ClampMin = "0"))
	float ExposureSeconds = 2.5f;

	UPROPERTY(EditAnywhere, Config, Category = "Heart", meta = (ClampMin = "1"))
	float HeartFrontCmPerSecond = 100.f;

	UPROPERTY(EditAnywhere, Config, Category = "Boils", meta = (ClampMin = "0", ClampMax = "8"))
	int32 MaxBoilsPerNest = 2;

	UPROPERTY(EditAnywhere, Config, Category = "Boils", meta = (ClampMin = "0", ClampMax = "8"))
	int32 MaxBoilsOfHeart = 4;

	UPROPERTY(EditAnywhere, Config, Category = "Boils", meta = (ClampMin = "1"))
	float BoilRegrowSeconds = 45.f;

	UPROPERTY(EditAnywhere, Config, Category = "Boils", meta = (ClampMin = "0", ClampMax = "2500"))
	float BoilHoleRadiusCm = 900.f;
};
