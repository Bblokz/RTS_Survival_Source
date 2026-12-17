// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSVisibilityGrid: a vision circle marks exactly the cells whose centre it holds, per player bit.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/Visibility/RTSVisibilityGrid.h"

namespace RTSVisibilityGridTestsPrivate
{
	// A map of 1000 x 1000 cm around the origin in cells of 100 cm: cell centres lie at ..., -150, -50, 50, 150, ...
	constexpr float HalfExtent = 500.f;
	constexpr int32 CellsPerSide = 10;
	constexpr float CellSize = 100.f;
	constexpr float Tolerance = 0.001f;
	constexpr int32 SecondPlayer = 2;
	constexpr int32 ThirdPlayer = 3;

	const uint8 PlayerOneBit = FRTSPlayers::GetPlayerBit(RTSPlayers::HumanPlayer);
	const uint8 PlayerTwoBit = FRTSPlayers::GetPlayerBit(SecondPlayer);
	const uint8 PlayerThreeBit = FRTSPlayers::GetPlayerBit(ThirdPlayer);

	FRTSVisibilityGrid MakeGrid()
	{
		FRTSVisibilityGrid Grid;
		Grid.Init(FVector2D::ZeroVector, HalfExtent, CellsPerSide);
		return Grid;
	}

	int32 CountCellsWithBits(const FRTSVisibilityGrid& Grid, const uint8 Bits)
	{
		int32 Count = 0;
		for (int32 Row = 0; Row < CellsPerSide; ++Row)
		{
			for (int32 Column = 0; Column < CellsPerSide; ++Column)
			{
				const FVector2D CellCenter(-HalfExtent + (Column + 0.5f) * CellSize,
				                           -HalfExtent + (Row + 0.5f) * CellSize);
				if ((Grid.GetMaskAtLocation(CellCenter) & Bits) != 0)
				{
					++Count;
				}
			}
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVisibilityGridInsideOutsideEdgeTest, "RTS.Visibility.Grid.InsideOutsideEdge",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSVisibilityGridInsideOutsideEdgeTest::RunTest(const FString& Parameters)
{
	using namespace RTSVisibilityGridTestsPrivate;
	FRTSVisibilityGrid Grid = MakeGrid();
	TestTrue(TEXT("The grid has cells after Init"), Grid.GetIsInitialized());
	TestEqual(TEXT("Cell size is the map side over the cell count"), Grid.GetCellSize(), CellSize, Tolerance);
	TestEqual(TEXT("Nothing is seen before the first stamp"), CountCellsWithBits(Grid, RTSPlayers::AllPlayersMask), 0);

	// From the centre of a cell with a radius of two cells: the cell centres two cells away lie exactly on the edge.
	const FVector2D Source(50.f, 50.f);
	constexpr float Radius = 200.f;
	Grid.StampCircle(Source, Radius, PlayerOneBit);

	TestEqual(TEXT("The source's own cell is seen"), Grid.GetMaskAtLocation(Source), PlayerOneBit);
	TestEqual(TEXT("A cell one cell away is seen"), Grid.GetMaskAtLocation(FVector2D(150.f, 50.f)), PlayerOneBit);
	TestEqual(TEXT("A cell whose centre lies on the edge is seen (+X)"),
	          Grid.GetMaskAtLocation(FVector2D(250.f, 50.f)), PlayerOneBit);
	TestEqual(TEXT("A cell whose centre lies on the edge is seen (-Y)"),
	          Grid.GetMaskAtLocation(FVector2D(50.f, -150.f)), PlayerOneBit);
	TestEqual(TEXT("A cell whose centre lies past the edge is not seen"),
	          Grid.GetMaskAtLocation(FVector2D(350.f, 50.f)), static_cast<uint8>(0));
	// Centre at distance 223.6: outside, although the circle cuts a corner of the cell's row and column range.
	TestEqual(TEXT("A diagonal cell with its centre outside the circle is not seen"),
	          Grid.GetMaskAtLocation(FVector2D(250.f, 150.f)), static_cast<uint8>(0));
	// Centre at distance 141.4.
	TestEqual(TEXT("A diagonal cell with its centre inside the circle is seen"),
	          Grid.GetMaskAtLocation(FVector2D(150.f, 150.f)), PlayerOneBit);
	// Any spot of a seen cell reads the cell, also one further from the source than the radius.
	TestEqual(TEXT("A query reads the cell the location lies in"),
	          Grid.GetMaskAtLocation(FVector2D(299.f, 99.f)), PlayerOneBit);
	// Centres within 200 of the source: offsets (dx, dy) in cells with dx^2 + dy^2 <= 4, which are 13 cells.
	TestEqual(TEXT("The circle covers exactly the cells whose centre it holds"),
	          CountCellsWithBits(Grid, PlayerOneBit), 13);
	TestEqual(TEXT("No other player sees anything"),
	          CountCellsWithBits(Grid, static_cast<uint8>(RTSPlayers::AllPlayersMask & ~PlayerOneBit)), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVisibilityGridOutsideMapTest, "RTS.Visibility.Grid.OutsideMap",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSVisibilityGridOutsideMapTest::RunTest(const FString& Parameters)
{
	using namespace RTSVisibilityGridTestsPrivate;
	FRTSVisibilityGrid Grid = MakeGrid();
	// A circle over the corner of the map: the part outside is dropped, the part inside is stamped.
	Grid.StampCircle(FVector2D(450.f, 450.f), 150.f, PlayerOneBit);
	TestEqual(TEXT("The corner cell is seen"), Grid.GetMaskAtLocation(FVector2D(450.f, 450.f)), PlayerOneBit);
	TestEqual(TEXT("Past +X of the map nothing is seen"),
	          Grid.GetMaskAtLocation(FVector2D(550.f, 450.f)), static_cast<uint8>(0));
	TestEqual(TEXT("Past +Y of the map nothing is seen"),
	          Grid.GetMaskAtLocation(FVector2D(450.f, 550.f)), static_cast<uint8>(0));
	TestEqual(TEXT("Past -X of the map nothing is seen"),
	          Grid.GetMaskAtLocation(FVector2D(-501.f, 0.f)), static_cast<uint8>(0));
	TestEqual(TEXT("Far off the map nothing is seen"),
	          Grid.GetMaskAtLocation(FVector2D(1.0e12f, -1.0e12f)), static_cast<uint8>(0));
	// Centres within 150 of (450, 450) that lie on the map: (450,450), (350,450), (450,350), (350,350).
	TestEqual(TEXT("Only the cells on the map are stamped"), CountCellsWithBits(Grid, PlayerOneBit), 4);

	// Sources off the map: one that reaches onto it and one that does not, also very far away.
	Grid.Clear();
	Grid.StampCircle(FVector2D(-600.f, -450.f), 160.f, PlayerTwoBit);
	TestEqual(TEXT("A source off the map still sees the cells it reaches"),
	          Grid.GetMaskAtLocation(FVector2D(-450.f, -450.f)), PlayerTwoBit);
	TestEqual(TEXT("A source off the map reaches one cell here"), CountCellsWithBits(Grid, PlayerTwoBit), 1);
	Grid.Clear();
	Grid.StampCircle(FVector2D(5000.f, 0.f), 200.f, PlayerTwoBit);
	Grid.StampCircle(FVector2D(-1.0e12f, 1.0e12f), 200.f, PlayerTwoBit);
	TestEqual(TEXT("A source that does not reach the map stamps nothing"),
	          CountCellsWithBits(Grid, RTSPlayers::AllPlayersMask), 0);

	FRTSVisibilityGrid EmptyGrid;
	EmptyGrid.StampCircle(FVector2D::ZeroVector, 200.f, PlayerOneBit);
	TestEqual(TEXT("A grid without cells answers nothing"),
	          EmptyGrid.GetMaskAtLocation(FVector2D::ZeroVector), static_cast<uint8>(0));
	TestFalse(TEXT("Init refuses a map without size"), EmptyGrid.Init(FVector2D::ZeroVector, 0.f, CellsPerSide));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVisibilityGridTwoPlayersTest, "RTS.Visibility.Grid.TwoPlayersOverlap",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSVisibilityGridTwoPlayersTest::RunTest(const FString& Parameters)
{
	using namespace RTSVisibilityGridTestsPrivate;
	FRTSVisibilityGrid Grid = MakeGrid();
	Grid.StampCircle(FVector2D(-150.f, 50.f), 200.f, PlayerOneBit);
	Grid.StampCircle(FVector2D(150.f, 50.f), 200.f, PlayerTwoBit);

	TestEqual(TEXT("Only player 1 sees its far side"), Grid.GetMaskAtLocation(FVector2D(-350.f, 50.f)), PlayerOneBit);
	TestEqual(TEXT("Only player 2 sees its far side"), Grid.GetMaskAtLocation(FVector2D(350.f, 50.f)), PlayerTwoBit);
	TestEqual(TEXT("Both see the overlap"), Grid.GetMaskAtLocation(FVector2D(-50.f, 50.f)),
	          static_cast<uint8>(PlayerOneBit | PlayerTwoBit));
	TestEqual(TEXT("Nobody sees the far corner"), Grid.GetMaskAtLocation(FVector2D(450.f, -450.f)),
	          static_cast<uint8>(0));

	// One stamp can carry several players, and the neutral owner has no bit.
	Grid.StampCircle(FVector2D(450.f, -450.f), 10.f, static_cast<uint8>(PlayerTwoBit | PlayerThreeBit));
	TestEqual(TEXT("A stamp with two bits marks both players"), Grid.GetMaskAtLocation(FVector2D(450.f, -450.f)),
	          static_cast<uint8>(PlayerTwoBit | PlayerThreeBit));
	Grid.StampCircle(FVector2D(-450.f, -450.f), 10.f, FRTSPlayers::GetPlayerBit(RTSPlayers::NeutralOwner));
	TestEqual(TEXT("The neutral owner sees nothing"), Grid.GetMaskAtLocation(FVector2D(-450.f, -450.f)),
	          static_cast<uint8>(0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVisibilityGridSmallRadiusTest, "RTS.Visibility.Grid.RadiusSmallerThanCell",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSVisibilityGridSmallRadiusTest::RunTest(const FString& Parameters)
{
	using namespace RTSVisibilityGridTestsPrivate;
	FRTSVisibilityGrid Grid = MakeGrid();
	// Reaches the centre of its cell.
	Grid.StampCircle(FVector2D(60.f, 60.f), 20.f, PlayerOneBit);
	TestEqual(TEXT("A small circle over a cell centre marks that one cell"), CountCellsWithBits(Grid, PlayerOneBit), 1);
	TestEqual(TEXT("The marked cell is the one under the circle"),
	          Grid.GetMaskAtLocation(FVector2D(50.f, 50.f)), PlayerOneBit);

	// In the corner of a cell, short of every cell centre.
	Grid.Clear();
	Grid.StampCircle(FVector2D(95.f, 95.f), 20.f, PlayerOneBit);
	TestEqual(TEXT("A small circle that holds no cell centre marks nothing"), CountCellsWithBits(Grid, PlayerOneBit), 0);

	Grid.StampCircle(FVector2D(50.f, 50.f), 0.f, PlayerOneBit);
	TestEqual(TEXT("A radius of zero on a cell centre marks that cell"), CountCellsWithBits(Grid, PlayerOneBit), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVisibilityGridClearTest, "RTS.Visibility.Grid.Clear",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSVisibilityGridClearTest::RunTest(const FString& Parameters)
{
	using namespace RTSVisibilityGridTestsPrivate;
	FRTSVisibilityGrid Grid = MakeGrid();
	Grid.StampCircle(FVector2D::ZeroVector, 2000.f, RTSPlayers::AllPlayersMask);
	TestEqual(TEXT("A circle over the whole map marks every cell"),
	          CountCellsWithBits(Grid, RTSPlayers::AllPlayersMask), CellsPerSide * CellsPerSide);
	Grid.Clear();
	TestEqual(TEXT("Clear leaves nothing seen"), CountCellsWithBits(Grid, RTSPlayers::AllPlayersMask), 0);
	TestTrue(TEXT("Clear keeps the cells"), Grid.GetIsInitialized());
	Grid.StampCircle(FVector2D(50.f, 50.f), 10.f, PlayerTwoBit);
	TestEqual(TEXT("The grid can be stamped again after Clear"), CountCellsWithBits(Grid, PlayerTwoBit), 1);

	// A second Init starts over with the new size.
	constexpr int32 SmallerCellsPerSide = 5;
	TestTrue(TEXT("Init again succeeds"), Grid.Init(FVector2D(1000.f, 1000.f), HalfExtent, SmallerCellsPerSide));
	TestEqual(TEXT("Init again leaves nothing seen"), Grid.GetMaskAtLocation(FVector2D(1050.f, 1050.f)),
	          static_cast<uint8>(0));
	TestEqual(TEXT("Init again sets the new cell size"), Grid.GetCellSize(), 200.f, Tolerance);
	return true;
}

#endif
