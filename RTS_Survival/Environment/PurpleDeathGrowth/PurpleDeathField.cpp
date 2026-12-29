// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathField.h"

namespace PurpleDeathField
{
	// The grid grows in whole tiles of the ground mesh.
	constexpr int32 TileCells = 8;
	constexpr int32 MaxCellsPerSide = 512;
	constexpr float CollarSpeedCmPerSecond = 500.f;
	// The burst: this much faster near the source.
	constexpr float RushRadiusCm = 1200.f;
	constexpr float RushSpeedMlt = 3.f;
	constexpr float SecondRushRadiusCm = 2200.f;
	constexpr float SecondRushSpeedMlt = 2.f;
	// The front never stands as a circle: the reach is up to this share shorter, the speed this share off.
	constexpr float ReachRaggedness = 0.16f;
	constexpr float SpeedRaggedness = 0.45f;
	constexpr float ReachNoiseCells = 5.f;
	constexpr float SpeedNoiseCells = 3.f;
	// The wave finds the quick cells, so it runs ahead of the mean speed; this brings it back to the asked speed.
	constexpr float WavePathCost = 1.06f;
	constexpr float HoldRaggedness = 0.15f;
	constexpr float WitherRaggedSeconds = 3.f;
	constexpr float FlushDelaySeconds = 1.f;
	// Rising or falling ground takes this much longer per centimetre of height.
	constexpr float SlopeCostPerCm = 0.012f;
	constexpr float DirectionInertia = 1.4f;
	constexpr uint32 SaltReach = 11;
	constexpr uint32 SaltSpeed = 23;
	constexpr uint32 SaltJitter = 37;
	constexpr uint32 SaltHold = 41;
	constexpr uint32 SaltWither = 59;
	constexpr int32 SerializeMagic = 0x50444632;
	constexpr int32 FewPlans = 2048;
	constexpr float SerializeTimeSteps = 100.f;

	const FIntPoint Steps[8] = {
		{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}
	};

	float HashToUnit(const int32 X, const int32 Y, const uint32 Salt)
	{
		uint32 Hash = uint32(X) * 73856093u ^ uint32(Y) * 19349663u ^ Salt * 83492791u;
		Hash ^= Hash >> 13;
		Hash *= 1274126177u;
		Hash ^= Hash >> 16;
		return float(Hash & 0xFFFFu) / 32767.5f - 1.f;
	}

	uint8 PackDirection(const FVector2D& Direction)
	{
		return uint8(FMath::RoundToInt(FMath::Atan2(Direction.Y, Direction.X) / UE_TWO_PI * 256.0) & 0xFF);
	}

	FVector2D UnpackDirection(const uint8 Packed)
	{
		const double Angle = Packed / 256.0 * UE_TWO_PI;
		return FVector2D(FMath::Cos(Angle), FMath::Sin(Angle));
	}

	FIntPoint ToCell(const FVector2D& Location)
	{
		return FIntPoint(FMath::FloorToInt(Location.X / PurpleDeath::CellCm),
		                 FMath::FloorToInt(Location.Y / PurpleDeath::CellCm));
	}

	int32 PackTime(const float Time)
	{
		return Time >= PurpleDeath::Never ? -1 : FMath::RoundToInt(Time * SerializeTimeSteps);
	}

	float UnpackTime(const int32 Packed)
	{
		return Packed < 0 ? PurpleDeath::Never : Packed / SerializeTimeSteps;
	}

	// Every time kept in a cell lies on a step that the saved state can hold, so a restored field is the same field.
	float SnapTime(const float Time)
	{
		return UnpackTime(PackTime(Time));
	}
}

void FPurpleDeathField::Reset()
{
	M_Cells.Empty();
	M_Sources.Empty();
	M_Anchors.Empty();
	M_Wave.Empty();
	M_Planned.Empty();
	M_Size = FIntPoint::ZeroValue;
	M_MinCell = FIntPoint::ZeroValue;
	M_LastChangeTime = 0.f;
	M_FlushTime = PurpleDeath::Never;
	M_NumSamplesTaken = 0;
	++M_Revision;
}

int32 FPurpleDeathField::OpenSource(const float Time, const FVector& Location, const float ReachCm,
                                    const float ReachCapCm, const float SpeedCmPerSecond)
{
	if (M_Sources.Num() >= PurpleDeath::MaxSources || ReachCm <= 0.f || SpeedCmPerSecond <= 0.f)
	{
		return INDEX_NONE;
	}
	(void)Advance(Time);
	EnsureBounds(Location, FMath::Max(ReachCm, ReachCapCm));
	FPurpleDeathSource& Source = M_Sources.AddDefaulted_GetRef();
	Source.Location = Location;
	Source.ReachCm = ReachCm;
	Source.SpeedCmPerSecond = SpeedCmPerSecond;
	Source.OpenTime = Time;
	Source.bIsAlive = true;
	RestartWave(Time);
	return M_Sources.Num() - 1;
}

void FPurpleDeathField::SetReach(const float Time, const int32 Source, const float ReachCm)
{
	if (not M_Sources.IsValidIndex(Source) || not M_Sources[Source].bIsAlive)
	{
		return;
	}
	(void)Advance(Time);
	M_Sources[Source].ReachCm = ReachCm;
	EnsureBounds(M_Sources[Source].Location, ReachCm);
	RestartWave(Time);
}

void FPurpleDeathField::KillSource(const float Time, const int32 Source, const FPurpleDeathWither& Wither)
{
	if (not M_Sources.IsValidIndex(Source) || not M_Sources[Source].bIsAlive)
	{
		return;
	}
	(void)Advance(Time);
	M_Sources[Source].bIsAlive = false;
	float LastLeave = Time;
	for (int32 Index = 0; Index < M_Cells.Num(); ++Index)
	{
		FPurpleDeathCell& Cell = M_Cells[Index];
		if (Cell.Source != Source || Cell.bIsWithering || Cell.Arrival > Time)
		{
			continue;
		}
		const int32 Heir = FindOtherSource(Index, Source);
		if (Heir != INDEX_NONE)
		{
			Cell.Source = uint8(Heir);
			continue;
		}
		WitherCell(Index, M_Sources[Source], Wither, Time);
		LastLeave = FMath::Max(LastLeave, Cell.Leave);
	}
	const float NewFlush = LastLeave + PurpleDeathField::FlushDelaySeconds;
	M_FlushTime = M_FlushTime < PurpleDeath::Never ? FMath::Max(M_FlushTime, NewFlush) : NewFlush;
	RestartWave(Time);
}

void FPurpleDeathField::WitherCell(const int32 Index, const FPurpleDeathSource& Dead,
                                   const FPurpleDeathWither& Wither, const float Time)
{
	const float Distance = FVector2D::Distance(GetCellCentre(Index), FVector2D(Dead.Location));
	const float Ragged = (0.5f + 0.5f * CellNoise(Index, PurpleDeathField::SaltWither)) *
		PurpleDeathField::WitherRaggedSeconds;
	FPurpleDeathCell& Cell = M_Cells[Index];
	Cell.bIsWithering = 1;
	Cell.Leave = PurpleDeathField::SnapTime(
		Time + Wither.StartSeconds + Distance / FMath::Max(Wither.CmPerSecond, 1.f) + Ragged);
}

void FPurpleDeathField::Cut(const float Time, const TConstArrayView<FPurpleDeathCut> Cuts)
{
	if (M_Cells.IsEmpty() || Cuts.IsEmpty())
	{
		return;
	}
	(void)Advance(Time);
	TArray<int32> Changed;
	for (const FPurpleDeathCut& Hole : Cuts)
	{
		const FVector2D Half(Hole.RadiusCm);
		const FIntPoint Low = (PurpleDeathField::ToCell(Hole.Location - Half) - M_MinCell)
			.ComponentMax(FIntPoint::ZeroValue);
		const FIntPoint High = (PurpleDeathField::ToCell(Hole.Location + Half) - M_MinCell)
			.ComponentMin(M_Size - FIntPoint(1));
		for (int32 Y = Low.Y; Y <= High.Y; ++Y)
		{
			for (int32 X = Low.X; X <= High.X; ++X)
			{
				const int32 Index = ToIndex(FIntPoint(X, Y));
				if (CutCell(Index, Hole, Time))
				{
					Changed.Add(Index);
				}
			}
		}
	}
	RestartWaveAt(Time, Cuts, Changed);
}

void FPurpleDeathField::Reopen(const float Time, const FVector2D& Location, const float RadiusCm)
{
	if (M_Cells.IsEmpty() || RadiusCm <= 0.f)
	{
		return;
	}
	(void)Advance(Time);
	const FVector2D Half(RadiusCm);
	const FIntPoint Low = (PurpleDeathField::ToCell(Location - Half) - M_MinCell).ComponentMax(FIntPoint::ZeroValue);
	const FIntPoint High = (PurpleDeathField::ToCell(Location + Half) - M_MinCell).ComponentMin(M_Size - FIntPoint(1));
	TArray<int32> Changed;
	for (int32 Y = Low.Y; Y <= High.Y; ++Y)
	{
		for (int32 X = Low.X; X <= High.X; ++X)
		{
			const int32 Index = ToIndex(FIntPoint(X, Y));
			FPurpleDeathCell& Cell = M_Cells[Index];
			// Covered ground keeps its height; only what is still to be entered is looked at again.
			const bool bIsAhead = Cell.Arrival > Time && not Cell.bIsWithering && not GetIsInAnyCollar(Index);
			if (bIsAhead && FVector2D::DistSquared(GetCellCentre(Index), Location) <= FMath::Square(RadiusCm))
			{
				Cell.Terrain = TerrainUnknown;
				Cell.Arrival = PurpleDeath::Never;
				Changed.Add(Index);
			}
		}
	}
	const FPurpleDeathCut Circle{Location, RadiusCm, 0.f};
	RestartWaveAt(Time, MakeArrayView(&Circle, 1), Changed);
}

bool FPurpleDeathField::GetIsAnchored(const int32 Index) const
{
	constexpr float AnchorCm = 250.f;
	const FVector2D Centre = GetCellCentre(Index);
	return M_Anchors.ContainsByPredicate([&Centre](const FVector2D& Anchor)
	{
		return FVector2D::DistSquared(Centre, Anchor) <= FMath::Square(AnchorCm);
	});
}

bool FPurpleDeathField::CutCell(const int32 Index, const FPurpleDeathCut& Hole, const float Time)
{
	FPurpleDeathCell& Cell = M_Cells[Index];
	if (FVector2D::DistSquared(GetCellCentre(Index), Hole.Location) > FMath::Square(Hole.RadiusCm) ||
		Cell.bIsWithering || GetIsInAnyCollar(Index) || GetIsAnchored(Index))
	{
		return false;
	}
	const float Hold = Hole.HoldSeconds *
		(1.f + PurpleDeathField::HoldRaggedness * CellNoise(Index, PurpleDeathField::SaltHold));
	Cell.EarliestRegrow = FMath::Max(Cell.EarliestRegrow, PurpleDeathField::SnapTime(Time + Hold));
	if (GetIsCellCovered(Cell, Time))
	{
		Cell.Leave = PurpleDeathField::SnapTime(Time);
	}
	Cell.Arrival = PurpleDeath::Never;
	return true;
}

bool FPurpleDeathField::Advance(const float Time, const int32 MaxSamples)
{
	if (M_Cells.IsEmpty())
	{
		return true;
	}
	if (M_FlushTime <= Time)
	{
		// The flush belongs to one moment on both sides, so nothing may be left waiting before it.
		int32 Unlimited = MAX_int32;
		const float FlushTime = M_FlushTime;
		(void)AdvanceWave(FlushTime + PurpleDeath::LookaheadSeconds, Unlimited);
		FlushWithered(FlushTime);
	}
	ForgetReachedPlans(Time);
	int32 Samples = MaxSamples;
	return AdvanceWave(Time + PurpleDeath::LookaheadSeconds, Samples);
}

void FPurpleDeathField::FlushWithered(const float Time)
{
	M_FlushTime = PurpleDeath::Never;
	for (FPurpleDeathCell& Cell : M_Cells)
	{
		if (not Cell.bIsWithering)
		{
			continue;
		}
		Cell.bIsWithering = 0;
		Cell.Arrival = PurpleDeath::Never;
		Cell.Source = PurpleDeath::NoSource;
	}
	RestartWave(Time);
}

void FPurpleDeathField::EnsureBounds(const FVector& Location, const float ReachCm)
{
	const float TileCm = PurpleDeathField::TileCells * PurpleDeath::CellCm;
	const float Half = ReachCm + PurpleDeath::CellCm;
	FIntPoint Low(FMath::FloorToInt((Location.X - Half) / TileCm), FMath::FloorToInt((Location.Y - Half) / TileCm));
	FIntPoint High(FMath::CeilToInt((Location.X + Half) / TileCm), FMath::CeilToInt((Location.Y + Half) / TileCm));
	Low *= PurpleDeathField::TileCells;
	High *= PurpleDeathField::TileCells;
	if (not M_Cells.IsEmpty())
	{
		Low = Low.ComponentMin(M_MinCell);
		High = High.ComponentMax(M_MinCell + M_Size);
	}
	const FIntPoint NewSize = (High - Low).ComponentMin(FIntPoint(PurpleDeathField::MaxCellsPerSide));
	if (NewSize == M_Size && Low == M_MinCell)
	{
		return;
	}
	TArray<FPurpleDeathCell> NewCells;
	NewCells.SetNum(NewSize.X * NewSize.Y);
	const FIntPoint Shift = M_MinCell - Low;
	for (int32 Index = 0; Index < M_Cells.Num(); ++Index)
	{
		const FIntPoint Local = ToLocal(Index) + Shift;
		if (Local.X < NewSize.X && Local.Y < NewSize.Y)
		{
			NewCells[Local.Y * NewSize.X + Local.X] = M_Cells[Index];
		}
	}
	M_Cells = MoveTemp(NewCells);
	M_MinCell = Low;
	M_Size = NewSize;
	// Cell numbers changed; every caller restarts the wave.
	M_Wave.Reset();
	++M_Revision;
}

void FPurpleDeathField::SeedCollar(const int32 Source)
{
	const FPurpleDeathSource& Seed = M_Sources[Source];
	const FVector2D Centre(Seed.Location);
	for (int32 Index = 0; Index < M_Cells.Num(); ++Index)
	{
		const FVector2D Offset = GetCellCentre(Index) - Centre;
		const float Distance = Offset.Size();
		if (Distance > PurpleDeath::StreetLevelRadiusCm)
		{
			continue;
		}
		FPurpleDeathCell& Cell = M_Cells[Index];
		Cell.Terrain = TerrainOpen;
		Cell.Height = Seed.Location.Z;
		if (Distance > PurpleDeath::CollarCm || GetIsCellCovered(Cell, Seed.OpenTime))
		{
			continue;
		}
		Cell.bIsWithering = 0;
		Cell.Leave = PurpleDeath::Never;
		Cell.Arrival = PurpleDeathField::SnapTime(
			Seed.OpenTime + Distance / PurpleDeathField::CollarSpeedCmPerSecond);
		Cell.Source = uint8(Source);
		Cell.Direction = PurpleDeathField::PackDirection(Offset);
		M_Planned.Add(Index);
		M_Wave.Add({Cell.Arrival, Index});
	}
}

bool FPurpleDeathField::AdvanceWave(const float Horizon, int32& InOutSamples)
{
	while (not M_Wave.IsEmpty() && M_Wave.HeapTop().Time <= Horizon)
	{
		FWaveNode Node;
		M_Wave.HeapPop(Node, EAllowShrinking::No);
		if (M_Cells[Node.Cell].Arrival != Node.Time)
		{
			// A shorter way was found after this one was queued.
			continue;
		}
		if (not RelaxNeighbours(Node, InOutSamples))
		{
			M_Wave.HeapPush(Node);
			return false;
		}
	}
	return true;
}

bool FPurpleDeathField::RelaxNeighbours(const FWaveNode& Node, int32& InOutSamples)
{
	const FIntPoint Local = ToLocal(Node.Cell);
	const FPurpleDeathCell From = M_Cells[Node.Cell];
	if (not M_Sources.IsValidIndex(From.Source) || not M_Sources[From.Source].bIsAlive)
	{
		return true;
	}
	for (const FIntPoint& Step : PurpleDeathField::Steps)
	{
		const FIntPoint TargetLocal = Local + Step;
		if (not GetIsInGrid(TargetLocal))
		{
			continue;
		}
		const int32 Target = ToIndex(TargetLocal);
		const FPurpleDeathCell& Cell = M_Cells[Target];
		if (Cell.bIsWithering || Cell.Arrival <= Node.Time)
		{
			continue;
		}
		const int32 Owner = FindSpreadingSource(From.Source, Target);
		if (Owner == INDEX_NONE)
		{
			continue;
		}
		if (Cell.Terrain != TerrainOpen && Cell.Terrain < TerrainBlocked && InOutSamples <= 0)
		{
			return false;
		}
		if (GetCanEnter(Node.Cell, Target, InOutSamples))
		{
			TryEnter(Node, Target, Step, Owner);
		}
	}
	return true;
}

int32 FPurpleDeathField::FindSpreadingSource(const int32 FromSource, const int32 Target) const
{
	// Where one nest ends another may go on from its ground: a heart that opens inside a nest's cover spreads past it.
	return GetIsInReach(M_Sources[FromSource], Target) ? FromSource : FindOtherSource(Target, FromSource);
}

bool FPurpleDeathField::GetCanEnter(const int32 From, const int32 Target, int32& InOutSamples)
{
	const FPurpleDeathCell& Cell = M_Cells[Target];
	if (Cell.Terrain >= TerrainBlocked)
	{
		return false;
	}
	if (Cell.Terrain != TerrainOpen)
	{
		--InOutSamples;
		SampleTerrain(From, Target);
	}
	return Cell.Terrain == TerrainOpen;
}

void FPurpleDeathField::SampleTerrain(const int32 From, const int32 Target)
{
	FPurpleDeathCell& Cell = M_Cells[Target];
	FPurpleDeathTerrainSample Ground;
	Ground.Height = M_Cells[From].Height;
	if (M_Terrain)
	{
		Ground = M_Terrain->Sample(FVector(GetCellCentre(From), M_Cells[From].Height), GetCellCentre(Target));
	}
	++M_NumSamplesTaken;
	if (Ground.bIsOpen)
	{
		Cell.Terrain = TerrainOpen;
		Cell.Height = Ground.Height;
		return;
	}
	Cell.Terrain = FMath::Max<uint8>(Cell.Terrain + 1, TerrainRefused);
}

bool FPurpleDeathField::GetIsCornerShut(const int32 FromCell, const FIntPoint& Step) const
{
	if (Step.X == 0 || Step.Y == 0)
	{
		return false;
	}
	const FIntPoint Local = ToLocal(FromCell);
	return M_Cells[ToIndex(Local + FIntPoint(Step.X, 0))].Terrain >= TerrainRefused ||
		M_Cells[ToIndex(Local + FIntPoint(0, Step.Y))].Terrain >= TerrainRefused;
}

float FPurpleDeathField::GetStepCost(const int32 From, const int32 Target, const FIntPoint& Step,
                                     const FPurpleDeathSource& Source) const
{
	const float Length = PurpleDeath::CellCm * (Step.X != 0 && Step.Y != 0 ? UE_SQRT_2 : 1.f);
	const float Ragged = 1.f + PurpleDeathField::SpeedRaggedness *
		(0.7f * SmoothNoise(Target, PurpleDeathField::SpeedNoiseCells, PurpleDeathField::SaltSpeed) +
			0.3f * CellNoise(Target, PurpleDeathField::SaltJitter));
	const float Slope = 1.f + PurpleDeathField::SlopeCostPerCm *
		FMath::Abs(M_Cells[Target].Height - M_Cells[From].Height);
	const float Distance = FVector2D::Distance(GetCellCentre(Target), FVector2D(Source.Location));
	const float Rush = Distance < PurpleDeathField::RushRadiusCm
		                   ? PurpleDeathField::RushSpeedMlt
		                   : Distance < PurpleDeathField::SecondRushRadiusCm
		                   ? PurpleDeathField::SecondRushSpeedMlt
		                   : 1.f;
	return PurpleDeathField::WavePathCost * Length * Ragged * Slope / (Source.SpeedCmPerSecond * Rush);
}

void FPurpleDeathField::TryEnter(const FWaveNode& Node, const int32 Target, const FIntPoint& Step, const int32 Owner)
{
	if (GetIsCornerShut(Node.Cell, Step))
	{
		return;
	}
	const FPurpleDeathCell& From = M_Cells[Node.Cell];
	FPurpleDeathCell& Cell = M_Cells[Target];
	const float Cost = GetStepCost(Node.Cell, Target, Step, M_Sources[Owner]);
	float Arrival = PurpleDeathField::SnapTime(FMath::Max(Node.Time + Cost, Cell.EarliestRegrow));
	if (Arrival < M_LastChangeTime)
	{
		// This ground only just came within reach; remembered, so a later shot elsewhere does not start it over.
		Arrival = PurpleDeathField::SnapTime(M_LastChangeTime + Cost);
		Cell.EarliestRegrow = Arrival;
	}
	if (Arrival >= Cell.Arrival)
	{
		return;
	}
	if (Cell.Arrival >= PurpleDeath::Never)
	{
		M_Planned.Add(Target);
	}
	const FVector2D Heading = PurpleDeathField::UnpackDirection(From.Direction) * PurpleDeathField::DirectionInertia +
		FVector2D(Step.X, Step.Y).GetSafeNormal();
	Cell.Arrival = Arrival;
	Cell.Source = uint8(Owner);
	Cell.Direction = PurpleDeathField::PackDirection(Heading);
	M_Wave.HeapPush({Arrival, Target});
	++M_Revision;
}

void FPurpleDeathField::RestartWave(const float Time)
{
	M_LastChangeTime = Time;
	M_Wave.Reset();
	M_Planned.Reset();
	M_ForgetPlansAt = PurpleDeathField::FewPlans;
	for (FPurpleDeathCell& Cell : M_Cells)
	{
		if (Cell.Arrival > Time && not Cell.bIsWithering)
		{
			Cell.Arrival = PurpleDeath::Never;
		}
	}
	SeedYoungCollars(Time);
	QueueFrontier(Time);
	++M_Revision;
}

void FPurpleDeathField::SeedYoungCollars(const float Time)
{
	constexpr float CollarSeconds = PurpleDeath::CollarCm / PurpleDeathField::CollarSpeedCmPerSecond;
	for (int32 Source = 0; Source < M_Sources.Num(); ++Source)
	{
		// The collar of a source that only just opened is still on its way and was forgotten above.
		if (M_Sources[Source].bIsAlive && Time - M_Sources[Source].OpenTime <= CollarSeconds)
		{
			SeedCollar(Source);
		}
	}
}

bool FPurpleDeathField::GetCanCutsDelay(const int32 Index, const TConstArrayView<FPurpleDeathCut> Cuts) const
{
	using namespace PurpleDeathField;
	const FPurpleDeathCell& Cell = M_Cells[Index];
	if (not M_Sources.IsValidIndex(Cell.Source))
	{
		return true;
	}
	// The way to a planned cell lies within what the growth can travel from now to the end of the plan.
	float QuickestSpeed = 0.f;
	for (const FPurpleDeathSource& Source : M_Sources)
	{
		QuickestSpeed = FMath::Max(QuickestSpeed, Source.bIsAlive ? Source.SpeedCmPerSecond : 0.f);
	}
	constexpr float QuickestCells = 1.f / (WavePathCost * (1.f - SpeedRaggedness));
	constexpr float MarginCm = 4.f * PurpleDeath::CellCm;
	const float Travel = QuickestSpeed * QuickestCells * PurpleDeath::LookaheadSeconds + MarginCm;
	const FVector2D Centre = GetCellCentre(Index);
	return Cuts.ContainsByPredicate([&](const FPurpleDeathCut& Hole)
	{
		const float RushesWithin = Hole.RadiusCm + SecondRushRadiusCm + Travel * RushSpeedMlt;
		const bool bMayRush = M_Sources.ContainsByPredicate([&Hole, RushesWithin](const FPurpleDeathSource& Source)
		{
			return Source.bIsAlive && FVector2D::Distance(Hole.Location, FVector2D(Source.Location)) < RushesWithin;
		});
		const float Reaches = Hole.RadiusCm + Travel * (bMayRush ? RushSpeedMlt : 1.f);
		return FVector2D::DistSquared(Centre, Hole.Location) < FMath::Square(Reaches);
	});
}

void FPurpleDeathField::RestartWaveAt(const float Time, const TConstArrayView<FPurpleDeathCut> Cuts,
                                      TArray<int32>& Changed)
{
	M_LastChangeTime = Time;
	M_Planned.RemoveAllSwap([this, Time, Cuts, &Changed](const int32 Index)
	{
		FPurpleDeathCell& Cell = M_Cells[Index];
		if (Cell.Arrival <= Time || Cell.bIsWithering)
		{
			return true;
		}
		if (Cell.Arrival < PurpleDeath::Never && not GetCanCutsDelay(Index, Cuts))
		{
			return false;
		}
		Cell.Arrival = PurpleDeath::Never;
		Changed.Add(Index);
		return true;
	});
	// Whatever is still planned the same way stays queued.
	M_Wave.RemoveAllSwap([this](const FWaveNode& Node) { return M_Cells[Node.Cell].Arrival != Node.Time; });
	TArray<int32> Beside;
	for (const int32 Index : Changed)
	{
		for (const FIntPoint& Step : PurpleDeathField::Steps)
		{
			const FIntPoint Neighbour = ToLocal(Index) + Step;
			if (GetIsInGrid(Neighbour))
			{
				Beside.Add(ToIndex(Neighbour));
			}
		}
	}
	Beside.Sort();
	int32 Previous = INDEX_NONE;
	for (const int32 Index : Beside)
	{
		const FPurpleDeathCell& Cell = M_Cells[Index];
		if (Index != Previous && Cell.Arrival < PurpleDeath::Never && not Cell.bIsWithering)
		{
			M_Wave.Add({Cell.Arrival, Index});
		}
		Previous = Index;
	}
	SeedYoungCollars(Time);
	M_Wave.Heapify();
	++M_Revision;
}

void FPurpleDeathField::ForgetReachedPlans(const float Time)
{
	if (M_Planned.Num() < M_ForgetPlansAt)
	{
		return;
	}
	M_Planned.RemoveAllSwap([this, Time](const int32 Index) { return M_Cells[Index].Arrival <= Time; });
	constexpr int32 Growth = 2;
	M_ForgetPlansAt = FMath::Max(M_Planned.Num() * Growth, PurpleDeathField::FewPlans);
}

void FPurpleDeathField::QueueFrontier(const float Time)
{
	for (int32 Index = 0; Index < M_Cells.Num(); ++Index)
	{
		const FPurpleDeathCell& Cell = M_Cells[Index];
		if (Cell.Arrival < PurpleDeath::Never && not Cell.bIsWithering && GetHasOpenNeighbour(Index, Time))
		{
			M_Wave.Add({Cell.Arrival, Index});
		}
	}
	M_Wave.Heapify();
}

bool FPurpleDeathField::GetHasOpenNeighbour(const int32 Index, const float Time) const
{
	const FIntPoint Local = ToLocal(Index);
	for (const FIntPoint& Step : PurpleDeathField::Steps)
	{
		const FIntPoint Neighbour = Local + Step;
		if (not GetIsInGrid(Neighbour))
		{
			continue;
		}
		const FPurpleDeathCell& Cell = M_Cells[ToIndex(Neighbour)];
		if (Cell.Arrival > Time && Cell.Terrain < TerrainBlocked)
		{
			return true;
		}
	}
	return false;
}

int32 FPurpleDeathField::FindOtherSource(const int32 Index, const int32 Excluded) const
{
	int32 Best = INDEX_NONE;
	float BestDistance = PurpleDeath::Never;
	for (int32 Source = 0; Source < M_Sources.Num(); ++Source)
	{
		if (Source == Excluded || not M_Sources[Source].bIsAlive || not GetIsInReach(M_Sources[Source], Index))
		{
			continue;
		}
		const float Distance = FVector2D::Distance(GetCellCentre(Index), FVector2D(M_Sources[Source].Location));
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = Source;
		}
	}
	return Best;
}

bool FPurpleDeathField::GetIsInReach(const FPurpleDeathSource& Source, const int32 Index) const
{
	const float DistanceSquared = FVector2D::DistSquared(GetCellCentre(Index), FVector2D(Source.Location));
	if (DistanceSquared > FMath::Square(Source.ReachCm))
	{
		return false;
	}
	const float SafeReach = Source.ReachCm * (1.f - PurpleDeathField::ReachRaggedness);
	if (DistanceSquared <= FMath::Square(SafeReach))
	{
		return true;
	}
	const float Shorter = PurpleDeathField::ReachRaggedness *
		(0.5f + 0.5f * SmoothNoise(Index, PurpleDeathField::ReachNoiseCells, PurpleDeathField::SaltReach));
	return DistanceSquared <= FMath::Square(Source.ReachCm * (1.f - Shorter));
}

bool FPurpleDeathField::GetIsInAnyCollar(const int32 Index) const
{
	const FVector2D Centre = GetCellCentre(Index);
	return M_Sources.ContainsByPredicate([&Centre](const FPurpleDeathSource& Source)
	{
		return Source.bIsAlive && FVector2D::DistSquared(Centre, FVector2D(Source.Location)) <=
			FMath::Square(PurpleDeath::CollarCm);
	});
}

bool FPurpleDeathField::GetIsInGrid(const FIntPoint& Local) const
{
	return Local.X >= 0 && Local.Y >= 0 && Local.X < M_Size.X && Local.Y < M_Size.Y;
}

FVector2D FPurpleDeathField::GetCellCentre(const int32 Index) const
{
	const FIntPoint Cell = ToLocal(Index) + M_MinCell;
	return FVector2D((Cell.X + 0.5) * PurpleDeath::CellCm, (Cell.Y + 0.5) * PurpleDeath::CellCm);
}

int32 FPurpleDeathField::FindCell(const FVector2D& Location) const
{
	const FIntPoint Local = PurpleDeathField::ToCell(Location) - M_MinCell;
	return GetIsInGrid(Local) ? ToIndex(Local) : INDEX_NONE;
}

bool FPurpleDeathField::GetIsCellCovered(const FPurpleDeathCell& Cell, const float Time)
{
	return Cell.Arrival <= Time && (Time < Cell.Leave || Cell.Leave < Cell.Arrival);
}

float FPurpleDeathField::GetCellThickness(const FPurpleDeathCell& Cell, const float Time)
{
	if (not GetIsCellCovered(Cell, Time))
	{
		return 0.f;
	}
	return FMath::Clamp((Time - Cell.Arrival) / PurpleDeath::GrowInSeconds, 0.f, 1.f);
}

bool FPurpleDeathField::GetIsCovered(const FVector2D& Location, const float Time) const
{
	const int32 Index = FindCell(Location);
	return Index != INDEX_NONE && GetIsCellCovered(M_Cells[Index], Time);
}

float FPurpleDeathField::GetThickness(const FVector2D& Location, const float Time) const
{
	if (M_Cells.IsEmpty())
	{
		return 0.f;
	}
	const double GridX = Location.X / PurpleDeath::CellCm - 0.5 - M_MinCell.X;
	const double GridY = Location.Y / PurpleDeath::CellCm - 0.5 - M_MinCell.Y;
	const FIntPoint Low(FMath::FloorToInt(GridX), FMath::FloorToInt(GridY));
	float Corners[4] = {};
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		const FIntPoint Local = Low + FIntPoint(Corner & 1, Corner >> 1);
		Corners[Corner] = GetIsInGrid(Local) ? GetCellThickness(M_Cells[ToIndex(Local)], Time) : 0.f;
	}
	return FMath::BiLerp(Corners[0], Corners[1], Corners[2], Corners[3], float(GridX - Low.X), float(GridY - Low.Y));
}

float FPurpleDeathField::GetCoveredFraction(const FVector2D& Centre, const float RadiusCm, const float Time) const
{
	if (M_Cells.IsEmpty() || RadiusCm <= 0.f)
	{
		return 0.f;
	}
	const FIntPoint Low = PurpleDeathField::ToCell(Centre - FVector2D(RadiusCm));
	const FIntPoint High = PurpleDeathField::ToCell(Centre + FVector2D(RadiusCm));
	int32 NumGround = 0;
	int32 NumCovered = 0;
	for (int32 Y = Low.Y; Y <= High.Y; ++Y)
	{
		for (int32 X = Low.X; X <= High.X; ++X)
		{
			const FVector2D Cell((X + 0.5) * PurpleDeath::CellCm, (Y + 0.5) * PurpleDeath::CellCm);
			if (FVector2D::DistSquared(Cell, Centre) > FMath::Square(RadiusCm))
			{
				continue;
			}
			const FIntPoint Local = FIntPoint(X, Y) - M_MinCell;
			const FPurpleDeathCell* const Ground = GetIsInGrid(Local) ? &M_Cells[ToIndex(Local)] : nullptr;
			NumGround += Ground && Ground->Terrain >= TerrainRefused ? 0 : 1;
			NumCovered += Ground && GetIsCellCovered(*Ground, Time) ? 1 : 0;
		}
	}
	if (NumGround > 0)
	{
		return float(NumCovered) / float(NumGround);
	}
	// A circle smaller than one cell.
	return GetIsCovered(Centre, Time) ? 1.f : 0.f;
}

float FPurpleDeathField::GetSecondsUntilCovered(const FVector2D& Location, const float Time) const
{
	const int32 Index = FindCell(Location);
	if (Index == INDEX_NONE)
	{
		return PurpleDeath::Never;
	}
	const FPurpleDeathCell& Cell = M_Cells[Index];
	if (GetIsCellCovered(Cell, Time))
	{
		return 0.f;
	}
	if (not Cell.bIsWithering && Cell.Arrival < PurpleDeath::Never)
	{
		return FMath::Max(Cell.Arrival - Time, 0.f);
	}
	float Soonest = PurpleDeath::Never;
	for (const FPurpleDeathSource& Source : M_Sources)
	{
		if (not Source.bIsAlive || Cell.Terrain >= TerrainBlocked || not GetIsInReach(Source, Index))
		{
			continue;
		}
		const float Distance = FVector2D::Distance(Location, FVector2D(Source.Location));
		const float Arrival = Source.OpenTime + Distance / Source.SpeedCmPerSecond;
		Soonest = FMath::Min(Soonest, FMath::Max(Arrival - Time, PurpleDeath::LookaheadSeconds));
	}
	return Soonest;
}

void FPurpleDeathField::CollectFrontCells(const int32 Source, const float Time, TArray<int32>& OutCells) const
{
	OutCells.Reset();
	for (int32 Index = 0; Index < M_Cells.Num(); ++Index)
	{
		const FPurpleDeathCell& Cell = M_Cells[Index];
		if (Cell.Source == Source && not Cell.bIsWithering && GetIsCellCovered(Cell, Time) &&
			GetHasOpenNeighbour(Index, Time))
		{
			OutCells.Add(Index);
		}
	}
}

int32 FPurpleDeathField::CountCovered(const float Time) const
{
	int32 Count = 0;
	for (const FPurpleDeathCell& Cell : M_Cells)
	{
		Count += GetIsCellCovered(Cell, Time) ? 1 : 0;
	}
	return Count;
}

float FPurpleDeathField::CellNoise(const int32 Index, const uint32 Salt) const
{
	const FIntPoint Cell = ToLocal(Index) + M_MinCell;
	return PurpleDeathField::HashToUnit(Cell.X, Cell.Y, Salt);
}

float FPurpleDeathField::SmoothNoise(const int32 Index, const float CellsPerStep, const uint32 Salt) const
{
	using PurpleDeathField::HashToUnit;
	const FIntPoint Cell = ToLocal(Index) + M_MinCell;
	const float X = Cell.X / CellsPerStep;
	const float Y = Cell.Y / CellsPerStep;
	const int32 X0 = FMath::FloorToInt(X);
	const int32 Y0 = FMath::FloorToInt(Y);
	return FMath::BiLerp(HashToUnit(X0, Y0, Salt), HashToUnit(X0 + 1, Y0, Salt), HashToUnit(X0, Y0 + 1, Salt),
	                     HashToUnit(X0 + 1, Y0 + 1, Salt), FMath::SmoothStep(0.f, 1.f, X - X0),
	                     FMath::SmoothStep(0.f, 1.f, Y - Y0));
}

bool FPurpleDeathField::Serialize(FArchive& Ar)
{
	if (not SerializeHeader(Ar))
	{
		return false;
	}
	SerializeCells(Ar);
	if (Ar.IsError())
	{
		return false;
	}
	if (Ar.IsLoading())
	{
		// The wave itself is not stored: it follows from the cells.
		M_Wave.Reset();
		QueueFrontier(M_LastChangeTime);
		M_Planned.Reset();
		for (int32 Index = 0; Index < M_Cells.Num(); ++Index)
		{
			if (M_Cells[Index].Arrival > M_LastChangeTime && M_Cells[Index].Arrival < PurpleDeath::Never)
			{
				M_Planned.Add(Index);
			}
		}
		++M_Revision;
	}
	return true;
}

bool FPurpleDeathField::SerializeHeader(FArchive& Ar)
{
	int32 Magic = PurpleDeathField::SerializeMagic;
	int32 NumSources = M_Sources.Num();
	FIntPoint Size = M_Size;
	Ar << Magic << Size.X << Size.Y << M_MinCell.X << M_MinCell.Y << M_LastChangeTime << M_FlushTime << NumSources;
	const bool bIsSizeSane = Size.X >= 0 && Size.Y >= 0 && Size.X <= PurpleDeathField::MaxCellsPerSide &&
		Size.Y <= PurpleDeathField::MaxCellsPerSide;
	if (Ar.IsError() || Magic != PurpleDeathField::SerializeMagic || not bIsSizeSane || NumSources < 0 ||
		NumSources > PurpleDeath::MaxSources)
	{
		return false;
	}
	if (Ar.IsLoading())
	{
		M_Size = Size;
		M_Sources.Reset();
		M_Sources.SetNum(NumSources);
		M_Cells.Reset();
		M_Cells.SetNum(M_Size.X * M_Size.Y);
	}
	for (FPurpleDeathSource& Source : M_Sources)
	{
		uint8 bAlive = Source.bIsAlive;
		Ar << Source.Location << Source.ReachCm << Source.SpeedCmPerSecond << Source.OpenTime << bAlive;
		Source.bIsAlive = bAlive != 0;
	}
	return not Ar.IsError();
}

void FPurpleDeathField::SerializeCells(FArchive& Ar)
{
	// One property after the other, each as the difference with the cell before it: that packs far better.
	const auto SerializePlane = [this, &Ar](const auto& Read, const auto& Write)
	{
		int32 Previous = 0;
		for (FPurpleDeathCell& Cell : M_Cells)
		{
			const int32 Difference = Ar.IsSaving() ? Read(Cell) - Previous : 0;
			uint32 Zigzag = (uint32(Difference) << 1) ^ uint32(Difference >> 31);
			Ar.SerializeIntPacked(Zigzag);
			Previous += int32(Zigzag >> 1) ^ -int32(Zigzag & 1);
			if (Ar.IsLoading())
			{
				Write(Cell, Previous);
			}
		}
	};
	constexpr int32 TerrainMask = 7;
	constexpr int32 WitherShift = 3;
	constexpr int32 DirectionShift = 3;
	using FCell = FPurpleDeathCell;
	SerializePlane([](const FCell& Cell) { return Cell.Terrain | Cell.bIsWithering << WitherShift; },
	               [](FCell& Cell, const int32 Value)
	               {
		               Cell.Terrain = uint8(Value & TerrainMask);
		               Cell.bIsWithering = uint8((Value >> WitherShift) & 1);
	               });
	SerializePlane([](const FCell& Cell) { return int32(Cell.Source); },
	               [](FCell& Cell, const int32 Value) { Cell.Source = uint8(Value); });
	SerializePlane([](const FCell& Cell) { return Cell.Direction >> DirectionShift; },
	               [](FCell& Cell, const int32 Value) { Cell.Direction = uint8(Value << DirectionShift); });
	SerializePlane([](const FCell& Cell) { return FMath::RoundToInt(Cell.Height); },
	               [](FCell& Cell, const int32 Value) { Cell.Height = float(Value); });
	SerializePlane([](const FCell& Cell) { return PurpleDeathField::PackTime(Cell.Arrival); },
	               [](FCell& Cell, const int32 Value) { Cell.Arrival = PurpleDeathField::UnpackTime(Value); });
	SerializePlane([](const FCell& Cell) { return PurpleDeathField::PackTime(Cell.Leave); },
	               [](FCell& Cell, const int32 Value) { Cell.Leave = PurpleDeathField::UnpackTime(Value); });
	SerializePlane([](const FCell& Cell) { return PurpleDeathField::PackTime(Cell.EarliestRegrow); },
	               [](FCell& Cell, const int32 Value) { Cell.EarliestRegrow = PurpleDeathField::UnpackTime(Value); });
}
