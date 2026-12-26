// Copyright (C) Bas Blokzijl - All rights reserved.

// An attack on rows: what lies already must not move while the player draws on.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderRow.h"

namespace WorldBuilderAttack8RowsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Many = 1000;

	double GetHilly(const FVector2D& Place)
	{
		constexpr double WaveCm = 1500.0;
		constexpr double HeightCm = 300.0;
		return (FMath::Sin(Place.X / WaveCm) + FMath::Cos(Place.Y / WaveCm)) * HeightCm;
	}

	/** @return The number of the first piece that is not where it was, or INDEX_NONE; the last one may still turn with the mouse. */
	int32 FindMoved(const TArray<FWorldBuilderRowPiece>& Before, const TArray<FWorldBuilderRowPiece>& After)
	{
		constexpr double ToleranceCm = 0.1;
		constexpr float ToleranceDegrees = 0.1f;
		for (int32 Index = 0; Index < Before.Num() - 1; ++Index)
		{
			const bool bIsSame = After.IsValidIndex(Index) && After[Index].Position.Equals(Before[Index].Position, ToleranceCm)
				&& FMath::Abs(FMath::FindDeltaAngleDegrees(After[Index].Yaw, Before[Index].Yaw)) < ToleranceDegrees;
			if (not bIsSame)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack8RowStaysTest, "RTS.WorldBuilder.Attack8.RowStaysWhileDrawing",
	WorldBuilderAttack8RowsPrivate::Flags)

/**
 * The player draws a row with a wandering hand over hills, frame by frame. The walls and trees that lie there already stay
 * where they are; if they jumped, the row could never be put where the player wants it.
 */
bool FWorldBuilderAttack8RowStaysTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack8RowsPrivate;
	FWorldBuilderRowKind Wall;
	Wall.Foot = FBox2D(FVector2D(0.0, -20.0), FVector2D(400.0, 20.0));
	Wall.bIsJoined = true;
	Wall.bLeans = true;
	FWorldBuilderRowKind Tree;
	Tree.Foot = FBox2D(FVector2D(-150.0, -250.0), FVector2D(150.0, 250.0));
	Tree.Yaw = 30.f;
	constexpr int32 Frames = 120;
	constexpr double MostTurn = 0.5;
	for (const int32 Seed : {11, 12, 13, 14, 15, 16, 17, 18})
	{
		const FRandomStream Random(Seed);
		const FWorldBuilderRowKind& Kind = Seed % 2 == 0 ? Wall : Tree;
		TArray<FVector2D> Path = {FVector2D::ZeroVector};
		double Heading = Random.FRandRange(0.f, UE_TWO_PI);
		TArray<FWorldBuilderRowPiece> Pieces = WorldBuilderRows::Lay(Path, Kind, {}, Many, GetHilly);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Heading += Random.FRandRange(-MostTurn, MostTurn);
			const FVector2D Step = FVector2D(FMath::Cos(Heading), FMath::Sin(Heading)) * Random.FRandRange(30.f, 300.f);
			const int32 PointsBefore = Path.Num();
			WorldBuilderRows::Extend(Path, Path.Last() + Step, Kind);
			const TArray<FWorldBuilderRowPiece> Longer = WorldBuilderRows::Lay(Path, Kind, {}, Many, GetHilly);
			// Coming back beside an earlier part of the line makes it shorter, which is meant.
			const int32 Moved = Path.Num() > PointsBefore ? FindMoved(Pieces, Longer) : INDEX_NONE;
			if (Moved != INDEX_NONE)
			{
				AddError(FString::Printf(TEXT("seed %d, frame %d: piece %d of %d moved"), Seed, Frame, Moved, Pieces.Num()));
				return true;
			}
			Pieces = Longer;
		}
		TestTrue(FString::Printf(TEXT("seed %d: a row was laid"), Seed), Pieces.Num() > 5);
	}
	return true;
}

#endif
