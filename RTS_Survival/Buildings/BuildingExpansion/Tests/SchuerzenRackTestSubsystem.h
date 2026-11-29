// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SchuerzenRackTestSubsystem.generated.h"

class ABuildingExpansion;
class ACPPController;
class ANomadicVehicle;
class ATankMaster;
class USkeletalMeshComponent;
class UStaticMeshComponent;

UENUM()
enum class ESchuerzenRackTestStage : uint8
{
	WaitingForStart,
	WaitingForTruck,
	WaitingForDeploy,
	WaitingForBxpLoaded,
	WaitingForBxpBuilt,
	WaitingForSkirtedTank,
	WaitingForPackUpCheck,
	WaitingForBxpDeath,
	WaitingForPlainTank,
	Finished
};

/**
 * @brief -SchuerzenRackValidate: the Strike Division medium tank factory's Schuerzen rack (A3b Schwenkkran) through the
 * real owner flow. Deploys an SD Medium Tank Factory, checks the option (AtBuildingOrigin, 3 slots), places the rack by
 * option click + placement click, checks the construction mesh (moving pieces at loop row 0) and the hidden loop mesh
 * while it builds, then the shown loop mesh with a running clock and compiled WPO loop materials, shell holes, the bonus
 * (a Pz III M trained there gets the panel hull and two add-on zones), the loop mesh hidden during a pack-up and back
 * after the cancel, the bonus gone after the rack dies (the next Pz III M trains plain). Samples the factory crane's
 * bones while it works and logs their reach and clearance to the rack (RTS_SCHUERZEN_TEST CRANE). Optional
 * -SchuerzenAnchorX= / -SchuerzenAnchorY=. Log lines RTS_SCHUERZEN_TEST; not in shipping builds.
 */
UCLASS()
class RTS_SURVIVAL_API USchuerzenRackTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	ESchuerzenRackTestStage M_Stage = ESchuerzenRackTestStage::WaitingForStart;
	float M_BootSeconds = -1.f;
	float M_StageSeconds = 0.f;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	bool bM_StageActionDone = false;
	bool bM_SawConstructionState = false;
	FVector M_Anchor = FVector::ZeroVector;
	int32 M_SlotIndex = 1;
	int32 M_SkirtedModuleCount = INDEX_NONE;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Factory;

	UPROPERTY()
	TWeakObjectPtr<ABuildingExpansion> M_Rack;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_SkirtedTank;

	// Tanks that existed before a training click; the trained one is the new Pz III M.
	TSet<TWeakObjectPtr<ATankMaster>> M_KnownTanks;
	float M_SettleStart = 0.f;

	// Crane sampling while the factory trains.
	int32 M_CraneSamples = 0;
	int32 M_CraneMontageSamples = 0;
	float M_CraneMaxReach = 0.f;
	// The crane's animations key a root bone scale 10x below its reference pose: the bones as posed (reading 1) and
	// scaled back up to mesh size about the root (reading 2, the size the concept round assumed).
	float M_CraneRootScaleNow = 0.f;
	float M_CraneRootScaleRef = 0.f;
	float M_CraneMaxBoundsExtent = 0.f;
	float M_CraneFullMaxReach = 0.f;
	float M_CraneFullMinZ = TNumericLimits<float>::Max();
	float M_CraneFullMaxZ = TNumericLimits<float>::Lowest();
	float M_CraneFullMinClearanceBracket = -1.f;
	float M_CraneFullMinDavitEnvelopeGap = TNumericLimits<float>::Max();
	FString M_CraneFullClosestBone;
	// The crane's skinned vertices (editor import data, each rigid on its heaviest bone) posed like the montage poses
	// the bones: the real clearance between the crane geometry and the rack (bones sit far from the arm geometry).
	bool bM_CraneVertsCached = false;
	TArray<FVector3f> M_CraneVerts;
	TArray<int32> M_CraneVertBones;
	TArray<FTransform> M_CraneRefInverse;
	int32 M_CraneVertSamples = 0;
	float M_CraneVertMaxReach = 0.f;
	float M_CraneVertMinZ = TNumericLimits<float>::Max();
	float M_CraneVertMaxZ = TNumericLimits<float>::Lowest();
	// Smallest sphere radius (cm) around a crane vertex that overlapped the rack's collision, or -1 when none did.
	float M_CraneVertRackBracket = -1.f;
	float M_CraneVertEnvelopeGap = TNumericLimits<float>::Max();
	FString M_CraneVertTouch;
	// Crane vertices that came near the rack (inside its bounds + 2.5 m), factory space, on a 5 cm grid; written to
	// Saved/SchuerzenRack/crane_points.txt for the swept-davit clearance (Model/sk_crane_clearance.py).
	TSet<FIntVector> M_CraneNearCells;
	float M_CraneMinZ = TNumericLimits<float>::Max();
	float M_CraneMaxZ = TNumericLimits<float>::Lowest();
	// Smallest sphere radius (cm) of the ladder that touched the rack along a bone segment, or -1 when none did.
	float M_CraneMinClearanceBracket = -1.f;
	float M_CraneMinDavitEnvelopeGap = TNumericLimits<float>::Max();
	FString M_CraneClosestBone;

	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	float GetStageElapsed() const;
	void EnterStage(ESchuerzenRackTestStage NewStage);
	void FailAndFinish(const FString& Description, const FString& Details = FString());
	void Finish();
	ACPPController* GetPlayerController() const;

	void TickWaitingForStart();
	bool StartGameAndGetIsReady() const;
	bool FindAnchor(FVector& OutAnchor) const;
	void GivePlayerResources() const;
	void TickWaitingForTruck();
	void TickWaitingForDeploy();
	void StartPlacingRack();
	void TickWaitingForBxpLoaded();
	void TickWaitingForBxpBuilt();
	void CheckConstructionState(const ABuildingExpansion& Rack);
	void CheckBuiltRack(ABuildingExpansion& Rack);
	void CheckLoopMaterials(const UStaticMeshComponent& Loop);
	void CheckHoles(ABuildingExpansion& Rack);
	bool ClickTrainPzIIIM();
	ATankMaster* FindNewTrainedPzIIIM();
	void TickWaitingForSkirtedTank();
	void TickWaitingForPackUpCheck();
	void TickWaitingForBxpDeath();
	void TickWaitingForPlainTank();

	UStaticMeshComponent* GetLoopMesh(const ABuildingExpansion& Rack) const;
	static float GetClock(const UStaticMeshComponent& Mesh);
	USkeletalMeshComponent* FindFactoryCrane() const;
	void SampleCrane();
	void CacheCraneVertices(const USkeletalMeshComponent& Crane);
	void SampleCraneVertices(const USkeletalMeshComponent& Crane, UStaticMeshComponent* RackMesh, bool bMontage);
	// Sweeps sphere radii along a bone segment against the rack; lowers InOutBracket to the smallest radius that touches.
	void SweepCraneSegment(UStaticMeshComponent& RackMesh, const FVector& From, const FVector& To, float& InOutBracket,
	                       const FString& Label, bool bMontage) const;
	void LogCrane();
};
