// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "NavModifierComponent.h"
#include "RTSVehicleNavFootprintGeometry.h"
#include "RTSVehicleNavFootprintComponent.generated.h"

class UNavArea;
class UPrimitiveComponent;

/**
 * @brief Blocks vehicles from a deployed building, building expansion or field defence: the ground-level simple
 * collision of its source meshes becomes UNavArea_RTSVehicleBlocked (Null on the vehicle navmeshes), minus keep-clear
 * lanes for trained units and harvesters. The owner creates it with FindOrCreate, gives sources and lanes, and turns it
 * on while its mesh is solid; turning it on asks moving vehicles whose path crosses it to plan again.
 * Works under RuntimeGeneration=DynamicModifiersOnly: it is a modifier, not geometry.
 */
UCLASS(ClassGroup=(Navigation))
class RTS_SURVIVAL_API URTSVehicleNavFootprintComponent : public UNavModifierComponent
{
	GENERATED_BODY()

public:
	URTSVehicleNavFootprintComponent(const FObjectInitializer& ObjectInitializer);

	/** @return The owner's footprint, created and registered (disabled) when it has none yet. */
	static URTSVehicleNavFootprintComponent* FindOrCreate(AActor& Owner);

	/** @return The footprint's keep-clear lanes, or none when the actor has no footprint. */
	static TArray<FRTSNavKeepClearLane> GetKeepClearLanesOf(const AActor* Actor);

	void SetSourceComponents(const TArray<UPrimitiveComponent*>& SourceComponents);
	void SetKeepClearLanes(const TArray<FRTSNavKeepClearLane>& KeepClearLanes);

	/**
	 * @brief Turns the footprint on or off in the navmesh; on also rebuilds it from the current meshes and lanes.
	 * @param bEnable Whether vehicles are blocked.
	 */
	void SetFootprintEnabled(bool bEnable);

	/** Rebuild after the source meshes or the owner's transform changed (construction mesh to built mesh). */
	void RefreshFootprint();

	bool GetIsFootprintEnabled() const { return bM_IsFootprintEnabled; }
	const TArray<FRTSNavKeepClearLane>& GetKeepClearLanes() const { return M_KeepClearLanes; }

	/** @return The pieces currently marked in the navmesh (rebuilt when stale); empty while disabled. */
	TArray<FRTSNavFootprintPiece> GetFootprintPieces() const;

protected:
	virtual void CalcAndCacheBounds() const override;
	virtual void CalculateBounds() const override;
	virtual void GetNavigationData(FNavigationRelevantData& Data) const override;

private:
	UPROPERTY()
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_SourceComponents;

	UPROPERTY()
	TArray<FRTSNavKeepClearLane> M_KeepClearLanes;

	bool bM_IsFootprintEnabled = false;

	// Rebuilt in CalculateBounds, which the navigation system calls whenever the bounds are stale.
	mutable TArray<FRTSNavFootprintPiece> M_Pieces;

	void BuildPieces() const;

	void AddPieceModifiers(const TArray<FRTSNavFootprintPiece>& Pieces, TSubclassOf<UNavArea> PieceAreaClass,
	                       FNavigationRelevantData& Data) const;
	float FindGroundZ() const;
	void SetEmptyBounds() const;
	void RequestRepathOfCrossingVehicles() const;
};
