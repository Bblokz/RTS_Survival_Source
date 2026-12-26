// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class ANomadicVehicle;
class AShieldRailStorageStation;
class UResourceDropOff;
class UStaticMeshComponent;

/**
 * @brief The stores on the plate of a rail HQ with their cranes: puts them there while the building stands and takes them away
 * with it. The shed (AShieldRailShed) has one on every machine, so host and guest each make their own.
 */
class FShieldRailStorage
{
public:
	/**
	 * @brief Call every tick while the building stands; makes what is missing.
	 * @param Headquarters The HQ vehicle, standing as its building.
	 * @param bIsBuildingMoved Whether the building was put in another place just now, which resets the ground it blocks.
	 */
	void Update(ANomadicVehicle& Headquarters, bool bIsBuildingMoved);
	/** @brief Takes everything away; harvesters that were being unloaded keep what they still have. */
	void Remove();

	AShieldRailStorageStation* GetStation() const { return M_Station.Get(); }

private:
	TWeakObjectPtr<ANomadicVehicle> M_Headquarters;
	// Belongs to the HQ, so that a click or a shell on the stores is one on the HQ.
	TWeakObjectPtr<UStaticMeshComponent> M_Bins;
	TWeakObjectPtr<AShieldRailStorageStation> M_Station;
	// The storage that got the extra room of the settings; null for an HQ without one.
	TWeakObjectPtr<UResourceDropOff> M_DropOff;

	void Place(ANomadicVehicle& Headquarters, UResourceDropOff* DropOff);
	void MakeBins(ANomadicVehicle& Headquarters, UStaticMeshComponent& Building);
	void BlockGround(ANomadicVehicle& Headquarters) const;
	/** The host keeps the storage; a guest gets the amounts from it. */
	static bool GetIsHost(const AActor& Actor);
	void ChangeExtraStorage(bool bIsAdding) const;
};
