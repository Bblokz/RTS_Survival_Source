// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

namespace PurpleDeath
{
	constexpr float CellCm = 200.f;
	// Far beyond any match; also "this cell was never left".
	constexpr float Never = 1.0e9f;
	constexpr uint8 NoSource = MAX_uint8;
	constexpr int32 MaxSources = 32;
	// The wave is known this far ahead, so the shader can draw the lip before a cell counts as covered.
	constexpr float LookaheadSeconds = 12.f;
	// A freshly covered cell takes this long to reach its full thickness and its full damage.
	constexpr float GrowInSeconds = 2.5f;
	// Covered from the first moment and never cut: the nest itself stands here.
	constexpr float CollarCm = 550.f;
	// Inside this distance of a source the ground is the street level around it, not the bottom of the shaft.
	constexpr float StreetLevelRadiusCm = 700.f;
}

struct FPurpleDeathTerrainSample
{
	bool bIsOpen = true;
	float Height = 0.f;
};

/** @brief Where the growth asks for the ground; the tests answer without a world. */
class IPurpleDeathTerrain
{
public:
	virtual ~IPurpleDeathTerrain() = default;
	/** @param From Covered ground the growth comes from. @param Location The next cell. */
	virtual FPurpleDeathTerrainSample Sample(const FVector& From, const FVector2D& Location) = 0;
};

struct FPurpleDeathSource
{
	FVector Location = FVector::ZeroVector;
	float ReachCm = 0.f;
	float SpeedCmPerSecond = 50.f;
	float OpenTime = 0.f;
	bool bIsAlive = false;
};

/** @brief How the cover of a dead source dries out: a wave that starts late and runs outward. */
struct FPurpleDeathWither
{
	float StartSeconds = 2.f;
	float CmPerSecond = 250.f;
};

struct FPurpleDeathCut
{
	FVector2D Location = FVector2D::ZeroVector;
	float RadiusCm = 0.f;
	float HoldSeconds = 0.f;
};

struct FPurpleDeathCell
{
	// Covered while Arrival <= time, and either time < Leave or Leave < Arrival (an older hole that closed again).
	float Arrival = PurpleDeath::Never;
	float Leave = PurpleDeath::Never;
	float EarliestRegrow = 0.f;
	float Height = 0.f;
	uint8 Source = PurpleDeath::NoSource;
	// Direction the growth came from, 256 steps to the turn: vessels run along it.
	uint8 Direction = 0;
	uint8 Terrain = 0;
	uint8 bIsWithering = 0;
};

/**
 * @brief The growth as arrival times on a 2 m grid: a wave from every living source that never passes its reach.
 * Host and guest run the same operations at the same growth times and get the same field. Holds no engine objects.
 */
class RTS_SURVIVAL_API FPurpleDeathField
{
public:
	static constexpr uint8 TerrainUnknown = 0;
	static constexpr uint8 TerrainOpen = 1;
	// 2 and up: refused that many times less one, from different heights.
	static constexpr uint8 TerrainRefused = 2;
	static constexpr uint8 TerrainBlocked = 4;

	void SetTerrain(IPurpleDeathTerrain* Terrain) { M_Terrain = Terrain; }
	void Reset();

	/**
	 * @brief Starts a source; its collar is covered at once and the first metres go faster, so the burst shows.
	 * @param Time Growth time of the opening.
	 * @param Location Centre at street level.
	 * @param ReachCm Reach now.
	 * @param ReachCapCm Reach after every surge; the grid is made large enough for it.
	 * @param SpeedCmPerSecond Front speed over open flat ground.
	 * @return Source index, INDEX_NONE when there are too many.
	 */
	int32 OpenSource(float Time, const FVector& Location, float ReachCm, float ReachCapCm, float SpeedCmPerSecond);
	void SetReach(float Time, int32 Source, float ReachCm);
	// Cells another living source reaches change owner, the others wither outward from the dead source.
	void KillSource(float Time, int32 Source, const FPurpleDeathWither& Wither);
	void Cut(float Time, TConstArrayView<FPurpleDeathCut> Cuts);
	// Feet of standing spines: no hole takes the ground from under them. Not in the saved state; it follows from the spines.
	void SetAnchors(TArray<FVector2D>&& Anchors) { M_Anchors = MoveTemp(Anchors); }
	/** @brief Looks at the ground here again: what stood on it is gone, so the wave can go on through it. */
	void Reopen(float Time, const FVector2D& Location, float RadiusCm);

	/**
	 * @brief Brings the wave to Time plus the lookahead.
	 * @param Time Growth time.
	 * @param MaxSamples Most ground traces now; the rest waits for the next call.
	 * @return True when it got all the way.
	 */
	bool Advance(float Time, int32 MaxSamples = MAX_int32);

	bool GetIsCovered(const FVector2D& Location, float Time) const;
	// 0 to 1, soft at the front: how thick the growth is under a unit.
	float GetThickness(const FVector2D& Location, float Time) const;
	// Ground that cannot be covered (buildings) does not count.
	float GetCoveredFraction(const FVector2D& Centre, float RadiusCm, float Time) const;
	// 0 when covered, Never when no living source gets there; an estimate beyond the lookahead.
	float GetSecondsUntilCovered(const FVector2D& Location, float Time) const;

	bool GetIsEmpty() const { return M_Cells.IsEmpty(); }
	int32 GetNumCells() const { return M_Cells.Num(); }
	FIntPoint GetSize() const { return M_Size; }
	FIntPoint GetMinCell() const { return M_MinCell; }
	FVector2D GetCellCentre(int32 Index) const;
	const FPurpleDeathCell& GetCell(const int32 Index) const { return M_Cells[Index]; }
	int32 FindCell(const FVector2D& Location) const;
	int32 GetNumSources() const { return M_Sources.Num(); }
	const FPurpleDeathSource& GetSource(const int32 Source) const { return M_Sources[Source]; }
	static bool GetIsCellCovered(const FPurpleDeathCell& Cell, float Time);
	static float GetCellThickness(const FPurpleDeathCell& Cell, float Time);
	// Covered cells beside uncovered ground.
	void CollectFrontCells(int32 Source, float Time, TArray<int32>& OutCells) const;
	int32 CountCovered(float Time) const;
	// Goes up with every change a picture of the field has to follow.
	uint32 GetRevision() const { return M_Revision; }
	int32 GetNumSamplesTaken() const { return M_NumSamplesTaken; }

	bool Serialize(FArchive& Ar);

private:
	struct FWaveNode
	{
		float Time = 0.f;
		int32 Cell = INDEX_NONE;
		bool operator<(const FWaveNode& Other) const
		{
			return Time < Other.Time || (Time == Other.Time && Cell < Other.Cell);
		}
	};

	void EnsureBounds(const FVector& Location, float ReachCm);
	void SeedCollar(int32 Source);
	bool AdvanceWave(float Horizon, int32& InOutSamples);
	bool RelaxNeighbours(const FWaveNode& Node, int32& InOutSamples);
	// The source that may take Target from ground of FromSource, INDEX_NONE when none reaches it.
	int32 FindSpreadingSource(int32 FromSource, int32 Target) const;
	void TryEnter(const FWaveNode& Node, int32 Target, const FIntPoint& Step, int32 Owner);
	float GetStepCost(int32 From, int32 Target, const FIntPoint& Step, const FPurpleDeathSource& Source) const;
	bool GetCanEnter(int32 From, int32 Target, int32& InOutSamples);
	void SampleTerrain(int32 From, int32 Target);
	// Forgets everything after Time and starts the wave again from the edge of what is covered then.
	void RestartWave(float Time);
	void QueueFrontier(float Time);
	// The same after a hole, but it only touches the planned cells that the hole can delay.
	void RestartWaveAt(float Time, TConstArrayView<FPurpleDeathCut> Cuts, TArray<int32>& Changed);
	bool GetCanCutsDelay(int32 Index, TConstArrayView<FPurpleDeathCut> Cuts) const;
	void SeedYoungCollars(float Time);
	void ForgetReachedPlans(float Time);
	bool CutCell(int32 Index, const FPurpleDeathCut& Hole, float Time);
	void FlushWithered(float Time);
	void WitherCell(int32 Index, const FPurpleDeathSource& Dead, const FPurpleDeathWither& Wither, float Time);
	int32 FindOtherSource(int32 Index, int32 Excluded) const;
	bool GetIsInReach(const FPurpleDeathSource& Source, int32 Index) const;
	bool GetIsInAnyCollar(int32 Index) const;
	bool GetIsAnchored(int32 Index) const;
	bool GetHasOpenNeighbour(int32 Index, float Time) const;
	bool GetIsCornerShut(int32 FromCell, const FIntPoint& Step) const;
	bool SerializeHeader(FArchive& Ar);
	void SerializeCells(FArchive& Ar);
	bool GetIsInGrid(const FIntPoint& Local) const;
	FIntPoint ToLocal(int32 Index) const { return FIntPoint(Index % M_Size.X, Index / M_Size.X); }
	int32 ToIndex(const FIntPoint& Local) const { return Local.Y * M_Size.X + Local.X; }
	// Same value for a place whatever the size of the grid, -1 to 1: per cell, or smooth over several cells.
	float CellNoise(int32 Index, uint32 Salt) const;
	float SmoothNoise(int32 Index, float CellsPerStep, uint32 Salt) const;

	IPurpleDeathTerrain* M_Terrain = nullptr;
	TArray<FPurpleDeathCell> M_Cells;
	TArray<FPurpleDeathSource> M_Sources;
	TArray<FVector2D> M_Anchors;
	TArray<FWaveNode> M_Wave;
	// Every cell that gets covered later than now is in here; reached ones are dropped now and then.
	TArray<int32> M_Planned;
	int32 M_ForgetPlansAt = 0;
	FIntPoint M_Size = FIntPoint::ZeroValue;
	FIntPoint M_MinCell = FIntPoint::ZeroValue;
	// No new arrival may lie before this: the last time the rules changed.
	float M_LastChangeTime = 0.f;
	float M_FlushTime = PurpleDeath::Never;
	uint32 M_Revision = 0;
	int32 M_NumSamplesTaken = 0;
};
