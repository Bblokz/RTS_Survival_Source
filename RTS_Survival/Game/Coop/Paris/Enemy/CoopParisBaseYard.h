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
 * @brief Fixed places for seven buildings of the Soviet base, on the host. The base lies among ruins, and the search of the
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
	 * @brief The checks on the ground of a place: free as the planner wants it, and level.
	 * @param Box The box that keeps the place free, which must not count.
	 * @return Null when the building can stand there, else what is wrong.
	 */
	static const TCHAR* FindProblem(const UWorld& World, const FCoopParisYardSite& Site, const AActor* Box);
	/**
	 * @return Whether nine points of the ground lie at the height of the middle. The planner also refuses a point on a steep triangle;
	 * small bumps in the ruins would then close a place that was looked at and is level enough.
	 */
	static bool GetIsLevel(const UWorld& World, const FCoopParisYardSite& Site);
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
	/** @brief Puts the box of a place or takes it away. */
	static void SetKeptFree(UWorld& World, const FCoopParisYardPlace& Place, bool bIsKeptFree, TWeakObjectPtr<AActor>& Box);
	void StepConstruction(const ASkirmishEnemyController& Controller);
	/**
	 * @return Index of the first refused building that can go on its place.
	 * @param bOutIsOccupied Units still have to leave it: the building saves its points and waits.
	 */
	int32 FindNext(const ASkirmishEnemyController& Controller, bool& bOutIsOccupied);
	/** @brief Sends idle units off the place. The space round it was looked at when it was chosen, so only its own ground counts. */
	FString ClearPlace(const ASkirmishEnemyController& Controller, int32 Place);
	/** @return Whether the building keeps its turn while units drive off its place. */
	bool GetMayWait(int32 Place, double Now);
	/** @return Why the building cannot go on its place at all, or empty. */
	FString FindReason(const ASkirmishEnemyController& Controller, int32 Place) const;
	/** @brief One line when the reason changes: a building that never rises has to say why. */
	void LogReason(int32 Place, const FString& Reason);
	/** @brief One line with the ground of the headquarters, as soon as it has unpacked. */
	void LogHeadquarters(const ASkirmishEnemyController& Controller);
	/** @brief Names what stands within the usual distance of a building that has just begun, such as the headquarters. */
	static void LogNeighbours(const UWorld& World, const FCoopParisYardSite& Site, const ABuildingExpansion& Building);
	/** @return Whether the whole price is saved. Saves as the planner does: nothing later in the order is paid before. */
	bool Save(const ASkirmishEnemyController& Controller, int32 Place);
	void GiveBackSavings(const ASkirmishEnemyController& Controller);
	void Build(const ASkirmishEnemyController& Controller, int32 Place);

	FCoopParisYardWatch M_Watch;
	// One for every place, null while its building stands.
	TArray<TWeakObjectPtr<AActor>> M_Boxes;
	// By place: what was logged last.
	TMap<int32, FString> M_Reasons;
	// By place: since when units stand on it.
	TMap<int32, double> M_OccupiedSince;
	TSet<TWeakObjectPtr<const ABuildingExpansion>> M_Known;
	FConstruction M_Construction;
	int32 M_Savings = 0;
	bool bM_HasLoggedHeadquarters = false;
	bool bM_IsRunning = false;
};
