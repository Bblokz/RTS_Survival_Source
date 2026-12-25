// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderEnemySpawners.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "WorldBuilderAirPatrols.h"

namespace WorldBuilderEnemySpawnersPrivate
{
	FName GetGroupId(const FWorldBuilderGroup& Group)
	{
		return FName(*FString::Printf(TEXT("CustomMapGroup%d"), Group.Key));
	}

	/** Fills the unit lists of waves and drops, which are different types with the same fields. */
	template <typename EntryType>
	TArray<EntryType> MakeEntries(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog)
	{
		TArray<EntryType> Entries;
		for (const FWorldBuilderUnits& Kind : Group.Units)
		{
			if (const FWorldBuilderUnitEntry* const Unit = Catalog.FindUnit(Kind.UnitId))
			{
				EntryType& Entry = Entries.AddDefaulted_GetRef();
				Entry.UnitOptions = {Unit->Unit};
				Entry.Count = Kind.Count;
			}
		}
		return Entries;
	}
}

void AWorldBuilderWaveSpawner::InitFromGroup(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog,
                                             const TArray<FVector>& RouteOffsets)
{
	using namespace WorldBuilderEnemySpawnersPrivate;
	const bool bIsPatrol = Group.Type == EWorldBuilderGroupType::Patrol;
	SpawnerId = GetGroupId(Group);
	Behaviour = bIsPatrol ? EEnemyWaveSpawnerBehaviour::PatrolWave : EEnemyWaveSpawnerBehaviour::AttackWave;
	SpawnPoints = {FVector::ZeroVector};
	Waypoints = RouteOffsets;
	Units = FEnemyWaveSpawnerUnits();
	Units.BaseUnits = MakeEntries<FEnemyWaveSpawnerUnitEntry>(Group, Catalog);
	Timing = FEnemyWaveSpawnerTiming();
	Timing.bStartOnBeginPlay = true;
	// UWorldBuilderMissionSubsystem gives the enemy enough supply for all of them. Waves that top it up themselves
	// take it from each other.
	Timing.bAddsOwnWaveSupply = false;
	Timing.FirstWaveDelay = 0.f;
	Timing.Repeat = EEnemyWaveSpawnerRepeat::Once;
	if (bIsPatrol)
	{
		// The first point is usually where the patrol appears; it should set off, not stand there first.
		constexpr int32 SecondPoint = 1;
		PatrolSettings.Patrol.OverrideFirstPatrolPointIndex = SecondPoint;
	}
	else
	{
		AttackSettings.bEndAtPlayerHQ = Group.bGoToPlayerBase;
	}
}

void AWorldBuilderAirDrop::InitFromGroup(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog,
                                          const EWorldBuilderEnemyFaction Faction)
{
	using namespace WorldBuilderEnemySpawnersPrivate;
	FEnemyAirDropUnits DropUnits;
	DropUnits.BaseUnits = MakeEntries<FEnemyAirDropUnitEntry>(Group, Catalog);
	FEnemyAirDropDeliverySettings DropDelivery;
	DropDelivery.Delivery = Group.bParachute ? EEnemyAirDropDelivery::Parachute : EEnemyAirDropDelivery::CargoPlane;
	if (WorldBuilderEnemyFactions::GetIsGerman(Faction))
	{
		// The planes that also bring the units of the players.
		DropDelivery.CargoPlaneAbility = EGlobalAbility::GA_GerPzIIIFlak41Drop;
		DropDelivery.ParachuteAbility = EGlobalAbility::GA_GerParatroopers;
	}
	// Those that patrol get their orders from the map: FWorldBuilderAirPatrols.
	DropDelivery.bHandUnitsToEnemyAI = not FWorldBuilderAirPatrols::GetIsWanted(Group);
	constexpr float DropDelay = 0.f;
	InitRuntimeAirDrop(GetGroupId(Group), DropUnits, DropDelivery, DropDelay);
}
