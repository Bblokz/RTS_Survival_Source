// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ForgeMeltFlow.h"
#include "ForgeMeltLayout.h"
#include "ForgeMeltNetwork.h"
#include "ForgeMeltTypes.h"
#include "GameFramework/Actor.h"

#include "ForgeMeltActor.generated.h"

class UForgeMeltPieceSet;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UPointLightComponent;
class USplineMeshComponent;
class UStaticMesh;

/** @brief What a moving piece shows now, to skip an update that changes nothing. */
struct FForgeMeltShownState
{
	// Instances only.
	FTransform Transform = FTransform::Identity;
	// Bent metal only: the part of its length that is shown; zero hides it.
	double WetPart = 1.0;
	// At the front these go far outside 0 to 1. Until something was given to the mesh they are a value that never occurs.
	float StartHeat = TNumericLimits<float>::Lowest();
	float EndHeat = TNumericLimits<float>::Lowest();
};

/** @brief All instances of one piece in one look. */
USTRUCT()
struct FForgeMeltInstanceGroup
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Component = nullptr;

	EForgeMeltPieceType Type = EForgeMeltPieceType::Trough_400;
	EForgeMeltLook Look = EForgeMeltLook::Built;
	// The pieces shown now, to skip an update that changes nothing.
	TArray<uint64> ShownKeys;
	// Per instance, only for pieces that move or have metal; empty for all others.
	TArray<FForgeMeltPiece> MovingPieces;
	TArray<FForgeMeltShownState> ShownStates;
};

/** @brief All bent meshes of one piece in one look; those that are not needed stay hidden for later. */
USTRUCT()
struct FForgeMeltBentGroup
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TArray<TObjectPtr<USplineMeshComponent>> Components;

	EForgeMeltPieceType Type = EForgeMeltPieceType::Trough_400;
	EForgeMeltLook Look = EForgeMeltLook::Built;
	// Per component the piece it shows; the key is zero while it is not used.
	TArray<uint64> ShownKeys;
	TArray<FForgeMeltPiece> Pieces;
	TArray<FForgeMeltShownState> ShownStates;
};

/** @brief What moves in one channel that is shown. */
struct FForgeMeltChannelState
{
	// Where its metal is in the flow of the real network: a preview can have split the channel.
	int32 FlowChannelId = INDEX_NONE;
	double FlowOffset = 0.0;

	double Length = 0.0;
	double WetLength = 0.0;
	double Heat = 0.0;
	// 0 closed, 1 open.
	double GateLift = 1.0;
	double StairSeconds = 0.0;
	// 1 when the stair stands still and all its basins have filled up, 0 when it runs.
	double StairIdle = 0.0;
	bool bIsNew = true;
	bool bIsStairMoving = false;
	bool bHasChanged = true;
};

/**
 * @brief Shows a network of melt channels, runs the metal through it and moves gates and stairs. Spawn it anywhere, give it the
 * network after each change, and a plan as often as needed while a player draws. It has no collision and does not affect navigation.
 * @note M_PieceSet: set in blueprint or with SetPieceSet; without it all pieces are blocks.
 */
UCLASS()
class RTS_SURVIVAL_API AForgeMeltActor : public AActor
{
	GENERATED_BODY()

public:
	AForgeMeltActor();

	virtual void Tick(float DeltaSeconds) override;

	/** Set the meshes before the first network is shown; later changes only reach new components. */
	void SetPieceSet(UForgeMeltPieceSet* PieceSet);

	/** Shows this network from now on and ends a preview. Channels that stay keep their metal. */
	void SetNetwork(const FForgeMeltNetwork& Network);
	/** @return The real network, also during a preview. */
	const FForgeMeltNetwork& GetNetwork() const { return M_Network; }

	/** Shows a line that is being placed: in the network when it is allowed, otherwise beside it with the trouble in red. */
	void ShowPlan(const FForgeMeltPlan& Plan);
	void ClearPlan();

	// These change the real network; a preview shows it with the next plan.
	void SetPartBroken(int32 ChannelId, int32 PartIndex, bool bIsBroken);
	void SetPumpBroken(int32 ChannelId, bool bIsBroken);
	void SetGateOpen(int32 ChannelId, bool bIsOpen);

	const FForgeMeltFlow& GetFlow() const { return M_Flow; }
	/** Fills everything the metal can reach at once, with the stairs running. */
	void FillAll();

	// When what stands on the ground changed: a new network or a broken or repaired part. Not for gates, pumps and previews.
	FSimpleMulticastDelegate OnNetworkChanged;

private:
	UPROPERTY(VisibleAnywhere, Category = "Forge Melt", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USceneComponent> M_Root;

	UPROPERTY(EditDefaultsOnly, Category = "Forge Melt", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UForgeMeltPieceSet> M_PieceSet;

	// Stairs that run come first, then pools with hot metal. Zero turns the lights off. They have no shadows.
	UPROPERTY(EditDefaultsOnly, Category = "Forge Melt|Light",
		meta = (AllowPrivateAccess = "true", ClampMin = "0", ClampMax = "8"))
	int32 M_LargestLightCount = 4;

	// In candelas.
	UPROPERTY(EditDefaultsOnly, Category = "Forge Melt|Light", meta = (AllowPrivateAccess = "true"))
	float M_LightIntensity = 60.f;

	UPROPERTY(EditDefaultsOnly, Category = "Forge Melt|Light", meta = (AllowPrivateAccess = "true", ForceUnits = "cm"))
	float M_LightRadius = 1400.f;

	UPROPERTY(EditDefaultsOnly, Category = "Forge Melt|Light", meta = (AllowPrivateAccess = "true"))
	FLinearColor M_LightColour = FLinearColor(1.f, 0.38f, 0.1f);

	// Stands in for every mesh that is not in the piece set.
	UPROPERTY()
	TObjectPtr<UStaticMesh> M_FallbackMesh;

	// Stands in, coloured, for the preview materials that the piece set does not have.
	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_FallbackMaterial;

	UPROPERTY(Transient)
	TMap<EForgeMeltLook, TObjectPtr<UMaterialInstanceDynamic>> M_FallbackLookMaterials;

	UPROPERTY(Transient)
	TArray<FForgeMeltInstanceGroup> M_InstanceGroups;

	UPROPERTY(Transient)
	TArray<FForgeMeltBentGroup> M_BentGroups;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> M_Lights;

	FForgeMeltNetwork M_Network;
	FForgeMeltFlow M_Flow;

	// The network of an allowed plan, only used during a preview.
	FForgeMeltNetwork M_PlanNetwork;
	bool bM_IsShowingPlan = false;
	// A refused line, shown beside the real network.
	TArray<FForgeMeltPiece> M_RefusedPieces;

	TMap<int32, FForgeMeltChannelState> M_ChannelStates;
	// Heat of the metal in each pool; below zero when there is none.
	TMap<int32, double> M_NodeHeats;
	TSet<int32> M_ChangedNodeIds;
	bool bM_IsAnimating = false;

	bool bM_HasReportedMissingPieceSet = false;

	bool GetIsValidFallbackMesh() const;
	// The piece set, or an empty one while none is set.
	const UForgeMeltPieceSet& GetPieceSet() const;
	void ReportMissingPieceSet();
	const FForgeMeltNetwork& GetShownNetwork() const { return bM_IsShowingPlan ? M_PlanNetwork : M_Network; }

	// Shows the pieces of the network or the plan, with everything that moves where it is now.
	void RefreshLayout();
	void ShowLayout(const TArray<FForgeMeltPiece>& Pieces);
	void ShowInstances(EForgeMeltPieceType Type, EForgeMeltLook Look, const TArray<const FForgeMeltPiece*>& Pieces);
	void ShowBentPieces(EForgeMeltPieceType Type, EForgeMeltLook Look, const TArray<const FForgeMeltPiece*>& Pieces);
	FForgeMeltInstanceGroup* FindOrAddInstanceGroup(EForgeMeltPieceType Type, EForgeMeltLook Look, bool bCanAdd);
	FForgeMeltBentGroup* FindOrAddBentGroup(EForgeMeltPieceType Type, EForgeMeltLook Look, bool bCanAdd);
	int32 GetUnusedBentComponent(FForgeMeltBentGroup& Group);
	void BendComponent(USplineMeshComponent& Component, const FForgeMeltPiece& Piece) const;
	// Fits the stand-in block into the space of a piece whose mesh is missing.
	FTransform GetInstanceTransform(EForgeMeltPieceType Type, const FTransform& PieceTransform) const;

	void MatchStatesToNetwork();
	void FindFlowOfChannel(const FForgeMeltChannel& Channel, FForgeMeltChannelState& OutState) const;
	void UpdateStates(double Seconds);
	void UpdateMetal(const FForgeMeltChannel& Channel, FForgeMeltChannelState& InOutState) const;
	void UpdateStair(const FForgeMeltChannel& Channel, double Seconds, FForgeMeltChannelState& InOutState) const;
	void UpdateNodes();

	/**
	 * @brief Brings the meshes in line with the states.
	 * @param bIsForced Looks at every piece, for after a new layout; otherwise only at those of channels and pools that changed.
	 */
	void ApplyStates(bool bIsForced);
	void ApplyToInstances(FForgeMeltInstanceGroup& Group, bool bIsForced) const;
	void ApplyToBentPieces(FForgeMeltBentGroup& Group, bool bIsForced) const;
	bool GetHasPieceChanged(const FForgeMeltPiece& Piece) const;
	FForgeMeltShownState GetPieceState(const FForgeMeltPiece& Piece) const;
	void SetMeltState(
		const FForgeMeltPiece& Piece, const FForgeMeltChannelState& Channel, FForgeMeltShownState& OutState) const;
	void SetPoolState(const FForgeMeltPiece& Piece, FForgeMeltShownState& OutState) const;
	void SetStairState(
		const FForgeMeltPiece& Piece, const FForgeMeltChannelState& Channel, FForgeMeltShownState& OutState) const;

	void UpdateLights();
	UPointLightComponent* GetOrAddLight(int32 LightIndex);

	void SetupMeshComponent(UMeshComponent& Component, EForgeMeltPieceType Type, EForgeMeltLook Look);
	void ApplyLook(UMeshComponent& Component, EForgeMeltLook Look);
	UMaterialInterface* GetFallbackLookMaterial(EForgeMeltLook Look);
};
