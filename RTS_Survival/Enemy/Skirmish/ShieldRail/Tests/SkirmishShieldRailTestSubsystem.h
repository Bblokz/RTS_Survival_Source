// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseState.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Subsystems/WorldSubsystem.h"

#include "SkirmishShieldRailTestSubsystem.generated.h"

class ASkirmishEnemyController;
class USkirmishShieldRailComponent;

/**
 * @brief -SkirmishShieldRails: plays a skirmish map (-SkirmishRailMap=SK_Domruine) through the lobby setup against the
 * Director of Shield (Rails), with building points to spare. It passes when the AI
 * - builds its build order, with most of it on the rail base (-SkirmishRailLeast=<count>),
 * - buys both bays on the plate of its HQ, and sends a damaged tank and squad there (not with -ShieldRailBaysPlaceholder),
 * - has nothing standing on a platform or on track that does not belong there,
 * - has supply in every region once the track lies,
 * - loses supply in a region when the test shells its link, and repairs that by itself.
 */
UCLASS()
class USkirmishShieldRailTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
#if RTS_WITH_MAP_TESTS
	enum class EPhase : uint8
	{
		Building,
		ServeUnits,
		CutTrack,
		WaitForOutage,
		WaitForRepair
	};

	EPhase M_Phase = EPhase::Building;
	double M_FirstTick = 0.0;
	double M_NextCheck = 0.0;
	double M_PhaseStartedAt = 0.0;
	double M_LastGrowthAt = 0.0;
	int32 M_LastBuildingCount = 0;
	int32 M_CutRegionId = INDEX_NONE;
	FShieldRailSectionId M_CutSection;
	// A damaged tank and squad of the AI, and whether each was seen in its bay.
	TWeakObjectPtr<AActor> M_Patients[2];
	bool bM_WasServed[2] = {false, false};
	bool bM_AreHurt[2] = {false, false};
	bool bM_Started = false;
	bool bM_Finished = false;

	ASkirmishEnemyController* FindController() const;
	void LaunchLobbySetup();
	void StartMatch();
	void Check(double Now);
	void CheckBuilding(const ASkirmishEnemyController& Controller, const USkirmishShieldRailComponent& Rails, double Now);
	/** @return What is wrong with the finished base; empty when it is good. */
	FString FindBaseFault(const ASkirmishEnemyController& Controller, const USkirmishShieldRailComponent& Rails) const;
	void SpawnPatients(const USkirmishShieldRailComponent& Rails);
	void ServeUnits(const USkirmishShieldRailComponent& Rails, double Now);
	void CutTrack(const USkirmishShieldRailComponent& Rails);
	void EnterPhase(EPhase Phase);
	void Finish(bool bHasPassed, const FString& Reason);
#endif
};
