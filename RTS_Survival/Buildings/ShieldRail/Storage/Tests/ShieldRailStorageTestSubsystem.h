// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Subsystems/WorldSubsystem.h"

#include "ShieldRailStorageTestSubsystem.generated.h"

class ANomadicVehicle;
class AShieldRailStorageStation;
class UHarvester;
class UResourceDropOff;

/**
 * @brief -ShieldRailStorageValidate: unfolds the HQ of a player's rail base on a small map, lets three Soviet harvesters bring
 * radixite and metal, and checks that the cranes store exactly that and that the piles follow.
 * Log: RTS_SHIELD_RAIL_STORAGE RESULT PASS or FAIL.
 */
UCLASS()
class UShieldRailStorageTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
#if RTS_WITH_MAP_TESTS
	enum class EStep : uint8
	{
		Start,
		WaitForStation,
		SettleHarvesters,
		Unload,
		Done
	};

	struct FLoad
	{
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<UHarvester> Harvester;
		ERTSResourceType Resource = ERTSResourceType::Resource_None;
		int32 Amount = 0;
		bool bHasDocked = false;
	};

	EStep M_Step = EStep::Start;
	double M_StepStart = -1.0;
	int32 M_FaultCount = 0;
	TWeakObjectPtr<ANomadicVehicle> M_Headquarters;
	TWeakObjectPtr<AShieldRailStorageStation> M_Station;
	TArray<FLoad> M_Loads;

	double GetStepSeconds() const;
	void EnterStep(EStep Step);
	void Check(bool bIsRight, const FString& What);
	void StartGame() const;
	void SpawnHeadquarters();
	void FindStation();
	void SpawnHarvesters();
	void OrderHarvesters();
	void WatchHarvesters();
	void CheckStorage();
	void Finish();
	UResourceDropOff* GetDropOff() const;
#endif
};
