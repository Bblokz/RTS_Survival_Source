#pragma once

#include "../../Data/Manifest/CoopEncounterData.h"
#include "Commandlets/Commandlet.h"
#include "UObject/StrongObjectPtr.h"
#include "CoopBerlinDataCommandlet.generated.h"

USTRUCT()
struct FCoopReviewEntry
{
	GENERATED_BODY()

	UPROPERTY()
	FString Origin;
	UPROPERTY()
	FString NodeId;
	UPROPERTY()
	FString Revision;
	UPROPERTY()
	FString Disposition;
	UPROPERTY()
	FString Reason;
	UPROPERTY()
	TArray<FCoopRecipe> Rows;
};

USTRUCT()
struct FCoopReview
{
	GENERATED_BODY()

	UPROPERTY()
	FString Inventory;
	UPROPERTY()
	TArray<FCoopReviewEntry> Entries;
	UPROPERTY()
	TArray<FString> Dependencies;
};


/** @brief Run in an editor commandlet to inventory, regenerate or compare the Berlin catalogue without BeginPlay. */
UCLASS()
class UCoopBerlinDataCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};

#if WITH_EDITOR
namespace CoopBake
{
	inline constexpr TCHAR Solo[] = TEXT("/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/");
	inline constexpr TCHAR Map[] = TEXT("/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin");
	struct FInputs
	{
		TArray<TStrongObjectPtr<UObject>> KeepAlive;
		TMap<FString, TWeakObjectPtr<UObject>> Assets;
		TMap<FString, TWeakObjectPtr<AActor>> Placements;
		TSet<FString> Nodes;
		TSet<FString> Required;
		FCoopBundle Manifest;
		FCoopReview Review;
		TMap<FString, FCoopBundle> Bundles;
		FString Error;
	};

	bool Inventory(FInputs& Inputs);
	bool Convert(FInputs& Inputs);
}
#endif
