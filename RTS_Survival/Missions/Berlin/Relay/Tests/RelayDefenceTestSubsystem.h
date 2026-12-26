// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "RelayDefenceTestSubsystem.generated.h"

class UMissionBase;
class USovietCounterattackMission;
class ASquadController;

/**
 * @brief -RelayDefenceValidate on Ger_Berlin: starts the transfer at the relay bunker by moving player infantry into it
 * and checks that the enemy's patrols and attackers turn to the bunker, that far infantry retreats to it, that the
 * seconds stand above it and that the defence ends with the transfer. Logs RTS_RELAY_TEST lines and quits.
 * Only built with RTS_WITH_MAP_TESTS.
 */
UCLASS()
class URelayDefenceTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual TStatId GetStatId() const override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	int32 M_Step = 0;
	int32 M_Failed = 0;
	int32 M_MostDefenders = 0;
	double M_StepSeconds = 0.;
	FString M_FirstText;
	// Every unit that was patrolling or attacking when the transfer began, with its distance to the bunker.
	TMap<TWeakObjectPtr<AActor>, double> M_Distances;
	// Enemy tanks seen on the harbour quay, with the second they appeared.
	TMap<TWeakObjectPtr<AActor>, double> M_QuayTanks;

	// The counterattack stage, once this test has ended it.
	TWeakObjectPtr<USovietCounterattackMission> M_Counterattack;
	double M_CounterattackSeconds = 0.;
	// When each stage was first seen running.
	TMap<TWeakObjectPtr<UMissionBase>, double> M_StageSeconds;
	double M_SabotageSeconds = 0.;

	void NextStep(const TCHAR* Name);
	/** @brief Ends the stages before the relay stage. @return Whether the relay stage runs. */
	bool OpenRelayStage() const;
	void MoveInfantryIn();
	void HoldPosition() const;
	void CheckDefenders();
	void CheckEnd();
	/** @brief Ends the counterattack, waits for a repeated train, then blows both rail yard targets up. */
	void WatchRailway();
	void CheckRailway();
	void WatchQuay();
	/** @brief The basin beside the quay has no way out: a tank that appears in it stays there. */
	void CheckQuay();
	/** @return Formation members that neither defend the bunker nor run away. */
	int32 CountUntouched() const;
	void Check(bool bCondition, const TCHAR* Name, const FString& Detail);
	void Finish();
};
