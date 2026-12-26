// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GammaCannonTestSubsystem.generated.h"

class ABuildingExpansion;
class ACPPController;
class ACPPTurretsMaster;
class USkeletalMeshComponent;
class ANomadicVehicle;
enum class ERTSResourceType : uint8;

UENUM()
enum class EGammaCannonTestStage : uint8
{
	WaitingForStart,
	WaitingForTruck,
	WaitingForDeploy,
	WaitingForBxpLoaded,
	WaitingForBxpBuilt,
	IgnoringEnemiesOutsideArc,
	HittingEnemiesInsideArc,
	HoldingAtArcEdge,
	ShellingGroundInsideArc,
	Finished
};

/**
 * @brief -GammaCannonValidate: the Gamma Facility's Radixite cannon ("Little Wespe") through the real owner flow.
 * Deploys a Strike Gamma Facility turned by 90 degrees, checks the option, that the placement preview shows the fire
 * arc (60 degrees to either side of the building's front), places and pays the cannon, then checks the turret on its
 * deck, that enemies outside the arc are never targeted and that enemies just inside both edges get hit.
 * Last it is ordered to shell ground outside the arc (it must stop at the edge, loaded, and hold) and inside it.
 * Optional -GammaCannonAnchorX= / -GammaCannonAnchorY=. Log lines RTS_GAMMA_CANNON_TEST; not in shipping builds.
 */
UCLASS()
class UGammaCannonTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EGammaCannonTestStage M_Stage = EGammaCannonTestStage::WaitingForStart;
	float M_BootSeconds = -1.f;
	float M_StageSeconds = 0.f;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	bool bM_StageActionDone = false;
	FVector M_Anchor = FVector::ZeroVector;
	int32 M_SlotIndex = 1;
	int32 M_RadixiteBeforeClick = 0;
	int32 M_MetalBeforeClick = 0;
	float M_EnemyStartHealth = 0.f;
	int32 M_InsideAngleIndex = 0;
	bool bM_TargetedOutsideArc = false;
	float M_LargestMuzzleYaw = 0.f;
	int32 M_LastMagazine = 0;
	int32 M_ShotCount = 0;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Factory;

	UPROPERTY()
	TWeakObjectPtr<ABuildingExpansion> M_Cannon;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Enemy;

	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_EnemiesOutside;

	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	float GetStageElapsed() const;
	void EnterStage(EGammaCannonTestStage NewStage);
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
	void StartPlacingCannon();
	void TickWaitingForBxpLoaded();
	void TickWaitingForBxpBuilt();
	void CheckPlacementArc();
	void CheckBuiltCannon(ABuildingExpansion& Cannon);
	void CheckTurret(ABuildingExpansion& Cannon);
	AActor* SpawnEnemyAtAngle(float AngleFromFront, float Distance);
	void SpawnEnemiesOutsideArc();
	void SpawnEnemyInsideArc();
	void TickIgnoringEnemiesOutsideArc();
	void TickHittingEnemiesInsideArc();
	void OrderShellingAtAngle(float AngleFromFront, EGammaCannonTestStage NewStage);
	void SampleGun();
	void TickHoldingAtArcEdge();
	void TickShellingGroundInsideArc();
	void KeepCannonAlive() const;
	const USkeletalMeshComponent* GetGunMesh() const;
	float GetMuzzleYawFromFront() const;
	ACPPTurretsMaster* GetTurret() const;
};
