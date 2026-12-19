// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Collapse/CollapseFXParameters.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallChunkLayout.h"

#include "ResourceDepletionComponent.generated.h"

class UMaterialInterface;
class UMeshComponent;
class UNiagaraSystem;
class UResourceComponent;
class USoundBase;
class UStaticMeshComponent;

/** Tuning of how a resource breaks apart as it is harvested. Fractions only: the amounts may change freely. */
USTRUCT(BlueprintType)
struct FResourceDepletionSettings
{
	GENERATED_BODY()

	// Share of the chunk weight (lowest chunks) that stays as the stump until the resource is empty.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Depletion", meta=(ClampMin="0.0", ClampMax="0.6"))
	float StumpShare = 0.15f;

	// Height noise on the top-down order, as a share of the chunks' height span: the break line is ragged.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Depletion", meta=(ClampMin="0.0", ClampMax="0.5"))
	float OrderHeightJitter = 0.08f;

	// Noise on each chunk's break threshold, in units of the chunk's own weight share: not exactly proportional.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Depletion", meta=(ClampMin="0.0", ClampMax="2.0"))
	float ThresholdJitter = 1.f;

	// Debris speed of chunks breaking off during harvest (1 = the wall hit speed).
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Depletion")
	float BreakDebrisSpeedScale = 0.6f;

	// Debris speed of the stump when the resource collapses.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Depletion")
	float CollapseDebrisSpeedScale = 1.3f;

	// The actor lives this long after the stump collapsed, when the Blueprint asks to destroy it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Depletion")
	float DestroyDelayAfterCollapse = 4.5f;

	// Optional: played once per harvest step that breaks chunks, at the highest broken chunk.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Depletion")
	TObjectPtr<USoundBase> BreakSound = nullptr;

	// Optional: spawned once per harvest step that breaks chunks, at the highest broken chunk (dust, sparks).
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Depletion")
	TObjectPtr<UNiagaraSystem> BreakSystem = nullptr;

	// Empty resource: the component throws every standing chunk with EmptyCollapseFX and the Blueprint's
	// BP_OnResourceStorageEmpty does not run. For Blueprints whose empty event hides the mesh and drives a geometry
	// collection by hand (the radixite crystals), and for those with no empty event (the crater).
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Depletion|Empty")
	bool bHandleEmptyInsteadOfBlueprint = false;

	// Sound and VFX at the owner's location when the component handles the empty resource.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Depletion|Empty",
		meta=(EditCondition="bHandleEmptyInsteadOfBlueprint"))
	FCollapseFX EmptyCollapseFX;

	// When the component handles the empty resource: destroy the owner DestroyDelayAfterCollapse later.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Depletion|Empty",
		meta=(EditCondition="bHandleEmptyInsteadOfBlueprint"))
	bool bDestroyOwnerWhenEmpty = true;
};

/**
 * @brief Breaks a resource apart from the top down while it is harvested (2026-12-04).
 * Works on every static mesh of the owner whose mesh carries a UWallChunkLayout (chunk meshes made by
 * Tools/ResourceChunks). All chunks of all those meshes are ordered top to bottom once; each gets a break threshold
 * on the harvested share of the resource, weighted by chunk size and jittered. A chunk breaks when the harvested
 * share passes its threshold, so each harvest breaks roughly its share of the chunks, never exact amounts. The
 * lowest chunks are the stump and stay until the resource collapses. Breaking hides the chunk through the masked
 * material (WallChunkMask custom primitive data) and throws it as pooled debris.
 * ACPPResourceMaster routes CollapseMesh here: a chunked mesh throws its stump and plays the Blueprint's collapse FX
 * instead of the geometry collection. On empty the owner asks TryHandleEmptyInsteadOfBlueprint first, and after the
 * Blueprint event throws whatever stump is still standing (CollapseStandingChunkMeshes).
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UResourceDepletionComponent : public UActorComponent
{
	GENERATED_BODY()
	friend struct FRTSFacetReadback;
	TOptional<uint8> M_InstalledAmount;

public:
	UResourceDepletionComponent();

	/** @brief Re-reads the amount left; call after a Blueprint changed TotalAmount directly (growth). */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Depletion")
	void RefreshDepletion();

	/**
	 * @brief Breaks MeshToCollapse and the chunk meshes attached under it: every standing chunk flies, the meshes
	 * hide and lose collision, and the collapse FX play (once per mesh). A collapse that keeps the owner while the
	 * resource still holds an amount (a tower side) is ignored: the chunks break with the harvest instead.
	 * @return False when MeshToCollapse has no chunk layout (the caller keeps its geometry collection collapse).
	 */
	bool TryCollapseMesh(UMeshComponent* MeshToCollapse, const FCollapseDuration& CollapseDuration,
	                     const FCollapseFX& CollapseFX);

	/**
	 * @brief Called by the owner when the resource empties, before its Blueprint event.
	 * @return True when the settings let the component handle it: the stump flew and the Blueprint event must not run.
	 */
	bool TryHandleEmptyInsteadOfBlueprint();

	/** @brief Throws the stump of every chunk mesh that nothing collapsed yet, after the Blueprint's empty event. */
	void CollapseStandingChunkMeshes();

	/** @return Whether this component breaks the mesh chunk by chunk (the owner must not remove it whole). */
	bool GetIsChunkMesh(const UStaticMeshComponent* Component);

	int32 GetChunkCount() const { return M_Chunks.Num(); }
	int32 GetStumpChunkCount() const;
	int32 GetHiddenChunkCount() const;
	/** @return Chunk meshes that collapsed (thrown whole, e.g. a tower side the Blueprint collapses mid-harvest). */
	int32 GetCollapsedMeshCount() const;
	/** @return Hidden share of the chunk weight above the stump, 0..1. */
	float GetBrokenWeightShare() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Depletion")
	FResourceDepletionSettings Settings;

public:
	void NetCopy_Amount(uint8 Amount);
private:

	struct FChunkMeshState
	{
		TWeakObjectPtr<UStaticMeshComponent> Component;
		TWeakObjectPtr<UWallChunkLayout> Layout;
		uint32 HiddenWords[WallChunkMask::MaxMaskFloats] = {};
		TArray<TWeakObjectPtr<UMaterialInterface>> IntactMaterials;
		bool bShowsDamaged = false;
		bool bCollapsed = false;
		// The Blueprint's collapse FX played for this mesh; a repeated Blueprint collapse stays quiet.
		bool bPlayedCollapseFX = false;
	};

	struct FDepletionChunk
	{
		int32 MeshState = INDEX_NONE;
		int32 ChunkIndex = INDEX_NONE;
		float Weight = 1.f;
		// Harvested share at which the chunk breaks; above 1 for the stump.
		float Threshold = 2.f;
		bool bIsStump = false;
		bool bIsHidden = false;
	};

	bool EnsureInitialised();
	void GatherChunkMeshes();
	void BuildThresholds();
	void OnAmountChanged();
	void CollapseStanding(const FCollapseDuration& CollapseDuration);
	/**
	 * @brief Throws the standing chunks of MeshToCollapse and the chunk meshes under it and hides those meshes.
	 * @param BlueprintCollapseFX The Blueprint's collapse FX, played once per mesh; null for the stumps thrown on empty.
	 */
	void CollapseChunkMeshesUnder(const UMeshComponent* MeshToCollapse, const FCollapseDuration& CollapseDuration,
	                              const FCollapseFX* BlueprintCollapseFX);
	void PlayBlueprintCollapseFXOnce(TConstArrayView<int32> StatesUnder, const FCollapseFX* BlueprintCollapseFX,
	                                 const FVector& Location);
	/** @return Whether a chunk mesh (collapsed or not) is MeshToCollapse or attached under it. */
	bool GetHasChunkMeshUnder(const UMeshComponent* MeshToCollapse) const;
	void ApplyHarvestedShare(float HarvestedShare, bool bThrowDebris);

	void SetChunkHidden(FDepletionChunk& Chunk, bool bHidden);
	void WriteMask(const FChunkMeshState& State) const;
	void SwapToDamagedMaterials(FChunkMeshState& State) const;
	void ThrowChunks(TConstArrayView<int32> ChunkIndices, float SpeedScale) const;
	void PlayBreakEffects(const FVector& WorldLocation) const;
	FVector GetChunkWorldCentre(const FDepletionChunk& Chunk) const;
	bool GetIsValidResource() const;

	UPROPERTY()
	TWeakObjectPtr<UResourceComponent> M_Resource;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> M_LoadedDebrisSystem;

	TArray<FChunkMeshState> M_MeshStates;
	TArray<FDepletionChunk> M_Chunks;
	FDelegateHandle M_AmountChangedHandle;
	bool bM_IsInitialised = false;
	bool bM_HasCollapsedStump = false;
};
