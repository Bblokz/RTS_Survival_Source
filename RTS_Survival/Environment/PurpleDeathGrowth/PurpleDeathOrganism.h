// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UObject/ObjectKey.h"
#include "PurpleDeathOrganism.generated.h"

class UBoxComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USplineMeshComponent;
class UStaticMeshComponent;
struct FPurpleDeathBody;

/**
 * @brief What is seen of a nest, an artery or the heart. Host and guest each spawn their own and pose it from the
 * times in FPurpleDeathBody alone, so a guest that joins late sees the same picture. It takes no hits.
 */
UCLASS(NotBlueprintable, Transient)
class APurpleDeathOrganism : public AActor
{
	GENERATED_BODY()

public:
	APurpleDeathOrganism();

	/** @brief Builds the parts. @param GroundOnSpine Street height under every spine point of an artery. */
	void Setup(const FPurpleDeathBody& Body, TConstArrayView<FVector> GroundOnSpine);

	/**
	 * @brief Poses every part for one moment. Costs nothing while the last pose still holds.
	 * @param Body Times of the body.
	 * @param Time Growth time.
	 */
	void UpdatePose(const FPurpleDeathBody& Body, float Time);

	/**
	 * @brief An open nest that is hit clenches and lights up; one that its roots shield does not.
	 * @param Strength 1 at the hit, 0 when it is over.
	 * @param Clench How far the whole nest is drawn together, see GetClench.
	 */
	void ShowWound(float Strength, float Clench) const;

	/**
	 * @brief At half and at a quarter of its health a nest jerks together once and stays narrower.
	 * @param Wounds How many of the two it has passed. @param Seconds Since the last of them.
	 * @return 0 as it grew, 1 at the height of the jerk.
	 */
	static float GetClench(int32 Wounds, float Seconds);

	/** @brief A closed heart stops shells itself; once it is open its target does. */
	void SetStopsShots(bool bStopsShots);

	/** @return Rate of the visible swelling, read from the material; 0 for a body without one. */
	float GetBeatsPerSecond() const;

	// Distance along the spine to the weak spot.
	float GetWeakSpotDistance() const { return M_WeakSpotDistance; }
	int32 GetNumSegments() const { return M_Segments.Num(); }

private:
	UPROPERTY()
	TObjectPtr<USceneComponent> M_Root;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> M_Light;

	// Keeps vehicles from driving through a nest or the heart; shots pass.
	UPROPERTY()
	TObjectPtr<UBoxComponent> M_Blocker;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_Bud;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_Body;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_Husk;

	// The core of the heart, or the swollen weak spot of an artery.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_Core;

	// Flaps of a nest or shell plates of the heart, hinged at their outer edge.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> M_Plates;

	UPROPERTY()
	TArray<TObjectPtr<USplineMeshComponent>> M_Segments;

	// The components own these materials; a parameter has to reach all slots of a part.
	TMap<TObjectKey<UPrimitiveComponent>, TArray<TWeakObjectPtr<UMaterialInstanceDynamic>>> M_Materials;

	// Scale of the full grown bud; a placeholder ball has its own.
	FVector M_BudScale = FVector::OneVector;
	FVector M_BodyScale = FVector::OneVector;
	float M_WeakSpotDistance = 0.f;
	float M_SegmentLength = 0.f;
	float M_SettledAfter = -1.f;
	uint32 M_LastPoseKey = 0;

	void SetupNest();
	void SetupHeart();
	void SetupArtery(const FPurpleDeathBody& Body, TConstArrayView<FVector> GroundOnSpine);
	void SetupLightAndBlocker(float LightHeight, float BlockerRadius, float BlockerHeight);
	void AddSegments(TConstArrayView<FVector> Path);
	void SetupSegmentMesh(USplineMeshComponent& Segment, int32 Index) const;
	void AddPlates(const TCHAR* MeshName, TConstArrayView<float> Scales, float HingeRadius, float HingeHeight, const FVector& HalfSize);
	UStaticMeshComponent* AddPart(const TCHAR* MeshName, const FVector& HalfSize, float Height);
	void CollectMaterials(UPrimitiveComponent& Part);
	void SetPartScalar(const UPrimitiveComponent* Part, FName Parameter, float Value) const;
	void SetPlates(TConstArrayView<float> OpenPitches, float Open, float Wither) const;

	void PoseNest(const FPurpleDeathBody& Body, float Time) const;
	void PoseHeart(const FPurpleDeathBody& Body, float Time) const;
	void PoseArtery(const FPurpleDeathBody& Body, float Time) const;
	void PoseWeakSpot(const FPurpleDeathBody& Body, float Time) const;
	void PoseHusk(float SecondsDead, float SlumpSeconds) const;
	void PoseLight(const FPurpleDeathBody& Body, float Time) const;
	static float GetSettleSeconds(const FPurpleDeathBody& Body);
};
