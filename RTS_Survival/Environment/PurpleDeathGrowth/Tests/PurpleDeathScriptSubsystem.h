// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PurpleDeathScriptSubsystem.generated.h"

class ACameraActor;

/**
 * @brief Plays a text file of timed growth commands in a game run and measures and photographs the result. Started
 * with -PurpleDeathScript=<file>; Source/Tools/PurpleDeathGrowth/run_script.sh does that. One command per line, the
 * first word is its second: warn, nest, artery, heart, vulnerable, kill, hit, shell, danger, spine, unit, hold, mend, look, falls, move, attack, cut, view, shot, hide, measure,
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

	/**
	 * @brief A unit that shoots the nearest root spine, and the nest when no root stands. With a place to rest it
	 * leaves the cover before it is swallowed and comes back, the way a player changes his tanks.
	 */
	struct FRootCutter
	{
		FString Tag;
		FName Body;
		FVector RestPlace = FVector::ZeroVector;
		bool bRests = false;
		float LeaveShare = 1.f;
		float RestUntil = 0.f;
		TWeakObjectPtr<AActor> Target;
		bool bShootsRoot = false;
	};

	TArray<FCommand> M_Commands;
	TArray<FRootCutter> M_Cutters;
	TArray<FTrackedUnit> M_Units;
	// Tags of units that must not shoot, * for all.
	TSet<FString> M_Holding;
	TSet<TWeakObjectPtr<AActor>> M_Silenced;
	/** A soldier that died, until it is known which way his body went. */
	struct FFall
	{
		FVector From = FVector::ZeroVector;
		float Time = 0.f;
	};

	bool bM_WatchesFalls = false;
	TMap<TWeakObjectPtr<AActor>, FFall> M_Falls;
	// Units and nests whose end was logged.
	TSet<FString> M_Ended;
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
	void OrderAttack(const FString& Tag, FName Body) const;
	void OrderAttackOn(const FString& Tag, AActor* Target) const;
	void TickCutters();
	/** @brief A squad gets its soldiers and their rifles later than itself, so this looks again every frame. */
	void TickHolding();
	/** @return Whether the unit is on its way out or rests, so it does not shoot now. */
	bool TickRest(FRootCutter& Cutter, AActor& Unit) const;
	void OrderMove(const FString& Tag, const FVector& Place) const;
	/** @brief Heals a unit, or every man of a squad, so that it outlives more blows than it would. */
	void Mend(const FString& Tag) const;
	/** @brief Logs of each soldier of a player near a place whether he stands or lies. Works on both PCs of a match. */
	void LookAtSoldiers(int32 Player, const FVector& Place, float Radius) const;
	void TickFalls();
	void LogEnds();
	void SelectUnit(const FString& Tag) const;
	void SetCoverParameter(FName Parameter, float Value) const;
	void ProbeGround(const FVector& From, const FVector& To) const;
	void HideGrowth(bool bHide) const;
	void Report(const FString& Name) const;
	void RecordFrame();
	void LogMeasurement();
};
