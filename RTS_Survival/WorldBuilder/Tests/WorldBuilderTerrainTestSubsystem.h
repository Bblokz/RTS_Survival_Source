// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "WorldBuilderTerrainTestSubsystem.generated.h"

class ACameraActor;
class ANavigationData;
class UWorldBuilderTerrain;

UENUM()
enum class EWorldBuilderTerrainTestPhase : uint8
{
	WaitingForFirstNavmesh,
	// The flat template is on screen, for the "before" pictures.
	ShootingBefore,
	WaitingForNavmesh,
	ShootingAfter,
	Exiting
};

/** A camera view that the test saves as a picture. */
struct FWorldBuilderTestView
{
	FString Name;
	FVector Eye = FVector::ZeroVector;
	FVector Target = FVector::ZeroVector;
};

/**
 * @brief Milestone 0 proof, started with -RTSWorldBuilderTerrainTest on a template map: sculpts and paints the landscape at
 * runtime and checks collision, physical materials and the navmesh of every agent against the terrain data.
 * Saves pictures to -RTSWorldBuilderShots=<folder> and logs RTS_WORLDBUILDER_TERRAIN_TEST RESULT PASS or FAIL.
 */
UCLASS()
class UWorldBuilderTerrainTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	void EnterPhase(EWorldBuilderTerrainTestPhase NewPhase);
	bool GetIsNavmeshReady() const;
	bool StartTest();
	void EditTerrain();
	void PaintLayerSpots();
	void CheckCollision();
	void CheckPhysicalMaterials();
	void CheckNavmesh();
	void CheckNavmeshOfAgent(const ANavigationData& NavigationData);
	/** @return Whether all pictures of this phase were taken. */
	bool TickPictures(const FString& Prefix);
	void SetView(const FWorldBuilderTestView& View);
	void Check(bool bCondition, const FString& Name, const FString& Details);
	void Finish();

	bool GetIsValidTerrain() const;

	UPROPERTY()
	TObjectPtr<UWorldBuilderTerrain> M_Terrain;

	UPROPERTY()
	TWeakObjectPtr<ACameraActor> M_Camera;

	EWorldBuilderTerrainTestPhase M_Phase = EWorldBuilderTerrainTestPhase::WaitingForFirstNavmesh;
	double M_PhaseStartSeconds = 0.0;
	TArray<FWorldBuilderTestView> M_Views;
	int32 M_NextView = 0;
	int32 M_FramesInView = 0;
	int32 M_FailedChecks = 0;
	int32 M_ExitFramesLeft = 0;
};
