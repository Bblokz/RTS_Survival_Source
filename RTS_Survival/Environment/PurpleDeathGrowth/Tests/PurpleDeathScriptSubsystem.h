// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PurpleDeathScriptSubsystem.generated.h"

class ACameraActor;

/**
 * @brief Plays a text file of timed growth commands in a game run and measures and photographs the result. Started
 * with -PurpleDeathScript=<file>; Source/Tools/PurpleDeathGrowth/run_script.sh does that. One command per line, the
 * first word is its second: warn, nest, artery, heart, vulnerable, kill, hit, shell, unit, move, view, shot, hide, measure,
 * report, quit. Not in a shipping build.
 */
UCLASS()
class UPurpleDeathScriptSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

private:
	struct FCommand
	{
		float Time = 0.f;
		TArray<FString> Words;
	};

	struct FTrackedUnit
	{
		FString Tag;
		TWeakObjectPtr<AActor> Actor;
	};

	TArray<FCommand> M_Commands;
	TArray<FTrackedUnit> M_Units;
	TWeakObjectPtr<ACameraActor> M_Camera;
	FString M_OutputDirectory;
	int32 M_NextCommand = 0;
	float M_ScriptTime = 0.f;
	double M_StartSeconds = 0.0;
	bool bM_IsRunning = false;

	FString M_MeasureName;
	int32 M_MeasureFramesLeft = 0;
	TArray<float> M_GpuMs;
	TArray<float> M_CpuMs;

	bool GetIsReady();
	void HoldView() const;
	void Run(const FCommand& Command);
	bool RunGrowthCommand(const FCommand& Command);
	void RunToolCommand(const FCommand& Command);
	void SpawnUnit(const FCommand& Command);
	void SetView(const FCommand& Command);
	void SelectUnit(const FString& Tag) const;
	void SetCoverParameter(FName Parameter, float Value) const;
	void ProbeGround(const FVector& From, const FVector& To) const;
	void HideGrowth(bool bHide) const;
	void Report(const FString& Name) const;
	void RecordFrame();
	void LogMeasurement();
};
