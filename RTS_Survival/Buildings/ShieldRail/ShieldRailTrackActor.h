// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShieldRailLayout.h"
#include "ShieldRailPaths.h"
#include "ShieldRailTypes.h"

#include "ShieldRailTrackActor.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UShieldRailPieceSet;
class USplineMeshComponent;
class UStaticMesh;

/** @brief All instances of one piece in one look. */
USTRUCT()
struct FShieldRailInstanceGroup
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Component = nullptr;

	EShieldRailPieceType Type = EShieldRailPieceType::Bed_400;
	EShieldRailLook Look = EShieldRailLook::Built;
	// The pieces shown now, to skip an update that changes nothing.
	TArray<uint64> ShownKeys;
};

/** @brief All bent meshes of one piece in one look; those that are not needed stay hidden for later. */
USTRUCT()
struct FShieldRailBentGroup
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TArray<TObjectPtr<USplineMeshComponent>> Components;

	EShieldRailPieceType Type = EShieldRailPieceType::Bed_400;
	EShieldRailLook Look = EShieldRailLook::Built;
	// Per component the piece it shows; zero while it is hidden.
	TArray<uint64> ShownKeys;
};

/**
 * @brief Shows rail track. Give it a layout as often as needed, also every frame while a player places track: it only
 * touches the meshes that changed. The track has no collision and does not affect navigation.
 * @note M_PieceSet: set in blueprint; without it all pieces are blocks.
 */
UCLASS()
class RTS_SURVIVAL_API AShieldRailTrackActor : public AActor
{
	GENERATED_BODY()

public:
	AShieldRailTrackActor();

	/** Set the meshes before the first layout is shown; later changes only reach new components. */
	void SetPieceSet(UShieldRailPieceSet* PieceSet);

	/** Shows these pieces and nothing else. Locations are in the world, wherever the actor is. */
	void ShowLayout(const TArray<FShieldRailPiece>& Pieces);
	void ShowNetwork(const FShieldRailNetwork& Network);
	/** Shows a track that is being placed: in the network when it is allowed, otherwise by itself with the trouble in red. */
	void ShowPlan(const FShieldRailTrackPlan& Plan);
	void ClearTrack();

private:
	UPROPERTY(VisibleAnywhere, Category = "Shield Rail", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USceneComponent> M_Root;

	UPROPERTY(EditDefaultsOnly, Category = "Shield Rail", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UShieldRailPieceSet> M_PieceSet;

	// Stands in for every mesh that is not in the piece set.
	UPROPERTY()
	TObjectPtr<UStaticMesh> M_FallbackMesh;

	// Stands in, coloured, for the preview materials that the piece set does not have.
	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_FallbackMaterial;

	UPROPERTY(Transient)
	TMap<EShieldRailLook, TObjectPtr<UMaterialInstanceDynamic>> M_FallbackLookMaterials;

	UPROPERTY(Transient)
	TArray<FShieldRailInstanceGroup> M_InstanceGroups;

	UPROPERTY(Transient)
	TArray<FShieldRailBentGroup> M_BentGroups;

	bool bM_HasReportedMissingPieceSet = false;

	bool GetIsValidFallbackMesh() const;
	// The piece set, or an empty one while none is set.
	const UShieldRailPieceSet& GetPieceSet() const;
	void ReportMissingPieceSet();

	// Splits rail pairs into single rails while there is no mesh for the pair.
	TArray<FShieldRailPiece> GetShowablePieces(const TArray<FShieldRailPiece>& Pieces) const;
	void ShowInstances(EShieldRailPieceType Type, EShieldRailLook Look, const TArray<const FShieldRailPiece*>& Pieces);
	void ShowBentPieces(EShieldRailPieceType Type, EShieldRailLook Look, const TArray<const FShieldRailPiece*>& Pieces);
	FShieldRailInstanceGroup* FindOrAddInstanceGroup(EShieldRailPieceType Type, EShieldRailLook Look, bool bCanAdd);
	FShieldRailBentGroup* FindOrAddBentGroup(EShieldRailPieceType Type, EShieldRailLook Look, bool bCanAdd);
	int32 GetHiddenBentComponent(FShieldRailBentGroup& Group);
	void BendComponent(USplineMeshComponent& Component, const FShieldRailPiece& Piece) const;
	FTransform GetInstanceTransform(const FShieldRailPiece& Piece) const;

	void SetupMeshComponent(UMeshComponent& Component, EShieldRailPieceType Type, EShieldRailLook Look);
	void ApplyLook(UMeshComponent& Component, EShieldRailPieceType Type, EShieldRailLook Look);
	UMaterialInterface* GetFallbackLookMaterial(EShieldRailLook Look);
};
