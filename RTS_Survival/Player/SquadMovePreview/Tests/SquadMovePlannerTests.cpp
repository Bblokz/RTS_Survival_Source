#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Player/SquadMovePreview/SquadMovePlanner.h"

namespace SquadMovePlannerTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** Soldiers of one squad standing in a line behind the origin, facing +X. */
	void AddSquad(FSquadMovePlanRequest& Request, const int32 UnitCount, const FVector& SquadCentre)
	{
		const int32 SquadIndex = Request.SquadCount;
		++Request.SquadCount;
		for (int32 UnitIndex = 0; UnitIndex < UnitCount; ++UnitIndex)
		{
			FSquadMovePlannerUnit& Unit = Request.Units.AddDefaulted_GetRef();
			Unit.SquadIndex = SquadIndex;
			Unit.Location = SquadCentre + FVector(0.0f, static_cast<float>(UnitIndex) * 100.0f, 0.0f);
		}
	}

	/** Cover whose soldier stands at Location and looks along TowardCover. */
	FRTSCoverPoint MakeCover(
		const int64 PointId,
		const FVector& Location,
		const FVector& TowardCover,
		const ERTSCoverType CoverType)
	{
		FRTSCoverPoint CoverPoint;
		CoverPoint.PointId = PointId;
		CoverPoint.Location = Location;
		CoverPoint.CoverNormal = -TowardCover;
		CoverPoint.CoverType = CoverType;
		return CoverPoint;
	}

	FSquadMovePlanRequest MakeRequest(const FVector& Anchor)
	{
		FSquadMovePlanRequest Request;
		Request.Anchor = Anchor;
		Request.Facing = FVector::ForwardVector;
		return Request;
	}

	int32 CountType(const FSquadMovePlan& Plan, const ESquadPlannedPositionType Type)
	{
		int32 Count = 0;
		for (const FSquadUnitPlannedPosition& Position : Plan.UnitPositions)
		{
			Count += Position.Type == Type ? 1 : 0;
		}
		return Count;
	}

	bool UsesCover(const FSquadMovePlan& Plan, const int64 PointId)
	{
		for (const FSquadUnitPlannedPosition& Position : Plan.UnitPositions)
		{
			if (Position.GetIsCover() && Position.CoverPoint.PointId == PointId)
			{
				return true;
			}
		}
		return false;
	}

	float SmallestSpacing(const FSquadMovePlan& Plan)
	{
		float Smallest = TNumericLimits<float>::Max();
		for (int32 First = 0; First < Plan.UnitPositions.Num(); ++First)
		{
			for (int32 Second = First + 1; Second < Plan.UnitPositions.Num(); ++Second)
			{
				Smallest = FMath::Min(Smallest, FVector::Dist2D(
					Plan.UnitPositions[First].Location,
					Plan.UnitPositions[Second].Location));
			}
		}
		return Smallest;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerPreparedStandsTest,
	"RTS.SquadMovePlanner.PreparedStandsBeforePlainCoverBetweenThem",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerPreparedStandsTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTestsPrivate;
	// Two stands behind a vehicle's shields with plain cover between them, too close to both to share.
	FSquadMovePlanRequest Request = MakeRequest(FVector(2000.0f, 0.0f, 0.0f));
	AddSquad(Request, 3, FVector::ZeroVector);
	Request.CoverPoints.Add(MakeCover(1, FVector(2000.0f, 0.0f, 0.0f), FVector::ForwardVector, ERTSCoverType::Crouch));
	Request.CoverPoints.Add(MakeCover(2, FVector(2000.0f, -50.0f, 0.0f), FVector::RightVector, ERTSCoverType::TrenchStandUp));
	Request.CoverPoints.Add(MakeCover(3, FVector(2000.0f, 50.0f, 0.0f), FVector::RightVector, ERTSCoverType::TrenchStandUp));
	Request.CoverPoints[1].bSnapSoldierToSocket = true;
	Request.CoverPoints[2].bSnapSoldierToSocket = true;

	FSquadMovePlan StandsPlan;
	FSquadMovePlanner::BuildPlan(Request, StandsPlan);
	TestTrue(TEXT("Both prepared stands are used"), UsesCover(StandsPlan, 2) && UsesCover(StandsPlan, 3));
	TestFalse(TEXT("Plain cover between the stands stays empty"), UsesCover(StandsPlan, 1));

	Request.CoverPoints[1].bSnapSoldierToSocket = false;
	Request.CoverPoints[2].bSnapSoldierToSocket = false;
	FSquadMovePlan PlainPlan;
	FSquadMovePlanner::BuildPlan(Request, PlainPlan);
	TestTrue(TEXT("Among plain cover the nearest point still wins"), UsesCover(PlainPlan, 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerCoverTypesTest,
	"RTS.SquadMovePlanner.UsesNearbyCoverAndKeepsTypesApart",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerCoverTypesTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTestsPrivate;
	FSquadMovePlanRequest Request = MakeRequest(FVector(2000.0f, 0.0f, 0.0f));
	AddSquad(Request, 4, FVector::ZeroVector);
	Request.CoverPoints.Add(MakeCover(1, FVector(2050.0f, 100.0f, 0.0f), FVector::ForwardVector, ERTSCoverType::Crouch));
	Request.CoverPoints.Add(MakeCover(2, FVector(2050.0f, -150.0f, 0.0f), FVector::ForwardVector, ERTSCoverType::StandingLeft));
	Request.CoverPoints.Add(MakeCover(3, FVector(6000.0f, 0.0f, 0.0f), FVector::ForwardVector, ERTSCoverType::Crouch));

	FSquadMovePlan Plan;
	FSquadMovePlanner::BuildPlan(Request, Plan);
	TestEqual(TEXT("Every soldier gets a position"), Plan.UnitPositions.Num(), 4);
	TestEqual(TEXT("The crouch point near the cursor is a crouch-cover position"),
		CountType(Plan, ESquadPlannedPositionType::CrouchCover), 1);
	TestEqual(TEXT("The standing point near the cursor is a standing-cover position"),
		CountType(Plan, ESquadPlannedPositionType::StandingCover), 1);
	TestEqual(TEXT("Soldiers without cover get regular positions"),
		CountType(Plan, ESquadPlannedPositionType::RegularStanding), 2);
	TestFalse(TEXT("Cover far from the cursor is not used"), UsesCover(Plan, 3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerSpacingTest,
	"RTS.SquadMovePlanner.KeepsPositionsUniqueAndSpaced",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerSpacingTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTestsPrivate;
	FSquadMovePlanRequest Request = MakeRequest(FVector(2000.0f, 0.0f, 0.0f));
	AddSquad(Request, 7, FVector::ZeroVector);
	// A left and a right variant of the same wall end sit almost on top of each other.
	Request.CoverPoints.Add(MakeCover(1, FVector(2000.0f, 0.0f, 0.0f), FVector::ForwardVector, ERTSCoverType::StandingLeft));
	Request.CoverPoints.Add(MakeCover(2, FVector(2000.0f, 20.0f, 0.0f), FVector::ForwardVector, ERTSCoverType::StandingRight));
	Request.CoverPoints.Add(MakeCover(3, FVector(2000.0f, 200.0f, 0.0f), FVector::ForwardVector, ERTSCoverType::Crouch));

	FSquadMovePlan Plan;
	FSquadMovePlanner::BuildPlan(Request, Plan);
	TestEqual(TEXT("Only one of two overlapping cover points is used"),
		CountType(Plan, ESquadPlannedPositionType::StandingCover), 1);
	TestTrue(TEXT("No two soldiers are planned closer than the minimum spacing"),
		SmallestSpacing(Plan) >= Request.Settings.MinimumSlotSpacing - KINDA_SMALL_NUMBER);
	TSet<int64> UsedPointIds;
	for (const FSquadUnitPlannedPosition& Position : Plan.UnitPositions)
	{
		TestTrue(TEXT("Every soldier has a real position type"), Position.Type != ESquadPlannedPositionType::None);
		if (Position.GetIsCover())
		{
			bool bAlreadyUsed = false;
			UsedPointIds.Add(Position.CoverPoint.PointId, &bAlreadyUsed);
			TestFalse(TEXT("A cover point is given to one soldier only"), bAlreadyUsed);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerChosenFacingTest,
	"RTS.SquadMovePlanner.ArrowFacingFiltersCover",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerChosenFacingTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTestsPrivate;
	FSquadMovePlanRequest Request = MakeRequest(FVector(2000.0f, 0.0f, 0.0f));
	AddSquad(Request, 2, FVector::ZeroVector);
	// Both sides of one wall: one soldier would look along +X, the other along -X.
	Request.CoverPoints.Add(MakeCover(1, FVector(1950.0f, 0.0f, 0.0f), FVector::ForwardVector, ERTSCoverType::Crouch));
	Request.CoverPoints.Add(MakeCover(2, FVector(2100.0f, 0.0f, 0.0f), -FVector::ForwardVector, ERTSCoverType::Crouch));

	Request.bFacingChosenByPlayer = true;
	Request.Facing = FVector::ForwardVector;
	FSquadMovePlan ForwardPlan;
	FSquadMovePlanner::BuildPlan(Request, ForwardPlan);
	TestTrue(TEXT("Cover that protects against the arrow's direction is used"), UsesCover(ForwardPlan, 1));
	TestFalse(TEXT("Cover on the far side of the wall is dropped"), UsesCover(ForwardPlan, 2));

	Request.Facing = -FVector::ForwardVector;
	FSquadMovePlan BackwardPlan;
	FSquadMovePlanner::BuildPlan(Request, BackwardPlan);
	TestTrue(TEXT("Turning the arrow around switches to the other side of the wall"), UsesCover(BackwardPlan, 2));
	TestFalse(TEXT("The first side is dropped once it no longer protects"), UsesCover(BackwardPlan, 1));

	Request.bFacingChosenByPlayer = false;
	Request.Facing = FVector::ForwardVector;
	FSquadMovePlan FreePlan;
	FSquadMovePlanner::BuildPlan(Request, FreePlan);
	TestTrue(TEXT("Without an arrow both sides stay available, so the cursor decides"),
		UsesCover(FreePlan, 1) && UsesCover(FreePlan, 2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerFollowsCursorTest,
	"RTS.SquadMovePlanner.PlanFollowsTheCursor",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerFollowsCursorTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTestsPrivate;
	FSquadMovePlanRequest Request = MakeRequest(FVector(2000.0f, 0.0f, 0.0f));
	AddSquad(Request, 3, FVector::ZeroVector);
	Request.CoverPoints.Add(MakeCover(1, FVector(2000.0f, 0.0f, 0.0f), FVector::ForwardVector, ERTSCoverType::Crouch));
	Request.CoverPoints.Add(MakeCover(2, FVector(4000.0f, 0.0f, 0.0f), FVector::ForwardVector, ERTSCoverType::Crouch));

	FSquadMovePlan NearFirstPlan;
	FSquadMovePlanner::BuildPlan(Request, NearFirstPlan);
	TestTrue(TEXT("The cover under the cursor is used"), UsesCover(NearFirstPlan, 1) && not UsesCover(NearFirstPlan, 2));

	Request.Anchor = FVector(4000.0f, 0.0f, 0.0f);
	FSquadMovePlan NearSecondPlan;
	FSquadMovePlanner::BuildPlan(Request, NearSecondPlan);
	TestTrue(TEXT("Moving the cursor moves the plan to the other cover"),
		UsesCover(NearSecondPlan, 2) && not UsesCover(NearSecondPlan, 1));

	Request.Anchor = FVector(3000.0f, 3000.0f, 0.0f);
	FSquadMovePlan OpenPlan;
	FSquadMovePlanner::BuildPlan(Request, OpenPlan);
	TestEqual(TEXT("Away from all cover every soldier stands in the open"),
		CountType(OpenPlan, ESquadPlannedPositionType::RegularStanding), 3);
	for (const FSquadUnitPlannedPosition& Position : OpenPlan.UnitPositions)
	{
		TestTrue(TEXT("Open positions form up around the cursor"),
			FVector::Dist2D(Position.Location, Request.Anchor) <= Request.Settings.RegularUnitSpacing * 1.5f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerFormationTest,
	"RTS.SquadMovePlanner.OpenFormationFollowsFacing",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerFormationTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTestsPrivate;
	FSquadMovePlanRequest Request = MakeRequest(FVector(2000.0f, 500.0f, 0.0f));
	AddSquad(Request, 7, FVector::ZeroVector);
	Request.Facing = FVector::RightVector;
	Request.bFacingChosenByPlayer = true;

	FSquadMovePlan Plan;
	FSquadMovePlanner::BuildPlan(Request, Plan);
	// Seven men form a block of 4 + 3 around the cursor instead of one long line.
	const float HalfRowSpacing = Request.Settings.RegularRowSpacing * 0.5f;
	int32 FrontRowCount = 0;
	int32 BackRowCount = 0;
	FVector LocationSum = FVector::ZeroVector;
	for (const FSquadUnitPlannedPosition& Position : Plan.UnitPositions)
	{
		TestTrue(TEXT("Soldiers in the open face the chosen direction"),
			Position.Facing.Equals(FVector::RightVector, KINDA_SMALL_NUMBER));
		const float DepthBehindAnchor = FVector::DotProduct(Request.Anchor - Position.Location, Request.Facing);
		FrontRowCount += FMath::IsNearlyEqual(DepthBehindAnchor, -HalfRowSpacing, 1.0f) ? 1 : 0;
		BackRowCount += FMath::IsNearlyEqual(DepthBehindAnchor, HalfRowSpacing, 1.0f) ? 1 : 0;
		LocationSum += Position.Location;
	}
	TestEqual(TEXT("The front row is the wider one"), FrontRowCount, 4);
	TestEqual(TEXT("The rest stands in a second row"), BackRowCount, 3);
	TestTrue(TEXT("The block is centred on the cursor"),
		FVector::Dist2D(LocationSum / 7.0f, Request.Anchor) < Request.Settings.RegularRowSpacing * 0.5f);
	TestTrue(TEXT("Rows keep the open spacing"),
		SmallestSpacing(Plan) >= Request.Settings.RegularUnitSpacing - 1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerSquadsTest,
	"RTS.SquadMovePlanner.KeepsSquadsSideBySideWithoutCrossing",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerSquadsTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTestsPrivate;
	FSquadMovePlanRequest Request = MakeRequest(FVector(3000.0f, 0.0f, 0.0f));
	// Facing +X makes +Y the right-hand side: squad 0 stands on the right, squad 1 on the left.
	AddSquad(Request, 3, FVector(0.0f, 800.0f, 0.0f));
	AddSquad(Request, 3, FVector(0.0f, -800.0f, 0.0f));

	FSquadMovePlan Plan;
	FSquadMovePlanner::BuildPlan(Request, Plan);
	TestEqual(TEXT("Each squad has its own anchor"), Plan.SquadAnchors.Num(), 2);
	TestTrue(TEXT("The squad that stands on the right is sent to the right"),
		Plan.SquadAnchors[0].Y > Plan.SquadAnchors[1].Y);
	// Three men stand in one row, two unit spacings wide; the gap is the free ground between the two blocks.
	TestTrue(TEXT("Neighbouring squads keep the squad gap between their blocks"),
		FMath::IsNearlyEqual(
			FVector::Dist2D(Plan.SquadAnchors[0], Plan.SquadAnchors[1]),
			Request.Settings.RegularUnitSpacing * 2.0f + Request.Settings.SquadGap,
			1.0f));
	for (int32 UnitIndex = 0; UnitIndex < Request.Units.Num(); ++UnitIndex)
	{
		const int32 SquadIndex = Request.Units[UnitIndex].SquadIndex;
		const int32 OtherSquadIndex = 1 - SquadIndex;
		TestTrue(TEXT("A soldier is planned closer to its own squad's anchor"),
			FVector::Dist2D(Plan.UnitPositions[UnitIndex].Location, Plan.SquadAnchors[SquadIndex]) <
			FVector::Dist2D(Plan.UnitPositions[UnitIndex].Location, Plan.SquadAnchors[OtherSquadIndex]));
	}
	// Within a squad the leftmost soldier gets the leftmost position.
	TestTrue(TEXT("Soldiers keep their left-to-right order"),
		Plan.UnitPositions[0].Location.Y < Plan.UnitPositions[1].Location.Y &&
		Plan.UnitPositions[1].Location.Y < Plan.UnitPositions[2].Location.Y);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerStabilityTest,
	"RTS.SquadMovePlanner.PreviousPlanKeepsItsCover",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerStabilityTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTestsPrivate;
	FSquadMovePlanRequest Request = MakeRequest(FVector(2000.0f, 0.0f, 0.0f));
	AddSquad(Request, 1, FVector::ZeroVector);
	Request.CoverPoints.Add(MakeCover(1, FVector(2000.0f, 100.0f, 0.0f), FVector::ForwardVector, ERTSCoverType::Crouch));
	Request.CoverPoints.Add(MakeCover(2, FVector(2000.0f, -130.0f, 0.0f), FVector::ForwardVector, ERTSCoverType::Crouch));

	FSquadMovePlan FreshPlan;
	FSquadMovePlanner::BuildPlan(Request, FreshPlan);
	TestTrue(TEXT("A fresh plan takes the nearest cover"), UsesCover(FreshPlan, 1));

	Request.PreviousCoverPointIds.Add(2);
	FSquadMovePlan StickyPlan;
	FSquadMovePlanner::BuildPlan(Request, StickyPlan);
	TestTrue(TEXT("Cover from the plan on screen wins against a slightly nearer point"), UsesCover(StickyPlan, 2));

	Request.CoverPoints[0].Location = FVector(2000.0f, 10.0f, 0.0f);
	FSquadMovePlan ClearlyNearerPlan;
	FSquadMovePlanner::BuildPlan(Request, ClearlyNearerPlan);
	TestTrue(TEXT("A clearly nearer point still takes over"), UsesCover(ClearlyNearerPlan, 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerBehindCoverTest,
	"RTS.SquadMovePlanner.SoldiersWithoutCoverLineUpBehindIt",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerBehindCoverTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTestsPrivate;
	FSquadMovePlanRequest Request = MakeRequest(FVector(2000.0f, 0.0f, 0.0f));
	AddSquad(Request, 4, FVector::ZeroVector);
	const FVector CoverLocation(2000.0f, 0.0f, 0.0f);
	Request.CoverPoints.Add(MakeCover(1, CoverLocation, FVector::ForwardVector, ERTSCoverType::Crouch));

	FSquadMovePlan Plan;
	FSquadMovePlanner::BuildPlan(Request, Plan);
	TestEqual(TEXT("One soldier takes the single cover point"),
		CountType(Plan, ESquadPlannedPositionType::CrouchCover), 1);
	for (const FSquadUnitPlannedPosition& Position : Plan.UnitPositions)
	{
		if (Position.Type != ESquadPlannedPositionType::RegularStanding)
		{
			continue;
		}
		// The covered soldier looks along +X at its wall; the others must be on the -X side of him.
		TestTrue(TEXT("Soldiers without cover stand behind the covered one, not in front of the wall"),
			Position.Location.X < CoverLocation.X - Request.Settings.MinimumSlotSpacing);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerThinObstacleTest,
	"RTS.SquadMovePlanner.ThinObstacleTakesOnlyItsCapacity",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerThinObstacleTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTestsPrivate;
	FSquadMovePlanRequest Request = MakeRequest(FVector(2000.0f, 0.0f, 0.0f));
	AddSquad(Request, 5, FVector::ZeroVector);
	// A pole at the cursor with a cover point on four sides, and room for one soldier.
	const FVector PoleLocation(2000.0f, 0.0f, 0.0f);
	const FVector Sides[] = {FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector, -FVector::RightVector};
	for (int32 SideIndex = 0; SideIndex < 4; ++SideIndex)
	{
		FRTSCoverPoint PolePoint = MakeCover(
			SideIndex + 1,
			PoleLocation - Sides[SideIndex] * 100.0f,
			Sides[SideIndex],
			ERTSCoverType::StandingLeft);
		PolePoint.ThinObstacleId = 7;
		PolePoint.ThinObstacleCapacity = 1;
		Request.CoverPoints.Add(PolePoint);
	}
	FSquadMovePlan Plan;
	FSquadMovePlanner::BuildPlan(Request, Plan);
	TestEqual(TEXT("Only one soldier is planned onto the pole"),
		CountType(Plan, ESquadPlannedPositionType::StandingCover), 1);
	TestEqual(TEXT("The rest of the squad forms up in the open"),
		CountType(Plan, ESquadPlannedPositionType::RegularStanding), 4);

	for (FRTSCoverPoint& PolePoint : Request.CoverPoints)
	{
		PolePoint.ThinObstacleCapacity = 3;
	}
	FSquadMovePlan RoomierPlan;
	FSquadMovePlanner::BuildPlan(Request, RoomierPlan);
	TestEqual(TEXT("A wider obstacle takes as many soldiers as it has room for"),
		CountType(RoomierPlan, ESquadPlannedPositionType::StandingCover), 3);
	return true;
}

namespace SquadMovePlannerTestsPrivate
{
	/** Squads of four standing side by side behind the origin, planned in the open at Anchor. */
	FSquadMovePlan PlanOpenFormation(const EFormation Formation, const int32 SquadCount, const FVector& Anchor)
	{
		FSquadMovePlanRequest Request = MakeRequest(Anchor);
		Request.Formation = Formation;
		for (int32 SquadIndex = 0; SquadIndex < SquadCount; ++SquadIndex)
		{
			AddSquad(Request, 4, FVector(0.0f, static_cast<float>(SquadIndex) * 1000.0f, 0.0f));
		}
		FSquadMovePlan Plan;
		FSquadMovePlanner::BuildPlan(Request, Plan);
		return Plan;
	}

	/** Number of distinct values of the anchors along Axis, which is the number of rows or columns of squads. */
	int32 CountDistinctAnchorOffsets(const FSquadMovePlan& Plan, const FVector& Axis)
	{
		TArray<float> Offsets;
		for (const FVector& SquadAnchor : Plan.SquadAnchors)
		{
			const float Offset = FVector::DotProduct(SquadAnchor, Axis);
			if (not Offsets.ContainsByPredicate([Offset](const float Known) { return FMath::IsNearlyEqual(Known, Offset, 1.0f); }))
			{
				Offsets.Add(Offset);
			}
		}
		return Offsets.Num();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerRectangleTest,
	"RTS.SquadMovePlanner.RectangleFormationIsABlockNotALine",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerRectangleTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTestsPrivate;
	const FVector Anchor(5000.0f, 0.0f, 0.0f);
	const FSquadMovePlan Plan = PlanOpenFormation(EFormation::RectangleFormation, 6, Anchor);
	TestEqual(TEXT("Six squads stand three wide"), CountDistinctAnchorOffsets(Plan, FVector::RightVector), 3);
	TestEqual(TEXT("Six squads stand two deep"), CountDistinctAnchorOffsets(Plan, FVector::ForwardVector), 2);
	FVector AnchorSum = FVector::ZeroVector;
	for (const FVector& SquadAnchor : Plan.SquadAnchors)
	{
		AnchorSum += SquadAnchor;
	}
	TestTrue(TEXT("The rectangle is centred on the cursor"), FVector::Dist2D(AnchorSum / 6.0f, Anchor) < 1.0f);
	TestEqual(TEXT("Without cover everybody stands in the open"),
		CountType(Plan, ESquadPlannedPositionType::RegularStanding), 24);
	const FSquadMovePlannerSettings Settings;
	TestTrue(TEXT("Blocks of different squads do not run into each other"),
		SmallestSpacing(Plan) >= Settings.RegularUnitSpacing - 1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerFormationShapeTest,
	"RTS.SquadMovePlanner.FormationShapePlacesTheSquads",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerFormationShapeTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTestsPrivate;
	const FVector Anchor(5000.0f, 0.0f, 0.0f);

	const FSquadMovePlan SpearPlan = PlanOpenFormation(EFormation::SpearFormation, 6, Anchor);
	TestEqual(TEXT("A spear of six squads is 1 + 2 + 3 rows deep"),
		CountDistinctAnchorOffsets(SpearPlan, FVector::ForwardVector), 3);
	int32 SquadsOnCursor = 0;
	for (const FVector& SquadAnchor : SpearPlan.SquadAnchors)
	{
		SquadsOnCursor += FVector::Dist2D(SquadAnchor, Anchor) < 1.0f ? 1 : 0;
		TestTrue(TEXT("Nobody stands in front of the spear's tip"), SquadAnchor.X < Anchor.X + 1.0f);
	}
	TestEqual(TEXT("The tip of the spear is one squad on the cursor"), SquadsOnCursor, 1);

	const FSquadMovePlan ThinSpearPlan = PlanOpenFormation(EFormation::ThinSpearFormation, 9, Anchor);
	TestEqual(TEXT("A thin spear never gets wider than three squads"),
		CountDistinctAnchorOffsets(ThinSpearPlan, FVector::ForwardVector), 4);

	const FSquadMovePlan ArcPlan = PlanOpenFormation(EFormation::SemiCircleFormation, 3, Anchor);
	int32 OutwardFacingSquads = 0;
	for (int32 SquadIndex = 0; SquadIndex < ArcPlan.SquadAnchors.Num(); ++SquadIndex)
	{
		const float LateralOffset = ArcPlan.SquadAnchors[SquadIndex].Y - Anchor.Y;
		if (FMath::IsNearlyZero(LateralOffset, 1.0f))
		{
			TestTrue(TEXT("The middle squad of the arc looks straight ahead"),
				ArcPlan.SquadFacings[SquadIndex].Equals(FVector::ForwardVector, KINDA_SMALL_NUMBER));
			continue;
		}
		// Facing +X, +Y is the right-hand side: a squad on a wing looks toward its own side.
		OutwardFacingSquads += ArcPlan.SquadFacings[SquadIndex].Y * LateralOffset > 0.0f ? 1 : 0;
		TestTrue(TEXT("The wings of the arc hang back"), ArcPlan.SquadAnchors[SquadIndex].X < Anchor.X - 1.0f);
	}
	TestEqual(TEXT("Both wings of the arc face outward"), OutwardFacingSquads, 2);
	return true;
}

namespace SquadMovePlannerTrenchSpreadTestsPrivate
{
	using namespace SquadMovePlannerTestsPrivate;

	// Firing steps 100 cm apart along +Y; the near wall at X 0 looks +X, the far wall at X -100 looks -X.
	constexpr float StepSpacing = 100.0f;
	constexpr int32 FarWallIdOffset = 100000;

	void AddStraightTrench(FSquadMovePlanRequest& Request, const float FirstY, const float LastY)
	{
		int64 PointId = 1;
		for (float StepY = FirstY; StepY <= LastY + 1.0f; StepY += StepSpacing)
		{
			Request.CoverPoints.Add(MakeCover(
				PointId, FVector(0.0f, StepY, 0.0f), FVector::ForwardVector, ERTSCoverType::TrenchStandUp));
			Request.CoverPoints.Add(MakeCover(
				PointId + FarWallIdOffset, FVector(-100.0f, StepY, 0.0f), -FVector::ForwardVector,
				ERTSCoverType::TrenchStandUp));
			++PointId;
		}
	}

	struct FPlannedSpan
	{
		float MinY = TNumericLimits<float>::Max();
		float MaxY = -TNumericLimits<float>::Max();
		int32 FarWallCount = 0;
		int32 CoverCount = 0;
	};

	FPlannedSpan MeasureSpan(const FSquadMovePlan& Plan)
	{
		FPlannedSpan Span;
		for (const FSquadUnitPlannedPosition& Position : Plan.UnitPositions)
		{
			if (not Position.GetIsCover())
			{
				continue;
			}
			++Span.CoverCount;
			Span.FarWallCount += Position.CoverPoint.PointId >= FarWallIdOffset ? 1 : 0;
			Span.MinY = FMath::Min(Span.MinY, static_cast<float>(Position.Location.Y));
			Span.MaxY = FMath::Max(Span.MaxY, static_cast<float>(Position.Location.Y));
		}
		return Span;
	}

	FSquadMovePlanRequest MakeTrenchRequest(const FVector& Anchor, const FVector& Facing, const float DragLength)
	{
		FSquadMovePlanRequest Request = MakeRequest(Anchor);
		Request.Facing = Facing;
		Request.bFacingChosenByPlayer = true;
		Request.TrenchSpreadDragLength = DragLength;
		return Request;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerTrenchSpreadWidthTest,
	"RTS.SquadMovePlanner.TrenchSpreadGrowsWithTheDrag",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerTrenchSpreadWidthTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTrenchSpreadTestsPrivate;
	const FSquadMovePlannerSettings Settings;
	const auto PlanWithDrag = [](const float DragLength)
	{
		FSquadMovePlanRequest Request = MakeTrenchRequest(FVector(20.0f, 0.0f, 0.0f), FVector::ForwardVector, DragLength);
		AddStraightTrench(Request, -3000.0f, 3000.0f);
		AddSquad(Request, 4, FVector(-1000.0f, -300.0f, 0.0f));
		AddSquad(Request, 4, FVector(-1000.0f, 300.0f, 0.0f));
		FSquadMovePlan Plan;
		FSquadMovePlanner::BuildPlan(Request, Plan);
		return Plan;
	};

	const FSquadMovePlan ShortPlan = PlanWithDrag(100.0f);
	const FPlannedSpan ShortSpan = MeasureSpan(ShortPlan);
	TestTrue(TEXT("A drag from a trench spreads along it"), ShortPlan.bIsTrenchSpread);
	TestEqual(TEXT("Short drag: every soldier gets a firing step"), ShortSpan.CoverCount, 8);
	TestEqual(TEXT("Short drag: all on the wall that faces the arrow"), ShortSpan.FarWallCount, 0);
	TestTrue(TEXT("Short drag: soldiers stand on neighbouring steps"),
		ShortSpan.MaxY - ShortSpan.MinY <= 7.0f * StepSpacing + 1.0f);
	TestTrue(TEXT("Short drag: the soldiers stand around the anchor"),
		ShortSpan.MinY <= 0.0f && ShortSpan.MaxY >= 0.0f);

	constexpr float LongDrag = 2000.0f;
	const FSquadMovePlan LongPlan = PlanWithDrag(LongDrag);
	const FPlannedSpan LongSpan = MeasureSpan(LongPlan);
	const float ExpectedWidth = LongDrag * Settings.DragLengthToTrenchSpreadWidth;
	TestEqual(TEXT("Long drag: every soldier gets a firing step"), LongSpan.CoverCount, 8);
	TestEqual(TEXT("Long drag: all on the wall that faces the arrow"), LongSpan.FarWallCount, 0);
	TestTrue(FString::Printf(TEXT("Long drag: the soldiers cover twice the arrow's length (%.0f)"),
		LongSpan.MaxY - LongSpan.MinY), FMath::Abs(LongSpan.MaxY - LongSpan.MinY - ExpectedWidth) <= StepSpacing);
	TestTrue(TEXT("Long drag: the spread is centred on the anchor"),
		FMath::Abs(LongSpan.MaxY + LongSpan.MinY) <= 2.0f * StepSpacing);
	TestTrue(TEXT("Long drag: the soldiers are spread evenly"),
		SmallestSpacing(LongPlan) >= ExpectedWidth / 7.0f - StepSpacing);

	const FSquadMovePlan NoDragPlan = PlanWithDrag(0.0f);
	TestFalse(TEXT("Without a drag the formation shape is used"), NoDragPlan.bIsTrenchSpread);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerTrenchSpreadWallTest,
	"RTS.SquadMovePlanner.TrenchSpreadPicksAWallAndNeedsATrench",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerTrenchSpreadWallTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTrenchSpreadTestsPrivate;
	// Dragged the other way the far wall protects; dragged along the trench the nearer wall is used.
	const struct
	{
		FVector Anchor;
		FVector Facing;
		bool bExpectFarWall;
		const TCHAR* Label;
	} Cases[] = {
		{FVector(-80.0f, 0.0f, 0.0f), -FVector::ForwardVector, true, TEXT("arrow toward the far wall's side")},
		{FVector(10.0f, 0.0f, 0.0f), FVector::RightVector, false, TEXT("arrow along the trench, near wall closer")},
		{FVector(-95.0f, 0.0f, 0.0f), FVector::RightVector, true, TEXT("arrow along the trench, far wall closer")},
	};
	for (const auto& Case : Cases)
	{
		FSquadMovePlanRequest Request = MakeTrenchRequest(Case.Anchor, Case.Facing, 1500.0f);
		AddStraightTrench(Request, -3000.0f, 3000.0f);
		AddSquad(Request, 6, FVector(-1000.0f, 0.0f, 0.0f));
		FSquadMovePlan Plan;
		FSquadMovePlanner::BuildPlan(Request, Plan);
		const FPlannedSpan Span = MeasureSpan(Plan);
		TestEqual(FString::Printf(TEXT("%s: every soldier on a step"), Case.Label), Span.CoverCount, 6);
		TestEqual(FString::Printf(TEXT("%s: one wall only"), Case.Label),
			Span.FarWallCount, Case.bExpectFarWall ? 6 : 0);
		TestTrue(FString::Printf(TEXT("%s: spread along the trench"), Case.Label),
			Span.MaxY - Span.MinY > 2000.0f);
	}

	FSquadMovePlanRequest AwayRequest = MakeTrenchRequest(FVector(2000.0f, 0.0f, 0.0f), FVector::ForwardVector, 1500.0f);
	AddStraightTrench(AwayRequest, -3000.0f, 3000.0f);
	AddSquad(AwayRequest, 4, FVector(-1000.0f, 0.0f, 0.0f));
	FSquadMovePlan AwayPlan;
	FSquadMovePlanner::BuildPlan(AwayRequest, AwayPlan);
	TestFalse(TEXT("A drag that starts away from any trench keeps the formation shape"), AwayPlan.bIsTrenchSpread);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerTrenchSpreadBendTest,
	"RTS.SquadMovePlanner.TrenchSpreadFollowsABend",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerTrenchSpreadBendTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTrenchSpreadTestsPrivate;
	// The trench runs north along X 0 with its wall looking east, then bends east with its wall looking south.
	FSquadMovePlanRequest Request = MakeTrenchRequest(FVector(0.0f, -1000.0f, 0.0f), FVector::ForwardVector, 2500.0f);
	int64 PointId = 1;
	for (float StepY = -2000.0f; StepY <= -99.0f; StepY += StepSpacing)
	{
		Request.CoverPoints.Add(MakeCover(
			PointId++, FVector(0.0f, StepY, 0.0f), FVector::ForwardVector, ERTSCoverType::TrenchStandUp));
	}
	Request.CoverPoints.Add(MakeCover(
		PointId++, FVector::ZeroVector, FVector(1.0f, -1.0f, 0.0f).GetSafeNormal(), ERTSCoverType::TrenchStandUp));
	for (float StepX = 100.0f; StepX <= 2001.0f; StepX += StepSpacing)
	{
		Request.CoverPoints.Add(MakeCover(
			PointId++, FVector(StepX, 0.0f, 0.0f), -FVector::RightVector, ERTSCoverType::TrenchStandUp));
	}
	AddSquad(Request, 12, FVector(-1000.0f, -1000.0f, 0.0f));
	FSquadMovePlan Plan;
	FSquadMovePlanner::BuildPlan(Request, Plan);
	int32 CoverCount = 0;
	int32 PastTheBend = 0;
	for (const FSquadUnitPlannedPosition& Position : Plan.UnitPositions)
	{
		CoverCount += Position.GetIsCover() ? 1 : 0;
		PastTheBend += Position.GetIsCover() && Position.Location.X >= 100.0f ? 1 : 0;
	}
	TestTrue(TEXT("The drag spreads along the trench"), Plan.bIsTrenchSpread);
	TestEqual(TEXT("Every soldier gets a firing step"), CoverCount, 12);
	TestTrue(FString::Printf(TEXT("Soldiers follow the trench round the bend (%d)"), PastTheBend), PastTheBend >= 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerTrenchSpreadSquadsTest,
	"RTS.SquadMovePlanner.TrenchSpreadKeepsSquadsTogether",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerTrenchSpreadSquadsTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTrenchSpreadTestsPrivate;
	FSquadMovePlanRequest Request = MakeTrenchRequest(FVector::ZeroVector, FVector::ForwardVector, 2000.0f);
	AddStraightTrench(Request, -3000.0f, 3000.0f);
	// Squad 0 stands south (-Y) of squad 1; units 0-3 are squad 0, units 4-7 squad 1.
	AddSquad(Request, 4, FVector(-1000.0f, -1500.0f, 0.0f));
	AddSquad(Request, 4, FVector(-1000.0f, 1500.0f, 0.0f));
	FSquadMovePlan Plan;
	FSquadMovePlanner::BuildPlan(Request, Plan);
	float NorthernmostOfFirstSquad = -TNumericLimits<float>::Max();
	float SouthernmostOfSecondSquad = TNumericLimits<float>::Max();
	for (int32 UnitIndex = 0; UnitIndex < Plan.UnitPositions.Num(); ++UnitIndex)
	{
		const float StepY = Plan.UnitPositions[UnitIndex].Location.Y;
		if (Request.Units[UnitIndex].SquadIndex == 0)
		{
			NorthernmostOfFirstSquad = FMath::Max(NorthernmostOfFirstSquad, StepY);
		}
		else
		{
			SouthernmostOfSecondSquad = FMath::Min(SouthernmostOfSecondSquad, StepY);
		}
	}
	TestTrue(TEXT("Each squad holds its own stretch, on its own side"),
		NorthernmostOfFirstSquad < SouthernmostOfSecondSquad);
	TestTrue(TEXT("Each squad's anchor lies on its stretch"),
		Plan.SquadAnchors[0].Y < 0.0f && Plan.SquadAnchors[1].Y > 0.0f);

	// A trench of five steps holds five soldiers; the other three line up behind it.
	FSquadMovePlanRequest ShortTrenchRequest = MakeTrenchRequest(FVector::ZeroVector, FVector::ForwardVector, 2000.0f);
	AddStraightTrench(ShortTrenchRequest, -200.0f, 200.0f);
	AddSquad(ShortTrenchRequest, 4, FVector(-1000.0f, -300.0f, 0.0f));
	AddSquad(ShortTrenchRequest, 4, FVector(-1000.0f, 300.0f, 0.0f));
	FSquadMovePlan ShortTrenchPlan;
	FSquadMovePlanner::BuildPlan(ShortTrenchRequest, ShortTrenchPlan);
	const FPlannedSpan ShortSpan = MeasureSpan(ShortTrenchPlan);
	TestEqual(TEXT("Every step of a short trench is used"), ShortSpan.CoverCount, 5);
	TestEqual(TEXT("Only the wall that faces the arrow"), ShortSpan.FarWallCount, 0);
	bool bLeftoversBehind = true;
	for (const FSquadUnitPlannedPosition& Position : ShortTrenchPlan.UnitPositions)
	{
		bLeftoversBehind &= Position.GetIsCover() || Position.Location.X < -100.0f;
	}
	TestTrue(TEXT("Soldiers without a step stand behind the trench"), bLeftoversBehind);
	TestTrue(TEXT("Nobody stands on top of anybody"),
		SmallestSpacing(ShortTrenchPlan) >= FSquadMovePlannerSettings().MinimumSlotSpacing - 1.0f);

	// Six squads, a trench of five steps: whole squads fill it first, the others stand in formation behind it.
	FSquadMovePlanRequest CrowdedRequest = MakeTrenchRequest(FVector::ZeroVector, FVector::ForwardVector, 2000.0f);
	AddStraightTrench(CrowdedRequest, -200.0f, 200.0f);
	for (int32 SquadNumber = 0; SquadNumber < 6; ++SquadNumber)
	{
		AddSquad(CrowdedRequest, 4, FVector(-1500.0f, -1500.0f + 600.0f * SquadNumber, 0.0f));
	}
	FSquadMovePlan CrowdedPlan;
	FSquadMovePlanner::BuildPlan(CrowdedRequest, CrowdedPlan);
	const FPlannedSpan CrowdedSpan = MeasureSpan(CrowdedPlan);
	TestEqual(TEXT("Crowded: every step of the trench is used"), CrowdedSpan.CoverCount, 5);
	bool bCrowdBehind = true;
	for (const FSquadUnitPlannedPosition& Position : CrowdedPlan.UnitPositions)
	{
		bCrowdBehind &= Position.GetIsCover() || Position.Location.X < -100.0f;
	}
	TestTrue(TEXT("Crowded: soldiers without a step stand behind the trench"), bCrowdBehind);
	TestTrue(FString::Printf(TEXT("Crowded: squads behind do not pile up (%.0f)"), SmallestSpacing(CrowdedPlan)),
		SmallestSpacing(CrowdedPlan) >= FSquadMovePlannerSettings().MinimumSlotSpacing - 1.0f);
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerTrenchSpreadTakenStepsTest,
	"RTS.SquadMovePlanner.TrenchSpreadWalksPastTakenSteps",
	SquadMovePlannerTestsPrivate::TestFlags)

bool FSquadMovePlannerTrenchSpreadTakenStepsTest::RunTest(const FString& Parameters)
{
	using namespace SquadMovePlannerTrenchSpreadTestsPrivate;
	FSquadMovePlanRequest Request = MakeTrenchRequest(FVector(20.0f, 0.0f, 0.0f), FVector::ForwardVector, 2000.0f);
	AddStraightTrench(Request, -3000.0f, 3000.0f);
	// Soldiers of another squad hold five neighbouring steps of the near wall north of the anchor, and the step
	// right at the anchor: the spread must reach past them and never pick one.
	TSet<int64> TakenIds;
	for (int32 CoverPointIndex = Request.CoverPoints.Num() - 1; CoverPointIndex >= 0; --CoverPointIndex)
	{
		const FRTSCoverPoint& CoverPoint = Request.CoverPoints[CoverPointIndex];
		const bool bIsNearWall = CoverPoint.PointId < FarWallIdOffset;
		const bool bIsTaken = (CoverPoint.Location.Y >= 300.0f && CoverPoint.Location.Y <= 700.0f) ||
			FMath::IsNearlyZero(CoverPoint.Location.Y);
		if (bIsNearWall && bIsTaken)
		{
			TakenIds.Add(CoverPoint.PointId);
			Request.TakenTrenchSteps.Add(CoverPoint);
			Request.CoverPoints.RemoveAt(CoverPointIndex);
		}
	}
	TestTrue(TEXT("A taken step at the anchor still marks it as a trench"), FSquadMovePlanner::GetIsAnchorAtTrench(Request));
	AddSquad(Request, 8, FVector(-1000.0f, 0.0f, 0.0f));
	FSquadMovePlan Plan;
	FSquadMovePlanner::BuildPlan(Request, Plan);
	const FPlannedSpan Span = MeasureSpan(Plan);
	TestTrue(TEXT("The drag spreads along the trench"), Plan.bIsTrenchSpread);
	TestEqual(TEXT("Every soldier gets a free step"), Span.CoverCount, 8);
	TestEqual(TEXT("All on the near wall"), Span.FarWallCount, 0);
	TestTrue(FString::Printf(TEXT("The spread reaches past the taken steps (%.0f)"), Span.MaxY), Span.MaxY >= 1800.0f);
	bool bUsesTakenStep = false;
	for (const FSquadUnitPlannedPosition& Position : Plan.UnitPositions)
	{
		bUsesTakenStep |= Position.GetIsCover() && TakenIds.Contains(Position.CoverPoint.PointId);
	}
	TestFalse(TEXT("No soldier is put on a step somebody else holds"), bUsesTakenStep);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSquadMovePlannerFloorBeforeStairsTest,
	"RTS.SquadMovePlanner.FloorBeforeTheStepsBesideIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSquadMovePlannerFloorBeforeStairsTest::RunTest(const FString& Parameters)
{
	constexpr double FloorHeight = 720.0;
	const FVector Step(100.0, 0.0, 604.0);
	const FVector HighStep(180.0, 0.0, 660.0);
	const FVector Near(300.0, 0.0, 722.0);
	const FVector Far(600.0, 0.0, 720.0);
	const FVector Wanted(110.0, 0.0, FloorHeight);
	TestEqual(TEXT("The nearest place on the floor, though a step is nearer"),
	          FSquadMovePlanner::ChoosePlaceOnFloor({Step, Far, Near, HighStep}, Wanted, FloorHeight), Near);
	TestEqual(TEXT("Whatever the order of the places"),
	          FSquadMovePlanner::ChoosePlaceOnFloor({Near, HighStep, Step, Far}, Wanted, FloorHeight), Near);
	TestEqual(TEXT("On a full floor the nearest step"),
	          FSquadMovePlanner::ChoosePlaceOnFloor({HighStep, Step}, Wanted, FloorHeight), Step);
	return true;
}

#endif
