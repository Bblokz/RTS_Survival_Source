// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "ShieldRailPartsHoist.h"

#include "ShieldRailStorageStation.generated.h"

class ANomadicVehicle;
class UStaticMeshComponent;
struct FHarvesterCargoSlot;

/** @brief The pile in one store. It sinks through the floor of the store as the storage empties. */
struct FShieldRailPile
{
	ERTSResourceType Resource = ERTSResourceType::Resource_None;
	TWeakObjectPtr<UStaticMeshComponent> Mesh;
	// Between nothing and a full store; the mesh follows the target.
	float Fill = 0.f;
	float TargetFill = 0.f;
};

/**
 * @brief The two cranes in the yard of a rail HQ that unload harvesters into the stores for radixite and metal, the piles in
 * all three stores, and the hoist for vehicle parts. Its frame is that of the HQ's building mesh (ShieldRailStorageLayout).
 */
UCLASS()
class AShieldRailStorageStation : public AResourceUnloadStation
{
	GENERATED_BODY()

public:
	AShieldRailStorageStation();

	/**
	 * @brief Makes the station on the building of the HQ and links it to a storage.
	 * @param Headquarters Its building must stand.
	 * @param DropOff What the cranes fill; null for an HQ that stores nothing, whose cranes then never move.
	 * @return Null when it could not be made.
	 */
	static AShieldRailStorageStation* SpawnStation(ANomadicVehicle& Headquarters, UResourceDropOff* DropOff);

	/** @return How far down a pile stands: 0 for a full store; metal and crates go by whole layers. */
	static double GetPileDepth(ERTSResourceType Resource, double Fill);

	float GetShownFill(ERTSResourceType Resource) const;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void OnUnloadStationReady() override;
	virtual void TickUnloadStation(float DeltaSeconds) override;

private:
	TArray<FShieldRailPile> M_Piles;
	FShieldRailPartsHoist M_Hoist;
	TWeakObjectPtr<UStaticMeshComponent> M_HoistBody;
	TWeakObjectPtr<UStaticMeshComponent> M_HoistRope;
	TWeakObjectPtr<UStaticMeshComponent> M_HoistHead;
	TWeakObjectPtr<UStaticMeshComponent> M_HoistLoad;
	TWeakObjectPtr<UStaticMeshComponent> M_CrateOnPad;
	// Not set before the first look at the storage: what the HQ starts with needs no hoist.
	TOptional<int32> M_LastVehicleParts;
	float M_SecondsToNextRead = 0.f;
	bool bM_HasStorage = false;

	void SetUpMeshes();
	void MakePiles();
	void MakeHoist();
	/** @return Null when the storage does not take the resource. */
	static const FHarvesterCargoSlot* FindSlot(const TMap<ERTSResourceType, FHarvesterCargoSlot>& Storage,
	                                           ERTSResourceType Resource);
	void ReadStorage();
	void PlacePile(const FShieldRailPile& Pile) const;
	void PlaceHoist() const;
	/** The fog hides the HQ, but not what is attached to it. */
	void HideWithBuilding();
};
