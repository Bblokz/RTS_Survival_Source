// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderPlace.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"
#include "UObject/ObjectKey.h"

class UWorldBuilderCatalog;

/** A unit as searches see it, also after it is gone. */
struct FWorldBuilderSeenUnit
{
	FWorldBuilderFoundUnit Unit;
	FTrainingOption Option;
	int32 Player = INDEX_NONE;
};

/** What has happened to a unit, or what a player has done. */
struct FWorldBuilderHappened
{
	EWorldBuilderStatementKind Kind = EWorldBuilderStatementKind::AnyLost;
	EWorldBuilderStage Stage = EWorldBuilderStage::Finished;
	TWeakObjectPtr<AActor> Unit;
	TObjectKey<AActor> UnitKey;
	FString Name;
	FVector2D Place = FVector2D::ZeroVector;
	// The unit, or for training what is trained.
	FWorldBuilderSeenUnit Seen;
	int32 RegionKey = INDEX_NONE;
	bool bIsFieldDefense = false;
	ETechnology Technology = ETechnology::Tech_NONE;
	EGlobalAbility Ability = EGlobalAbility::GA_None;
};

/** Which events of a map are about what has happened. Knows no level and no units, so that the unit tests can ask it. */
class FWorldBuilderHappenedRules
{
public:
	/** @param Mission Must live as long as this. @param Catalog For events about one type of unit; can be null. */
	FWorldBuilderHappenedRules(const FWorldBuilderMission& Mission, const UWorldBuilderCatalog* Catalog, bool bIsCoop, uint8 EnemyPlayer);

	/** @return The numbers of the people of a side; nobody for the enemy. */
	static TArray<uint8> ListPeople(EWorldBuilderTriggerSide Side, bool bIsCoop);
	/** @return The same, and the number of the enemy for the enemy and for everybody. */
	TArray<uint8> ListPlayers(EWorldBuilderTriggerSide Side) const;
	/** @return Whether a unit fits a search, also its side and region. */
	bool GetFits(const FWorldBuilderSeenUnit& Seen, const FWorldBuilderPlace& Search) const;
	/** @return Whether an event of the map is about this. */
	bool GetIsMeant(const FWorldBuilderStatement& Event, const FWorldBuilderHappened& Happened) const;

private:
	static bool GetIsBuilt(EWorldBuilderBuiltKind Kind, const FWorldBuilderHappened& Happened);

	const FWorldBuilderMission& M_Mission;
	const UWorldBuilderCatalog* M_Catalog = nullptr;
	bool bM_IsCoop = false;
	uint8 M_EnemyPlayer = 0;
};

/** Remembers who stands in which region, and tells who has come in and who has left. */
class FWorldBuilderRegionWatch
{
public:
	struct FCrossing
	{
		FObjectKey Unit;
		int32 RegionKey = INDEX_NONE;
		bool bEnters = true;
	};

	void Watch(int32 RegionKey) { M_Inside.FindOrAdd(RegionKey); }
	bool GetIsEmpty() const { return M_Inside.IsEmpty(); }
	/** The unit goes on under another key, without going anywhere. */
	void Replace(const FObjectKey& Old, const FObjectKey& New);
	/**
	 * @param Units All that are alive, and where they are. Those that are not among them any more leave their region.
	 * @return Nothing the first time: who stands there at the start has not come in.
	 */
	TArray<FCrossing> Look(const FWorldBuilderMission& Mission, const TArray<TPair<FObjectKey, FVector2D>>& Units);

private:
	// By the key of their region: who was there at the last look.
	TMap<int32, TSet<FObjectKey>> M_Inside;
	bool bM_HasLooked = false;
};
