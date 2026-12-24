// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "ShieldRailTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailLocalChangesTest, "RTS.ShieldRail.Layout.AddingLeavesFarPieces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailLocalChangesTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	constexpr double LargestReach = 2000.0;
	for (const double Degrees : {15.0, 45.0, 90.0})
	{
		FShieldRailNetwork Network;
		const int32 MainId = AddStraight(Network, FVector2D(-5000.0, 0.0), FVector2D(5000.0, 0.0));
		const TArray<FShieldRailPiece> Before = ShieldRailLayout::MakeLayout(Network);
		const FVector2D BranchEnd = ShieldRailMath::GetDirection(FMath::DegreesToRadians(Degrees)) * 4500.0;
		const int32 BranchId = AddStraight(
			Network, FVector2D::ZeroVector, BranchEnd, FShieldRailJoin::MakeTrack(MainId, 5000.0));
		const TArray<FShieldRailPiece> After = ShieldRailLayout::MakeLayout(Network);
		const double Reach = GetLargestChangeDistance(Before, After, FVector2D::ZeroVector);
		TestTrue(FString::Printf(TEXT("At %.0f degrees pieces change"), Degrees), Reach > 0.0);
		TestTrue(FString::Printf(TEXT("At %.0f degrees none further than 20 metres"), Degrees), Reach < LargestReach);
		Network.RemoveTrack(BranchId);
		TestTrue(TEXT("Removing the track gives the old pieces back"), GetLayoutKeys(Network) == GetSortedKeys(Before));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailParallelTracksTest, "RTS.ShieldRail.Layout.ParallelTracks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailParallelTracksTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	FShieldRailNetwork Network;
	AddStraight(Network, FVector2D(-4000.0, 0.0), FVector2D(4000.0, 0.0));
	const TArray<FShieldRailPiece> Before = ShieldRailLayout::MakeLayout(Network);
	const int32 SecondId = AddStraight(Network, FVector2D(-4000.0, 500.0), FVector2D(4000.0, 500.0));
	TestTrue(TEXT("Two tracks five metres apart fit"), SecondId != INDEX_NONE);
	const TArray<FShieldRailPiece> After = ShieldRailLayout::MakeLayout(Network);
	TestTrue(TEXT("The first one does not change"),
	         GetLargestChangeDistance(Before, After, FVector2D::ZeroVector) == 0.0);
	TestEqual(TEXT("They have no frogs"), CountFrogs(After), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailJunctionPiecesTest, "RTS.ShieldRail.Layout.JunctionPieces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailJunctionPiecesTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	FShieldRailNetwork Network;
	const int32 MainId = AddStraight(Network, FVector2D(-5000.0, 0.0), FVector2D(5000.0, 0.0));
	AddStraight(
		Network, FVector2D::ZeroVector, ShieldRailMath::GetDirection(FMath::DegreesToRadians(15.0)) * 4500.0,
		FShieldRailJoin::MakeTrack(MainId, 5000.0));
	const TArray<FShieldRailPiece> Pieces = ShieldRailLayout::MakeLayout(Network);
	const int32 LongSleeperCount = CountPieces(Pieces, EShieldRailPieceType::Sleeper_560) +
		CountPieces(Pieces, EShieldRailPieceType::Sleeper_660) + CountPieces(Pieces, EShieldRailPieceType::Sleeper_760) +
		CountPieces(Pieces, EShieldRailPieceType::Sleeper_860);
	TestTrue(TEXT("The main route has long sleepers"), LongSleeperCount > 0);
	TestTrue(TEXT("Rails that cross at a sharp angle have the longest frog"),
	         CountPieces(Pieces, EShieldRailPieceType::Frog_20) > 0);
	for (const FShieldRailPiece& Piece : Pieces)
	{
		const double SineToMain = FMath::Abs(Piece.Transform.GetUnitAxis(EAxis::X).Y);
		TestTrue(TEXT("A frog lies along the line that halves the sharp angle"),
		         Piece.Type != EShieldRailPieceType::Frog_20 || SineToMain < FMath::Sin(FMath::DegreesToRadians(12.0)));
	}
	TestTrue(TEXT("There is a switch stand"), CountPieces(Pieces, EShieldRailPieceType::SwitchStand) > 0);
	TestEqual(TEXT("Every dead end has a buffer stop"), CountPieces(Pieces, EShieldRailPieceType::BufferStop), 3);
	const bool bIsMainWhole = not Pieces.ContainsByPredicate([](const FShieldRailPiece& Piece)
	{
		// The main route's sleepers lie square to X.
		return Piece.Type >= EShieldRailPieceType::Sleeper_560 && Piece.Type <= EShieldRailPieceType::Sleeper_860 &&
			FMath::Abs(Piece.Transform.GetUnitAxis(EAxis::X).Y) > 0.3;
	});
	TestTrue(TEXT("The long sleepers are the main route's"), bIsMainWhole);

	FShieldRailNetwork Crossing;
	AddStraight(Crossing, FVector2D(-4000.0, 0.0), FVector2D(4000.0, 0.0));
	AddStraight(Crossing, FVector2D(0.0, -4000.0), FVector2D(0.0, 4000.0));
	TestTrue(TEXT("A square crossing has a frog where each pair of rails cross"),
	         CountPieces(ShieldRailLayout::MakeLayout(Crossing), EShieldRailPieceType::Frog) >= 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSpacingTest, "RTS.ShieldRail.Layout.SpacingRunsOn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSpacingTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	FShieldRailNetwork Network;
	AddStraight(Network, FVector2D(0.0, 0.0), FVector2D(4100.0, 0.0));
	const FShieldRailTrackPlan Plan = ShieldRailPaths::PlanDraggedTrack(
		Network, {FVector2D(4100.0, 0.0), FVector2D(9000.0, 2500.0)}, FShieldRailTerrain(), 500.0);
	TestTrue(TEXT("The track goes on"), Plan.GetIsAllowed());
	// The bend may start right at the joint, so that sleepers are a little nearer along X.
	constexpr double BendTolerance = 4.0;
	TArray<double> Distances;
	for (const FShieldRailPiece& Piece : ShieldRailLayout::MakeLayout(Plan.Network))
	{
		if (GetIsSleeper(Piece) && Piece.GetLocation().X < 4300.0)
		{
			Distances.Add(Piece.GetLocation().X);
		}
		if (Piece.bIsBent && Piece.Type == EShieldRailPieceType::RailPair_400)
		{
			const double Length = Piece.StartTangent.Size();
			TestTrue(TEXT("Bent pieces are about four metres long"), Length > 199.0 && Length < 601.0);
		}
	}
	Distances.Sort();
	TestTrue(TEXT("There are sleepers on both sides of the joint"), Distances.Num() > 26);
	for (int32 SleeperIndex = 1; SleeperIndex < Distances.Num(); ++SleeperIndex)
	{
		TestTrue(TEXT("Sleepers keep their spacing over the joint"),
		         FMath::IsNearlyEqual(Distances[SleeperIndex] - Distances[SleeperIndex - 1], 160.0, BendTolerance));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailCutLookTest, "RTS.ShieldRail.Layout.CutAndRefused",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailCutLookTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	FShieldRailNetwork Network;
	const int32 TrackId = AddStraight(Network, FVector2D(0.0, 0.0), FVector2D(8000.0, 0.0));
	Network.SetSectionCut(TrackId, 4, true);
	const TArray<FShieldRailPiece> Pieces = ShieldRailLayout::MakeLayout(Network);
	const int32 CutEndCount = CountPieces(Pieces, EShieldRailPieceType::CutEnd_A) +
		CountPieces(Pieces, EShieldRailPieceType::CutEnd_B);
	const int32 DebrisCount = CountPieces(Pieces, EShieldRailPieceType::CutDebris_A) +
		CountPieces(Pieces, EShieldRailPieceType::CutDebris_B);
	TestEqual(TEXT("A cut has two broken ends"), CutEndCount, 2);
	TestEqual(TEXT("And debris"), DebrisCount, 1);
	int32 CutPieceCount = 0;
	for (const FShieldRailPiece& Piece : Pieces)
	{
		if (Piece.Look != EShieldRailLook::Cut)
		{
			continue;
		}
		++CutPieceCount;
		const double X = Piece.GetLocation().X;
		TestTrue(TEXT("Only the cut section shows as cut"), X > 3199.0 && X < 4001.0);
	}
	for (const FShieldRailPiece& Piece : Pieces)
	{
		const double X = Piece.GetLocation().X;
		const double FacingX = Piece.Transform.GetUnitAxis(EAxis::X).X;
		TestFalse(TEXT("The cut has no gravel of its own"),
		          Piece.Type == EShieldRailPieceType::Bed_400 && X > 3199.0 && X < 3999.0);
		TestTrue(TEXT("The first broken end lies on the last good point"),
		         Piece.Type != EShieldRailPieceType::CutEnd_A || (FMath::IsNearlyEqual(X, 3200.0, 0.1) && FacingX > 0.99));
		TestTrue(TEXT("The other one faces back into the cut"),
		         Piece.Type != EShieldRailPieceType::CutEnd_B || (FMath::IsNearlyEqual(X, 4000.0, 0.1) && FacingX < -0.99));
	}
	TestTrue(TEXT("The missing rails and sleepers are shown"), CutPieceCount >= 6);

	const FShieldRailCurve Curve = FShieldRailCurve::MakeStraight(FVector2D(0.0, 0.0), FVector2D(6000.0, 0.0));
	const TArray<FShieldRailPiece> Refused = ShieldRailLayout::MakeRefusedLayout(
		Curve, {FShieldRailFailure{EShieldRailRefusal::Blocked, 2000.0, 3000.0}});
	bool bHasRefused = false;
	for (const FShieldRailPiece& Piece : Refused)
	{
		const double X = Piece.GetLocation().X;
		const bool bIsInside = X > 1999.0 && X < 2999.0;
		bHasRefused |= Piece.Look == EShieldRailLook::Refused;
		TestTrue(TEXT("Exactly the blocked part is refused"), (Piece.Look == EShieldRailLook::Refused) == bIsInside);
	}
	TestTrue(TEXT("There is a refused part"), bHasRefused);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailGroundKindsTest, "RTS.ShieldRail.Layout.PavedAndRaised",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailGroundKindsTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	FShieldRailCurve Curve = FShieldRailCurve::MakeStraight(FVector2D(0.0, 0.0), FVector2D(8000.0, 0.0), 100.0);
	for (FShieldRailHeightKnot& Knot : Curve.Knots)
	{
		Knot.Ground = 0.0;
	}
	FShieldRailNetwork Network;
	int32 TrackId = INDEX_NONE;
	Network.AddTrack(Curve, MakeNewTrack(), TrackId);
	Network.SetTrackRanges(TrackId, {
		                       FShieldRailTrackRange{EShieldRailRangeKind::Paved, 2000.0, 2800.0},
		                       FShieldRailTrackRange{EShieldRailRangeKind::Slab, 0.0, 700.0},
		                       FShieldRailTrackRange{EShieldRailRangeKind::RetainingWall, 4000.0, 6000.0}
	                       });
	const TArray<FShieldRailPiece> Pieces = ShieldRailLayout::MakeLayout(Network);
	TestTrue(TEXT("There are plates"), CountPieces(Pieces, EShieldRailPieceType::BedPaved_400) >= 2);
	TestEqual(TEXT("Both ends of the plates run out on gravel"),
	          CountPieces(Pieces, EShieldRailPieceType::BedPavedEnd), 2);
	TestEqual(TEXT("The platform has one entry"), CountPieces(Pieces, EShieldRailPieceType::PlatformEntry), 1);
	TestTrue(TEXT("Raised track has slopes"), CountPieces(Pieces, EShieldRailPieceType::Embankment_400) > 0);
	TestTrue(TEXT("And a wall where asked"), CountPieces(Pieces, EShieldRailPieceType::EmbankmentWall_400) >= 5);
	TestEqual(TEXT("Only the end on gravel has a round end"), CountPieces(Pieces, EShieldRailPieceType::BedEnd), 1);
	const bool bHasSleepersOnPlatform = Pieces.ContainsByPredicate([](const FShieldRailPiece& Piece)
	{
		return GetIsSleeper(Piece) && Piece.GetLocation().X < 600.0;
	});
	TestTrue(TEXT("The rails on a platform lie on sleepers"), bHasSleepersOnPlatform);
	for (const FShieldRailPiece& Piece : Pieces)
	{
		const double X = Piece.GetLocation().X;
		if (Piece.Type == EShieldRailPieceType::PlatformEntry)
		{
			TestTrue(TEXT("The entry sits on the edge and faces into the platform"),
			         FMath::IsNearlyEqual(X, 700.0, 0.1) && Piece.Transform.GetUnitAxis(EAxis::X).X < -0.99);
		}
		if (GetIsSleeper(Piece))
		{
			TestFalse(TEXT("No sleepers show in plates"), X > 2001.0 && X < 2799.0);
			TestTrue(TEXT("Nor in the sill of the platform"), FMath::Abs(X - 700.0) > 75.0);
			TestTrue(TEXT("Sleepers lie at the height of the track"),
			         FMath::IsNearlyEqual(Piece.GetLocation().Z, 100.0, 0.01));
		}
		if (Piece.Type == EShieldRailPieceType::Embankment_400)
		{
			TestTrue(TEXT("Slopes stand on the ground and reach the track"),
			         FMath::IsNearlyZero(Piece.Start.Z, 0.01) && FMath::IsNearlyEqual(Piece.StartScale.Y, 1.0, 0.001));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSharedRailsTest, "RTS.ShieldRail.Layout.RailsDoNotOverlap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSharedRailsTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	constexpr double LargestSine = 0.2;
	for (const double Degrees : {15.0, 45.0, 90.0})
	{
		FShieldRailNetwork Network;
		const int32 MainId = AddStraight(Network, FVector2D(-5000.0, 0.0), FVector2D(5000.0, 0.0));
		AddStraight(
			Network, FVector2D::ZeroVector, ShieldRailMath::GetDirection(FMath::DegreesToRadians(Degrees)) * 4500.0,
			FShieldRailJoin::MakeTrack(MainId, 5000.0));
		int32 RailCount = 0;
		for (const FShieldRailPiece& Piece : ShieldRailLayout::MakeLayout(Network))
		{
			if (Piece.Type != EShieldRailPieceType::RailSingle_400)
			{
				continue;
			}
			++RailCount;
			const auto GetIsClear = [LargestSine](const FVector& Location, const FVector& Tangent)
			{
				const bool bIsAlongMain = FMath::Abs(Tangent.Y) < LargestSine * Tangent.Size();
				const double GapToMainRail = FMath::Abs(FMath::Abs(Location.Y) - ShieldRailKit::HalfGauge);
				return not bIsAlongMain || GapToMainRail > ShieldRailKit::RailWidth - 1.0;
			};
			TestTrue(FString::Printf(TEXT("At %.0f degrees no rail lies on a rail of the main track"), Degrees),
			         GetIsClear(Piece.Start, Piece.StartTangent) && GetIsClear(Piece.End, Piece.EndTangent));
		}
		TestTrue(TEXT("The bend has both its rails"), RailCount >= 2);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailPiecesFitTest, "RTS.ShieldRail.Layout.PiecesFit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailPiecesFitTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	constexpr double Radius = 1200.0;
	constexpr double StraightLength = 900.0;
	// A straight, a quarter turn to the right and a climb that begins halfway.
	FShieldRailCurve Curve = FShieldRailCurve::MakeStraight(FVector2D(0.0, 0.0), FVector2D(StraightLength, 0.0));
	Curve.Segments.Add({FVector2D(StraightLength, 0.0), 0.0, Radius * UE_DOUBLE_HALF_PI, 1.0 / Radius});
	Curve.Knots = {{0.0, 0.0, 0.0}, {600.0, 0.0, 0.0}, {Curve.GetLength(), 100.0, 0.0}};
	const FVector2D Centre(StraightLength, Radius);

	TArray<FShieldRailPiece> Rails = ShieldRailLayout::MakeRefusedLayout(Curve, {}).FilterByPredicate(
		[](const FShieldRailPiece& Piece) { return Piece.Type == EShieldRailPieceType::RailPair_400; });
	TestTrue(TEXT("There are pieces to compare"), Rails.Num() >= 6);
	FVector LastEnd = FVector::ZeroVector;
	FVector LastDirection = FVector::ForwardVector;
	for (const FShieldRailPiece& Rail : Rails)
	{
		const FVector Along = Rail.Transform.GetUnitAxis(EAxis::X);
		const FVector UnbentEnd =
			Rail.Transform.GetLocation() + Along * Rail.Transform.GetScale3D().X * ShieldRailKit::PieceLength;
		const FVector End = Rail.bIsBent ? Rail.End : UnbentEnd;
		const FVector StartDirection = Rail.bIsBent ? Rail.StartTangent.GetSafeNormal() : Along;
		TestTrue(TEXT("A piece starts where the last one ends"), Rail.GetLocation().Equals(LastEnd, 0.1));
		TestTrue(TEXT("And in the same direction"), StartDirection.Equals(LastDirection, 0.005));
		LastEnd = End;
		LastDirection = Rail.bIsBent ? Rail.EndTangent.GetSafeNormal() : Along;

		const bool bStartsInBend = Rail.GetLocation().X > StraightLength - 0.1;
		TestTrue(TEXT("No piece runs from the straight into the bend"), bStartsInBend || End.X < StraightLength + 0.1);
		if (bStartsInBend)
		{
			const FVector Middle = (Rail.Start + Rail.End) * 0.5 + (Rail.StartTangent - Rail.EndTangent) * 0.125;
			TestTrue(TEXT("A bent piece follows the arc"),
			         FMath::IsNearlyEqual(FVector2D::Distance(FVector2D(Middle), Centre), Radius, 0.1));
		}
	}
	return true;
}

#endif
