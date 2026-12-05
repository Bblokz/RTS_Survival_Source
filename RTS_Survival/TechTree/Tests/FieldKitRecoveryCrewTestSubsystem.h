// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "FieldKitRecoveryCrewTestSubsystem.generated.h"

class ANomadicVehicle;
class ASquadController;
class ATankMaster;
class URecoveryCrewComponent;

UENUM()
enum class EFieldKitRecoveryCrewTestPhase : uint8
{
	WaitingForStart,
	// Factories and damaged tanks are out, the Burrower kit is researched; no crew may exist yet.
	BeforeResearch,
	// The Recovery Crews kit is researched; the standing Light Forge must get its crew.
	WaitingForCrew,
	// The crew must repair the tank inside the range and leave the one outside alone; it is hammered meanwhile.
	Repairing,
	// The Medium Tank Factory, a truck when the kit was researched, deploys and must get its own crew.
	DeployingTruckFactory,
	// The Light Forge starts packing up (crew gone), the pack-up is cancelled (crew back).
	CancellingPackUp,
	// The Light Forge packs up fully (no crew), then redeploys (a new crew).
	PackingUp,
	Redeploying,
	// The Medium Tank Factory is destroyed; its crew must go with it.
	KillingFactory,
	Finished
};

/**
 * @brief Map test for the Recovery Crews field kit on RTS_ToCopySmall (-FieldKitRecoveryCrewValidate). Spawns a
 * deployed Light Steel Forge, a Medium Tank Factory truck and two damaged tanks (one inside the repair range, one
 * outside), researches the Burrower StG 44 kit and then the Recovery Crews kit through the player tech manager, and
 * checks: 3 crew soldiers that cannot die, cannot be selected, are not in the target lists and never fire; no second
 * crew on a second apply; the repair inside the range only; the range disc only while selected; a crew for the truck
 * once it deploys; crew removal on pack-up and death and a new crew on a cancelled pack-up and a redeploy.
 * Logs RTS_RECOVERYCREW_TEST; not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UFieldKitRecoveryCrewTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EFieldKitRecoveryCrewTestPhase M_Phase = EFieldKitRecoveryCrewTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	int32 M_FailedCheckCount = 0;
	int32 M_PassedCheckCount = 0;
	FVector M_Anchor = FVector::ZeroVector;
	bool bM_PhaseActionDone = false;
	bool bM_HammeredCrew = false;
	float M_NearTankStartHealth = 0.f;
	float M_FarTankStartHealth = 0.f;
	float M_NearTankHighestFraction = 0.f;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_LightForge;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_MedFactory;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_NearTank;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_FarTank;

	// The crew of the Medium Tank Factory, kept to check it goes with the factory.
	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_MedFactoryCrew;

	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	float GetPhaseElapsed() const;
	void EnterPhase(EFieldKitRecoveryCrewTestPhase NewPhase);
	void Finish();
	void StartGameAndUnpause() const;

	void TickWaitingForStart();
	void TickBeforeResearch();
	void TickWaitingForCrew();
	void TickRepairing();
	void TickDeployingTruckFactory();
	void TickCancellingPackUp();
	void TickPackingUp();
	void TickRedeploying();
	void TickKillingFactory();

	bool SpawnScene();
	ANomadicVehicle* SpawnFactory(ENomadicSubtype Subtype, const FVector& Location, bool bStartAsBuilding) const;
	ATankMaster* SpawnDamagedTank(const FVector& Location) const;
	void ResearchKit(ETechnology Technology, const TCHAR* Label);

	URecoveryCrewComponent* GetCrewComponent(const ANomadicVehicle* Factory) const;
	bool GetHasWorkingCrew(const ANomadicVehicle* Factory) const;
	void CheckCrew(const ANomadicVehicle* Factory, const FString& Label);
	void CheckSecondApplyAddsNothing();
	void CheckRangeDisc();
	void HammerCrew();
	void CheckCrewGone(const ANomadicVehicle* Factory, const FString& Label);
	int32 CountCrewSquadsInWorld() const;
	bool DeployAndForceFinish(ANomadicVehicle* Factory);
	float GetHealth(const ATankMaster* Tank) const;
	float GetHealthFraction(const ATankMaster* Tank) const;
};
