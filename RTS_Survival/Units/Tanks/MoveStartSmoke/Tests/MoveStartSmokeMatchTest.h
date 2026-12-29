// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "MoveStartSmokeMatchTest.generated.h"

class ACameraActor;
class ACPPController;
class ATrackedTankMaster;
class UNiagaraComponent;
class UNiagaraSystem;
class UMoveStartSmoke;
struct FMoveSmokeTake;

/** @brief Run the disposable UT_RunningGear match, or observe both ends of a LAN vehicle drive, with -RTSMoveStartSmokeTest. */
UCLASS()
class UMoveStartSmokeMatchTest : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override
	{
		return true;
	}

private:
	UPROPERTY()
	TWeakObjectPtr<ACPPController> M_Player;

	UPROPERTY()
	TWeakObjectPtr<ACameraActor> M_Camera;

	UPROPERTY()
	TArray<TWeakObjectPtr<ATrackedTankMaster>> M_Units;

	UPROPERTY()
	TArray<TWeakObjectPtr<UNiagaraComponent>> M_Leases;

	UPROPERTY()
	TArray<TObjectPtr<UNiagaraSystem>> M_Trials;

#if RTS_WITH_MAP_TESTS && WITH_DEV_AUTOMATION_TESTS
	struct FCost
	{
		double OrderMs = 0.;
		double GameMs = 0.;
		double GpuMs = 0.;
		double Draws = 0.;
		int32 Samples = 0;
	};

	FCost M_Cost;
	TSoftObjectPtr<UNiagaraSystem> M_OriginalSystem;
	TArray<FTransform> M_Homes;
	TArray<FVector> M_Contacts;
	TArray<int32> M_StartFrames;
	int32 M_Completed = 0;
	TSet<FObjectKey> M_Observed;
	TArray<const FMoveSmokeTake*> M_Plan;
	FString M_Output;
	int32 M_Take = INDEX_NONE;
	int32 M_Frame = 0;
	int32 M_Events = 0;
	int32 M_Errors = 0;
	int32 M_OriginalCVar = 0;
	double M_Boot = 0.;
	double M_OrderTime = 0.;
	bool bM_Lan = false;

	/** @brief One enemy in the open between the players' tanks and one far out in the fog, each with a move order. */
	void SpawnLanEnemies();
	void OrderLanEnemies();
	TArray<TWeakObjectPtr<ATrackedTankMaster>> M_LanEnemies;
	FTimerHandle M_LanHandle;
	bool bM_Done = false;
	bool bM_Spawned = false;
	bool bM_Visible = false;

	void Check(bool bPass, const TCHAR* What);
	void Finish();
	void Observe(const ATrackedTankMaster& Vehicle);
	bool SpawnFleet(UWorld& World);
	void WaitForGame(UWorld& World);
	void Prepare(UMoveStartSmoke& Smoke);
	void Aim(const FMoveSmokeTake& Take);
	void Issue(UMoveStartSmoke& Smoke);
	void CheckPairs(const UMoveStartSmoke& Smoke);
	void CheckLeases();
	void CheckDispatch(const UMoveStartSmoke& Smoke);
	void CheckNullQueue(int32 Accepted);
	void CheckFog(UMoveStartSmoke& Smoke);
	void CheckExclusions(UMoveStartSmoke& Smoke);
	void Step(UMoveStartSmoke& Smoke);
	void Picture();
	void SampleCost();
	void EndTake(UMoveStartSmoke& Smoke);
	const FMoveSmokeTake& Current() const;
#endif
};
