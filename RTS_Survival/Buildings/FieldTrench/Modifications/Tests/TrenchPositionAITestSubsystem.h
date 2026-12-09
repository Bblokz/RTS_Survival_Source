// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"

#include "TrenchPositionAITestSubsystem.generated.h"

class AEnemyController;
class ARTSFieldTrench;
class ARTSTrenchModification;
class ASquadController;
class UEnemyBaseTrenchComponent;

UENUM()
enum class ETrenchPositionAITestStep : uint8
{
	WaitingForStart,
	Digging,
	WaitingForCrews,
	Done
};

/** One AI of the test: its controller, the trench it dug and what it must set onto it. */
struct FTrenchPositionAITestCase
{
	FString Label;
	TWeakObjectPtr<AEnemyController> Controller;
	TWeakObjectPtr<ARTSFieldTrench> Trench;
	// A squad of the AI spawned beside the trench once the positions stand; it must man a gun.
	TWeakObjectPtr<ASquadController> Squad;
	const TCHAR* SquadClassPath = nullptr;
	EFieldTrenchKit ExpectedKit = EFieldTrenchKit::Soviet;
	// A skirmish AI pays building points; the campaign's enemy sets its positions for free.
	bool bPaysBuildingPoints = false;
	bool bCrewChecked = false;
};

/**
 * @brief Map test of the AIs setting trench positions, started with -TrenchPositionAIValidate on RTS_ToCopySmall
 * with -NullRHI. Three AIs each dig a trench through their base trench component: the map's own enemy controller (the
 * campaign's Soviets), a Soviet skirmish AI and a Strike Division skirmish AI. The test checks for each: without
 * building points a skirmish AI sets nothing; with them it sets a position of its own kit (a DShK for the Soviets, a
 * German position for the Strike Division) onto its own trench, owned by itself, and pays that position's building
 * points; it never sets more than its cap per trench and keeps its positions apart; the human's radixite is never
 * touched; and a squad of that AI beside the trench mans a gun.
 * Logs RTS_TRENCH_POSITION_AI_TEST; the last line holds RESULT PASS or FAIL. Not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UTrenchPositionAITestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	ETrenchPositionAITestStep M_Step = ETrenchPositionAITestStep::WaitingForStart;
	float M_StepStartSeconds = -1.0f;
	float M_TestStartSeconds = -1.0f;
	int32 M_FailedCheckCount = 0;
	bool bM_IsFinished = false;
	int32 M_ExitFramesLeft = 0;
	int32 M_HumanRadixiteAtStart = 0;

	TArray<FTrenchPositionAITestCase> M_Cases;
	// Trench sites already taken by a case, so the next one digs somewhere else.
	TArray<FVector> M_UsedSites;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	void EnterStep(const ETrenchPositionAITestStep NewStep);
	float GetStepSeconds() const;
	void Finish();

	void TickWaitingForStart();
	void TickDigging();
	void TickWaitingForCrews();

	/** @return False when a controller could not be found or spawned. */
	bool SetUpCases();
	AEnemyController* FindCampaignController() const;
	AEnemyController* SpawnSkirmishController(const int32 Player, const bool bStrikeDivision, const FVector& Location) const;
	/** @brief Has the case's AI dig a straight trench on free ground near the test's base. */
	void DigTrenchFor(FTrenchPositionAITestCase& Case);
	/** @brief Has the AI set its positions and checks kit, owner, payment, caps and spacing. */
	void CheckPositionsOf(FTrenchPositionAITestCase& Case);
	/** @brief A skirmish AI without building points sets nothing. */
	void CheckSetsNothingWithoutPoints(const FTrenchPositionAITestCase& Case, UEnemyBaseTrenchComponent& Trenches);
	void CheckFirstPosition(const FTrenchPositionAITestCase& Case, const ARTSTrenchModification* Position,
	                        const int32 PointsSpent);
	void SpawnSquadBesideTrench(FTrenchPositionAITestCase& Case) const;
	/** @return The case's position a soldier of its AI works; null when none is manned. */
	const ARTSTrenchModification* FindMannedPosition(const FTrenchPositionAITestCase& Case) const;
};
