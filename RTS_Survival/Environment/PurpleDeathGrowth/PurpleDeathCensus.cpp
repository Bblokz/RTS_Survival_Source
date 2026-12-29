// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathCensus.h"

namespace PurpleDeathCensus
{
	// The largest grid, 512 x 512, takes about a second and a half at 60 frames.
	constexpr int32 CellsPerStep = 3000;
	constexpr float SquareMetresPerCell = PurpleDeath::CellCm * PurpleDeath::CellCm / 10000.f;
}

void FPurpleDeathCensus::Reset()
{
	*this = FPurpleDeathCensus();
}

void FPurpleDeathCensus::Step(const FPurpleDeathField& Field, const float Time, FRandomStream& Random)
{
	if (Field.GetSize() != M_Size || Field.GetMinCell() != M_MinCell)
	{
		// The grid grew: the numbers of the cells mean other places now. The old areas stay until the round is done.
		for (int32 Source = 0; Source < PurpleDeath::MaxSources; ++Source)
		{
			M_Running[Source] = FTally();
			M_Done[Source].Candidates.Reset();
		}
		M_Size = Field.GetSize();
		M_MinCell = Field.GetMinCell();
		M_NextCell = 0;
	}
	const int32 End = FMath::Min(M_NextCell + PurpleDeathCensus::CellsPerStep, Field.GetNumCells());
	for (; M_NextCell < End; ++M_NextCell)
	{
		const FPurpleDeathCell& Cell = Field.GetCell(M_NextCell);
		if (Cell.Source >= PurpleDeath::MaxSources || Cell.bIsWithering || not FPurpleDeathField::GetIsCellCovered(Cell, Time))
		{
			continue;
		}
		FTally& Tally = M_Running[Cell.Source];
		++Tally.Cells;
		if (Tally.Candidates.Num() < MaxCandidates)
		{
			Tally.Candidates.Add(M_NextCell);
			continue;
		}
		// Every covered cell has the same chance to be among the candidates in the end.
		const int32 Slot = Random.RandHelper(Tally.Cells);
		if (Slot < MaxCandidates)
		{
			Tally.Candidates[Slot] = M_NextCell;
		}
	}
	if (M_NextCell >= Field.GetNumCells())
	{
		FinishRound();
	}
}

void FPurpleDeathCensus::FinishRound()
{
	int32 Cells = 0;
	for (int32 Source = 0; Source < PurpleDeath::MaxSources; ++Source)
	{
		Cells += M_Running[Source].Cells;
		M_Done[Source] = M_Running[Source];
		M_Running[Source] = FTally();
	}
	M_Total = Cells * PurpleDeathCensus::SquareMetresPerCell;
	M_NextCell = 0;
}

float FPurpleDeathCensus::GetSquareMetres(const int32 Source) const
{
	return Source >= 0 && Source < PurpleDeath::MaxSources
		? M_Done[Source].Cells * PurpleDeathCensus::SquareMetresPerCell : 0.f;
}

TConstArrayView<int32> FPurpleDeathCensus::GetCandidates(const int32 Source) const
{
	return Source >= 0 && Source < PurpleDeath::MaxSources ? TConstArrayView<int32>(M_Done[Source].Candidates)
		: TConstArrayView<int32>();
}
