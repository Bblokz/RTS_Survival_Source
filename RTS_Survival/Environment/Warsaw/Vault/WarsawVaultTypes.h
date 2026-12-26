// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "WarsawVaultTypes.generated.h"

class UBoxComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class USceneComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class UStaticMesh;
class UStaticMeshComponent;

/** @brief A box the navigation mesh leaves out. The meshes themselves never cut the navigation. */
USTRUCT(BlueprintType)
struct FWarsawNavBlock
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Navigation")
	FVector Center = FVector::ZeroVector;

	// Half sizes; a block without size is not used.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Navigation")
	FVector HalfSize = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Navigation")
	float Yaw = 0.f;
};

/** @brief One effect of a prop: where, how big, how long after the start. */
USTRUCT(BlueprintType)
struct FWarsawPropEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect")
	TObjectPtr<UNiagaraSystem> System = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect")
	TObjectPtr<USoundBase> Sound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect")
	FVector Offset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect")
	float Scale = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect", meta = (ClampMin = "0", Units = "Seconds"))
	float Delay = 0.f;
};

/** @brief What the vault props share: navigation boxes, mesh collision, effects. */
struct FWarsawVaultProps
{
	static constexpr int32 MaxNavBlocks = 8;

	/** @brief Constructor only: the pool of boxes that ApplyNavBlocks sizes. */
	static void CreateNavBoxes(AActor& Owner, USceneComponent* Root, TArray<TObjectPtr<UBoxComponent>>& OutBoxes);
	static void ApplyNavBlocks(const TArray<FWarsawNavBlock>& Blocks, const TArray<TObjectPtr<UBoxComponent>>& Boxes);

	/** @brief Constructor only: a mesh without navigation, attached to the root. */
	static UStaticMeshComponent* CreateMesh(AActor& Owner, USceneComponent* Root, const FName& Name);

	/** @brief Stands in the way of shots and of building placement, is no target itself. */
	static void SetupBlockerCollision(UStaticMeshComponent* Mesh);

	/**
	 * @brief A looping effect that lives as long as its owner.
	 * @param Effect The system and its place in the owner's space; without a system nothing happens.
	 * @param Parent The component to follow.
	 * @return The running effect, or null.
	 */
	static UNiagaraComponent* StartLoop(const FWarsawPropEffect& Effect, USceneComponent* Parent);
	static void StopLoops(TArray<TObjectPtr<UNiagaraComponent>>& Loops);

	/**
	 * @brief A one-shot effect with its sound.
	 * @param Owner The prop; the offset is in its space.
	 * @param Effect System, sound, offset and scale; the delay is the caller's business.
	 * @param Attenuation Hearing range of the sound.
	 * @param Concurrency Limit on sounds at the same time.
	 */
	static void PlayOnce(const AActor& Owner, const FWarsawPropEffect& Effect, USoundAttenuation* Attenuation,
	                     USoundConcurrency* Concurrency);
};
