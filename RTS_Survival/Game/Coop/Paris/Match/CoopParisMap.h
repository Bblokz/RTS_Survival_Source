// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"
#include "RTS_Survival/Game/Coop/Paris/Speech/CoopParisBridgeWatch.h"

class AParisCatacombEntrance;
class AParisContainmentStation;
class ASupplyPoint;
class ACPPResourceMaster;
struct FCoopStartArea;

/**
 * @brief The places of the match, read once from the tagged actors of the map on each PC. All heights are those of the
 * ground, not of the actor that marks the place.
 */
struct FCoopParisMap
{
	/** Reads the tags of CoopParisTypes.h. @return False when the match cannot run on this map; OutError says why. */
	bool Read(UWorld& World, FString& OutError);

	/** Host: room for both arrivals, with two Radixite fields per player. */
	bool MakeStartAreas(UWorld& World, const class UCoopBerlinArrival& Units, TArray<FCoopStartArea>& OutAreas,
	                    FString& OutError) const;

	/** @return The place of a tag of the cue catalogue, for example Coop.Paris.Crown.Arc; unset for an unknown one. */
	TOptional<FVector> FindAnchor(FName Anchor) const;

	ASupplyPoint* GetCrown(const ECoopParisCrown Crown) const { return Crowns[static_cast<int32>(Crown)].Get(); }
	const FVector& GetCrownLocation(const ECoopParisCrown Crown) const { return CrownLocations[static_cast<int32>(Crown)]; }
	const FVector& GetNest(const ECoopParisCrown Crown) const { return Nests[static_cast<int32>(Crown)]; }
	const FVector& GetWeakSpot(const ECoopParisCrown Crown) const { return WeakSpots[static_cast<int32>(Crown)]; }
	/** From the nest over the waypoints of the map to the heart. */
	const TArray<FVector>& GetArtery(const ECoopParisCrown Crown) const { return Arteries[static_cast<int32>(Crown)]; }

	/**
	 * @brief Shows sealed or burst entrances and running or dead stations on this PC. These actors send nothing over the
	 * network and repeating a state does nothing, so both PCs call it with whatever the status says.
	 * @param BurstNests A bit per crown whose nest is open or was killed.
	 */
	void ShowBursts(uint8 BurstNests) const;

	TWeakObjectPtr<ASupplyPoint> Crowns[CoopParis::CrownCount];
	// The shaft and the sedative plant that belong to each crown; a map without them only looks plainer.
	TWeakObjectPtr<AParisCatacombEntrance> Entrances[CoopParis::CrownCount];
	TWeakObjectPtr<AParisContainmentStation> Stations[CoopParis::CrownCount];
	FVector CrownLocations[CoopParis::CrownCount];
	FVector Nests[CoopParis::CrownCount];
	FVector WeakSpots[CoopParis::CrownCount];
	TArray<FVector> Arteries[CoopParis::CrownCount];
	// Starts of player 1 and 2 with the direction in which the columns drive.
	FTransform Starts[2];
	FVector SovietBase = FVector::ZeroVector;
	FRotator SovietBaseRotation = FRotator::ZeroRotator;
	// Where the Soviets leave the map after they break.
	FVector Retreat = FVector::ZeroVector;
	FVector Heart = FVector::ZeroVector;
	FVector Metro = FVector::ZeroVector;
	// The actor at the metro tag; may be a plain marker.
	TWeakObjectPtr<AActor> MetroActor;
	FCoopParisBridges Bridges;

private:
	void ReadMetro(UWorld& World, AActor* Marker);
	void ReadCatacombs(UWorld& World);
};
