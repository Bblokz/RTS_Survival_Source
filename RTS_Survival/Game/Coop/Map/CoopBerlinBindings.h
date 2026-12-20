#pragma once

#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "../Data/Manifest/CoopEncounterData.h"
#include "GameFramework/Actor.h"
#include "CoopBerlinBindings.generated.h"

class UGlobalAbility;

USTRUCT()
struct FCoopAlarmArea
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	FVector2D Centre = FVector2D(-2167, -3000);

	UPROPERTY(EditAnywhere)
	double Radius = 9000;

	UPROPERTY(EditAnywhere)
	double North = -3000;

	UPROPERTY(EditAnywhere)
	TArray<TSoftClassPtr<UGlobalAbility>> Aircraft;
};

USTRUCT()
struct FCoopMapRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	FName Key;
	UPROPERTY(EditAnywhere)
	TSoftClassPtr<AActor> ActorClass;
	UPROPERTY(EditAnywhere)
	TArray<TSoftClassPtr<UActorComponent>> Components;
	UPROPERTY(EditAnywhere)
	int32 ExpectedOwner = INDEX_NONE;
	UPROPERTY(EditAnywhere)
	FName Tag;
	UPROPERTY(EditAnywhere)
	TArray<FName> Children;
};

USTRUCT()
struct FCoopMapLink
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	FName Key;
	UPROPERTY(EditAnywhere)
	TWeakObjectPtr<AActor> Target;
};

USTRUCT()
struct FCoopRoute
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	FName Id;
	UPROPERTY(EditAnywhere)
	TArray<FVector> Legs;
};

USTRUCT()
struct FCoopMapCatalogue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	int32 Id = 0;
	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<UObject> Asset;
};


/** @brief Author the immutable Berlin binding contract independently of the distributed level. */
UCLASS()
class UCoopBerlinMap : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere)
	FBox Bounds = FBox(ForceInit);

	UPROPERTY(EditAnywhere)
	TArray<FCoopMapRule> Rules;

	UPROPERTY(EditAnywhere)
	TArray<FCoopRoute> Routes;

	UPROPERTY(EditAnywhere)
	TArray<FCoopMapCatalogue> Stages;

	// Record the reviewed inventory without introducing soft dependencies on solo content.
	UPROPERTY(EditAnywhere)
	TArray<FString> ReviewedSources;

	UPROPERTY(EditAnywhere)
	TArray<FCoopMapCatalogue> Cues;

	UPROPERTY(EditAnywhere)
	TArray<TSoftObjectPtr<UCoopEncounterData>> Encounters;

	UPROPERTY(EditAnywhere)
	TArray<TSoftObjectPtr<UObject>> Dependencies;

	UPROPERTY(EditAnywhere)
	FString ManifestDigest;

	UPROPERTY(EditAnywhere)
	TSoftClassPtr<AActor> SovietController;

	UPROPERTY(EditAnywhere)
	FEnemyFallbackSettings Fallback;

	UPROPERTY(EditAnywhere)
	TMap<ERTSGameDifficulty, FCoopAlarmArea> AlarmAreas;

	// Public minimap locations only. These do not participate in alarm checks.
	UPROPERTY(EditAnywhere)
	TArray<FVector> DetectionZones;

	UPROPERTY(EditAnywhere)
	TMap<ERTSGameDifficulty, uint8> RoofGuns;

	UPROPERTY(EditAnywhere)
	TMap<FName, int32> StrikeValues;
};

/** @brief Place once in the persistent copy to bind cooked actor references before release. */
UCLASS()
class ACoopBerlinBindings : public AActor
{
	GENERATED_BODY()
public:
	ACoopBerlinBindings();

	UPROPERTY(EditInstanceOnly)
	TSoftObjectPtr<UCoopBerlinMap> Definition;

	UPROPERTY(EditInstanceOnly)
	TArray<FCoopMapLink> Links;

	TWeakObjectPtr<AActor> Source(FName Key) const;
	TWeakObjectPtr<AActor> Start(int32 Id) const;
	TWeakObjectPtr<AActor> Home() const;
	TArray<FVector> Route(FName Id) const;
};

struct FCoopMapFact
{
	FName Key;
	bool bTag = true;
	bool bType = true;
	bool bTransform = true;
	bool bSoviet = false;
	int32 Owner = INDEX_NONE;
	int32 Pads = 0;
};

/** @brief Use identical refusal reasons for synthetic fixtures, the saved level and both S1 inventories. */
struct FCoopMapValidator
{
	static TArray<FName> Required();
	static FString Check(const TArray<FCoopMapFact>& Facts);
	/**
	 * @brief Let map authors fix independent faults in one pass.
	 * @param World Loaded Berlin level and its sublevels.
	 * @param Provider Receives the encounter inventory when installation succeeds.
	 * @return Ordered diagnostics with the startup refusal first.
	 */
	static TArray<FString> InspectAll(UWorld& World, FCoopEncounterProvider& Provider);
	static FString Inspect(UWorld& World, FCoopEncounterProvider& Provider);
	static ACoopBerlinBindings* Bindings(UWorld& World);
};

/** @brief Poll on the game thread after streaming settles. Keep the instance resident through S7. */
struct FCoopBerlinGate
{
	bool Poll(UWorld& World);
#if WITH_EDITOR
	TArray<FString> LoadForAudit(UWorld& World);
#endif
	FString Error;
	FString Digest;
	FCoopEncounterProvider Provider;
	TArray<FString> Packages;
private:
	TArray<TSharedPtr<struct FStreamableHandle>> M_Resident;
	TSet<FSoftObjectPath> M_Known;
	TArray<FSoftObjectPath> M_Pending;
#if WITH_EDITOR
	TArray<FString> M_LoadProblems;
#endif
	void Include(const FSoftObjectPath& Path);
	void Scan(const UObject& Object);
	bool Discover(UWorld& World);
	bool Finish(UWorld& World);
};
