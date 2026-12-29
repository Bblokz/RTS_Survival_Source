// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallFallSettings.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleField.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallSectionFallMotion.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallSectionFallSubsystem.h"

// A straight wall of 9 x 7 m along Y, 60 cm thick, as BP_BerlinRuin_B2.
namespace WallSectionFallTests
{
	constexpr float Length = 900.f;
	constexpr float Height = 700.f;
	constexpr float MinArea = 12000.f;

	FWallHoleField MakeWall(const bool bWithRule = true)
	{
		FWallHoleField Field;
		constexpr float Thickness = 60.f;
		constexpr float TexelSize = 6.f;
		constexpr int32 MaxTexels = 512;
		Field.Init({FVector2D(0., -Length / 2.), FVector2D(0., Length / 2.)}, Thickness, 0.f, Height, TexelSize, MaxTexels);
		FWallHoleFieldSpanRule Rule;
		Rule.MinArea = bWithRule ? MinArea : 0.f;
		Field.SetSpanRule(Rule);
		return Field;
	}

	void Shoot(FWallHoleField& Field, const float U, const float Z, const float Radius = 70.f)
	{
		constexpr bool bFront = true;
		Field.AddHole({U, Z, Radius, Radius}, bFront);
	}

	/** @brief A row of shell holes, side by side. */
	void ShootRow(FWallHoleField& Field, const float From, const float To, const float Z)
	{
		constexpr float Step = 60.f;
		for (float U = From; U <= To; U += Step)
		{
			Shoot(Field, U, Z);
		}
	}

	/** @brief Takes out everything that falls. @return Sections of at least the rule's size. */
	int32 Settle(FWallHoleField& Field)
	{
		int32 Sections = 0;
		constexpr int32 MaxRounds = 4;
		for (int32 Round = 0; Round < MaxRounds; ++Round)
		{
			TArray<FWallHoleFieldIsland> Islands;
			Field.FindUnsupportedIslands(Islands);
			int32 Now = 0;
			for (const FWallHoleFieldIsland& Island : Islands)
			{
				if (not Island.bIsSlivers && Field.GetMasonryArea(Island.Texels) >= MinArea)
				{
					Field.RemoveSection(Island.Texels);
					++Now;
					continue;
				}
				Field.RemoveIsland(Island);
			}
			Sections += Now;
			if (Now == 0)
			{
				break;
			}
		}
		return Sections;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallSectionSpanTest, "RTS.Environment.WallSections.LostSpan",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWallSectionSpanTest::RunTest(const FString& Parameters)
{
	using namespace WallSectionFallTests;
	constexpr bool bFront = true;
	{
		FWallHoleField Field = MakeWall();
		TestEqual(TEXT("an intact wall stands"), Settle(Field), 0);
		Shoot(Field, 450.f, 250.f);
		TestEqual(TEXT("one hole takes nothing with it"), Settle(Field), 0);
		TestFalse(TEXT("wall above one hole stands"), Field.GetIsRemoved(450.f, 420.f, bFront));
	}
	{
		FWallHoleField Field = MakeWall();
		ShootRow(Field, 270.f, 630.f, 200.f);
		TestTrue(TEXT("over a wide gap a section comes down"), Settle(Field) > 0);
		TestTrue(TEXT("wall over the middle of the gap is gone"), Field.GetIsRemoved(450.f, 350.f, bFront));
		TestFalse(TEXT("wall beside the gap stands"), Field.GetIsRemoved(60.f, 350.f, bFront));
		TestFalse(TEXT("the far top corner stands"), Field.GetIsRemoved(840.f, 650.f, bFront));
		TestTrue(TEXT("a section does not use up the shell hole budget"),
		         Field.GetRemovedArea(false) < Field.GetRemovedArea(true) - MinArea);
		TestEqual(TEXT("then it is quiet"), Settle(Field), 0);
		// The next shells take the wall beside it; nothing may hang on between the two sections.
		ShootRow(Field, 690.f, 810.f, 200.f);
		(void)Settle(Field);
		int32 Threads = 0;
		constexpr float Step = 6.f;
		for (float Z = 300.f; Z < Height; Z += Step)
		{
			float Standing = 0.f;
			for (float U = Step; U < Length; U += Step)
			{
				const bool bStands = not Field.GetIsRemoved(U, Z, bFront);
				Threads += not bStands && Standing > 0.f && Standing < 20.f ? 1 : 0;
				Standing = bStands ? Standing + Step : 0.f;
			}
		}
		TestTrue(FString::Printf(TEXT("no threads of wall are left (%d)"), Threads), Threads <= 3);
	}
	{
		FWallHoleField Field = MakeWall(false);
		ShootRow(Field, 270.f, 630.f, 200.f);
		TestEqual(TEXT("walls without the rule keep it"), Settle(Field), 0);
		TestFalse(TEXT("nothing above the gap went"), Field.GetIsRemoved(450.f, 420.f, bFront));
	}
	{
		// A pier of 40 cm between two gaps does not hold up what is above it; one of 1.5 m does.
		FWallHoleField Thin = MakeWall();
		Thin.AddHole({200.f, 200.f, 150.f, 150.f}, bFront);
		Thin.AddHole({540.f, 200.f, 150.f, 150.f}, bFront);
		FWallHoleField Thick = MakeWall();
		Thick.AddHole({160.f, 200.f, 110.f, 110.f}, bFront);
		Thick.AddHole({620.f, 200.f, 110.f, 110.f}, bFront);
		TestTrue(TEXT("a thin pier gives way"), Settle(Thin) > 0);
		(void)Settle(Thick);
		TestFalse(TEXT("over a wide pier the wall stands"), Thick.GetIsRemoved(390.f, 500.f, bFront));
	}
	{
		// A window (U 500-620, Z 250-450) beside a pier that is shot away below.
		FWallHoleField Field = MakeWall();
		const TSharedRef<TBitArray<>> Masonry = MakeShared<TBitArray<>>(true, Field.GetColumnCount() * Field.GetRowCount());
		for (int32 Texel = 0; Texel < Masonry->Num(); ++Texel)
		{
			const FVector2D Point = Field.GetTexelPoint(Texel);
			(*Masonry)[Texel] = Point.X < 500. || Point.X > 620. || Point.Y < 250. || Point.Y > 450.;
		}
		Field.SetMasonry(Masonry);
		TestEqual(TEXT("a window alone brings nothing down"), Settle(Field), 0);
		ShootRow(Field, 270.f, 450.f, 200.f);
		TestTrue(TEXT("the pier over the gap falls"), Settle(Field) > 0);
		TestTrue(TEXT("it does not lean on the window"), Field.GetIsRemoved(475.f, 330.f, bFront));
		TestFalse(TEXT("the pier behind the window stands"), Field.GetIsRemoved(700.f, 330.f, bFront));
	}
	{
		// The host adds holes one by one, a guest that joins gets all at once.
		FWallHoleField OneByOne = MakeWall();
		for (float U = 270.f; U <= 630.f; U += 60.f)
		{
			Shoot(OneByOne, U, 200.f);
			(void)Settle(OneByOne);
		}
		FWallHoleField AtOnce = MakeWall();
		ShootRow(AtOnce, 270.f, 630.f, 200.f);
		(void)Settle(AtOnce);
		const float Difference = FMath::Abs(OneByOne.GetRemovedArea() - AtOnce.GetRemovedArea());
		TestTrue(FString::Printf(TEXT("about the same wall is left (%.1f m2 apart)"), Difference / 10000.f), Difference < 25000.f);
	}
	{
		// The gap under a hull waits for the tank's own rule.
		FWallHoleField Field = MakeWall();
		FWallHoleFieldBreach Breach;
		Breach.UMin = 250.f;
		Breach.UMax = 650.f;
		Field.AddBreach(Breach);
		TestEqual(TEXT("the wall over a hull is not taken twice"), Settle(Field), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallSectionChunksTest, "RTS.Environment.WallSections.Pieces",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWallSectionChunksTest::RunTest(const FString& Parameters)
{
	using namespace WallSectionFallTests;
	FWallHoleField Field = MakeWall();
	Shoot(Field, 200.f, 500.f);
	const TArray<int32> Texels = Field.FindStandingAbove([](float) { return 350.f; });
	const float Area = Field.GetMasonryArea(Texels);
	constexpr int32 Seed = 7;
	constexpr int32 Wanted = 8;
	TArray<FWallHoleFieldChunk> Pieces;
	Field.CutChunks(Texels, Wanted, Seed, Pieces);
	TArray<FWallHoleFieldChunk> Again;
	Field.CutChunks(Texels, Wanted, Seed, Again);
	TestTrue(TEXT("breaks into several pieces"), Pieces.Num() >= 5 && Pieces.Num() <= Wanted);
	TestEqual(TEXT("the same way every time"), Again.Num(), Pieces.Num());
	float Sum = 0.f;
	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		const FWallHoleFieldChunk& Piece = Pieces[Index];
		Sum += Piece.Area;
		TestTrue(TEXT("same mask"), Again.IsValidIndex(Index) && Again[Index].Texels == Piece.Texels);
		TestEqual(TEXT("mask size"), Piece.Texels.Num(), Piece.Width * Piece.Height);
		TestTrue(TEXT("lies in the section"), Piece.Bounds.Min.Z >= 340. && Piece.Bounds.Max.Z <= Height + 1.);
		TestTrue(TEXT("as thick as the wall"), FMath::IsNearlyEqual(Piece.Bounds.GetSize().X, 60., 1.));
		TestTrue(TEXT("its left border is cut away"), Piece.Map.R <= 0.f || Piece.Texels[0].B >= 128);
	}
	TestTrue(TEXT("together they are the section"), Sum > Area * 0.93f && Sum <= Area * 1.001f);
	Field.RemoveSection(Texels);
	TestTrue(TEXT("little stands of the upper half"), Field.GetStandingMasonryShare(360.f) < 0.01f);
	TestTrue(TEXT("the lower half stands"), Field.GetStandingMasonryShare(0.f) > 0.4f);
	return true;
}

namespace WallSectionFallTests
{
	// Two storeys with three windows each, as BP_BerlinRuin_B2_Facade2St.
	FWallHoleField MakeWindowWall()
	{
		FWallHoleField Field = MakeWall();
		const TSharedRef<TBitArray<>> Masonry = MakeShared<TBitArray<>>(true, Field.GetColumnCount() * Field.GetRowCount());
		for (int32 Texel = 0; Texel < Masonry->Num(); ++Texel)
		{
			const FVector2D Point = Field.GetTexelPoint(Texel);
			const double Bay = FMath::Fmod(Point.X, 300.);
			const double Storey = FMath::Fmod(Point.Y, 350.);
			(*Masonry)[Texel] = Bay < 90. || Bay > 210. || Storey < 90. || Storey > 260.;
		}
		Field.SetMasonry(Masonry);
		return Field;
	}

	struct FPieceLook
	{
		// Border cells of the mask that are not cut away and not at the edge of the wall itself.
		int32 OpenBorder = 0;
		// Separate runs of wall.
		int32 Lumps = 0;
	};

	FPieceLook LookAt(const FWallHoleField& Field, const FWallHoleFieldChunk& Piece)
	{
		// The shader's noise eats up to this far into the mask, and broken rebar shows further still.
		constexpr uint8 WhollyCut = 250;
		constexpr uint8 Cut = 128;
		const FVector2D First = Field.GetTexelPoint(0);
		const double Size = Field.GetTexelPoint(1).X - First.X;
		const int32 ColumnFrom = FMath::RoundToInt32((Piece.Map.R - First.X) / Size + 0.5);
		const int32 RowFrom = FMath::RoundToInt32((Piece.Map.G - First.Y) / Size + 0.5);
		FPieceLook Look;
		TArray<int32> Wall;
		TBitArray<> Open(false, Piece.Texels.Num());
		for (int32 Cell = 0; Cell < Piece.Texels.Num(); ++Cell)
		{
			const int32 Column = Cell % Piece.Width;
			const int32 Row = Cell / Piece.Width;
			const bool bRepeats = (Column == 0 && ColumnFrom > 0) || (Row == 0 && RowFrom > 0)
				|| (Column == Piece.Width - 1 && ColumnFrom + Piece.Width < Field.GetColumnCount())
				|| (Row == Piece.Height - 1 && RowFrom + Piece.Height < Field.GetRowCount());
			Look.OpenBorder += bRepeats && Piece.Texels[Cell].B < WhollyCut ? 1 : 0;
			const int32 Texel = ColumnFrom + Column + (RowFrom + Row) * Field.GetColumnCount();
			if (Piece.Texels[Cell].B < Cut && Field.GetMasonryArea(MakeArrayView(&Texel, 1)) > 0.f)
			{
				Wall.Add(Cell);
				Open[Cell] = true;
			}
		}
		for (const int32 Start : Wall)
		{
			if (not Open[Start])
			{
				continue;
			}
			++Look.Lumps;
			TArray<int32> Run = {Start};
			Open[Start] = false;
			while (not Run.IsEmpty())
			{
				const int32 Cell = Run.Pop();
				const int32 Column = Cell % Piece.Width;
				for (const int32 Beside : {Column > 0 ? Cell - 1 : INDEX_NONE, Column < Piece.Width - 1 ? Cell + 1 : INDEX_NONE,
				                           Cell - Piece.Width, Cell + Piece.Width})
				{
					if (Piece.Texels.IsValidIndex(Beside) && Open[Beside])
					{
						Open[Beside] = false;
						Run.Add(Beside);
					}
				}
			}
		}
		return Look;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallSectionWindowsTest, "RTS.Environment.WallSections.PiecesBetweenWindows",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWallSectionWindowsTest::RunTest(const FString& Parameters)
{
	using namespace WallSectionFallTests;
	const FWallHoleField Field = MakeWindowWall();
	const TArray<int32> Whole = Field.FindStandingAbove([](float) { return -1.f; });
	// What a hull pushes out: a strip of the ground floor. Its pieces must not show anything of the storey above.
	TArray<int32> Strip;
	for (const int32 Texel : Whole)
	{
		const FVector2D Point = Field.GetTexelPoint(Texel);
		if (Point.X > 200. && Point.X < 640. && Point.Y < 250.)
		{
			Strip.Add(Texel);
		}
	}
	const TArray<int32> Upper = Field.FindStandingAbove([](float) { return 250.f; });
	struct FCut
	{
		const TCHAR* Name;
		const TArray<int32>& Texels;
		int32 Wanted;
	};
	for (const FCut& Cut : {FCut{TEXT("pushed strip"), Strip, 6}, FCut{TEXT("upper storey"), Upper, 13}, FCut{TEXT("whole wall"), Whole, 14}})
	{
		int32 OpenBorder = 0;
		int32 Broken = 0;
		float LeastArea = 1.f;
		constexpr int32 Seeds = 12;
		for (int32 Seed = 0; Seed < Seeds; ++Seed)
		{
			TArray<FWallHoleFieldChunk> Pieces;
			Field.CutChunks(Cut.Texels, Cut.Wanted, Seed, Pieces);
			float Area = 0.f;
			for (const FWallHoleFieldChunk& Piece : Pieces)
			{
				const FPieceLook Look = LookAt(Field, Piece);
				OpenBorder += Look.OpenBorder;
				Broken += Look.Lumps != 1 ? 1 : 0;
				Area += Piece.Area;
			}
			LeastArea = FMath::Min(LeastArea, Area / Field.GetMasonryArea(Cut.Texels));
		}
		TestEqual(FString::Printf(TEXT("%s: nothing at the border of a mask shows, it would repeat over the wall"), Cut.Name), OpenBorder, 0);
		TestEqual(FString::Printf(TEXT("%s: every piece is one lump of wall"), Cut.Name), Broken, 0);
		TestTrue(FString::Printf(TEXT("%s: the pieces are the whole section (%.2f)"), Cut.Name, LeastArea), LeastArea > 0.93f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallSectionMotionTest, "RTS.Environment.WallSections.Motion",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWallSectionMotionTest::RunTest(const FString& Parameters)
{
	using namespace WallSectionFallTests;
	constexpr float Frame = 1.f / 30.f;
	constexpr float Ground = 100.f;
	constexpr int32 PiecesPerRow = 4;
	const FTransform Wall(FRotator(0., 90., 0.), FVector(1000., 2000., Ground));
	TArray<FBox> Pieces;
	TArray<float> Grounds;
	for (int32 Index = 0; Index < PiecesPerRow * 2; ++Index)
	{
		const FVector Low(-30., -300. + (Index % PiecesPerRow) * 150., 300. + (Index / PiecesPerRow) * 200.);
		Pieces.Emplace(Low, Low + FVector(60., 150., 200.));
		Grounds.Add(Ground);
	}
	const FVector Direction = FVector(0., -1., 0.);
	for (const EWallFallKind Kind : {EWallFallKind::Loose, EWallFallKind::Overhead, EWallFallKind::Pushed, EWallFallKind::Toppled})
	{
		const FString Name = FString::Printf(TEXT("kind %d: "), int32(Kind));
		FWallSectionFallMotion::FSetup Setup;
		Setup.Kind = Kind;
		Setup.Wall = Wall;
		Setup.Direction = Direction;
		Setup.PushVelocity = Kind == EWallFallKind::Pushed ? Direction * 300. : FVector::ZeroVector;
		Setup.CrackSeconds = 0.4f;
		Setup.Seed = 3;
		FWallSectionFallMotion Motion;
		Motion.Start(Pieces, Grounds, Setup);
		TestTrue(Name + TEXT("starts where the wall stands"), Motion.GetMeshTransform(0).GetLocation().Equals(Wall.GetLocation(), 1.));
		TArray<FWallFallHull> Hulls;
		if (Kind == EWallFallKind::Overhead)
		{
			FWallFallHull& Hull = Hulls.AddDefaulted_GetRef();
			Hull.Centre = FVector(1000., 2000., Ground + 125.);
			Hull.Forward = Direction;
			Hull.HalfSize = FVector(300., 170., 125.);
		}
		TArray<FWallFallHit> Hits;
		float Seconds = 0.f;
		double DeepestInHull = 0.;
		while (not Motion.GetIsDone() && Seconds < 12.f)
		{
			Motion.Advance(Frame, Hulls, Hits);
			Seconds += Frame;
			for (int32 Piece = 0; Piece < Motion.Num(); ++Piece)
			{
				const FVector Middle = Motion.GetWorldBox(Piece).GetCenter();
				const bool bInHull = not Hulls.IsEmpty() && FMath::Abs(Middle.X - 1000.) < 170. && FMath::Abs(Middle.Y - 2000.) < 300.;
				DeepestInHull = bInHull ? FMath::Max(DeepestInHull, Ground + 250. - Middle.Z) : DeepestInHull;
			}
		}
		TestTrue(Name + FString::Printf(TEXT("ends (%.1f s)"), Seconds), Motion.GetIsDone() && Seconds < 7.f);
		int32 Landings = 0;
		int32 OnHull = 0;
		float FootSpeed = 0.f;
		float TopSpeed = 0.f;
		for (const FWallFallHit& Hit : Hits)
		{
			OnHull += Hit.bOnHull ? 1 : 0;
			if (Hit.bOnHull || Hit.bIsSlam)
			{
				continue;
			}
			++Landings;
			if (Kind == EWallFallKind::Toppled)
			{
				TestTrue(Name + TEXT("landing speed is positive"), Hit.Speed > 0.f);
				float& RowSpeed = Hit.Piece < PiecesPerRow ? FootSpeed : TopSpeed;
				RowSpeed += Hit.Speed;
			}
		}
		TestEqual(Name + TEXT("every piece lands once"), Landings, Pieces.Num());
		if (Kind == EWallFallKind::Toppled)
		{
			TestTrue(Name + TEXT("the top row lands faster on average than the foot"), TopSpeed > FootSpeed);
		}
		TestTrue(Name + FString::Printf(TEXT("a tank under it is hit, not cut through (%.0f cm deep)"), DeepestInHull),
		         Kind != EWallFallKind::Overhead || (OnHull > 0 && DeepestInHull < 90.));
		FVector Middle = FVector::ZeroVector;
		for (int32 Piece = 0; Piece < Motion.Num(); ++Piece)
		{
			Middle += Motion.GetWorldBox(Piece).GetCenter() / Motion.Num();
		}
		const double Along = (Middle - Wall.GetLocation()) | Direction;
		TestTrue(Name + FString::Printf(TEXT("falls the way it was hit (%.0f cm)"), Along), Along > (Kind == EWallFallKind::Toppled ? 150. : 5.));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallSectionOnTankTest, "RTS.Environment.WallSections.OnTank",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWallSectionOnTankTest::RunTest(const FString& Parameters)
{
	constexpr float Frame = 1.f / 60.f;
	constexpr double HalfWidth = 190.;
	constexpr double Roof = 280.;
	FWallFallHull Hull;
	Hull.HalfSize = FVector(340., HalfWidth, Roof * 0.5);
	Hull.Centre = FVector(0., 0., Roof * 0.5);
	Hull.Velocity = FVector(250., 0., 0.);
	const FBox Slab(FVector(-30., -120., -100.), FVector(30., 120., 100.));
	// From the middle of the roof to a piece that only brushes the side.
	for (const double Beside : {5., 100., 170., 215., 260.})
	{
		float Longest = 0.f;
		float LongestStill = 0.f;
		float LongestStand = 0.f;
		double Highest = 0.;
		constexpr int32 Seeds = 16;
		for (int32 Seed = 0; Seed < Seeds; ++Seed)
		{
			FWallFallHull Tank = Hull;
			FWallSectionFallMotion::FSetup Setup;
			Setup.Kind = EWallFallKind::Overhead;
			Setup.Wall = FTransform(FVector(60., Beside, 480.));
			Setup.CrackSeconds = 0.f;
			Setup.Seed = Seed;
			FWallSectionFallMotion Motion;
			Motion.Start({Slab}, {0.f}, Setup);
			TArray<FWallFallHit> Hits;
			float Seconds = 0.f;
			float Still = 0.f;
			float Stand = 0.f;
			double Before = Motion.GetWorldBox(0).GetCenter().Z;
			const double Start = Before;
			while (not Motion.GetHasLanded(0) && Seconds < 7.f)
			{
				Tank.Centre += Tank.Velocity * Frame;
				Motion.Advance(Frame, {Tank}, Hits);
				Seconds += Frame;
				const FVector Middle = Motion.GetWorldBox(0).GetCenter();
				Highest = FMath::Max(Highest, Middle.Z - Start);
				// Beside the tank nothing holds it.
				const bool bHangs = Motion.GetIsMoving(0) && FMath::Abs(Middle.Y) > HalfWidth + 25. && (Before - Middle.Z) / Frame < 60.;
				Still = bHangs ? Still + Frame : 0.f;
				LongestStill = FMath::Max(LongestStill, Still);
				// Lying flat its middle is 30 cm over the roof.
				const bool bStands = Motion.GetIsMoving(0) && not Hits.IsEmpty() && Middle.Z > Roof + 75. && (Before - Middle.Z) / Frame < 60.;
				Stand = bStands ? Stand + Frame : 0.f;
				LongestStand = FMath::Max(LongestStand, Stand);
				Before = Middle.Z;
			}
			Longest = FMath::Max(Longest, Seconds);
		}
		const FString Name = FString::Printf(TEXT("%.0f cm beside the middle: "), Beside);
		TestTrue(Name + FString::Printf(TEXT("is down after %.2f s"), Longest), Longest < 2.6f);
		TestTrue(Name + FString::Printf(TEXT("hangs beside the tank for %.2f s"), LongestStill), LongestStill < 0.3f);
		TestTrue(Name + FString::Printf(TEXT("stands on the tank for %.2f s"), LongestStand), LongestStand < 0.2f);
		UE_LOG(LogTemp, Display, TEXT("RTS_ON_TANK %s stands %.2f hangs %.2f down %.2f"), *Name, LongestStand, LongestStill, Longest);
		TestTrue(Name + FString::Printf(TEXT("is not thrown up (%.0f cm)"), Highest), Highest < 20.);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallSectionShareTest, "RTS.Environment.WallSections.PieceShare",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWallSectionShareTest::RunTest(const FString&)
{
	constexpr int32 Wanted = 14;
	TestEqual(TEXT("a lone fall gets all it wants"), UWallSectionFallSubsystem::GetPieceShare(Wanted, 72), Wanted);
	TestEqual(TEXT("nothing free, no pieces"), UWallSectionFallSubsystem::GetPieceShare(Wanted, 0), 0);
	TestEqual(TEXT("the last free piece is used"), UWallSectionFallSubsystem::GetPieceShare(Wanted, 1), 1);
	int32 Free = 72;
	for (int32 Wall = 0; Wall < 8; ++Wall)
	{
		const int32 Share = UWallSectionFallSubsystem::GetPieceShare(Wanted, Free);
		TestTrue(FString::Printf(TEXT("wall %d of eight in the same moment has pieces"), Wall + 1), Share > 0);
		Free -= Share;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallSectionGroundSmokeSharesTest, "RTS.Environment.WallSections.GroundSmoke.Shares",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWallSectionGroundSmokeSharesTest::RunTest(const FString&)
{
	FWallGroundSmoke Settings;
	Settings.System = NewObject<UNiagaraSystem>();
	constexpr int32 NoClouds = 0;
	constexpr float Speed = 420.f;
	constexpr float SmallPiece = 1.f;
	double Owed = 0.;
	const FWallGroundSmokePlan SingleLanding = FWallGroundSmoke::GetPlan(
		Settings, SmallPiece, SmallPiece, Speed, EWallGroundSmokeImpact::Landing, NoClouds, Owed);
	TestEqual(TEXT("one loose piece makes one cloud on landing"), SingleLanding.Count, 1);
	TestTrue(TEXT("rounding up leaves a small negative balance"), Owed < 0. && Owed >= -0.5);
	const FWallGroundSmokePlan SingleSlam = FWallGroundSmoke::GetPlan(
		Settings, SmallPiece, SmallPiece, Speed, EWallGroundSmokeImpact::Slam, NoClouds, Owed);
	TestEqual(TEXT("the loose piece still has one cloud after its slam"), SingleLanding.Count + SingleSlam.Count, 1);

	constexpr int32 PieceCount = 14;
	constexpr float TinyPiece = 0.4f;
	constexpr float SectionArea = 24.f;
	constexpr float OtherPiece = (SectionArea - TinyPiece) / (PieceCount - 1);
	const double Total = static_cast<double>(SectionArea) / Settings.AreaPerCloud;
	Owed = 0.;
	const FWallGroundSmokePlan FirstLanding = FWallGroundSmoke::GetPlan(
		Settings, TinyPiece, SectionArea, Speed, EWallGroundSmokeImpact::Landing, NoClouds, Owed);
	TestEqual(TEXT("the first tiny piece has no sudden burst"), FirstLanding.Count, 0);
	TestEqual(TEXT("the tiny piece banks its full landing share"),
	          Owed, Total * TinyPiece / SectionArea * (1. - Settings.SlamPart));

	int32 Count = FirstLanding.Count;
	for (int32 Index = 1; Index < PieceCount; ++Index)
	{
		Count += FWallGroundSmoke::GetPlan(
			Settings, OtherPiece, SectionArea, Speed, EWallGroundSmokeImpact::Landing, Count, Owed).Count;
	}
	for (int32 Index = 0; Index < PieceCount; ++Index)
	{
		const float PieceArea = Index == 0 ? TinyPiece : OtherPiece;
		Count += FWallGroundSmoke::GetPlan(
			Settings, PieceArea, SectionArea, Speed, EWallGroundSmokeImpact::Slam, Count, Owed).Count;
	}
	TestTrue(TEXT("a 14-piece wall earns its total within one cloud"), FMath::Abs(Count - Total) <= 1.);
	TestEqual(TEXT("the wall accounts for every share including the tiny first piece"), Count + Owed, Total);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallSectionGroundSmokeSizeTest, "RTS.Environment.WallSections.GroundSmoke.Size",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWallSectionGroundSmokeSizeTest::RunTest(const FString&)
{
	FWallGroundSmoke Settings;
	Settings.System = NewObject<UNiagaraSystem>();
	constexpr float PieceArea = 4.f;
	constexpr float SectionArea = 20.f;
	constexpr float FootSpeed = 100.f;
	constexpr int32 NoClouds = 0;
	const auto Plan = [&](const float Speed, const EWallGroundSmokeImpact Impact)
	{
		double Owed = 0.;
		return FWallGroundSmoke::GetPlan(Settings, PieceArea, SectionArea, Speed, Impact, NoClouds, Owed);
	};

	const FWallGroundSmokePlan Slow = Plan(FootSpeed, EWallGroundSmokeImpact::Landing);
	const FWallGroundSmokePlan Fast = Plan(Settings.FullSpeed, EWallGroundSmokeImpact::Landing);
	const FWallGroundSmokePlan Slam = Plan(Settings.FullSpeed, EWallGroundSmokeImpact::Slam);
	const float Weight = (PieceArea + SectionArea) / 2.f;
	const float ExpectedFullSpeedScale = FMath::Lerp(Settings.MinScale, Settings.MaxScale, Weight / Settings.FullScaleArea);
	TestTrue(TEXT("the faster hits at the top make larger clouds than the foot"), Slow.Count > 0 && Fast.Scale > Slow.Scale);
	TestEqual(TEXT("speed affects scale, not count"), Slow.Count, Fast.Count);
	TestEqual(TEXT("scale uses the mean of the piece and section areas"), Fast.Scale, ExpectedFullSpeedScale);
	TestEqual(TEXT("the slow landing uses its speed share"), Slow.Scale,
	          Fast.Scale * FMath::Lerp(Settings.SlowShare, 1.f, FootSpeed / Settings.FullSpeed));
	TestEqual(TEXT("a slam uses its own scale multiplier"), Slam.Scale, Fast.Scale * Settings.SlamShare);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallSectionGroundSmokeBudgetTest, "RTS.Environment.WallSections.GroundSmoke.Budget",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWallSectionGroundSmokeBudgetTest::RunTest(const FString&)
{
	FWallGroundSmoke Settings;
	Settings.System = NewObject<UNiagaraSystem>();
	constexpr float SectionArea = 40.f;
	constexpr float LargePiece = 20.f;
	constexpr float PieceArea = 12.f;
	constexpr float NextPiece = 1.f;
	constexpr int32 FreeSlots = 1;
	constexpr int32 NoClouds = 0;
	const auto Landing = [&](const float Area, const int32 CloudsAlive, double& Owed)
	{
		return FWallGroundSmoke::GetPlan(
			Settings, Area, SectionArea, Settings.FullSpeed, EWallGroundSmokeImpact::Landing, CloudsAlive, Owed);
	};

	double Owed = 0.;
	const FWallGroundSmokePlan Capped = Landing(LargePiece, NoClouds, Owed);
	TestEqual(TEXT("a hit caps the number of clouds"), Capped.Count, Settings.MaxPerHit);
	TestTrue(TEXT("clouds above the hit cap can come out at a later contact"), Landing(NextPiece, Capped.Count, Owed).Count > 0);
	double FullOwed = 0.;
	const FWallGroundSmokePlan Full = Landing(PieceArea, NoClouds, FullOwed);
	double LimitedOwed = 0.;
	const FWallGroundSmokePlan Limited = Landing(PieceArea, Settings.MaxAlive - FreeSlots, LimitedOwed);
	TestEqual(TEXT("a world can use only its remaining slots"), Limited.Count, FreeSlots);
	TestEqual(TEXT("a crowded world keeps the same cloud scale"), Limited.Scale, Full.Scale);
	TestEqual(TEXT("clouds denied by the map budget are spent"), LimitedOwed, FullOwed);
	TestEqual(TEXT("freeing map slots cannot bring back dropped clouds"), Landing(NextPiece, NoClouds, LimitedOwed).Count, 0);
	double BlockedOwed = 0.;
	TestEqual(TEXT("an exhausted world makes no clouds"), Landing(PieceArea, Settings.MaxAlive, BlockedOwed).Count, 0);
	TestEqual(TEXT("an exhausted world still spends the requested clouds"), BlockedOwed, FullOwed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallSectionGroundSmokeCollapseTest, "RTS.Environment.WallSections.GroundSmoke.Collapse",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWallSectionGroundSmokeCollapseTest::RunTest(const FString&)
{
	FWallGroundSmoke Settings;
	Settings.System = NewObject<UNiagaraSystem>();
	constexpr float SectionArea = 40.f;
	constexpr float SmallRuin = 1.f;
	constexpr float NoSpeed = 0.f;
	constexpr int32 NoClouds = 0;
	constexpr int32 FreeSlots = 2;
	const auto Collapse = [&](const float Area, const int32 Alive)
	{
		double Owed = 0.;
		return FWallGroundSmoke::GetPlan(Settings, Area, Area, NoSpeed, EWallGroundSmokeImpact::Collapse, Alive, Owed);
	};

	const FWallGroundSmokePlan Whole = Collapse(SectionArea, NoClouds);
	TestEqual(TEXT("a collapse gets its share of the clouds"), Whole.Count, FMath::RoundToInt32(Settings.MaxPerFall * Settings.CollapseShare));
	TestEqual(TEXT("a large collapse uses its own share of the full scale"), Whole.Scale, Settings.MaxScale * Settings.CollapseScale);
	TestEqual(TEXT("the smallest ruin still gets a cloud"), Collapse(SmallRuin, NoClouds).Count, 1);
	TestEqual(TEXT("a collapse respects the map budget"), Collapse(SectionArea, Settings.MaxAlive - FreeSlots).Count, FreeSlots);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWallSectionGroundSmokeInvalidTest, "RTS.Environment.WallSections.GroundSmoke.Invalid",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWallSectionGroundSmokeInvalidTest::RunTest(const FString&)
{
	FWallGroundSmoke Settings;
	constexpr float SmallPiece = 1.f;
	constexpr float TinySection = 0.4f;
	constexpr float NearRest = 0.f;
	constexpr int32 NoClouds = 0;
	const auto Landing = [&](const float PieceArea, const float SectionArea, const float Speed, const int32 Alive)
	{
		double Owed = 0.;
		return FWallGroundSmoke::GetPlan(Settings, PieceArea, SectionArea, Speed, EWallGroundSmokeImpact::Landing, Alive, Owed);
	};

	TestEqual(TEXT("smoke requires a system"), Landing(SmallPiece, SmallPiece, NearRest, NoClouds).Count, 0);
	Settings.System = NewObject<UNiagaraSystem>();
	TestEqual(TEXT("negative piece area cannot produce smoke"), Landing(-SmallPiece, SmallPiece, NearRest, NoClouds).Count, 0);
	TestEqual(TEXT("negative section area cannot produce smoke"), Landing(SmallPiece, -SmallPiece, NearRest, NoClouds).Count, 0);
	TestEqual(TEXT("a section below the area threshold cannot produce smoke"), Landing(TinySection, TinySection, NearRest, NoClouds).Count, 0);
	const FWallGroundSmokePlan AtRest = Landing(SmallPiece, SmallPiece, NearRest, NoClouds);
	TestEqual(TEXT("a negative speed acts as zero"), Landing(SmallPiece, SmallPiece, -100.f, NoClouds).Scale, AtRest.Scale);
	TestEqual(TEXT("negative map usage acts as zero"),
	          Landing(SmallPiece, SmallPiece, NearRest, TNumericLimits<int32>::Min()).Count, AtRest.Count);
	constexpr float HugeArea = TNumericLimits<float>::Max();
	const FWallGroundSmokePlan Huge = Landing(HugeArea, HugeArea, Settings.FullSpeed, NoClouds);
	TestEqual(TEXT("huge areas still respect the hit cap"), Huge.Count, Settings.MaxPerHit);
	TestEqual(TEXT("huge areas still respect the scale cap"), Huge.Scale, Settings.MaxScale);

	Settings.MinPieceArea = -1.f;
	Settings.AreaPerCloud = 0.f;
	Settings.FullScaleArea = -1.f;
	Settings.FullSpeed = 0.f;
	Settings.MaxScale = -1.f;
	Settings.SlowShare = 2.f;
	Settings.SlamPart = -1.f;
	const FWallGroundSmokePlan Clamped = Landing(SmallPiece, SmallPiece, NearRest, NoClouds);
	TestEqual(TEXT("invalid divisors and shares still respect the hit cap"), Clamped.Count, Settings.MaxPerHit);
	TestEqual(TEXT("inverted scale bounds keep the positive minimum"), Clamped.Scale, Settings.MinScale);
	Settings.MaxPerHit = -1;
	TestEqual(TEXT("negative hit limit allows no clouds"), Landing(SmallPiece, SmallPiece, NearRest, NoClouds).Count, 0);
	Settings.MaxPerHit = 1;
	Settings.AliveSeconds = 0.f;
	TestEqual(TEXT("zero budget lifetime disables the hit"), Landing(SmallPiece, SmallPiece, NearRest, NoClouds).Count, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
