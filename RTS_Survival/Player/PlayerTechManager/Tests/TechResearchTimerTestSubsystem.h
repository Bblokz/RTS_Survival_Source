// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TechResearchTimerTestSubsystem.generated.h"

enum class ETechnology : uint8;
enum class ERTSResourceType : uint8;
class ACPPController;
class UPlayerResourceManager;
class UPlayerTechManager;

UENUM()
enum class ETechResearchTimerTestStage : uint8
{
	WaitingForStart,
	FirstResearchRunning,
	PausedResearchHeld,
	PausedResearchRunning,
	ExitPending,
	Finished
};

/**
 * @brief Headless check of the research timer that UPlayerTechManager owns: launch a map with
 * -TechResearchTimerValidate (-game). It pays for and researches two technologies without the tech tree widget and
 * checks payment, refusals, progress steps, the completion moment and that a paused game holds the research.
 * Logs RTS_TECH_RESEARCH_TEST CHECK PASS/FAIL lines and one RESULT line, then quits.
 */
UCLASS()
class UTechResearchTimerTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	void EnterStage(const ETechResearchTimerTestStage NewStage);
	void Finish();
	bool StartGameAndGetIsReady() const;

	void TickWaitingForStart();
	void TickFirstResearchRunning();
	void TickPausedResearchHeld();
	void TickPausedResearchRunning();

	/** @return The next technology after StartAfter that is neither researched nor in research; Tech_NONE if none. */
	ETechnology FindUnresearchedTechnology(const UPlayerTechManager& TechManager, ETechnology StartAfter) const;

	void OnResearchProgress(ETechnology Technology, float ElapsedResearchTime, float ResearchTime);
	void OnResearchCompleted(ETechnology Technology);

	UPROPERTY()
	TObjectPtr<UPlayerTechManager> M_TechManager = nullptr;

	UPROPERTY()
	TObjectPtr<UPlayerResourceManager> M_ResourceManager = nullptr;

	ETechResearchTimerTestStage M_Stage = ETechResearchTimerTestStage::WaitingForStart;
	ETechnology M_FirstTechnology;
	ETechnology M_SecondTechnology;
	// The resource the test pays with; chosen at start from what the player can hold on this map.
	ERTSResourceType M_PayResource;

	// Game time (stops while paused) and real time at which the current stage started.
	float M_StageStartGameSeconds = 0.f;
	double M_StageStartRealSeconds = 0.0;

	int32 M_ProgressEventsOfCurrent = 0;
	int32 M_CompletedEventsOfCurrent = 0;
	float M_CompletedAtGameSeconds = -1.f;
	float M_LastElapsedReported = 0.f;
	float M_ElapsedWhenPaused = 0.f;
	bool bM_HasDelegates = false;

	int32 M_PassedChecks = 0;
	int32 M_FailedChecks = 0;
	int32 M_ExitFramesLeft = 0;
};
