// Copyright (C) Bas Blokzijl - All rights reserved.

// Which part of a damaged wall can no longer stand, and how it splits into pieces.

#include "WallHoleField.h"

#include "Algo/StableSort.h"
#include "Math/RandomStream.h"

namespace WallHoleFieldSectionConstants
{
	constexpr uint8 Removed = 128;
	// As the support test of WallHoleField.cpp: the edge just outside an opening holds nothing either.
	constexpr uint8 RemovedWithRim = 83;
	constexpr int32 SupportRows = 2;
	// Edge the section leaves on the wall: the shader's noise makes it ragged over about half of this, cm.
	constexpr float WallEdgeScale = 45.f;
	// The part of that edge which carries nothing is narrower than this, cm. Below FootHeight a breach leaves its stub.
	constexpr float WidestRim = 21.f;
	constexpr float FootHeight = 45.f;
	// Narrower between the pieces: they still have to look like one wall while it cracks.
	constexpr float ChunkEdgeScale = 24.f;
	// The borders between the pieces wander by this much, cm.
	constexpr float BorderWander = 16.f;
	constexpr double WanderPerCm = 0.045;
	// Pieces are a little wider than high.
	constexpr double HeightWeight = 1.3;
	constexpr int32 MaxSeedSamples = 600;
	// Smaller pieces are left to the flying debris, cm2.
	constexpr float MinChunkArea = 2500.f;
	// Chamfer distance steps in texels: straight and diagonal.
	constexpr float Straight = 1.f;
	constexpr float Diagonal = 1.4142f;

	bool GetIsOpen(const FColor& Texel)
	{
		return Texel.B >= Removed || (Texel.R >= Removed && Texel.G >= Removed);
	}

	/** @return Distance of every cell to the nearest marked cell, in cells (two sweeps, a few percent off). */
	TArray<float> GetDistances(const TBitArray<>& Marked, const int32 Width, const int32 Height)
	{
		constexpr float Far = 1.e6f;
		TArray<float> Distance;
		Distance.SetNumUninitialized(Width * Height);
		for (int32 Index = 0; Index < Distance.Num(); ++Index)
		{
			Distance[Index] = Marked[Index] ? 0.f : Far;
		}
		const auto Relax = [&Distance, Width, Height](const int32 X, const int32 Y, const int32 StepX, const int32 StepY, const float Cost)
		{
			const int32 FromX = X + StepX;
			const int32 FromY = Y + StepY;
			if (FromX >= 0 && FromX < Width && FromY >= 0 && FromY < Height)
			{
				float& Own = Distance[X + Y * Width];
				Own = FMath::Min(Own, Distance[FromX + FromY * Width] + Cost);
			}
		};
		for (int32 Y = 0; Y < Height; ++Y)
		{
			for (int32 X = 0; X < Width; ++X)
			{
				Relax(X, Y, -1, 0, Straight);
				Relax(X, Y, 0, -1, Straight);
				Relax(X, Y, -1, -1, Diagonal);
				Relax(X, Y, 1, -1, Diagonal);
			}
		}
		for (int32 Y = Height - 1; Y >= 0; --Y)
		{
			for (int32 X = Width - 1; X >= 0; --X)
			{
				Relax(X, Y, 1, 0, Straight);
				Relax(X, Y, 0, 1, Straight);
				Relax(X, Y, 1, 1, Diagonal);
				Relax(X, Y, -1, 1, Diagonal);
			}
		}
		return Distance;
	}

	template <typename FVisit>
	void ForEachNeighbour(const int32 Texel, const int32 Width, const int32 Height, const FVisit& Visit)
	{
		const int32 Column = Texel % Width;
		const int32 Row = Texel / Width;
		if (Column > 0) { Visit(Texel - 1); }
		if (Column < Width - 1) { Visit(Texel + 1); }
		if (Row > 0) { Visit(Texel - Width); }
		if (Row < Height - 1) { Visit(Texel + Width); }
	}

	/** @return Middles for the pieces, spread evenly: each next one is the sample farthest from those before it. */
	TArray<FVector2D> SpreadSeeds(const TArray<FVector2D>& Samples, const int32 Wanted, FRandomStream& Random)
	{
		TArray<FVector2D> Seeds;
		Seeds.Add(Samples[Random.RandHelper(Samples.Num())]);
		while (Seeds.Num() < FMath::Min(Wanted, Samples.Num()))
		{
			double BestDistance = -1.;
			FVector2D Best = Samples[0];
			for (const FVector2D& Sample : Samples)
			{
				double Nearest = TNumericLimits<double>::Max();
				for (const FVector2D& Seed : Seeds)
				{
					Nearest = FMath::Min(Nearest, FVector2D::DistSquared(Sample, Seed));
				}
				// Not exactly even: walls do not break into a grid.
				Nearest *= Random.FRandRange(0.55f, 1.f);
				if (Nearest > BestDistance)
				{
					BestDistance = Nearest;
					Best = Sample;
				}
			}
			Seeds.Add(Best);
		}
		return Seeds;
	}

	/** @brief Splits the cells into runs of masonry that hang together (4 directions) and have one owner. @return Cells per run. */
	TArray<TArray<int32>> FindLumps(const TArray<int32>& Masonry, const TArray<int32>& OwnerOf, const int32 Width, const int32 Height)
	{
		TArray<TArray<int32>> Lumps;
		TBitArray<> Open(false, Width * Height);
		for (const int32 Texel : Masonry)
		{
			Open[Texel] = true;
		}
		for (const int32 First : Masonry)
		{
			if (not Open[First])
			{
				continue;
			}
			TArray<int32>& Lump = Lumps.AddDefaulted_GetRef();
			Lump.Add(First);
			Open[First] = false;
			for (int32 Next = 0; Next < Lump.Num(); ++Next)
			{
				ForEachNeighbour(Lump[Next], Width, Height, [&](const int32 Beside)
				{
					if (Open[Beside] && OwnerOf[Beside] == OwnerOf[First])
					{
						Open[Beside] = false;
						Lump.Add(Beside);
					}
				});
			}
		}
		return Lumps;
	}

	/**
	 * @brief Makes every piece one lump: wall across a window from the rest of its piece joins the piece it touches, becomes
	 * a piece of its own, or is left to the flying debris. As one piece the two would fly in formation with air between them.
	 * @param Masonry Texels of the section with wall behind them.
	 * @param MinLump Smallest piece of its own, in texels.
	 * @param Width Field width.
	 * @param Height Field height.
	 * @param InOutOwnerOf Piece of every texel.
	 * @param InOutPieces How many pieces there are.
	 */
	void JoinLumps(const TArray<int32>& Masonry, const int32 MinLump, const int32 Width, const int32 Height, TArray<int32>& InOutOwnerOf,
	               int32& InOutPieces)
	{
		constexpr int32 Rounds = 4;
		constexpr int32 MostExtraPieces = 4;
		const int32 PiecesBefore = InOutPieces;
		for (int32 Round = 0; Round < Rounds; ++Round)
		{
			const bool bIsLast = Round == Rounds - 1;
			TArray<TArray<int32>> Lumps = FindLumps(Masonry, InOutOwnerOf, Width, Height);
			// Largest first; equal ones keep their order, so every machine gets the same pieces.
			Algo::StableSort(Lumps, [](const TArray<int32>& One, const TArray<int32>& Other) { return One.Num() > Other.Num(); });
			TBitArray<> HasLump(false, InOutPieces);
			bool bHasJoined = false;
			for (const TArray<int32>& Lump : Lumps)
			{
				const int32 Owner = InOutOwnerOf[Lump[0]];
				if (Owner == INDEX_NONE)
				{
					continue;
				}
				if (not HasLump[Owner])
				{
					HasLump[Owner] = true;
					continue;
				}
				TMap<int32, int32> Contact;
				for (const int32 Texel : Lump)
				{
					ForEachNeighbour(Texel, Width, Height, [&](const int32 Beside)
					{
						const int32 Other = InOutOwnerOf[Beside];
						if (Other != INDEX_NONE && Other != Owner)
						{
							++Contact.FindOrAdd(Other);
						}
					});
				}
				int32 NewOwner = INDEX_NONE;
				int32 MostContact = 0;
				for (const TPair<int32, int32>& Pair : Contact)
				{
					const bool bIsBetter = Pair.Value > MostContact || (Pair.Value == MostContact && Pair.Key < NewOwner);
					NewOwner = bIsBetter ? Pair.Key : NewOwner;
					MostContact = FMath::Max(MostContact, Pair.Value);
				}
				const bool bIsAlone = NewOwner == INDEX_NONE || bIsLast;
				if (bIsAlone && Lump.Num() >= MinLump && InOutPieces - PiecesBefore < MostExtraPieces)
				{
					NewOwner = InOutPieces++;
					HasLump.Add(true);
				}
				else if (bIsAlone && Lump.Num() >= MinLump)
				{
					// Too large to vanish: it stays with its piece.
					continue;
				}
				else if (bIsAlone)
				{
					NewOwner = INDEX_NONE;
				}
				for (const int32 Texel : Lump)
				{
					InOutOwnerOf[Texel] = NewOwner;
				}
				bHasJoined = true;
			}
			if (not bHasJoined)
			{
				return;
			}
		}
	}

	/** @brief Gives the open texels of the section (windows, air beside a broken edge) to the piece whose wall is nearest. */
	void SpreadOwners(const TArray<int32>& Masonry, const TBitArray<>& Free, const int32 Width, const int32 Height, TArray<int32>& InOutOwnerOf)
	{
		TBitArray<> Waiting = Free;
		TArray<int32> Front;
		Front.Reserve(Masonry.Num());
		for (const int32 Texel : Masonry)
		{
			if (InOutOwnerOf[Texel] != INDEX_NONE)
			{
				Front.Add(Texel);
			}
		}
		for (int32 Next = 0; Next < Front.Num(); ++Next)
		{
			const int32 Owner = InOutOwnerOf[Front[Next]];
			ForEachNeighbour(Front[Next], Width, Height, [&](const int32 Beside)
			{
				if (Waiting[Beside])
				{
					Waiting[Beside] = false;
					InOutOwnerOf[Beside] = Owner;
					Front.Add(Beside);
				}
			});
		}
	}
}

float FWallHoleField::GetMasonryArea(const TConstArrayView<int32> Texels) const
{
	int32 Count = 0;
	for (const int32 Texel : Texels)
	{
		Count += GetIsMasonry(Texel) ? 1 : 0;
	}
	return Count * FMath::Square(M_TexelSize);
}

float FWallHoleField::GetStandingMasonryShare(const float FootHeight) const
{
	if (M_Texels.Num() != M_Width * M_Height)
	{
		return 1.f;
	}
	int32 All = 0;
	int32 Standing = 0;
	for (int32 Texel = 0; Texel < M_Texels.Num(); ++Texel)
	{
		if (not GetIsMasonry(Texel) || GetTexelZ(Texel / M_Width) - M_ZMin < FootHeight)
		{
			continue;
		}
		++All;
		Standing += WallHoleFieldSectionConstants::GetIsOpen(M_Texels[Texel]) ? 0 : 1;
	}
	return All > 0 ? static_cast<float>(Standing) / All : 1.f;
}

void FWallHoleField::AddLostSpans(const TBitArray<>& Solid, const TBitArray<>& Held, TArray<FWallHoleFieldIsland>& OutIslands) const
{
	using namespace WallHoleFieldSectionConstants;
	const int32 TexelCount = M_Width * M_Height;
	// Under a hull the wall is open for a moment before its top comes down; UWallTankBreachComponent decides when.
	const auto GetIsHullGap = [this](const int32 Index)
	{
		const FColor& Texel = M_Texels[Index];
		return Texel.B >= RemovedWithRim && (Texel.R < RemovedWithRim || Texel.G < RemovedWithRim);
	};
	TBitArray<> Bearing(false, TexelCount);
	for (int32 Row = 0; Row < M_Height; ++Row)
	{
		for (int32 From = 0; From < M_Width;)
		{
			const int32 First = From + Row * M_Width;
			if (not Solid[First] && not GetIsHullGap(First))
			{
				++From;
				continue;
			}
			int32 To = From;
			while (To < M_Width && (Solid[To + Row * M_Width] || GetIsHullGap(To + Row * M_Width)))
			{
				++To;
			}
			// The ends of the wall lean on the next one; a pier has an opening on both sides.
			const bool bIsPier = From > 0 && To < M_Width && (To - From) * M_TexelSize < M_SpanRule.MinPierWidth;
			if (not bIsPier)
			{
				Bearing.SetRange(First, To - From, true);
			}
			From = To;
		}
	}
	TBitArray<> Carried(false, TexelCount);
	// A window passes on the load of its lintel straight down, but no pier beside it can lean on it.
	const auto GetLeansOn = [this, &Carried](const int32 Index)
	{
		return Carried[Index] && GetIsMasonry(Index);
	};
	for (int32 Row = 0; Row < M_Height; ++Row)
	{
		const bool bSpreads = FMath::FloorToInt32(Row * M_SpanRule.SpreadPerHeight)
			!= FMath::FloorToInt32((Row - 1) * M_SpanRule.SpreadPerHeight);
		for (int32 Column = 0; Column < M_Width; ++Column)
		{
			const int32 Index = Column + Row * M_Width;
			if (not Bearing[Index])
			{
				continue;
			}
			const int32 Below = Index - M_Width;
			Carried[Index] = Row < SupportRows || Carried[Below]
				|| (bSpreads && ((Column > 0 && GetLeansOn(Below - 1)) || (Column < M_Width - 1 && GetLeansOn(Below + 1))));
		}
	}
	TBitArray<> Taken(false, TexelCount);
	const auto GetIsLost = [&Held, &Solid, &Carried, &Taken](const int32 Index)
	{
		return Held[Index] && Solid[Index] && not Carried[Index] && not Taken[Index];
	};
	TArray<int32> Stack;
	for (int32 Start = 0; Start < TexelCount; ++Start)
	{
		if (not GetIsLost(Start))
		{
			continue;
		}
		FWallHoleFieldIsland Section;
		Section.bLostItsSpan = true;
		Taken[Start] = true;
		Stack.Add(Start);
		FVector2D Sum = FVector2D::ZeroVector;
		while (not Stack.IsEmpty())
		{
			const int32 Index = Stack.Pop(EAllowShrinking::No);
			Section.Texels.Add(Index);
			Sum += GetTexelPoint(Index);
			const int32 Column = Index % M_Width;
			const int32 Neighbours[4] = {
				Column > 0 ? Index - 1 : INDEX_NONE, Column < M_Width - 1 ? Index + 1 : INDEX_NONE, Index - M_Width,
				Index + M_Width < TexelCount ? Index + M_Width : INDEX_NONE
			};
			for (const int32 Neighbour : Neighbours)
			{
				if (Neighbour >= 0 && GetIsLost(Neighbour))
				{
					Taken[Neighbour] = true;
					Stack.Add(Neighbour);
				}
			}
		}
		Section.Area = GetMasonryArea(Section.Texels);
		if (Section.Area < M_SpanRule.MinArea)
		{
			continue;
		}
		Section.CentreU = static_cast<float>(Sum.X / Section.Texels.Num());
		Section.CentreZ = static_cast<float>(Sum.Y / Section.Texels.Num());
		OutIslands.Add(MoveTemp(Section));
	}
}

TArray<int32> FWallHoleField::FindNewlyBreached(const FWallHoleField& Before) const
{
	using namespace WallHoleFieldSectionConstants;
	TArray<int32> Found;
	const bool bWasWhole = Before.M_Texels.Num() != M_Texels.Num();
	for (int32 Texel = 0; Texel < M_Texels.Num(); ++Texel)
	{
		if (M_Texels[Texel].B >= Removed && (bWasWhole || not GetIsOpen(Before.M_Texels[Texel])))
		{
			Found.Add(Texel);
		}
	}
	return Found;
}

TArray<int32> FWallHoleField::FindStandingAbove(const TFunctionRef<float(float)> GetCutZ) const
{
	using namespace WallHoleFieldSectionConstants;
	TArray<int32> Found;
	const bool bIsWhole = M_Texels.Num() != M_Width * M_Height;
	for (int32 Column = 0; Column < M_Width; ++Column)
	{
		const float CutZ = GetCutZ(GetTexelU(Column));
		for (int32 Row = 0; Row < M_Height; ++Row)
		{
			const int32 Texel = Column + Row * M_Width;
			if (GetTexelZ(Row) > CutZ && (bIsWhole || not GetIsOpen(M_Texels[Texel])))
			{
				Found.Add(Texel);
			}
		}
	}
	return Found;
}

void FWallHoleField::RemoveSection(const TConstArrayView<int32> Texels)
{
	using namespace WallHoleFieldSectionConstants;
	if (Texels.IsEmpty())
	{
		return;
	}
	EnsureTexels();
	TBitArray<> Section(false, M_Texels.Num());
	for (const int32 Texel : Texels)
	{
		Section[Texel] = true;
	}
	const TArray<float> Distances = GetDistances(Section, M_Width, M_Height);
	for (int32 Texel = 0; Texel < M_Texels.Num(); ++Texel)
	{
		FColor& Stored = M_Texels[Texel];
		if (Section[Texel])
		{
			Stored = FColor(MAX_uint8, MAX_uint8, MAX_uint8, Stored.A);
			continue;
		}
		Stored.B = FMath::Max(Stored.B, EncodeField(-Distances[Texel] * M_TexelSize / WallEdgeScale));
	}
	RemoveLeftRims();
}

void FWallHoleField::RemoveLeftRims()
{
	using namespace WallHoleFieldSectionConstants;
	// The edge around an opening belongs to no section. Where the wall behind it fell as well it would hang there as a thread.
	TBitArray<> Solid(false, M_Texels.Num());
	for (int32 Texel = 0; Texel < M_Texels.Num(); ++Texel)
	{
		const FColor& Stored = M_Texels[Texel];
		Solid[Texel] = Stored.B < RemovedWithRim && (Stored.R < RemovedWithRim || Stored.G < RemovedWithRim);
	}
	const TArray<float> Distances = GetDistances(Solid, M_Width, M_Height);
	const int32 FootRows = FMath::CeilToInt32(FootHeight / M_TexelSize);
	for (int32 Texel = FootRows * M_Width; Texel < M_Texels.Num(); ++Texel)
	{
		if (Distances[Texel] * M_TexelSize > WidestRim)
		{
			M_Texels[Texel] = FColor(MAX_uint8, MAX_uint8, MAX_uint8, M_Texels[Texel].A);
		}
	}
}

FBox FWallHoleField::GetMeshBox(const FBox2D& Stretch) const
{
	FBox Box(ForceInit);
	const auto AddPoint = [this, &Box, &Stretch](const float U)
	{
		for (const float Side : {-1.f, 1.f})
		{
			FVector Normal;
			Box += GetMeshPoint(U, Stretch.Min.Y, Side, Normal);
			Box += GetMeshPoint(U, Stretch.Max.Y, Side, Normal);
		}
	};
	AddPoint(Stretch.Min.X);
	AddPoint(Stretch.Max.X);
	// Round a corner of the wall.
	for (const float Corner : M_PathDistances)
	{
		if (Corner > Stretch.Min.X && Corner < Stretch.Max.X)
		{
			AddPoint(Corner);
		}
	}
	return Box;
}

void FWallHoleField::CutChunks(const TConstArrayView<int32> Texels, const int32 WantedChunks, const int32 Seed,
                               TArray<FWallHoleFieldChunk>& OutChunks) const
{
	using namespace WallHoleFieldSectionConstants;
	TArray<int32> Masonry;
	Masonry.Reserve(Texels.Num());
	for (const int32 Texel : Texels)
	{
		if (GetIsMasonry(Texel))
		{
			Masonry.Add(Texel);
		}
	}
	if (Masonry.IsEmpty() || WantedChunks <= 0)
	{
		return;
	}
	FRandomStream Random(Seed);
	TArray<FVector2D> Samples;
	const int32 Stride = FMath::DivideAndRoundUp(Masonry.Num(), MaxSeedSamples);
	for (int32 Index = 0; Index < Masonry.Num(); Index += Stride)
	{
		Samples.Add(GetTexelPoint(Masonry[Index]));
	}
	const TArray<FVector2D> Seeds = SpreadSeeds(Samples, WantedChunks, Random);
	const FVector2D Phase(Random.FRandRange(0.f, UE_TWO_PI), Random.FRandRange(0.f, UE_TWO_PI));
	TArray<int32> OwnerOf;
	OwnerOf.Init(INDEX_NONE, M_Width * M_Height);
	for (const int32 Texel : Masonry)
	{
		const FVector2D Point = GetTexelPoint(Texel);
		const FVector2D Wandered(Point.X + BorderWander * FMath::Sin(Point.Y * WanderPerCm + Phase.X),
		                         Point.Y + BorderWander * FMath::Sin(Point.X * WanderPerCm + Phase.Y));
		int32 Nearest = 0;
		double NearestDistance = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Seeds.Num(); ++Index)
		{
			const double Distance = FMath::Square(Wandered.X - Seeds[Index].X)
				+ FMath::Square((Wandered.Y - Seeds[Index].Y) * HeightWeight);
			if (Distance < NearestDistance)
			{
				NearestDistance = Distance;
				Nearest = Index;
			}
		}
		OwnerOf[Texel] = Nearest;
	}
	int32 PieceCount = Seeds.Num();
	JoinLumps(Masonry, FMath::CeilToInt32(MinChunkArea / FMath::Square(M_TexelSize)), M_Width, M_Height, OwnerOf, PieceCount);
	TBitArray<> Free(false, M_Width * M_Height);
	for (const int32 Texel : Texels)
	{
		Free[Texel] = not GetIsMasonry(Texel);
	}
	SpreadOwners(Masonry, Free, M_Width, M_Height, OwnerOf);
	// The wall of a piece, and everything it shows. The mask has to hold all of the second: what touches the border of
	// the texture repeats over the whole wall beyond it (strips of the upper floors hung on the pieces from the ground).
	TArray<FBox2D> Stretches;
	Stretches.Init(FBox2D(ForceInit), PieceCount);
	TArray<FIntRect> Shown;
	Shown.Init(FIntRect(M_Width, M_Height, -1, -1), PieceCount);
	TArray<int32> Counts;
	Counts.Init(0, PieceCount);
	for (const int32 Texel : Texels)
	{
		const int32 Owner = OwnerOf[Texel];
		if (Owner == INDEX_NONE)
		{
			continue;
		}
		Shown[Owner].Include(FIntPoint(Texel % M_Width, Texel / M_Width));
		if (GetIsMasonry(Texel))
		{
			Stretches[Owner] += GetTexelPoint(Texel);
			++Counts[Owner];
		}
	}
	const int32 Margin = FMath::CeilToInt32(ChunkEdgeScale / M_TexelSize) + 2;
	const bool bIsWhole = M_Texels.Num() != M_Width * M_Height;
	for (int32 Index = 0; Index < PieceCount; ++Index)
	{
		const float Area = Counts[Index] * FMath::Square(M_TexelSize);
		if (Area < MinChunkArea)
		{
			continue;
		}
		const FBox2D& Stretch = Stretches[Index];
		const int32 ColumnFrom = FMath::Max(0, Shown[Index].Min.X - Margin);
		const int32 ColumnTo = FMath::Min(M_Width, Shown[Index].Max.X + 1 + Margin);
		const int32 RowFrom = FMath::Max(0, Shown[Index].Min.Y - Margin);
		const int32 RowTo = FMath::Min(M_Height, Shown[Index].Max.Y + 1 + Margin);
		FWallHoleFieldChunk& Chunk = OutChunks.AddDefaulted_GetRef();
		Chunk.Width = ColumnTo - ColumnFrom;
		Chunk.Height = RowTo - RowFrom;
		Chunk.Area = Area;
		Chunk.Bounds = GetMeshBox(Stretch);
		Chunk.Map = FLinearColor(M_UMin + ColumnFrom * M_TexelSize, M_ZMin + RowFrom * M_TexelSize,
		                         1.f / (Chunk.Width * M_TexelSize), 1.f / (Chunk.Height * M_TexelSize));
		TBitArray<> Inside(false, Chunk.Width * Chunk.Height);
		TBitArray<> Outside(false, Chunk.Width * Chunk.Height);
		for (int32 Cell = 0; Cell < Chunk.Width * Chunk.Height; ++Cell)
		{
			const int32 Texel = ColumnFrom + Cell % Chunk.Width + (RowFrom + Cell / Chunk.Width) * M_Width;
			const bool bIsInside = OwnerOf[Texel] == Index;
			Inside[Cell] = bIsInside;
			Outside[Cell] = not bIsInside;
		}
		const TArray<float> ToInside = GetDistances(Inside, Chunk.Width, Chunk.Height);
		const TArray<float> ToOutside = GetDistances(Outside, Chunk.Width, Chunk.Height);
		Chunk.Texels.SetNumUninitialized(Inside.Num());
		for (int32 Cell = 0; Cell < Inside.Num(); ++Cell)
		{
			const int32 Texel = ColumnFrom + Cell % Chunk.Width + (RowFrom + Cell / Chunk.Width) * M_Width;
			FColor Value = bIsWhole ? FColor(0, 0, 0, 0) : M_Texels[Texel];
			const float Cells = Inside[Cell] ? 0.5f - ToOutside[Cell] : ToInside[Cell] - 0.5f;
			Value.B = FMath::Max(Value.B, EncodeField(Cells * M_TexelSize / ChunkEdgeScale));
			Chunk.Texels[Cell] = Value;
		}
	}
}
