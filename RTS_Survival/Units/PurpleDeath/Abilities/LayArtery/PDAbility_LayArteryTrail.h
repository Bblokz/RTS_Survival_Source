// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PDAbility_LayArteryTrail.generated.h"

class UMaterialInterface;
class USplineMeshComponent;
class UStaticMesh;

/**
 * @brief One artery that a Root Runner left: the record of its patches and their picture. Every patch rises, lives and
 * sinks on its own; the actor removes itself once it is closed and everything has withered. It stands at the world origin.
 * @note Spawned by UPDAbility_LayArtery on the host only, so a co-op guest does not see it yet.
 */
UCLASS(NotPlaceable, Transient)
class RTS_SURVIVAL_API APDAbility_LayArteryTrail : public AActor
{
	GENERATED_BODY()

public:
	APDAbility_LayArteryTrail();

	/**
	 * @brief Call right after spawning.
	 * @param OwnerPlayer Player of the worm that lays it.
	 * @param Mesh Artery segment, null draws a plain stand-in.
	 * @param SecondMesh Every third segment, null uses Mesh.
	 */
	void Setup(int32 OwnerPlayer, UStaticMesh* Mesh, UStaticMesh* SecondMesh);

	/** @param Ground Where the next patch lies; it joins the last one when they are close. */
	void AddPoint(const FVector& Ground);

	/** No more patches come; what lies withers as before. */
	void Close();

	/** @return Whether a place lies on a living artery of this player or of a team mate. */
	static bool GetIsOnTrail(const UWorld* World, const FVector& Place, int32 Player);

	int32 GetNumPoints() const { return M_Points.Num(); }

private:
	struct FArteryPoint
	{
		FVector Place = FVector::ZeroVector;
		double LaidAt = 0.0;
		// From the patch before to this one; none for the first of a strand or without rendering.
		TWeakObjectPtr<USplineMeshComponent> Segment;
	};

	/** @brief The one place where the artery becomes real growth, once the growth system can take it. */
	void LayLivingGrowth(const FVector& Ground) const;
	void Update();
	bool GetCovers(const FVector& Place) const;
	USplineMeshComponent* MakeSegment(const FVector& From, const FVector& To);
	void SmoothJoint(const FArteryPoint& Before, const FArteryPoint& Last, USplineMeshComponent& Next, const FVector& To);
	void LayDecal(const FVector& Ground);
	void RemoveOldest();

	UPROPERTY()
	TObjectPtr<UStaticMesh> M_Mesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> M_SecondMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_DecalMaterial;

	// Oldest first.
	TArray<FArteryPoint> M_Points;
	FTimerHandle M_UpdateTimer;
	int32 M_OwnerPlayer = 0;
	int32 M_NumSegmentsMade = 0;
	bool bM_IsClosed = false;
};
