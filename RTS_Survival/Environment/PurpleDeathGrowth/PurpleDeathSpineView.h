// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PurpleDeathSpine.h"
#include "PurpleDeathSpineMotion.h"
#include "PurpleDeathSpineView.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class USplineMeshComponent;
class UStaticMeshComponent;

/** @brief One mesh, drawn as many times as there are spines that show it. */
USTRUCT()
struct FPurpleDeathSpineLayer
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Component = nullptr;

	// Half size of the ball that stands in for a mesh that is not made yet; zero with the real mesh.
	FVector StandIn = FVector::ZeroVector;
	int32 NumShown = 0;
	TArray<FTransform> Places;
	// Of each: pose frame, withering, second pose frame and its share.
	TArray<FVector4f> Poses;
};

/** @brief The cord between a root spine and its nest. */
USTRUCT()
struct FPurpleDeathCord
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TObjectPtr<USplineMeshComponent>> Pieces;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;

	// Hides the open ends: one at the nest, one at the foot of the spine.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Knots;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> KnotMaterials;

	float LastGrown = -1.f;
	float LastSunk = -1.f;
	float LastWithered = -1.f;

	// The material's own beat; a joined cord beats stronger and each hit on the nest runs along it.
	float OwnSwell = 0.f;
	float OwnGlow = 0.f;
	bool bBeatsCalm = true;
	bool bShields = false;
};

/** @brief Draws every spine, needle, bulge and cord of the growth from their times, on host and guest alike. */
UCLASS(NotBlueprintable, NotPlaceable)
class APurpleDeathSpineView final : public AActor
{
	GENERATED_BODY()

public:
	APurpleDeathSpineView();

	/**
	 * @brief Poses everything for this moment.
	 * @param Spines All spines there are.
	 * @param Time Growth time.
	 * @param GetCordPath Points on the ground from the nest to a root spine; asked once for each.
	 * @param GetShieldedHit When a hit on the nest last ran into the cord of this root.
	 * @param GetCoverHeight How thick the cover lies on the ground here, in centimetres.
	 * @param GetOpenGround Height of the ground here; nothing where a house or a ledge is in the way.
	 */
	void Update(TConstArrayView<FPurpleDeathSpine> Spines, float Time,
	            TFunctionRef<TArray<FVector>(const FPurpleDeathSpine&)> GetCordPath,
	            TFunctionRef<float(const FPurpleDeathSpine&)> GetShieldedHit,
	            TFunctionRef<float(const FVector&)> GetCoverHeight,
	            TFunctionRef<TOptional<float>(const FVector&)> GetOpenGround);
	int32 GetNumCords() const { return M_Cords.Num(); }
	/** @brief The standing spine with its foot here lost health. */
	void NoteHurt(TConstArrayView<FPurpleDeathSpine> Spines, const FVector& Foot, float Time);
	/** @return The nearest unit that this spine notices. */
	TOptional<FVector> FindNear(const FPurpleDeathSpine& Spine) const;
#if RTS_WITH_MAP_TESTS
	/** @brief As if these units stood there, for good. */
	void SetUnitsForTest(const TArray<FVector>& Units) { M_Units = Units; M_NextGather = PurpleDeath::Never; }
#endif

	/** @brief Makes one of the layers that are still missing, to spread the work. @return False when there was none. */
	bool MakeNextLayer();

private:
	enum class ELayer : uint8
	{
		LancetA,
		LancetB,
		LancetC,
		Tusk,
		Scythe,
		Quill,
		ScytheStump,
		QuillStump,
		BulgeSmall,
		BulgeLarge,
		Needle,
		NeedleStuck,
		Count
	};

	UPROPERTY()
	TArray<FPurpleDeathSpineLayer> M_Layers;

	// By the number of the spine.
	UPROPERTY()
	TMap<int32, FPurpleDeathCord> M_Cords;

	// By the number of the spine.
	TMap<int32, FPurpleDeathSpineMotion> M_Motions;
	// Places of the units a spine can look at, gathered a few times per second.
	TArray<FVector> M_Units;
	float M_NextGather = 0.f;

	void GatherUnits(float Time);
	void AddBulge(const FPurpleDeathSpine& Spine, const FPurpleDeathSpinePose& Pose, float CoverHeight);
	/** @brief The ground breaks around the tank too: the foot of a tusk is hidden behind the hull from most sides. */
	void AddFlanks(const FPurpleDeathSpine& Tusk, const FPurpleDeathSpinePose& Pose, float Time,
	               TFunctionRef<float(const FVector&)> GetCoverHeight,
	               TFunctionRef<TOptional<float>(const FVector&)> GetOpenGround);
	void AddSpine(const FPurpleDeathSpine& Spine, const FPurpleDeathSpinePose& Pose, float Time);
	void AddNeedles(const FPurpleDeathSpine& Spine, float Time);
	void Add(ELayer Layer, FTransform Place, const FVector4f& Pose, float Out);
	static ELayer GetLayer(const FPurpleDeathSpine& Spine);
	static void ShowLayer(FPurpleDeathSpineLayer& Layer);

	void AddCord(const FPurpleDeathSpine& Spine, TConstArrayView<FVector> Path);
	USplineMeshComponent* AddCordPiece(bool bIsSecondShape);
	// The cord comes in from its -X.
	void AddKnot(FPurpleDeathCord& Cord, const FVector& Place, const FVector& AwayFromCord, const FVector& Beat);
	static void PoseCord(FPurpleDeathCord& Cord, const FPurpleDeathSpine& Spine, float Time);
	static void BeatCord(FPurpleDeathCord& Cord, const FPurpleDeathSpine& Spine, float HitTime, float Time);
	void DropOldCords(TConstArrayView<FPurpleDeathSpine> Spines);
	void DropOldMotions(TConstArrayView<FPurpleDeathSpine> Spines);
};
