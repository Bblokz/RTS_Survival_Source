// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
enum class ERTSResourceType : uint8;

/** @brief How a grab is put together; sizes in its own scale. */
struct FShieldRailGrabDesign
{
	UStaticMesh* Head = nullptr;
	// One half, with its hinge at the origin and opening towards +Y; the other half is the same one turned round.
	UStaticMesh* Jaw = nullptr;
	UStaticMesh* Rope = nullptr;
	UStaticMesh* RadixiteLoad = nullptr;
	UStaticMesh* MetalLoad = nullptr;
	double Scale = 1.0;
	double HingeBelowHead = 14.0;
	double HingeSpread = 13.0;
	double OpenDegrees = 30.0;
	double LoadBelowHead = 60.0;
	double RopeMeshLength = 100.0;
};

/** @brief The moving meshes of one grab: rope, head, two jaws and what it carries. The actor owns the components. */
struct FShieldRailGrabRig
{
	void Create(AActor& Owner, const FShieldRailGrabDesign& Design);
	/**
	 * @brief Puts everything in place, in the axes of the actor's root.
	 * @param RopeTop Where the rope comes from.
	 * @param HeadHeight Of the top of the head, straight below it.
	 * @param JawOpening From shut to open.
	 * @param Load What hangs in it; none for an empty grab.
	 */
	void Place(const FVector& RopeTop, double HeadHeight, double JawOpening, ERTSResourceType Load) const;

private:
	FShieldRailGrabDesign M_Design;
	TWeakObjectPtr<UStaticMeshComponent> M_Rope;
	TWeakObjectPtr<UStaticMeshComponent> M_Head;
	TWeakObjectPtr<UStaticMeshComponent> M_JawRight;
	TWeakObjectPtr<UStaticMeshComponent> M_JawLeft;
	TWeakObjectPtr<UStaticMeshComponent> M_RadixiteLoad;
	TWeakObjectPtr<UStaticMeshComponent> M_MetalLoad;
};

namespace ShieldRailParts
{
	/** @return A mesh without collision below the root of the actor; it takes any component class of a static mesh. */
	UStaticMeshComponent* Add(AActor& Owner, UStaticMesh* Mesh, const FVector& Location = FVector::ZeroVector);
	/** @return Many copies of one mesh without collision, none yet. */
	UInstancedStaticMeshComponent* AddCopies(AActor& Owner, UStaticMesh* Mesh);
}
