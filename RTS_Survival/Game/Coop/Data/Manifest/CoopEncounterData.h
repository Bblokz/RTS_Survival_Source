#pragma once

#include "../Resolve/CoopEncounter.h"
#include "Engine/DataAsset.h"
#include "CoopEncounterData.generated.h"

USTRUCT()
struct FCoopBundle
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Version = 1;
	UPROPERTY()
	int32 RandomVersion = 1;
	UPROPERTY()
	int32 RecipeSeed = 1945;
	UPROPERTY()
	FString Name;
	UPROPERTY()
	TArray<FCoopPrice> Values;
	UPROPERTY()
	TArray<FCoopEncounterRow> Rows;
	UPROPERTY()
	TArray<FString> Inputs;
	UPROPERTY()
	TArray<FString> Outputs;
	UPROPERTY()
	TArray<FString> Exclusions;
	UPROPERTY()
	TArray<FString> Dependencies;
	UPROPERTY()
	FString ReviewDigest;
};


/** @brief Bind only verified generated packages to the host job provider. */
UCLASS()
class UCoopEncounterData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere)
	FCoopBundle Content;

	UPROPERTY(VisibleAnywhere)
	FString Seal;
};

namespace CoopData
{
	inline constexpr TCHAR Root[] = TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/DataAssets/");
	inline constexpr TCHAR Generated[] = TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/DataAssets/Generated/DA_CoopBerlin_");
	FString Hash(const FString& Text);
	FString Digest(const FCoopBundle& Bundle);
	FString Path(const FString& Name);
}

/** @brief One host match owns the copied catalogue and rolled jobs until teardown, including across reconnect. */
class FCoopEncounterProvider
{
public:
	bool Install(const TArray<const UCoopEncounterData*>& Assets, FString& Error);
	bool InstallFixture(const TArray<FCoopRecipe>& Recipes, FString& Error);
	int32 Value(const FString& Type) const;
	FString Digest() const;
	TArray<FString> Dependencies() const;
	TArray<FCoopRecipe> Recipes() const;
	/**
	 * @brief Keep one immutable composition per match occurrence even on retry.
	 * @param Source Stable placement key.
	 * @param Difficulty Frozen difficulty.
	 * @param Seed Frozen match seed.
	 * @param Occurrence Unique source attempt shared by all departures.
	 * @param Wave One-based ordinal.
	 * @return Copy of the job or named failure.
	 */
	FCoopJob Resolve(const FString& Source, ERTSGameDifficulty Difficulty, int32 Seed, int32 Occurrence, int32 Wave);
	FCoopJob Gather(const FString& Source, ERTSGameDifficulty Difficulty, FCoopRoll Roll) const;
	/**
	 * @brief Freeze the surviving original muster before P2 queues extras.
	 * @param Source Muster placement key.
	 * @param Difficulty Frozen difficulty.
	 * @param Roll Original gather identity.
	 * @param Survivors Living options in gather order.
	 * @return Cached release or a named content error.
	 */
	FCoopJob ReleaseMuster(const FString& Source, ERTSGameDifficulty Difficulty, FCoopRoll Roll,
		const TArray<FCoopPick>& Survivors);
private:
	TArray<FCoopEncounterRow> M_Rows;
	TArray<FString> M_Dependencies;
	TMap<FString, FCoopJob> M_Jobs;
	FString M_Digest;
	const FCoopEncounterRow* Find(const FString& Source, ERTSGameDifficulty Difficulty) const;
};
