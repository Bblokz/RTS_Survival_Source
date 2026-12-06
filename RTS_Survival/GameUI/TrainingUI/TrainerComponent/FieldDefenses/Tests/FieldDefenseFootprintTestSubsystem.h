// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FieldDefenseFootprintTestSubsystem.generated.h"

class ACPPController;
class ARTSAsyncSpawner;
class AStaticPreviewMesh;
enum class EBuildingExpansionType : uint8;

/** One field defense at one yaw, checked over three ticks so new collision is in the scene before it is queried. */
struct FFieldDefenseFootprintTestCase
{
	EBuildingExpansionType BxpType;
	float Yaw = 0.f;
};

/** The three ticks of one case: plan and reserve, check the reserved tiles, measure the mesh's own collision. */
enum class EFieldDefenseFootprintCaseStep : uint8
{
	PlanAndReserve,
	CheckReservedTiles,
	MeasureMeshCollisionTiles
};

/**
 * @brief Map test -FieldDefenseFootprintValidate: plans every field defense at several yaws and logs the grid tiles of
 * its footprint (RTS_FIELD_DEFENSE_FOOTPRINT TILES) for Source/Tools/FieldDefenseFootprint to compare with the mesh;
 * checks that a planned defense reserves exactly those tiles. Run on a unit test map with -game.
 */
UCLASS()
class RTS_SURVIVAL_API UFieldDefenseFootprintTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	/**
	 * @brief The building grid tiles an actor takes up for placement, by the grid overlay's own rule: per tile the
	 * same box query, and an actor that reserves by tiles counts only through its tile blockers.
	 * @param World World to query.
	 * @param Owner Only this actor's components count.
	 * @param TileOrigin World centre of the tile that offset (0,0) stands for.
	 * @param GridStep Centre-to-centre distance of the grid tiles.
	 * @return Tile offsets from TileOrigin's tile.
	 */
	static TSet<FIntPoint> GetTilesTakenUpForPlacement(
		const UWorld& World,
		const AActor& Owner,
		const FVector& TileOrigin,
		float GridStep);

private:
	TArray<FFieldDefenseFootprintTestCase> M_Cases;
	int32 M_CaseIndex = 0;
	EFieldDefenseFootprintCaseStep M_CaseStep = EFieldDefenseFootprintCaseStep::PlanAndReserve;
	bool bM_HasStarted = false;
	bool bM_IsFinished = false;
	double M_StartSeconds = -1.0;
	float M_NextWaitLogSeconds = 0.f;
	int32 M_FailedCheckCount = 0;
	int32 M_ExitFramesLeft = 0;

	// Where every case is planned: snapped to the grid by the preview.
	FVector M_Spot = FVector::ZeroVector;

	// Tile offsets from the snapped preview location of the current case, as the green squares showed them.
	TSet<FIntPoint> M_ShownTiles;
	FVector M_SnappedLocation = FVector::ZeroVector;
	float M_GridStep = 0.f;

	UPROPERTY()
	TWeakObjectPtr<AStaticPreviewMesh> M_PlannedPreview;

	bool TryStart();
	void BuildCases();
	void TickCase();
	void PlanCaseAndReserve(const FFieldDefenseFootprintTestCase& Case);
	void CheckReservedTilesOfCase(const FFieldDefenseFootprintTestCase& Case);
	void MeasureMeshCollisionTilesOfCase(const FFieldDefenseFootprintTestCase& Case);

	/**
	 * @brief Which tiles around TileOrigin hold an overlap that Counts accepts, with the same box query the grid
	 * overlay uses per tile.
	 * @param World World to query.
	 * @param TileOrigin World centre of the tile that offset (0,0) stands for.
	 * @param GridStep Centre-to-centre distance of the grid tiles.
	 * @param Counts Whether an overlapping component takes up the tile.
	 * @return Tile offsets from TileOrigin's tile.
	 */
	static TSet<FIntPoint> GetTilesWithOverlap(
		const UWorld& World,
		const FVector& TileOrigin,
		float GridStep,
		TFunctionRef<bool(const UPrimitiveComponent*)> Counts);

	void Check(bool bPassed, const FString& Label, const FString& Details);
	void Finish();
	ACPPController* GetController() const;
	ARTSAsyncSpawner* GetAsyncSpawner() const;
	static FString TilesToString(const TSet<FIntPoint>& Tiles);
};
