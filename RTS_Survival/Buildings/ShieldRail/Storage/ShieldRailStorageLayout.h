// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintGeometry.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Resources/UnloadStation/UnloadStationTypes.h"

/**
 * The yard with the stores and the cranes in front of the command block of a rail HQ. Centimetres, in the axes of the HQ's
 * building mesh: +X is the front, +Y the side of the command block, Z 0 the ground. The meshes are built from the same
 * numbers in _AssetSource/ShieldRail/build_storage.py: change both.
 */
namespace ShieldRailStorageLayout
{
	// The top of the HQ's plate.
	constexpr double FloorHeight = 12.0;
	constexpr double StoresBack = 620.0;
	constexpr double StoresFront = 1060.0;
	// The rail of the harvesters' cranes; its lowest load travels well over the tallest harvester.
	constexpr double RailHeight = 640.0;
	// The beam of the small hoist that lifts vehicle parts, and the pad beside the hall that it lifts them from.
	constexpr double HoistHeight = 520.0;
	constexpr double PadAlongSide = 885.0;

	/** @brief A walled store on the plate; its pile stands in the middle. */
	struct FStore
	{
		ERTSResourceType Resource = ERTSResourceType::Resource_None;
		double Left = 0.0;
		double Right = 0.0;

		FVector GetMiddle() const
		{
			return FVector((StoresBack + StoresFront) * 0.5, (Left + Right) * 0.5, FloorHeight);
		}
	};

	/** @return The stores from the hall outwards: vehicle parts, radixite, metal. */
	const TArray<FStore>& GetStores();
	/** @return Null for a resource that has no store. */
	const FStore* FindStore(ERTSResourceType Resource);
	/** @return The open rail over both bays and over the stores of what harvesters bring. */
	TArray<FVector> GetRail();
	TArray<FUnloadBaySettings> GetBays();
	/** @return No bin for vehicle parts: no harvester carries them, the hoist lifts them. */
	TArray<FUnloadBinSettings> GetBins();
	/** @return Where harvesters wait for a bay: beyond the loop, before the door. */
	FVector GetWaitingPoint();
	/** @return The ground that the bays need open for harvesters, in the world. */
	TArray<FRTSNavKeepClearLane> GetBayLanes(const FTransform& Building);
}
