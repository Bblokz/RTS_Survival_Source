// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Engine/TimerHandle.h"
#include "UObject/Object.h"

#include "RuinLookWarmUp.generated.h"

class AActor;
class UMaterialInterface;
class URuinFallSettings;
class UStaticMesh;
class UStaticMeshComponent;
class UWallHoleDamageComponent;

/** One mesh as it will be drawn later: what the graphics driver has to prepare depends on all of this. */
USTRUCT()
struct FRuinLook
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UStaticMesh> Mesh;

	// One per slot; null is the mesh's own.
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> Materials;

	UPROPERTY()
	TEnumAsByte<EComponentMobility::Type> Mobility = EComponentMobility::Movable;

	UPROPERTY()
	bool bIsInstanced = false;

	UPROPERTY()
	bool bCastsShadow = true;

	UPROPERTY()
	bool bIsMirrored = false;

	/** @return The same text for looks that need the same preparation. */
	FString GetKey() const;
	static FRuinLook From(const UStaticMeshComponent& Component);
};

/**
 * @brief Prepares what a broken ruin will show (hole materials, sections, chunks, rubble), a few looks at a time from the start
 * of the match. What is drawn for the first time is grey for a frame or more: in a packaged game until the driver is ready
 * (r.PSOPrecache.ProxyCreationDelayStrategy), in the editor program until its shaders have been fetched; the engine prepares
 * nothing there. So a speck of every look is put into the scene far below the map, and only what has really been drawn counts
 * as ready. A wall that is hit before its turn keeps its whole look for up to a second.
 */
UCLASS()
class URuinLookWarmUp : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * @brief Collects every wall of the map that can get shell holes.
	 * @param Holder Owns the components that ask; they lie far below the map.
	 * @param Settings Rubble meshes.
	 */
	void Start(AActor& Holder, const URuinFallSettings& Settings);
	void Stop();

	void Add(const FRuinLook& Look);

	/** @return False when this would be grey now; its preparation starts at once then. Always true when nothing is ever drawn. */
	bool GetIsReadyOrAsk(const FRuinLook& Look);
	bool GetIsReady(const FRuinLook& Look) const { return not IsValid(M_Holder) || M_Ready.Contains(Look.GetKey()); }

	/** @return Looks that still have to be prepared; tests read it. */
	int32 GetWaiting() const { return M_Queue.Num() + M_Probes.Num(); }

private:
	void Step();
	void StepWalls();
	void StepProbes();
	void StepHeldWalls();
	void StartProbe(const FRuinLook& Look, const FString& Key);
	bool GetIsProbeDrawn(int32 Index);
	void AddWall(const UWallHoleDamageComponent& Holes);
	bool GetMayShowHoles(TWeakObjectPtr<UWallHoleDamageComponent> Wall);
	static FRuinLook GetHoleLook(const UWallHoleDamageComponent& Holes);

	UPROPERTY()
	TObjectPtr<AActor> M_Holder;

	UPROPERTY()
	TArray<FRuinLook> M_Queue;

	// In the scene until they have been drawn, then destroyed.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> M_Probes;

	TArray<FString> M_ProbeKeys;
	TArray<double> M_ProbeStarts;
	// The last frame in which something of it was still missing.
	TArray<uint64> M_ProbeFrames;

	TArray<TWeakObjectPtr<UWallHoleDamageComponent>> M_Walls;
	TMap<TWeakObjectPtr<UWallHoleDamageComponent>, double> M_HeldWalls;
	TSet<FString> M_Known;
	TSet<FString> M_Ready;
	FTimerHandle M_Timer;
	double M_StartSeconds = 0.;
	bool bM_HasReported = false;
};
