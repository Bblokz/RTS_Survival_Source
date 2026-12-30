// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

enum class EBuildingExpansionType : uint8;
enum class ERTSResourceType : uint8;
enum class EShieldRailPassingKind : uint8;
enum class EShieldRailWagonKind : uint8;

/** What an entry of the Depot menu of a Shield rail base is. */
enum class EShieldRailDepotItem : uint8
{
	// Not one of ours; the usual rules of the training menu count.
	None,
	// Comes with its own plate.
	Building,
	Plate,
	Track,
	// A passing bay or a siding.
	Passing,
	GunCar,
	DropCart,
	// Digs radixite beside the track.
	WheelCart,
	// Of the armoured train, built in the roundhouse that is selected.
	Wagon,
	// Sends the train out or calls it home.
	TrainOrder,
	ShellCart,
	// Stands on the plate of the HQ and goes straight onto its place there.
	HQBay
};

/** The menu entries of a Shield rail base: what they are, what they cost and how long they take. */
namespace ShieldRailDepot
{
	EShieldRailDepotItem GetItem(EBuildingExpansionType Type);
	/** @return Whether an entry is a car that the HQ trains in its queue: a gun car or one of the carts. */
	bool GetIsCar(EBuildingExpansionType Type);
	/** @return The entry of the settings' GunCars that is bought; none for anything but a gun car. */
	int32 GetGunDesign(EBuildingExpansionType Type);
	/** @return Which wagon an entry is; the motor wagon for anything that is none. */
	EShieldRailWagonKind GetWagonKind(EBuildingExpansionType Type);
	/** @return Which passing track an entry is; a bay for anything that is none. */
	EShieldRailPassingKind GetPassingKind(EBuildingExpansionType Type);
	/**
	 * @brief Finds the price of an entry without the track it needs.
	 * @param Type Menu entry.
	 * @param OutCosts Set only when true comes back.
	 * @return False when the game state has the price, or when it is not one of ours.
	 */
	bool TryGetCosts(EBuildingExpansionType Type, TMap<ERTSResourceType, int32>& OutCosts);
	/** @return Without a crane at the site; zero for what is there at once. */
	float GetBuildSeconds(EBuildingExpansionType Type);
}
