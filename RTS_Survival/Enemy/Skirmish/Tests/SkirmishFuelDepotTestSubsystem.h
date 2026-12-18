// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishFuelDepotTestSubsystem.generated.h"

class ABuildingExpansion;
class ASkirmishEnemyController;
class UFuelDeliveryDepotComponent;

/**
 * @brief -SkirmishFuelDepot on RTS_ToCopySmall: a Soviet skirmish AI with building points to spare builds its fuel
 * depot (after its refinery); no crane before it stands; then a truck comes from far out (the map edge behind the
 * base), stays out of the AI's unit pools, is unloaded by the crane for training points and drives home again.
 */
UCLASS()
class USkirmishFuelDepotTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	UPROPERTY()
	TWeakObjectPtr<ASkirmishEnemyController> M_Controller;

	TWeakObjectPtr<ABuildingExpansion> M_Depot;

#if RTS_WITH_MAP_TESTS
	bool StartScenario();
	void TickWaitForDepot(double Now);
	void TickWatchDeliveries(double Now);
	// Depots of the AI player: standing ones and ones still under construction (notes a crane seen too early).
	void CountDepots(int32& OutStanding, int32& OutUnderConstruction, ABuildingExpansion*& OutStandingDepot);
	UFuelDeliveryDepotComponent* GetDepotComponent() const;
	void SampleTruck();
	// After the first delivery: the depot is destroyed and its crane must go down with it.
	void DestroyDepot(double Now);
	void TickAfterDepotDestroyed(double Now);
	void Finish(bool bPassed, const TCHAR* Reason);

	bool bM_WatchingDeliveries = false;
	double M_FirstTickTime = 0.0;
	double M_ScenarioStartTime = 0.0;
	double M_PhaseStartTime = 0.0;
	double M_NextStatusTime = 0.0;
	bool bM_Finished = false;
	FVector M_BaseAnchor = FVector::ZeroVector;

	// A crane seen while the depot was still under construction (it must wait for the building).
	bool bM_CraneBeforeStanding = false;
	bool bM_SawUnderConstruction = false;
	int32 M_MaxStandingDepots = 0;
	// The first truck: where it was first seen, and whether it carried the pool-exclusion tag.
	TWeakObjectPtr<AActor> M_FirstTruck;
	float M_FirstTruckDistance = -1.f;
	bool bM_FirstTruckExcluded = false;
	bool bM_FirstTruckWentHome = false;
	TWeakObjectPtr<AActor> M_Crane;
	double M_DepotKillTime = 0.0;
#endif
};
