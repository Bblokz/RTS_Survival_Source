// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisYardWatch.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
class ABuildingExpansion;
class ASkirmishEnemyController;
class UWorld;

/** The place of one building in the Soviet base. Price and time are those of the planner; a test compares them. */
struct FCoopParisYardPlace
{
	EBuildingExpansionType Type = EBuildingExpansionType::BXT_Invalid;
	const TCHAR* Asset = TEXT("");
	int32 Cost = 0;
	float Seconds = 0.f;
	FVector2D Location = FVector2D::ZeroVector;
	double Yaw = 0.0;
};

/** The ground that the building of a place covers. */
struct FCoopParisYardSite
{
	FTransform Footprint = FTransform::Identity;
	FTransform Building = FTransform::Identity;
	FVector2D HalfExtent = FVector2D::ZeroVector;
	TWeakObjectPtr<const AActor> Ground;
};

/**
 * @brief Fixed places for six buildings of the Soviet base, on the host. The base lies among ruins, and the search of the
 * skirmish AI tries only a few points round its headquarters: it finds no room there for the large buildings. Each place is
 * kept free by an invisible box. When the planner finds no room for a building, this puts it on its place, for the same
 * points and the same time. A lost building is the planner's again first.
 */
class FCoopParisBaseYard
{
public:
	static TConstArrayView<FCoopParisYardPlace> GetPlaces();
	static UClass* LoadBuilding(const FCoopParisYardPlace& Place);
	/** @return Unset without ground, or for a building that the planner does not know. */
	static TOptional<FCoopParisYardSite> FindSite(const UWorld& World, const FCoopParisYardPlace& Place);
	/**
	 * @brief The checks of the planner on the ground of a place.
	 * @param Box The box that keeps the place free, which must not count.
	 * @return Null when the building can stand there, else what is wrong.
	 */
	static const TCHAR* FindProblem(const UWorld& World, const FCoopParisYardSite& Site, const AActor* Box);
	/** @return An actor whose invisible box covers the site for every planner of an enemy base, or null. */
	static AActor* KeepFree(UWorld& World, const FCoopParisYardSite& Site);

	/** @brief Call before the Soviets plan their first building. */
	void Start(ASkirmishEnemyController& Controller);
	/** @brief Call once a second. */
	void Step(ASkirmishEnemyController& Controller);
	/** @brief Nothing more is built; the boxes go. */
	void Dismiss();

private:
	struct FConstruction
	{
		TWeakObjectPtr<ABuildingExpansion> Building;
		int32 Place = INDEX_NONE;
		double StartedAt = 0.0;
	};

	FCoopParisYardSeen Look(const ASkirmishEnemyController& Controller);
	void UpdateBoxes(UWorld& World, const FCoopParisYardSeen& Seen);
	void StepConstruction(const ASkirmishEnemyController& Controller);
	/** @return Index of the first refused building whose place is free now. */
	int32 FindNext(const ASkirmishEnemyController& Controller) const;
	/** @return Whether the whole price is saved. Saves as the planner does: nothing later in the order is paid before. */
	bool Save(const ASkirmishEnemyController& Controller, int32 Place);
	void GiveBackSavings(const ASkirmishEnemyController& Controller);
	void Build(const ASkirmishEnemyController& Controller, int32 Place);

	FCoopParisYardWatch M_Watch;
	// One for every place, null while its building stands.
	TArray<TWeakObjectPtr<AActor>> M_Boxes;
	TSet<TWeakObjectPtr<const ABuildingExpansion>> M_Known;
	FConstruction M_Construction;
	int32 M_Savings = 0;
	bool bM_IsRunning = false;
};
