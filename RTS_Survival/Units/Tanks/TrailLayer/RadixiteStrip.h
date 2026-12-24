// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UObject/ObjectPtr.h"
#include "RadixiteStrip.generated.h"

class ASquadUnit;
class UMaterialInterface;

USTRUCT(BlueprintType)
struct FRadixiteStripSettings
{
	GENERATED_BODY()

	// Half the width of the strip: soldiers this close to a patch burn.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radixite Strip", meta = (ClampMin = "1.0"))
	float PatchRadiusCm = 275.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radixite Strip", meta = (ClampMin = "0.1"))
	float PatchLifeSeconds = 20.f;

	// Per soldier, however many patches overlap there.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radixite Strip", meta = (ClampMin = "0.0"))
	float DamagePerSecond = 15.f;

	// Any of these per patch, picked at random.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radixite Strip")
	TArray<TObjectPtr<UMaterialInterface>> DecalMaterials;
};

/**
 * @brief The poisoned ground one Crop Duster run leaves: a row of drying patches that burns hostile soldiers.
 * One overlap query serves the whole strip, so patches that overlap never damage a soldier twice in the same beat.
 */
UCLASS(NotBlueprintable)
class RTS_SURVIVAL_API ARadixiteStrip : public AActor
{
	GENERATED_BODY()

public:
	ARadixiteStrip();

	void InitStrip(const FRadixiteStripSettings& Settings, uint8 OwningPlayer);
	void AddPatch(const FTransform& GroundTransform);

	int32 GetLivePatchCount() const { return M_Patches.Num(); }

private:
	struct FStripPatch
	{
		FVector Location = FVector::ZeroVector;
		float DriesAtSeconds = 0.f;
	};

	// Holds the decal materials, so the garbage collector must see it.
	UPROPERTY()
	FRadixiteStripSettings M_Settings;
	TArray<FStripPatch> M_Patches;
	FTimerHandle M_BurnTimer;
	uint8 M_OwningPlayer = 0;

	// Raised every beat; a soldier found through several of its components burns once per beat.
	uint32 M_BurnBeat = 0;
	TMap<TWeakObjectPtr<ASquadUnit>, uint32> M_LastBurnBeatBySoldier;

	void SpawnPatchDecal(const FTransform& GroundTransform);
	void Burn();
	void RemoveDryPatches();
	void BurnSoldier(ASquadUnit& Soldier, uint32 BurnBeat);
	bool GetIsOnStrip(const FVector& Location) const;
};
