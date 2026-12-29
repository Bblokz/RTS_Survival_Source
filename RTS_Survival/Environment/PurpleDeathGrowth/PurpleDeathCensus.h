// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PurpleDeathField.h"

/** @brief Counts the covered ground of every nest, a part of the grid per tick, and keeps a few random cells of each. */
class RTS_SURVIVAL_API FPurpleDeathCensus
{
public:
	static constexpr int32 MaxCandidates = 16;

	void Reset();
	/** @brief Looks at the next part of the grid. @param Random Chooses the candidates. */
	void Step(const FPurpleDeathField& Field, float Time, FRandomStream& Random);

	/** @return Square metres on the whole map at the end of the last full round. */
	float GetSquareMetres() const { return M_Total; }
	float GetSquareMetres(int32 Source) const;
	// Covered cells of this source, chosen by chance in the last full round.
	TConstArrayView<int32> GetCandidates(int32 Source) const;

private:
	struct FTally
	{
		int32 Cells = 0;
		TArray<int32, TInlineAllocator<MaxCandidates>> Candidates;
	};

	FTally M_Running[PurpleDeath::MaxSources];
	FTally M_Done[PurpleDeath::MaxSources];
	float M_Total = 0.f;
	int32 M_NextCell = 0;
	FIntPoint M_Size = FIntPoint::ZeroValue;
	FIntPoint M_MinCell = FIntPoint::ZeroValue;

	void FinishRound();
};
