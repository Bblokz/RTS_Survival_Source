// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "ForgeMeltTestHelpers.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ForgeMelt/ForgeMeltLayout.h"
#include "RTS_Survival/Buildings/ForgeMelt/ForgeMeltLayoutParts.h"

namespace ForgeMeltLayoutTestHelpers
{
	using namespace ForgeMeltTestHelpers;

	constexpr double Tolerance = 0.5;

	inline TArray<FForgeMeltPiece> FindPieces(
		const TArray<FForgeMeltPiece>& Pieces, const int32 ChannelId, const TArray<EForgeMeltPieceType>& Types)
	{
		TArray<FForgeMeltPiece> Found = Pieces.FilterByPredicate([ChannelId, &Types](const FForgeMeltPiece& Piece)
		{
			return (ChannelId == INDEX_NONE || Piece.ChannelId == ChannelId) && Types.Contains(Piece.Type);
		});
		Found.StableSort([](const FForgeMeltPiece& First, const FForgeMeltPiece& Second)
		{
			return First.FlowStart < Second.FlowStart;
		});
		return Found;
	}

	inline TArray<FForgeMeltPiece> FindTroughs(const TArray<FForgeMeltPiece>& Pieces, const int32 ChannelId)
	{
		return FindPieces(Pieces, ChannelId, {EForgeMeltPieceType::Trough_400, EForgeMeltPieceType::TroughRaised_400});
	}

	inline int32 CountPieces(const TArray<FForgeMeltPiece>& Pieces, const EForgeMeltPieceType Type)
	{
		return FindPieces(Pieces, INDEX_NONE, {Type}).Num();
	}

	/** @return Whether a raised strip starts or ends at a distance. */
	inline bool GetIsOnSeam(const TArray<FForgeMeltPiece>& Troughs, const double Distance)
	{
		return Troughs.ContainsByPredicate([Distance](const FForgeMeltPiece& Trough)
		{
			return Trough.Type == EForgeMeltPieceType::TroughRaised_400 &&
				(FMath::Abs(Trough.FlowStart - Distance) < Tolerance || FMath::Abs(Trough.FlowEnd - Distance) < Tolerance);
		});
	}

	inline FVector GetStart(const FForgeMeltPiece& Piece)
	{
		return Piece.bIsBent ? Piece.Start : Piece.Transform.GetLocation();
	}

	inline FVector GetEnd(const FForgeMeltPiece& Piece)
	{
		return Piece.bIsBent ? Piece.End : Piece.Transform.TransformPosition(FVector(ForgeMeltKit::PieceLength, 0.0, 0.0));
	}

	/** @return What is wrong with strips that should cover a range without a gap; empty when they do. */
	inline FString GetCoverProblem(const TArray<FForgeMeltPiece>& Strips, const double From, const double To)
	{
		if (Strips.IsEmpty())
		{
			return TEXT("there are no strips");
		}
		if (FMath::Abs(Strips[0].FlowStart - From) > Tolerance || FMath::Abs(Strips.Last().FlowEnd - To) > Tolerance)
		{
			return FString::Printf(TEXT("they run from %.1f to %.1f"), Strips[0].FlowStart, Strips.Last().FlowEnd);
		}
		const double FirstLength = Strips[0].FlowEnd - Strips[0].FlowStart;
		if (FirstLength < 200.0 || FirstLength > 600.0)
		{
			return FString::Printf(TEXT("a strip is %.1f long"), FirstLength);
		}
		for (int32 StripIndex = 1; StripIndex < Strips.Num(); ++StripIndex)
		{
			const FForgeMeltPiece& Previous = Strips[StripIndex - 1];
			const FForgeMeltPiece& Strip = Strips[StripIndex];
			if (FMath::Abs(Previous.FlowEnd - Strip.FlowStart) > Tolerance ||
				FVector::Distance(GetEnd(Previous), GetStart(Strip)) > Tolerance)
			{
				return FString::Printf(TEXT("strips %d and %d do not join"), StripIndex - 1, StripIndex);
			}
			if (FMath::Abs(Strip.FlowEnd - Strip.FlowStart - FirstLength) > Tolerance)
			{
				return FString::Printf(TEXT("strip %d has another length"), StripIndex);
			}
		}
		return FString();
	}

	inline TSet<uint64> GetKeys(const TArray<FForgeMeltPiece>& Pieces)
	{
		TSet<uint64> Keys;
		for (const FForgeMeltPiece& Piece : Pieces)
		{
			Keys.Add(Piece.GetKey());
		}
		return Keys;
	}

	/** @return A straight, a bend and a straight that fall evenly. */
	inline FForgeMeltRoutePart MakeBentPart(const FVector2D& From, const double StartBed, const double EndBed)
	{
		FForgeMeltRoutePart Part;
		const FForgeMeltSegment First = FForgeMeltSegment::MakeStraight(From, From + FVector2D(700.0, 0.0));
		const FForgeMeltSegment Bend = {First.GetPoint(First.Length), 0.0, 1700.0, 1.0 / 1500.0};
		const FForgeMeltSegment Last = {Bend.GetPoint(Bend.Length), Bend.GetYawAt(Bend.Length), 900.0, 0.0};
		Part.Curve.Segments = {First, Bend, Last};
		Part.LineEnd = Part.Curve.GetLength();
		Part.Knots.Add({0.0, StartBed, StartBed});
		Part.Knots.Add({Part.LineEnd, EndBed, EndBed});
		return Part;
	}

	/** @return A network with one level channel of 6600 over a dip, from the tap to an open end. */
	inline FForgeMeltNetwork MakeDipNetwork(const double Depth, int32& OutChannelId)
	{
		FForgeMeltNetwork Network = MakeTapNetwork();
		FForgeMeltRoutePart Part = MakeFlowPart(FVector2D::ZeroVector, FVector2D(6600.0, 0.0));
		Part.Knots.Reset();
		Part.Knots.Add({0.0, 0.0, 0.0});
		Part.Knots.Add({2000.0, 0.0, 0.0});
		Part.Knots.Add({2600.0, 0.0, -Depth});
		Part.Knots.Add({4000.0, 0.0, -Depth});
		Part.Knots.Add({4600.0, 0.0, 0.0});
		Part.Knots.Add({6600.0, 0.0, 0.0});
		OutChannelId = AddPart(Network, GetTapId(Network), Part);
		return Network;
	}

	/** @return A network with a flow channel of 2000 and a stair after it. */
	inline FForgeMeltNetwork MakeStairNetwork(const int32 StepCount, const double StepRise, int32& OutStairId)
	{
		int32 FlowId = INDEX_NONE;
		FForgeMeltNetwork Network = MakeStraightNetwork(2000.0, FlowId);
		OutStairId = AddPart(
			Network, GetEndNodeId(Network, FlowId), MakeStairPart(FVector2D(2000.0, 0.0), 0.0, StepCount, StepRise));
		Network.SetAllBuilt();
		return Network;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltStripsCoverTest, "RTS.ForgeMelt.Layout.StripsCoverChannels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltStripsCoverTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltLayoutTestHelpers;
	int32 FirstId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(3130.0, FirstId);
	const int32 BentId = AddPart(
		Network, GetEndNodeId(Network, FirstId), MakeBentPart(FVector2D(3130.0, 0.0), 0.0, -250.0));
	if (not TestTrue(TEXT("There are two channels"), FirstId != INDEX_NONE && BentId != INDEX_NONE))
	{
		return false;
	}
	Network.SetAllBuilt();
	const TArray<FForgeMeltPiece> Pieces = ForgeMeltLayout::MakeLayout(Network);
	const double BentLength = Network.FindChannel(BentId)->GetLength();
	TestEqual(TEXT("From the tap to the edge of the pool"),
	          GetCoverProblem(FindTroughs(Pieces, FirstId), 0.0, 3130.0 - ForgeMeltKit::PoolRadius), FString());
	const TArray<FForgeMeltPiece> BentTroughs = FindTroughs(Pieces, BentId);
	TestEqual(TEXT("From the edge of the pool to the open end"),
	          GetCoverProblem(BentTroughs, ForgeMeltKit::PoolRadius, BentLength), FString());

	TArray<FForgeMeltPiece> Melts = FindPieces(Pieces, BentId, {EForgeMeltPieceType::Melt_400});
	Melts.RemoveAll([](const FForgeMeltPiece& Piece) { return Piece.FlowEnd <= ForgeMeltKit::PoolRadius + Tolerance; });
	TestEqual(TEXT("Metal lies in all of it"),
	          GetCoverProblem(Melts, ForgeMeltKit::PoolRadius, BentLength), FString());

	const bool bHasBend = BentTroughs.ContainsByPredicate([](const FForgeMeltPiece& Piece) { return Piece.bIsBent; });
	TestTrue(TEXT("Bends are bent pieces"), bHasBend);
	for (int32 StripIndex = 1; StripIndex < BentTroughs.Num(); ++StripIndex)
	{
		const FForgeMeltPiece& Previous = BentTroughs[StripIndex - 1];
		const FForgeMeltPiece& Strip = BentTroughs[StripIndex];
		const FVector Before = Previous.bIsBent ? Previous.EndTangent : Previous.Transform.GetUnitAxis(EAxis::X);
		const FVector After = Strip.bIsBent ? Strip.StartTangent : Strip.Transform.GetUnitAxis(EAxis::X);
		TestTrue(TEXT("Strips join without a kink"),
		         FVector::DotProduct(Before.GetSafeNormal(), After.GetSafeNormal()) > 0.99998);
	}
	const bool bIsStraightPlain = not FindTroughs(Pieces, FirstId).ContainsByPredicate(
		[](const FForgeMeltPiece& Piece) { return Piece.bIsBent; });
	TestTrue(TEXT("Straight level pieces are instances"), bIsStraightPlain);
	TestEqual(TEXT("The open end is closed"), CountPieces(Pieces, EForgeMeltPieceType::TroughEnd), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltPoolPiecesTest, "RTS.ForgeMelt.Layout.PoolsJoinTheirChannels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltPoolPiecesTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltLayoutTestHelpers;
	int32 InId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(3000.0, InId);
	const int32 PoolId = GetEndNodeId(Network, InId);
	const int32 LeftId = AddFlow(Network, PoolId, FVector2D(3000.0, -3000.0));
	const int32 RightId = AddFlow(Network, PoolId, FVector2D(4500.0, 2600.0));
	if (not TestTrue(TEXT("Both branches fit"), LeftId != INDEX_NONE && RightId != INDEX_NONE))
	{
		return false;
	}
	Network.SetAllBuilt();
	const TArray<FForgeMeltPiece> Pieces = ForgeMeltLayout::MakeLayout(Network);
	const FVector Centre(3000.0, 0.0, 0.0);

	const TArray<FForgeMeltPiece> Mouths = FindPieces(Pieces, INDEX_NONE, {EForgeMeltPieceType::PoolMouth});
	if (not TestEqual(TEXT("There is a mouth for each arm"), Mouths.Num(), 3))
	{
		return false;
	}
	const TArray<FVector> Edges = {
		GetEnd(FindTroughs(Pieces, InId).Last()), GetStart(FindTroughs(Pieces, LeftId)[0]),
		GetStart(FindTroughs(Pieces, RightId)[0])
	};
	for (const FVector& Edge : Edges)
	{
		const bool bHasMouth = Mouths.ContainsByPredicate([&Edge](const FForgeMeltPiece& Mouth)
		{
			const FVector MouthEdge = Mouth.Transform.TransformPosition(FVector(ForgeMeltKit::PoolRadius, 0.0, 0.0));
			return FVector::Distance(MouthEdge, Edge) < Tolerance;
		});
		TestTrue(TEXT("The first strip starts where a mouth ends"), bHasMouth);
	}

	double RimDegrees = 0.0;
	for (const FForgeMeltPiece& Rim : FindPieces(Pieces, INDEX_NONE, {EForgeMeltPieceType::PoolRim_15}))
	{
		const double HalfWedge = FMath::DegreesToRadians(ForgeMeltKit::PoolRimDegrees * 0.5);
		RimDegrees += FMath::RadiansToDegrees(
			2.0 * FMath::Atan(Rim.Transform.GetScale3D().Y * FMath::Tan(HalfWedge)));
		for (const FForgeMeltPiece& Mouth : Mouths)
		{
			const double Between = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(
				Rim.Transform.GetUnitAxis(EAxis::X), Mouth.Transform.GetUnitAxis(EAxis::X)), -1.0, 1.0)));
			TestTrue(TEXT("No rim lies in a mouth"), Between > ForgeMeltKit::PoolMouthHalfDegrees);
		}
	}
	TestTrue(TEXT("Rims and mouths close the circle"),
	         FMath::IsNearlyEqual(RimDegrees + 3.0 * 2.0 * ForgeMeltKit::PoolMouthHalfDegrees, 360.0, 0.1));
	TestEqual(TEXT("There is a gate at both ways out and none at the tap"),
	          CountPieces(Pieces, EForgeMeltPieceType::GateFrame), 2);
	TestEqual(TEXT("Every gate has a leaf"), CountPieces(Pieces, EForgeMeltPieceType::GateLeaf), 2);
	TestEqual(TEXT("A pool on the ground has no pier"), CountPieces(Pieces, EForgeMeltPieceType::PoolPier), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltRaisedPiecesTest, "RTS.ForgeMelt.Layout.RaisedOverADip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltRaisedPiecesTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltLayoutTestHelpers;
	constexpr double Depth = 700.0;
	int32 ChannelId = INDEX_NONE;
	const FForgeMeltNetwork Network = MakeDipNetwork(Depth, ChannelId);
	const TArray<FForgeMeltPiece> Pieces = ForgeMeltLayout::MakeLayout(Network);
	const TArray<FForgeMeltPiece> Troughs = FindTroughs(Pieces, ChannelId);
	TestEqual(TEXT("The change of trough leaves no gap"), GetCoverProblem(Troughs, 0.0, 6600.0), FString());
	for (const FForgeMeltPiece& Trough : Troughs)
	{
		const bool bIsRaised = Trough.Type == EForgeMeltPieceType::TroughRaised_400;
		const bool bIsOverDip = Trough.FlowStart > 2100.0 && Trough.FlowEnd < 4500.0;
		const bool bIsOnGround = Trough.FlowEnd < 2000.0 || Trough.FlowStart > 4600.0;
		TestTrue(TEXT("The trough is raised over the dip"), bIsRaised || not bIsOverDip);
		TestTrue(TEXT("The trough lies on the ground beside it"), not bIsRaised || not bIsOnGround);
	}
	TestEqual(TEXT("Both changes have a joint"), CountPieces(Pieces, EForgeMeltPieceType::TroughJoint), 2);

	const TArray<FForgeMeltPiece> Heads = FindPieces(Pieces, ChannelId, {EForgeMeltPieceType::PierHead});
	TestTrue(TEXT("There are piers"), Heads.Num() >= 3);
	for (const FForgeMeltPiece& Head : Heads)
	{
		TestTrue(TEXT("A pier stands under a seam"), GetIsOnSeam(Troughs, Head.FlowStart));
	}
	for (int32 HeadIndex = 1; HeadIndex < Heads.Num(); ++HeadIndex)
	{
		const double Spacing = Heads[HeadIndex].FlowStart - Heads[HeadIndex - 1].FlowStart;
		TestTrue(TEXT("Piers are about eight metres apart"), Spacing > 600.0 && Spacing < 1100.0);
	}
	const TArray<FForgeMeltPiece> Shafts = FindPieces(Pieces, ChannelId, {EForgeMeltPieceType::PierShaft_400});
	const TArray<FForgeMeltPiece> Feet = FindPieces(Pieces, ChannelId, {EForgeMeltPieceType::PierFoot});
	if (not TestEqual(TEXT("Every shaft has a foot"), Shafts.Num(), Feet.Num()))
	{
		return false;
	}
	for (int32 ShaftIndex = 0; ShaftIndex < Shafts.Num(); ++ShaftIndex)
	{
		const FVector Bottom = Shafts[ShaftIndex].Transform.TransformPosition(
			FVector(0.0, 0.0, -ForgeMeltKit::PierShaftLength));
		TestTrue(TEXT("A shaft stands on its foot"),
		         FVector::Distance(Bottom, Feet[ShaftIndex].Transform.GetLocation()) < Tolerance);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltRaisedPoolTest, "RTS.ForgeMelt.Layout.RaisedPoolStandsOnPier",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltRaisedPoolTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltLayoutTestHelpers;
	constexpr double Height = 600.0;
	ForgeMeltLayoutParts::FForgeMeltPool Pool;
	Pool.Location = FVector(100.0, 200.0, Height);
	TArray<FForgeMeltPiece> Pieces;
	ForgeMeltLayoutParts::AddPool(Pool, Pieces);
	const TArray<FForgeMeltPiece> Piers = FindPieces(Pieces, INDEX_NONE, {EForgeMeltPieceType::PoolPier});
	if (not TestEqual(TEXT("It has one pier"), Piers.Num(), 1))
	{
		return false;
	}
	const double Top = Piers[0].Transform.TransformPosition(FVector(0.0, 0.0, -ForgeMeltKit::PoolBaseDepth)).Z;
	const double Bottom = Piers[0].Transform.TransformPosition(
		FVector(0.0, 0.0, -ForgeMeltKit::PoolBaseDepth - ForgeMeltKit::PoolPierLength)).Z;
	TestTrue(TEXT("Its head is right below the pool"),
	         FMath::IsNearlyEqual(Top, Height - ForgeMeltKit::PoolBaseDepth, Tolerance));
	TestTrue(TEXT("It goes into the ground"), Bottom < 0.0 && Bottom > -100.0);
	TestEqual(TEXT("A pool without arms has a whole rim"), CountPieces(Pieces, EForgeMeltPieceType::PoolRim_15), 24);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltLidAndBreakTest, "RTS.ForgeMelt.Layout.LidsAndBrokenParts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltLidAndBreakTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltLayoutTestHelpers;
	int32 ChannelId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeDipNetwork(700.0, ChannelId);
	Network.SetLids(ChannelId, {1000.0});
	const TArray<FForgeMeltPiece> Whole = ForgeMeltLayout::MakeLayout(Network);
	TestEqual(TEXT("The lid covers its length"),
	          GetCoverProblem(FindPieces(Whole, ChannelId, {EForgeMeltPieceType::Lid_400}), 600.0, 1400.0), FString());
	const TArray<FForgeMeltPiece> LidEnds = FindPieces(Whole, ChannelId, {EForgeMeltPieceType::LidEnd});
	if (TestEqual(TEXT("Both sides of the lid are closed"), LidEnds.Num(), 2))
	{
		TestTrue(TEXT("They face away from it"), LidEnds[0].Transform.GetUnitAxis(EAxis::X).X < -0.99 &&
		         LidEnds[1].Transform.GetUnitAxis(EAxis::X).X > 0.99);
	}

	constexpr int32 BrokenPart = 4;
	Network.SetPartBroken(ChannelId, BrokenPart, true);
	const FVector2D Range = Network.FindChannel(ChannelId)->GetPartRange(BrokenPart);
	const TArray<FForgeMeltPiece> Broken = ForgeMeltLayout::MakeLayout(Network);
	const TArray<FForgeMeltPiece> Strips = FindPieces(Broken, ChannelId, {
		EForgeMeltPieceType::Trough_400, EForgeMeltPieceType::TroughRaised_400, EForgeMeltPieceType::Melt_400
	});
	for (const FForgeMeltPiece& Strip : Strips)
	{
		TestTrue(TEXT("Nothing lies in the broken part"),
		         Strip.FlowEnd < Range.X + Tolerance || Strip.FlowStart > Range.Y - Tolerance);
	}
	const TArray<FForgeMeltPiece> CutEnds = FindPieces(
		Broken, ChannelId, {EForgeMeltPieceType::TroughCutEnd_A, EForgeMeltPieceType::TroughCutEnd_B});
	if (TestEqual(TEXT("Both sides have a cut end"), CutEnds.Num(), 2))
	{
		TestTrue(TEXT("The cut ends point into the gap"),
		         FMath::IsNearlyEqual(CutEnds[0].Transform.GetLocation().X, Range.X, Tolerance) &&
		         FMath::IsNearlyEqual(CutEnds[1].Transform.GetLocation().X, Range.Y, Tolerance) &&
		CutEnds[0].Transform.GetUnitAxis(
			EAxis::X).X > 0.99 && CutEnds[1].Transform.GetUnitAxis(EAxis::X).X < -0.99);
	}
	const TArray<FForgeMeltPiece> Debris = FindPieces(
		Broken, ChannelId, {EForgeMeltPieceType::TroughDebris_A, EForgeMeltPieceType::TroughDebris_B});
	TestTrue(TEXT("Debris lies on the ground below"),
	         Debris.Num() == 1 && Debris[0].Transform.GetLocation().Z < -600.0);
	const TSet<uint64> KeysBefore = GetKeys(Whole);
	for (const FForgeMeltPiece& Head : FindPieces(Broken, ChannelId, {EForgeMeltPieceType::PierHead}))
	{
		TestTrue(TEXT("Piers that are left stay where they were"), KeysBefore.Contains(Head.GetKey()));
		TestTrue(TEXT("and under a seam"), GetIsOnSeam(FindTroughs(Broken, ChannelId), Head.FlowStart));
	}
	Network.SetPartBroken(ChannelId, BrokenPart, false);
	TestTrue(TEXT("Repairing gives the old pieces back"),
	         GetKeys(ForgeMeltLayout::MakeLayout(Network)).Difference(KeysBefore).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltStairPiecesTest, "RTS.ForgeMelt.Layout.StairPieces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltStairPiecesTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltLayoutTestHelpers;
	constexpr int32 StepCount = 5;
	constexpr double StepRise = 60.0;
	int32 StairId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStairNetwork(StepCount, StepRise, StairId);
	if (not TestTrue(TEXT("There is a stair"), StairId != INDEX_NONE))
	{
		return false;
	}
	const TArray<FForgeMeltPiece> Pieces = ForgeMeltLayout::MakeLayout(Network);
	TArray<FForgeMeltPiece> Bodies = FindPieces(Pieces, StairId, {
		EForgeMeltPieceType::StairFoot, EForgeMeltPieceType::StairBase_280, EForgeMeltPieceType::StairHead
	});
	TestEqual(TEXT("It has a foot, its steps and a head"), Bodies.Num(), StepCount + 2);
	for (int32 BodyIndex = 1; BodyIndex < Bodies.Num(); ++BodyIndex)
	{
		TestTrue(TEXT("They follow on each other"),
		         FMath::IsNearlyEqual(Bodies[BodyIndex - 1].FlowEnd, Bodies[BodyIndex].FlowStart, Tolerance));
	}
	const double Length = Network.FindChannel(StairId)->GetLength();
	TestTrue(TEXT("It fills the room between the pools"),
	         FMath::IsNearlyEqual(Bodies[0].FlowStart, ForgeMeltKit::PoolRadius, Tolerance) &&
	         FMath::IsNearlyEqual(Bodies.Last().FlowEnd, Length - ForgeMeltKit::PoolRadius, Tolerance));
	TestTrue(TEXT("The head lies on the level of its pool"),
	         FMath::IsNearlyEqual(Bodies.Last().Transform.GetLocation().Z, StepCount * StepRise, Tolerance));
	TestEqual(TEXT("Every step has a basin"), CountPieces(Pieces, EForgeMeltPieceType::StairBasin), StepCount);
	TestEqual(TEXT("Every basin pours, and the foot"), CountPieces(Pieces, EForgeMeltPieceType::StairPour), StepCount + 1);
	const TArray<FForgeMeltPiece> Pumps = FindPieces(Pieces, StairId, {EForgeMeltPieceType::StairPump});
	TestTrue(TEXT("There is one pump, on +Y"), Pumps.Num() == 1 && Pumps[0].Transform.GetLocation().Y > 300.0);
	TestEqual(TEXT("A stair has no gate"), CountPieces(Pieces, EForgeMeltPieceType::GateFrame), 0);
	TestEqual(TEXT("A stair has no trough"), FindTroughs(Pieces, StairId).Num(), 0);

	Network.SetPartBroken(StairId, 2, true);
	Network.SetPumpBroken(StairId, true);
	const TArray<FForgeMeltPiece> Broken = ForgeMeltLayout::MakeLayout(Network);
	TestEqual(TEXT("The broken step has a broken base"), CountPieces(Broken, EForgeMeltPieceType::StairBaseBroken), 1);
	TestEqual(TEXT("and a broken basin"), CountPieces(Broken, EForgeMeltPieceType::StairBasinBroken), 1);
	TestEqual(TEXT("The others are whole"), CountPieces(Broken, EForgeMeltPieceType::StairBasin), StepCount - 1);
	TestEqual(TEXT("The pump is broken"), CountPieces(Broken, EForgeMeltPieceType::StairPumpBroken), 1);
	TestEqual(TEXT("There is no whole pump"), CountPieces(Broken, EForgeMeltPieceType::StairPump), 0);

	Network.SetChannelBuilt(StairId, false);
	for (const FForgeMeltPiece& Piece : ForgeMeltLayout::MakeLayout(Network))
	{
		const bool bIsMetal = Piece.Type == EForgeMeltPieceType::StairBasinMelt || Piece.Type == EForgeMeltPieceType::StairPour;
		TestTrue(TEXT("A planned stair is shown as planned, without metal"), Piece.ChannelId != StairId ||
		         (Piece.Look == EForgeMeltLook::Planned && not bIsMetal));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltLocalChangesTest, "RTS.ForgeMelt.Layout.AddingLeavesFarPieces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltLocalChangesTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltLayoutTestHelpers;
	int32 FirstId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(3000.0, FirstId);
	const int32 PoolId = GetEndNodeId(Network, FirstId);
	AddFlow(Network, PoolId, FVector2D(7000.0, 0.0));
	Network.SetAllBuilt();
	const TArray<FForgeMeltPiece> Before = ForgeMeltLayout::MakeLayout(Network);
	TestTrue(TEXT("The same network gives the same pieces"),
	         GetKeys(Before).Difference(GetKeys(ForgeMeltLayout::MakeLayout(Network))).IsEmpty());

	const int32 BranchId = AddFlow(Network, PoolId, FVector2D(3000.0, 4000.0));
	TestTrue(TEXT("The branch fits"), BranchId != INDEX_NONE);
	Network.SetAllBuilt();
	const TSet<uint64> KeysAfter = GetKeys(ForgeMeltLayout::MakeLayout(Network));
	for (const FForgeMeltPiece& Piece : Before)
	{
		TestTrue(TEXT("Only the rim of the pool changes"),
		         KeysAfter.Contains(Piece.GetKey()) || Piece.Type == EForgeMeltPieceType::PoolRim_15);
	}

	// A pool in the second channel lays that channel anew, and nothing else.
	const int32 SecondId = Network.GetChannelsFrom(PoolId)[0];
	const TArray<FForgeMeltPiece> BeforeSplit = ForgeMeltLayout::MakeLayout(Network);
	TestTrue(TEXT("The pool fits"), Network.InsertPool(SecondId, 2000.0) != INDEX_NONE);
	const TSet<uint64> KeysAfterSplit = GetKeys(ForgeMeltLayout::MakeLayout(Network));
	for (const FForgeMeltPiece& Piece : BeforeSplit)
	{
		TestTrue(TEXT("Other channels and pools stay"),
		         Piece.ChannelId == SecondId || KeysAfterSplit.Contains(Piece.GetKey()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltPlannedPoolTest, "RTS.ForgeMelt.Layout.PlannedPoolInBuiltChannel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltPlannedPoolTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltLayoutTestHelpers;
	int32 ChannelId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(8000.0, ChannelId);
	TestTrue(TEXT("A pool fits in the channel"), Network.InsertPool(ChannelId, 4000.0) != INDEX_NONE);
	const TArray<FForgeMeltPiece> Pieces = ForgeMeltLayout::MakeLayout(Network);
	const TArray<FForgeMeltPiece> NewPieces = FindPieces(Pieces, INDEX_NONE, {
		EForgeMeltPieceType::PoolBase, EForgeMeltPieceType::PoolRim_15, EForgeMeltPieceType::PoolMouth,
		EForgeMeltPieceType::GateFrame, EForgeMeltPieceType::GateLeaf});
	TestTrue(TEXT("The new pool and its gate are planned"), not NewPieces.IsEmpty() &&
	not NewPieces.ContainsByPredicate(
		[](const FForgeMeltPiece& Piece) { return Piece.Look != EForgeMeltLook::Planned; }));
	TestEqual(TEXT("A planned pool has no metal"), CountPieces(Pieces, EForgeMeltPieceType::PoolMelt), 0);
	const TArray<FForgeMeltPiece> Troughs = FindTroughs(Pieces, INDEX_NONE);
	TestTrue(TEXT("Both halves of the channel stay built"), not Troughs.IsEmpty() &&
	not Troughs.ContainsByPredicate(
		[](const FForgeMeltPiece& Piece) { return Piece.Look != EForgeMeltLook::Built; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltFrontTest, "RTS.ForgeMelt.Layout.FrontIsSharp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltFrontTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltLayoutParts;
	constexpr double Tolerance = 0.001;
	TestTrue(TEXT("A front halfway a piece gives the numbers of the material"),
	         GetMeltHeats(400.0, 800.0, 600.0, 1.0).Equals(FVector2D(3.0, -2.0), Tolerance));
	TestTrue(TEXT("Metal behind the front is hot"),
	         GetMeltHeats(0.0, 400.0, 600.0, 1.0).Equals(FVector2D(1.0, 1.0), Tolerance));
	TestTrue(TEXT("Nothing is hot ahead of the front"),
	         GetMeltHeats(800.0, 1200.0, 600.0, 1.0).Equals(FVector2D::ZeroVector, Tolerance));
	TestTrue(TEXT("Metal that has set is cold everywhere"),
	         GetMeltHeats(400.0, 800.0, 600.0, 0.0).Equals(FVector2D::ZeroVector, Tolerance));
	const FVector2D Before = GetMeltHeats(0.0, 400.0, 410.0, 1.0);
	const FVector2D After = GetMeltHeats(400.0, 515.0, 410.0, 1.0);
	TestTrue(TEXT("Pieces of other lengths meet with the same heat"), FMath::IsNearlyEqual(Before.Y, After.X, Tolerance));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltStepPoseTest, "RTS.ForgeMelt.Layout.StepsTakeTurns",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltStepPoseTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltStairMotion;
	constexpr double StepRise = 80.0;
	constexpr int32 StepCount = 6;
	const auto GetIsAtRest = [](const FForgeMeltStepPose& Pose)
	{
		return FMath::IsNearlyZero(Pose.Lift, 0.01) && FMath::IsNearlyZero(Pose.TiltDegrees, 0.01) && not Pose.bIsPouring;
	};
	for (int32 StepIndex = 0; StepIndex < StepCount; ++StepIndex)
	{
		for (int32 HalfCycle = 0; HalfCycle < 12; ++HalfCycle)
		{
			TestTrue(TEXT("All basins are down between two turns"), GetIsAtRest(
				ForgeMeltLayout::GetStepPose(StepIndex, StepRise, HalfCycle * HalfCycleSeconds)));
		}
	}
	double LargestLift = 0.0;
	double LargestTilt = 0.0;
	for (double Seconds = StartSeconds; Seconds < 40.0; Seconds += 0.05)
	{
		for (int32 StepIndex = 0; StepIndex < StepCount; ++StepIndex)
		{
			const FForgeMeltStepPose Pose = ForgeMeltLayout::GetStepPose(StepIndex, StepRise, Seconds);
			const FForgeMeltStepPose Next = ForgeMeltLayout::GetStepPose(StepIndex + 1, StepRise, Seconds);
			LargestLift = FMath::Max(LargestLift, Pose.Lift);
			LargestTilt = FMath::Max(LargestTilt, Pose.TiltDegrees);
			TestTrue(TEXT("Neighbours take turns"), GetIsAtRest(Pose) || GetIsAtRest(Next));
			TestTrue(TEXT("What one basin pours is in the next"),
			         not Pose.bIsPouring || FMath::IsNearlyEqual(Pose.Fill + Next.Fill, 1.0, 0.001));
			TestTrue(TEXT("A basin only tips at the top"),
			         Pose.TiltDegrees < 0.01 || FMath::IsNearlyEqual(Pose.Lift, StepRise + ExtraLift, 0.01));
		}
	}
	TestTrue(TEXT("Basins reach the full height"), FMath::IsNearlyEqual(LargestLift, StepRise + ExtraLift, 0.01));
	TestTrue(TEXT("Basins tip all the way"), FMath::IsNearlyEqual(LargestTilt, PourDegrees, 0.01));

	FForgeMeltPiece Basin;
	Basin.Motion = EForgeMeltMotion::Basin;
	FForgeMeltStepPose Tipped;
	Tipped.Lift = StepRise + ExtraLift;
	Tipped.TiltDegrees = PourDegrees;
	const FTransform Posed = ForgeMeltLayout::GetPosedTransform(Basin, Tipped);
	TestTrue(TEXT("The lip is the hinge and only goes up"),
	         FVector::Distance(Posed.GetLocation(), FVector(0.0, 0.0, StepRise + ExtraLift)) < 0.01);
	TestTrue(TEXT("The back of a tipped basin is higher than its lip"),
	         Posed.TransformPosition(FVector(-250.0, 0.0, 0.0)).Z > Posed.GetLocation().Z + 100.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltRefusedLayoutTest, "RTS.ForgeMelt.Layout.RefusedPartsAreRed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltRefusedLayoutTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltLayoutTestHelpers;
	FForgeMeltPlan Plan;
	Plan.Refusal = EForgeMeltRefusal::Blocked;
	Plan.Route.Parts.Add(MakeFlowPart(FVector2D::ZeroVector, FVector2D(4000.0, 0.0)));
	Plan.Curve = Plan.Route.Parts[0].Curve;
	Plan.Route.Failures.Add({EForgeMeltRefusal::Blocked, 1900.0, 2100.0});
	const TArray<FForgeMeltPiece> Pieces = ForgeMeltLayout::MakeRefusedLayout(Plan);
	const TArray<FForgeMeltPiece> Troughs = FindTroughs(Pieces, INDEX_NONE);
	TestEqual(TEXT("The whole line is shown"), GetCoverProblem(Troughs, 0.0, 4000.0), FString());
	for (const FForgeMeltPiece& Trough : Troughs)
	{
		const bool bIsToBlame = Trough.FlowStart < 2100.0 && Trough.FlowEnd > 1900.0;
		TestTrue(TEXT("Only the part to blame is red"),
		         Trough.Look == (bIsToBlame ? EForgeMeltLook::Refused : EForgeMeltLook::Planned));
	}
	Plan.Route.Failures.Reset();
	Plan.Route.Parts.Reset();
	const TArray<FForgeMeltPiece> AllRed = ForgeMeltLayout::MakeRefusedLayout(Plan);
	TestTrue(TEXT("Without a route the whole line is red"), not AllRed.IsEmpty() &&
	not AllRed.ContainsByPredicate(
		[](const FForgeMeltPiece& Piece) { return Piece.Look != EForgeMeltLook::Refused; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltRefusedBentStairTest, "RTS.ForgeMelt.Layout.RefusedStairFollowsBend",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltRefusedBentStairTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltLayoutTestHelpers;
	constexpr int32 StepCount = 4;
	constexpr double StepRise = 80.0;
	constexpr double FlowRise = 150.0;
	const double StairLength = ForgeMeltRoute::GetStairLength(StepCount);
	// A flow part that rises with the ground, a stair on a bend, and a stair from its head pool to the end of the line.
	FForgeMeltPlan Plan;
	Plan.Refusal = EForgeMeltRefusal::StairOnBend;
	Plan.Route.Parts.Add(MakeFlowPart(FVector2D::ZeroVector, FVector2D(3000.0, 0.0), 0.0, FlowRise));
	FForgeMeltRoutePart Bent = MakeStairPart(FVector2D(3000.0, 0.0), 0.0, StepCount, StepRise, FlowRise);
	Bent.Curve.Segments = {FForgeMeltSegment{FVector2D(3000.0, 0.0), 0.0, StairLength, 1.0 / 2000.0}};
	Bent.LineStart = 3000.0;
	Bent.LineEnd = Bent.LineStart + StairLength;
	FForgeMeltRoutePart Last = MakeStairPart(
		Bent.Curve.GetPoint(StairLength), Bent.Curve.GetYawAt(StairLength), StepCount, StepRise,
		FlowRise + StepCount * StepRise);
	Last.LineStart = Bent.LineEnd;
	Last.LineEnd = Last.LineStart + StairLength;
	Plan.Route.Parts.Add(Bent);
	Plan.Route.Parts.Add(Last);
	Plan.Route.Failures.Add({EForgeMeltRefusal::StairOnBend, Bent.LineStart, Bent.LineEnd});

	const TArray<FForgeMeltPiece> Pieces = ForgeMeltLayout::MakeRefusedLayout(Plan);
	TestEqual(TEXT("A flow part may rise"),
	          GetCoverProblem(FindTroughs(Pieces, INDEX_NONE), 0.0, 3000.0 - ForgeMeltKit::PoolRadius), FString());
	TestEqual(TEXT("Two stairs share a pool, and the last one has its head pool"),
	          CountPieces(Pieces, EForgeMeltPieceType::PoolBase), 3);
	const TArray<FForgeMeltPiece> Steps = Pieces.FilterByPredicate(
		[](const FForgeMeltPiece& Piece) { return Piece.Type == EForgeMeltPieceType::StairBase_280; });
	if (not TestEqual(TEXT("Both stairs have all their steps"), Steps.Num(), StepCount * 2))
	{
		return false;
	}
	for (int32 StepIndex = 0; StepIndex < StepCount; ++StepIndex)
	{
		const FForgeMeltPiece& Step = Steps[StepIndex];
		const FVector2D OnCurve = Bent.Curve.GetPoint((Step.FlowStart + Step.FlowEnd) * 0.5);
		TestTrue(TEXT("Steps follow the bend"),
		         FVector2D::Distance(FVector2D(Step.Transform.GetLocation()), OnCurve) < Tolerance);
		TestTrue(TEXT("The bent stair is red"), Step.Look == EForgeMeltLook::Refused);
	}
	const FForgeMeltPiece* Head = Pieces.FindByPredicate(
		[](const FForgeMeltPiece& Piece) { return Piece.Type == EForgeMeltPieceType::StairHead; });
	const FVector2D PoolEdge = Bent.Curve.GetPoint(StairLength - ForgeMeltKit::PoolRadius);
	TestTrue(TEXT("The head of the bent stair reaches its pool"), Head != nullptr && FVector2D::Distance(FVector2D(
		Head->Transform.TransformPosition(FVector(ForgeMeltKit::StairHeadLength, 0.0, 0.0))), PoolEdge) < 10.0);
	return true;
}

#endif
