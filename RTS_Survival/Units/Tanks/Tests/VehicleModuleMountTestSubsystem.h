// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "VehicleModuleMountTestSubsystem.generated.h"

class ACPPController;
class ATankMaster;
class UArmorCalculation;
enum class EArmorPlate : uint8;
enum class EVehicleModuleMount : uint8;

enum class EVehicleModuleMountTestStep : uint8
{
	WaitingForGameStart,
	WaitingForModules,
	WaitingForBehaviours,
	Done
};

/**
 * @brief Map test for transmission and fuel tank modules on the real tank Blueprints, started with
 * -VehicleModuleMountValidate (spot: -VehicleModuleMountAt=X,Y). Spawns one tank per layout group, checks the installed
 * mounts against the subtype layout table, fires penetrating plate hits from facing and non-facing sides, destroys
 * each transmission and fuel tank and checks the transmission behaviour and fuel fires. Logs RTS_MODULEMOUNT lines and
 * quits.
 */
UCLASS()
class RTS_SURVIVAL_API UVehicleModuleMountTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	// The game boots paused behind the start widget; the test has to tick to start it.
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	bool bM_IsActive = false;
	bool bM_IsFinished = false;
	bool bM_IsSuppressingErrorDialogs = false;
	EVehicleModuleMountTestStep M_Step = EVehicleModuleMountTestStep::WaitingForGameStart;
	double M_StartRealSeconds = 0.0;
	float M_StepStartGameSeconds = 0.f;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	FVector M_Centre = FVector::ZeroVector;

	TWeakObjectPtr<ACPPController> M_PlayerController;
	// Row that takes the plate-routing volleys.
	TArray<TWeakObjectPtr<ATankMaster>> M_Tanks;
	// Untouched row whose transmission and fuel tanks are destroyed outright.
	TArray<TWeakObjectPtr<ATankMaster>> M_DestroyTanks;
	// Tanks that were not burning before their fuel tank was destroyed; a fire on them afterwards is a fuel fire.
	TArray<TWeakObjectPtr<ATankMaster>> M_FuelFireCandidates;

	float GetGameSeconds() const;
	float GetSecondsInStep() const;
	void EnterStep(EVehicleModuleMountTestStep NewStep);
	void Check(bool bCondition, const FString& Description, const FString& Details);
	void Finish(const TCHAR* Reason);

	void TickWaitingForGameStart(double RealSeconds);
	void SpawnTankRow(UWorld& World, float RowOffsetX, TArray<TWeakObjectPtr<ATankMaster>>& OutRow);
	static bool GetAreRowModulesFinalized(const TArray<TWeakObjectPtr<ATankMaster>>& Row);
	UArmorCalculation* GetReadyArmor(const TWeakObjectPtr<ATankMaster>& WeakTank);
	void TickWaitingForModules();
	void TickWaitingForBehaviours();

	void CheckTankMounts(ATankMaster& Tank, UArmorCalculation& Armor);
	void CheckTankPlateRouting(const ATankMaster& Tank, UArmorCalculation& Armor);
	void DestroyMountedModules(ATankMaster& Tank, UArmorCalculation& Armor);

	static bool GetIsModuleHit(const UArmorCalculation& Armor, int32 ModuleId);
	static void HitPlates(UArmorCalculation& Armor, const TArray<EArmorPlate>& Plates, int32 ImpactsPerPlate);
	static TArray<EArmorPlate> GetFacingPlates(EVehicleModuleMount Mount);
	static TArray<EArmorPlate> GetNonFacingPlates(EVehicleModuleMount Mount);
	static bool GetIsBurning(const ATankMaster& Tank);
	static bool GetHasTransmissionBehaviour(const ATankMaster& Tank);
	static FString GetTankLabel(const ATankMaster& Tank);
};
