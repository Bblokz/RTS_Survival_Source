// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PantherturmTestSubsystem.generated.h"

class ABuildingExpansion;
class ACPPController;
class ACPPTurretsMaster;
class ANomadicVehicle;
class UStaticMeshComponent;
enum class ERTSResourceType : uint8;

UENUM()
enum class EPantherturmTestStage : uint8
{
	WaitingForStart,
	WaitingForTruck,
	WaitingForDeploy,
	WaitingForBxpLoaded,
	WaitingForBxpBuilt,
	WaitingForTurretDamage,
	WaitingForPackUpCheck,
	WaitingForBxpDeath,
	Finished
};

/**
 * @brief -PantherturmValidate: the Strike Division experimental units factory's Pantherturm (C1b Wallkran) through the
 * real owner flow. Deploys an SD Experimental Units Factory, checks the option (AtBuildingOrigin, a free slot), places
 * the Pantherturm by option click + placement click and pays its price, checks the construction mesh (crane pieces at
 * loop row 0) and the hidden loop mesh while it builds, then the shown loop mesh with a running clock and its VAT loop
 * materials, the Panther D turret on the casemate's ring (socket Turret), shell holes, the turret damaging an enemy tank
 * in front of the factory, the loop mesh hidden during a pack-up and back after the cancel, and the loop frozen when the
 * Pantherturm dies. Optional -PantherturmAnchorX= / -PantherturmAnchorY=. Log lines RTS_PANTHERTURM_TEST; not in
 * shipping builds.
 */
UCLASS()
class RTS_SURVIVAL_API UPantherturmTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EPantherturmTestStage M_Stage = EPantherturmTestStage::WaitingForStart;
	float M_BootSeconds = -1.f;
	float M_StageSeconds = 0.f;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	bool bM_StageActionDone = false;
	bool bM_SawConstructionState = false;
	FVector M_Anchor = FVector::ZeroVector;
	int32 M_SlotIndex = 1;
	int32 M_RadixiteBeforeClick = 0;
	int32 M_MetalBeforeClick = 0;
	float M_EnemyStartHealth = 0.f;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Factory;

	UPROPERTY()
	TWeakObjectPtr<ABuildingExpansion> M_Pantherturm;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Enemy;

	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	float GetStageElapsed() const;
	void EnterStage(EPantherturmTestStage NewStage);
	void FailAndFinish(const FString& Description, const FString& Details = FString());
	void Finish();
	ACPPController* GetPlayerController() const;
	int32 GetResource(ERTSResourceType ResourceType) const;

	void TickWaitingForStart();
	bool StartGameAndGetIsReady() const;
	bool FindAnchor(FVector& OutAnchor) const;
	void GivePlayerResources() const;
	void TickWaitingForTruck();
	void TickWaitingForDeploy();
	void StartPlacingPantherturm();
	void TickWaitingForBxpLoaded();
	void TickWaitingForBxpBuilt();
	void CheckConstructionState(const ABuildingExpansion& Pantherturm);
	void CheckBuiltPantherturm(ABuildingExpansion& Pantherturm);
	void CheckTurret(const ABuildingExpansion& Pantherturm);
	void CheckLoopMaterials(const UStaticMeshComponent& Loop);
	void CheckHoles(ABuildingExpansion& Pantherturm);
	void SpawnEnemyInFront();
	void TickWaitingForTurretDamage();
	void TickWaitingForPackUpCheck();
	void TickWaitingForBxpDeath();

	UStaticMeshComponent* GetLoopMesh(const ABuildingExpansion& Pantherturm) const;
	ACPPTurretsMaster* GetTurret() const;
	static float GetClock(const UStaticMeshComponent& Mesh);
};
