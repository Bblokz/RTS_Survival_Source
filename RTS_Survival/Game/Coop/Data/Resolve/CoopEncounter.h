#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "CoopEncounter.generated.h"

UENUM()
enum class ECoopGroup : uint8
{
	Guard,
	Patrol,
	Pad,
	Attack,
	Muster,
	Rail,
	Strike
};

USTRUCT()
struct FCoopPrice
{
	GENERATED_BODY()

	UPROPERTY()
	FString Type;
	UPROPERTY()
	int32 Points = 0;
	UPROPERTY()
	int32 Numerator = 1;
	UPROPERTY()
	int32 Denominator = 1;
	UPROPERTY()
	int32 Value = 0;
	UPROPERTY()
	bool bEstimated = false;
	UPROPERTY()
	bool bCombat = true;
	UPROPERTY()
	bool bComparison = false;
};

USTRUCT()
struct FCoopPick
{
	GENERATED_BODY()

	UPROPERTY()
	FString Type;
	UPROPERTY()
	FString ClassPath;
	UPROPERTY()
	FString Post;
	UPROPERTY()
	int32 SpawnIndex = INDEX_NONE;
	UPROPERTY()
	int32 Rank = 0;
	UPROPERTY()
	bool bUnique = false;
	UPROPERTY()
	TArray<FString> Adjacent;
};

USTRUCT()
struct FCoopSlot
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FCoopPick> Options;
	UPROPERTY()
	int32 Count = 1;
	UPROPERTY()
	int32 Maximum = 1;
	UPROPERTY()
	int32 Growth = 0;
	UPROPERTY()
	ERTSGameDifficulty From = ERTSGameDifficulty::NewToRTS;
};

USTRUCT()
struct FCoopSchedule
{
	GENERATED_BODY()

	UPROPERTY()
	int32 FirstMs = 0;
	UPROPERTY()
	int32 IntervalMs = 0;
	UPROPERTY()
	int32 VariancePPM = 0;
	UPROPERTY()
	int32 SpacingMs = 0;
	UPROPERTY()
	int32 DurationMs = 0;
	UPROPERTY()
	int32 WaitMs = 0;
	UPROPERTY()
	int32 WatchOwner = 3;
	UPROPERTY()
	FString Reward;
	UPROPERTY()
	FString Fallback;
	UPROPERTY()
	TArray<FVector> Track;
	UPROPERTY()
	FVector Stop = FVector::ZeroVector;
	UPROPERTY()
	FVector Unload = FVector::ZeroVector;
	UPROPERTY()
	TArray<FVector> Approach;
	UPROPERTY()
	FString TrainClass;
	UPROPERTY()
	TArray<FString> Cargo;
	UPROPERTY()
	float SpawnSpacing = 0.f;
	UPROPERTY()
	int32 UnloadMs = 0;
	UPROPERTY()
	int32 DepartMs = 0;
};

USTRUCT()
struct FCoopRecipe
{
	GENERATED_BODY()

	UPROPERTY()
	FString Source;
	UPROPERTY()
	ERTSGameDifficulty Difficulty = ERTSGameDifficulty::Normal;
	UPROPERTY()
	ECoopGroup Group = ECoopGroup::Guard;
	UPROPERTY()
	TArray<FCoopSlot> Slots;
	UPROPERTY()
	TArray<FCoopPick> Escorts;
	UPROPERTY()
	FCoopPick Boss;
	UPROPERTY()
	int32 Waves = 1;
	UPROPERTY()
	int32 Points = 1;
	UPROPERTY()
	int32 Capacity = 20;
	UPROPERTY()
	int32 PerSeat = 10;
	UPROPERTY()
	FString Route;
	UPROPERTY()
	FString Factory;
	UPROPERTY()
	FString Settings;
	UPROPERTY()
	FCoopSchedule Schedule;
};

USTRUCT()
struct FCoopMember
{
	GENERATED_BODY()

	UPROPERTY()
	FCoopPick Pick;
	UPROPERTY()
	int32 Value = 0;
	UPROPERTY()
	int32 Share = 0;
	UPROPERTY()
	int32 Departure = 0;
	UPROPERTY()
	int32 Car = INDEX_NONE;
	UPROPERTY()
	bool bBoss = false;
};

USTRUCT()
struct FCoopJob
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FCoopMember> Units;
	UPROPERTY()
	int32 Originals = 0;
	UPROPERTY()
	int32 OriginalCV = 0;
	UPROPERTY()
	int32 Target = 0;
	UPROPERTY()
	int32 Total = 0;
	UPROPERTY()
	int32 Overshoot = 0;
	UPROPERTY()
	int32 FirstCV = 0;
	UPROPERTY()
	int32 SecondCV = 0;
	UPROPERTY()
	int32 Capacity = 0;
	UPROPERTY()
	int32 Departures = 0;
	UPROPERTY()
	FString Error;
};

USTRUCT()
struct FCoopEncounterRow
{
	GENERATED_BODY()

	UPROPERTY()
	FCoopRecipe Recipe;
	UPROPERTY()
	bool bFixed = false;
	UPROPERTY()
	FCoopJob Golden;
	UPROPERTY()
	TArray<FCoopJob> EarlierWaves;
};


/** @brief Supply one-based waves and a stable occurrence per host composition across retries. */
struct FCoopRoll
{
	int32 Seed = 0;
	int32 Occurrence = 0;
	int32 Wave = 1;
};

namespace CoopEncounter
{
	constexpr int32 StreamVersion = 1;
	constexpr int32 OverflowDelayMs = 30000;
	constexpr int32 MaxUnits = 64;
	constexpr int32 MaxWaves = 64;
	constexpr int32 GoldenSeed = 1945;

	TArray<FCoopPrice> Prices();
	int32 Value(const FString& Type);
	bool VerifyCosts(FString& Error);
	bool Split(FCoopJob& Job);
	bool Validate(const FCoopRecipe& Recipe, FString& Error);
	FCoopJob Resolve(const FCoopRecipe& Recipe, FCoopRoll Roll);
	FCoopJob Originals(const FCoopRecipe& Recipe, FCoopRoll Roll);
	FCoopJob Muster(const FCoopRecipe& Recipe, const TArray<FCoopPick>& Survivors);
	int32 Seat(int32 Share, int32 CommittedLaunches);
}
