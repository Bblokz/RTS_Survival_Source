// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTerrainProbe.h"
#include "WarsawBloomFooting.generated.h"

/**
 * @brief Lifts the growth of one bloom over the pavements. The road meshes of the map have no collision and lie up to 14 cm over
 * the ground that the growth measures, and its cover is only 6 cm thick in places. The growth measures once, in the middle of
 * each cell of 2 m: there lies a small plate that nothing else notices. It is never drawn and ignores every channel.
 * Round the middle the growth reads no cells but one street level, on a ring at 9 m: plates on that ring lift it over the
 * highest ground of the disc, and are gone again when the nest is open.
 * @note The growth reads 12 s ahead of its front and keeps what it read, so the plates only lie from a few seconds before a bloom
 * opens until a few seconds after.
 */
UCLASS()
class UWarsawBloomFooting : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	UWarsawBloomFooting();

	// Pavement 14 cm + 4 to spare, less the 6 cm of the thinnest cover. The rim of the cover ends 32 cm under the measured height.
	static constexpr float LiftCm = 12.f;

	/** @brief Lays the plates a few per step, so that they lie there when the grain is ripe. */
	void Begin(float ReachCm, float RipeInSeconds);
	/** @brief The growth opens now: lays what is still missing up to this reach and takes all away when it has been read. */
	void Finish(float ReachCm);
	/** @brief The nest is open: its street level has been read. */
	void RemoveRing();
	/** @brief Takes every plate away at once. */
	void Clear();

	double GetLongestStepMs() const { return M_LongestStepMs; }
	double GetAverageStepMs() const { return M_NumSteps > 0 ? M_AllStepsMs / M_NumSteps : 0.0; }
	int32 GetNumSteps() const { return M_NumSteps; }
	// Steps of more than 1 ms.
	int32 GetNumSlowSteps() const { return M_NumSlowSteps; }
	int32 GetNumLaid() const { return M_NumLaid; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// Middles of cells, the nearest first.
	TArray<FVector2D> M_Cells;
	// Ground of the cells that get the street level.
	TArray<float> M_DiscHeights;
	FPurpleDeathTerrainProbe M_Probe;
	FTimerHandle M_StepTimer;
	float M_ReachCm = 0.f;
	int32 M_NextCell = 0;
	int32 M_NumOnRing = 0;
	int32 M_NumRead = 0;
	int32 M_NumLaid = 0;
	float M_FinishedAt = 0.f;
	int32 M_NumSteps = 0;
	int32 M_NumSlowSteps = 0;
	double M_AllStepsMs = 0.0;
	double M_LongestStepMs = 0.0;

	void PickCells(float ReachCm);
	void LaySome();
	void LayUpTo(int32 EndCell);
	void NoteStep(double StartedAt);
	void LayPlate(const FVector2D& Location, float Ground, float HeightCm);
	void LayRing();
	// Highest ground of the disc, without wrecks and walls, and the lift.
	float GetDiscLevel() const;
	bool GetIsKnown(const FVector2D& Cell) const;
	// Clears when the growth has read nothing new for a while.
	void WatchReading();
	int32 CountRead() const;
	void StopTimer();
};
