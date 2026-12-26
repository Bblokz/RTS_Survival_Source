#pragma once

#include "CoreMinimal.h"

#include "GameDifficulty.generated.h"


// Saved maps of the world builder hold these numbers: only add at the end.
UENUM(BlueprintType)
enum class ERTSGameDifficulty : uint8
{
	NewToRTS,
	Normal,
	Hard,
	Brutal,
	Ironman
};

// Picked beside the difficulty; Arcade gives armored vehicles their health from before the 2026-11-03 lethality pass.
UENUM(BlueprintType)
enum class ERTSVehicleBalance : uint8
{
	Realistic,
	Arcade
};

USTRUCT(Blueprintable)
struct FRTSGameDifficulty
{
	GENERATED_BODY()
	
	UPROPERTY(BlueprintReadWrite)
	int32 DifficultyPercentage  =0;

	UPROPERTY(BlueprintReadWrite)
	ERTSGameDifficulty DifficultyLevel = ERTSGameDifficulty::Normal;
	
	UPROPERTY(BlueprintReadWrite)
	bool bIsInitialized = false;

	UPROPERTY(BlueprintReadWrite)
	bool bUseMutations = false;

	bool IsNormalOrHigher() const
	{
		return DifficultyLevel >= ERTSGameDifficulty::Normal;
	}
	bool IsHardOrHigher() const
	{
		return DifficultyLevel >= ERTSGameDifficulty::Hard;
	}
	bool IsBrutalOrHigher() const
	{
		return DifficultyLevel >= ERTSGameDifficulty::Brutal;
	}
	bool IsIronman() const
	{
		return DifficultyLevel == ERTSGameDifficulty::Ironman;
	}
};