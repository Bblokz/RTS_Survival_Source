// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ForgeMeltNetwork.h"
#include "NavModifierComponent.h"

#include "ForgeMeltBlocking.generated.h"

class AForgeMeltActor;
class UBoxComponent;

/** @brief A piece of ground that no unit can stand on. */
struct FForgeMeltNavBlock
{
	TArray<FVector2D> Corners;
	double MinZ = 0.0;
	double MaxZ = 0.0;
};

enum class EForgeMeltBoxUse : uint8
{
	// The channel itself: for shots, clicks and the placement of buildings.
	Body,
	// A lid, for vehicles, which drive with physics, and for soldiers, who move with sweeps.
	Crossing
};

struct FForgeMeltBox
{
	EForgeMeltBoxUse Use = EForgeMeltBoxUse::Body;
	FTransform Transform = FTransform::Identity;
	FVector HalfExtent = FVector::ZeroVector;
};

/** @brief A short part of the channels with all it blocks; the unit in which changes are made. */
struct FForgeMeltBlockingSlice
{
	TArray<FForgeMeltNavBlock> NavBlocks;
	TArray<FForgeMeltBox> Boxes;

	bool GetIsEmpty() const { return NavBlocks.IsEmpty() && Boxes.IsEmpty(); }
	/** @return The same number for the same content, to a centimetre. */
	uint64 GetKey() const;
};

namespace ForgeMeltBlocking
{
	/** @return What the built part of a network blocks. */
	TArray<FForgeMeltBlockingSlice> MakeSlices(const FForgeMeltNetwork& Network);
}

/**
 * @brief Marks a slice of the melt channels as closed for vehicles and soldiers in the navmesh. Made by UForgeMeltBlockingComponent.
 * It is a modifier, not geometry, so it works with a navmesh that only rebuilds modifiers.
 */
UCLASS()
class UForgeMeltNavBlockComponent : public UNavModifierComponent
{
	GENERATED_BODY()

public:
	UForgeMeltNavBlockComponent(const FObjectInitializer& ObjectInitializer);

	/** Give the blocks before the component is registered. */
	void SetBlocks(const TArray<FForgeMeltNavBlock>& Blocks) { M_Blocks = Blocks; }

protected:
	virtual void CalcAndCacheBounds() const override;
	virtual void CalculateBounds() const override;
	virtual void GetNavigationData(FNavigationRelevantData& Data) const override;

private:
	TArray<FForgeMeltNavBlock> M_Blocks;
};

/** @brief The components of one slice. */
USTRUCT()
struct FForgeMeltBlockingParts
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TArray<TObjectPtr<UActorComponent>> Components;
};

/**
 * @brief Closes the ground under the melt channels and makes their lids drivable. Call AddTo on a melt actor; from then on it
 * follows the network of that actor. Other owners call SetNetwork after each change.
 */
UCLASS()
class RTS_SURVIVAL_API UForgeMeltBlockingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UForgeMeltBlockingComponent();

	/** @return The blocking of a melt actor, added when it has none yet. */
	static UForgeMeltBlockingComponent* AddTo(AForgeMeltActor& MeltActor);

	/** Blocks what this network covers from now on. Only parts that changed are made again. */
	void SetNetwork(const FForgeMeltNetwork& Network);

private:
	UPROPERTY(Transient)
	TMap<uint64, FForgeMeltBlockingParts> M_Slices;

	void OnMeltNetworkChanged();

	void AddSlice(uint64 Key, const FForgeMeltBlockingSlice& Slice);
	void AddBox(const FForgeMeltBox& Box, bool bIsForVehicles, FForgeMeltBlockingParts& InOutParts);
	static void SetupBodyCollision(UBoxComponent& Box);
	static void SetupSoldierDeckCollision(UBoxComponent& Box);
	static void DestroyParts(const FForgeMeltBlockingParts& Parts);
	void SendUnitsRound(const FForgeMeltBlockingSlice& Slice) const;
};
