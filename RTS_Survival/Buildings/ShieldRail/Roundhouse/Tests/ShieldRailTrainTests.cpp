// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailRoundhouseYard.h"
#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailShunter.h"
#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailTrainPilot.h"
#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailTrainRightOfWay.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseState.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailJunctions.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSites.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSpur.h"
#include "RTS_Survival/Buildings/ShieldRail/Tests/ShieldRailTestHelpers.h"

namespace ShieldRailTrainTests
{
	const FVector2D WestOfHQ(-3000.0, 0.0);
	constexpr double PatrolSpeed = 300.0;
	constexpr double NoLimit = 1.0e9;
	constexpr double StopBeforeCut = 1000.0;

	/** @return A base whose track is all built. */
	FShieldRailNetwork MakeBuiltBase(const TArray<FShieldRailRegion>& Regions)
	{
		FShieldRailNetwork Network =
			ShieldRailBaseBuilder::UpdateBase(Regions, FShieldRailTerrain(), FShieldRailNetwork()).Network;
		TArray<int32> TrackIds;
		for (const FShieldRailTrack& Track : Network.GetTracks())
		{
			TrackIds.Add(Track.Id);
		}
		for (const int32 TrackId : TrackIds)
		{
			Network.SetTrackBuilt(TrackId, true);
		}
		return Network;
	}

	FShieldRailHeading GetHeadingAt(const FShieldRailNetwork& Network, const FVector2D& Point, const bool bForward = true)
	{
		return {ShieldRailTravel::FindNearestSpot(Network, Point, false), bForward};
	}

	/** @return How far a point lies from the nearest rails that are drawn, the bends of junctions included. */
	double GetGapToRails(const FShieldRailNetwork& Network, const FShieldRailJunctionSolver& Solver, const FVector2D& Point)
	{
		double Gap = NoLimit;
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			Gap = FMath::Min(Gap, Stretch.Curve.GetGapTo(Point));
		}
		for (const FShieldRailNode& Node : Network.GetNodes())
		{
			const FShieldRailJunction* Junction = Solver.FindJunction(Node.Id);
			for (int32 Index = 0; Junction != nullptr && Index < Junction->Routes.Num(); ++Index)
			{
				const FShieldRailCurve& Bend = Junction->Routes[Index].Curve;
				Gap = Bend.Segments.IsEmpty() ? Gap : FMath::Min(Gap, Bend.GetGapTo(Point));
			}
		}
		return Gap;
	}

	/** @brief The largest gap to the rails and the sharpest bend of a line. */
	struct FLineCheck
	{
		double LargestGap = 0.0;
		double SmallestRadius = NoLimit;
		double LargestStep = 0.0;

		FLineCheck(const FShieldRailNetwork& Network, const FShieldRailTrainLine& Line)
		{
			const FShieldRailJunctionSolver Solver(Network);
			constexpr double Reach = 200.0;
			for (double Distance = 0.0; Distance <= Line.GetLength(); Distance += 100.0)
			{
				LargestGap = FMath::Max(LargestGap, GetGapToRails(Network, Solver, FVector2D(Line.GetLocation(Distance))));
				if (Distance < Reach || Distance > Line.GetLength() - Reach)
				{
					continue;
				}
				const FVector2D Before(Line.GetLocation(Distance) - Line.GetLocation(Distance - Reach));
				const FVector2D After(Line.GetLocation(Distance + Reach) - Line.GetLocation(Distance));
				const double Turn = FMath::Abs(ShieldRailMath::WrapAngle(
					FMath::Atan2(After.Y, After.X) - FMath::Atan2(Before.Y, Before.X)));
				SmallestRadius = Turn < 0.01 ? SmallestRadius : FMath::Min(SmallestRadius, Reach / Turn);
			}
			for (int32 Index = 1; Index < Line.Points.Num(); ++Index)
			{
				LargestStep = FMath::Max(LargestStep, FVector::Distance(Line.Points[Index - 1], Line.Points[Index]));
			}
		}
	};

	FShieldRailObstacle GetHull(const FShieldRailWagonSeat& Seat)
	{
		using namespace ShieldRailTrainKit;
		TArray<FVector2D> Corners;
		for (const FVector2D& Corner : {
			     FVector2D(HalfWagon, HalfEndWidth), FVector2D(StraightHalf, HalfWidth), FVector2D(-StraightHalf, HalfWidth),
			     FVector2D(-HalfWagon, HalfEndWidth), FVector2D(-HalfWagon, -HalfEndWidth),
			     FVector2D(-StraightHalf, -HalfWidth), FVector2D(StraightHalf, -HalfWidth), FVector2D(HalfWagon, -HalfEndWidth)
		     })
		{
			Corners.Add(FVector2D(Seat.Body.TransformPosition(FVector(Corner, 0.0))));
		}
		return FShieldRailObstacle::MakePolygon(Corners);
	}

	bool GetDoWagonsTouch(const FShieldRailTrainMotion& Train)
	{
		for (int32 Index = 1; Index < Train.GetWagonCount(); ++Index)
		{
			if (GetHull(Train.GetSeat(Index - 1)).GetDoesOverlap(GetHull(Train.GetSeat(Index)), 0.0))
			{
				return true;
			}
		}
		return false;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainLapTest, "RTS.ShieldRail.Train.Lap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainLapTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	FShieldRailNetwork Network = MakeBuiltBase(ShieldRailTestHelpers::MakeRegionsWithIsland());
	for (const bool bForward : {true, false})
	{
		const FShieldRailLap Lap = ShieldRailTrainRoutes::FindLap(
			Network, GetHeadingAt(Network, WestOfHQ, bForward), {}, StopBeforeCut);
		if (not TestTrue(TEXT("The loop closes"), Lap.GetIsClosed()))
		{
			return false;
		}
		const FLineCheck Check(Network, Lap.Line);
		TestTrue(FString::Printf(TEXT("It keeps to the rails, %.1f"), Check.LargestGap), Check.LargestGap < 5.0);
		TestTrue(FString::Printf(TEXT("No bend is tighter than the kit's, %.0f"), Check.SmallestRadius),
		         Check.SmallestRadius > ShieldRailKit::SmallestRadius * 0.96);
		TestTrue(FString::Printf(TEXT("It has no holes, %.0f"), Check.LargestStep), Check.LargestStep < 110.0);
		TestTrue(TEXT("It goes round the outside: past the HQ and past the other plate"),
		         Lap.Line.GetPassesNear(WestOfHQ, 1500.0, 0.0, NoLimit) &&
		         Lap.Line.GetPassesNear(FVector2D(5500.0, 0.0), 700.0, 0.0, NoLimit));
	}
	// Each cut leaves a smaller round, until there is none; no way ever runs over a cut.
	TArray<FVector> CutPlaces;
	FShieldRailLap Lap = ShieldRailTrainRoutes::FindLap(Network, GetHeadingAt(Network, WestOfHQ), {}, StopBeforeCut);
	constexpr int32 MostCuts = 6;
	while (Lap.GetIsClosed() && CutPlaces.Num() < MostCuts)
	{
		const FVector Middle = Lap.Line.GetLocation(Lap.Line.GetLength() - Lap.LapLength * 0.5);
		const FShieldRailSpot Spot = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Middle), false);
		const FShieldRailStretch& Stretch = *Network.FindStretch(Spot.StretchId);
		CutPlaces.Add(ShieldRailTravel::GetLocation(Network, Spot));
		Network.SetSectionCut(Stretch.TrackId, Network.GetSectionAt(Stretch.TrackId, Stretch.TrackStart + Spot.Distance), true);
		Lap = ShieldRailTrainRoutes::FindLap(Network, GetHeadingAt(Network, WestOfHQ), {}, StopBeforeCut);
		TestFalse(TEXT("It never runs over a cut"), Lap.Line.GetPassesNear(FVector2D(CutPlaces.Last()), 100.0, 0.0, NoLimit));
	}
	TestFalse(TEXT("A cut loop does not close"), Lap.GetIsClosed());
	TestTrue(TEXT("It says that a cut is the reason"), Lap.bIsStoppedByCut);
	double Room = NoLimit;
	for (const FVector& CutPlace : CutPlaces)
	{
		Room = FMath::Min(Room, FVector::Dist2D(Lap.Line.Points.Last(), CutPlace));
	}
	TestTrue(FString::Printf(TEXT("It stops ten metres before the cut, %.0f from its middle"), Room), Room > 700.0 && Room < 2000.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainWayTest, "RTS.ShieldRail.Train.Way",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainWayTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	const FShieldRailNetwork Network = MakeBuiltBase(ShieldRailTestHelpers::MakeRegionsWithIsland());
	const FShieldRailSpot Island = ShieldRailTravel::FindNearestSpot(Network, FVector2D(11500.0, 1000.0), false);
	for (const bool bForward : {true, false})
	{
		FShieldRailTrainLine Way;
		if (not TestTrue(TEXT("There is a way to the island"), ShieldRailTrainRoutes::FindWay(
			                 Network, GetHeadingAt(Network, WestOfHQ, bForward), Island, {}, Way)))
		{
			return false;
		}
		const FLineCheck Check(Network, Way);
		TestTrue(FString::Printf(TEXT("It keeps to the rails, %.1f"), Check.LargestGap), Check.LargestGap < 5.0);
		TestTrue(FString::Printf(TEXT("Its bends are those of the kit, %.0f"), Check.SmallestRadius),
		         Check.SmallestRadius > ShieldRailKit::SmallestRadius * 0.96);
		TestTrue(TEXT("It gets there"), FVector::Dist2D(Way.Points.Last(), ShieldRailTravel::GetLocation(Network, Island)) < 1300.0);
		const FShieldRailHeading Found = ShieldRailTrainRoutes::FindHeading(
			Network, FVector2D(Way.Points.Last()), Way.GetDirection(Way.GetLength()), {});
		TestTrue(TEXT("The end is on the track and faces along it"), Found.GetIsValid());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainDriveTest, "RTS.ShieldRail.Train.Drive",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainDriveTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	constexpr double Step = 0.1;
	const FShieldRailNetwork Network = MakeBuiltBase(ShieldRailTestHelpers::MakeRegionsWithIsland());
	const FShieldRailJunctionSolver Solver(Network);
	const FShieldRailLap Lap = ShieldRailTrainRoutes::FindLap(Network, GetHeadingAt(Network, WestOfHQ), {}, StopBeforeCut);
	FShieldRailTrainMotion Train;
	Train.PutOn(Lap.Line, ShieldRailTrainKit::GetTrainLength(4), 4);
	double LargestGap = 0.0;
	double LargestJump = 0.0;
	bool bDoTouch = false;
	FVector Last = Train.GetSeat(3).Body.GetLocation();
	// Two rounds: the line is made longer while it drives, as a patrol does.
	for (int32 Index = 0; Index < 4000; ++Index)
	{
		if (Train.GetTrackAhead() < 3000.0)
		{
			const double From = Train.GetPlanStart();
			const FShieldRailHeading Heading = ShieldRailTrainRoutes::FindHeading(
				Network, FVector2D(Train.GetLine().GetLocation(From)), Train.GetLine().GetDirection(From), {});
			if (not TestTrue(TEXT("It finds the track under it"), Heading.GetIsValid()))
			{
				return false;
			}
			Train.GoOnAlong(ShieldRailTrainRoutes::FindLap(Network, Heading, {}, StopBeforeCut).Line);
		}
		Train.Advance(Step, PatrolSpeed, NoLimit);
		for (int32 Wagon = 0; Wagon < 4; ++Wagon)
		{
			const FShieldRailWagonSeat Seat = Train.GetSeat(Wagon);
			for (const FTransform& Bogie : Seat.Bogies)
			{
				LargestGap = FMath::Max(LargestGap, GetGapToRails(Network, Solver, FVector2D(Bogie.GetLocation())));
			}
		}
		bDoTouch |= GetDoWagonsTouch(Train);
		const FVector Now = Train.GetSeat(3).Body.GetLocation();
		LargestJump = FMath::Max(LargestJump, FVector::Distance(Now, Last));
		Last = Now;
	}
	TestTrue(FString::Printf(TEXT("Every bogie stays on the rails, %.1f"), LargestGap), LargestGap < 5.0);
	TestTrue(FString::Printf(TEXT("The last wagon never jumps, %.1f"), LargestJump), LargestJump < PatrolSpeed * Step * 1.1);
	TestFalse(TEXT("The wagons never touch each other"), bDoTouch);

	// Back the way it came: nothing moves when the other end takes the lead.
	while (not Train.GetIsStanding())
	{
		Train.Advance(Step, 0.0, NoLimit);
	}
	TArray<FTransform> Before;
	for (int32 Wagon = 0; Wagon < 4; ++Wagon)
	{
		Before.Add(Train.GetSeat(Wagon).Body);
	}
	Train.Reverse();
	for (int32 Wagon = 0; Wagon < 4; ++Wagon)
	{
		TestTrue(TEXT("A wagon stays where it is when the train changes ends"), Train.GetSeat(Wagon).Body.Equals(Before[Wagon], 0.5));
	}
	const double Ahead = FVector::Dist2D(Train.GetSeat(3).Body.GetLocation(), Before[3].GetLocation());
	Train.Advance(1.0, PatrolSpeed, NoLimit);
	Train.Advance(1.0, PatrolSpeed, NoLimit);
	const FVector Moved = Train.GetSeat(3).Body.GetLocation() - Before[3].GetLocation();
	TestTrue(TEXT("The last wagon leads now"), Moved.Dot(Before[3].GetLocation() - Before[2].GetLocation()) > 0.0 && Ahead < 1.0);

	// Something in the way stops it in front of that.
	const double Front = Train.GetFront();
	for (int32 Index = 0; Index < 300; ++Index)
	{
		Train.Advance(Step, PatrolSpeed, Front + 800.0 - Train.GetFront());
	}
	TestTrue(TEXT("It stops where the room ends"), Train.GetIsStanding() && FMath::Abs(Train.GetFront() - Front - 800.0) < 5.0);
	return true;
}

namespace ShieldRailTrainTests
{
	constexpr double TableReach = ShieldRailRoundhouseKit::SpurInnerEnd;

	/** @brief A base whose second plate has a dead end, driven as in the game. */
	struct FHomeBase
	{
		FShieldRailNetwork Network;
		TArray<FShieldRailTrainHome> Homes;
		FShieldRailTrainMotion Train;
		FShieldRailTrainPilot Pilot;
		int32 Revision = 1;
		double LargestStep = 0.0;
		double LargestGap = 0.0;
		int32 TurnCount = 0;
		double LongestPlanSeconds = 0.0;
		int32 HalfBendCount = 0;
		FString HalfBendInfo;

		/** @return Whether the line of the train starts or ends within a bend, where no new way can start. */
		bool GetHasHalfBend() const
		{
			constexpr double Tolerance = 2.0;
			const FShieldRailTrainLine& Line = Train.GetLine();
			return Line.Bends.ContainsByPredicate([&Line](const FVector2D& Bend)
			{
				return Bend.X < -Tolerance || Bend.Y > Line.GetLength() + Tolerance;
			});
		}

		/** @param bNeedsTwoExits Looks for a place where the loop runs along both exits. */
		explicit FHomeBase(const bool bNeedsTwoExits = false)
		{
			constexpr double TopHeight = 12.0;
			constexpr double LongTime = 1000.0;
			const FShieldRailBuilding* Design = ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusRailRoundhouse);
			FShieldRailBaseState State;
			State.SetHeadquarters({ShieldRailBuildings::MakeHQRegion(1, FVector2D::ZeroVector, 0.0), TopHeight});
			FShieldRailSiteQuery Query;
			Query.RegionId = State.GetNextRegionId();
			for (const FShieldRailSite& Site : ShieldRailSites::GetSites(*Design, State.GetRegions(), Query))
			{
				const FShieldRailPurchase Purchase = State.PlanRegion({Site.Region, TopHeight}, FShieldRailTerrain());
				const bool bHasSecond = ShieldRailSpur::FindSecond(Purchase.Network, Site.Region) != nullptr;
				if ((bHasSecond || not bNeedsTwoExits) && State.Commit(Purchase))
				{
					break;
				}
			}
			State.Advance(LongTime, *NewObject<UShieldRailSettings>());
			TakeOver(State, Query.RegionId);
		}

		FHomeBase(const FShieldRailBaseState& State, const int32 RoundhouseId) { TakeOver(State, RoundhouseId); }

		void TakeOver(const FShieldRailBaseState& State, const int32 RoundhouseId)
		{
			Network = State.GetNetwork();
			const FShieldRailPlatform* Plate = State.FindPlatform(RoundhouseId);
			if (Plate != nullptr)
			{
				AddHome(ShieldRailSpur::Find(Network, Plate->Region), 0);
				AddHome(ShieldRailSpur::FindSecond(Network, Plate->Region), 1);
			}
		}

		void AddHome(const FShieldRailTrack* Track, const int32 ExitIndex)
		{
			if (Track == nullptr)
			{
				return;
			}
			FShieldRailTrainHome& Home = Homes.AddDefaulted_GetRef();
			Home.TrackId = Track->Id;
			Home.InnerEnd = {Network.FindStretchOnTrack(Track->Id, 0.0)->Id, 0.0};
			const FVector InnerEnd = ShieldRailTravel::GetLocation(Network, Home.InnerEnd);
			const FVector Outward = Network.FindStretch(Home.InnerEnd.StretchId)->Curve.GetDirection3D(0.0).GetSafeNormal2D();
			Home.TableCentre = InnerEnd - Outward * TableReach;
			Home.ExitIndex = ExitIndex;
		}

		void PutTrainOnLoop(const bool bForward)
		{
			const FShieldRailLap Lap = ShieldRailTrainRoutes::FindLap(
				Network, GetHeadingAt(Network, WestOfHQ, bForward), {}, StopBeforeCut);
			Train.PutOn(Lap.Line, ShieldRailTrainKit::GetTrainLength(4), 4);
		}

		/** The train as it stands when it has just left the roundhouse. */
		void PutTrainOutside(const FShieldRailTrainHome& Home)
		{
			FShieldRailTrainAccess Access;
			Access.OwnTrackIds.Add(Home.TrackId);
			const FShieldRailLap Lap = ShieldRailTrainRoutes::FindLap(Network, {Home.InnerEnd, true}, Access, StopBeforeCut);
			Train = FShieldRailTrainMotion();
			Pilot = FShieldRailTrainPilot();
			Train.PutOn(Lap.Line, ShieldRailTrainKit::GetTrainLength(4), 4);
		}

		/** @return Whether the train did its order, without looking at the rails on the way. */
		bool Obey(const EShieldRailTrainOrder Order, const FVector2D& Goal, const double Seconds)
		{
			constexpr double Step = 0.25;
			Pilot.Order(Order, Goal);
			for (double Time = 0.0; Time < Seconds && not Pilot.GetIsDone(); Time += Step)
			{
				const double Start = FPlatformTime::Seconds();
				Pilot.Drive(Network, Revision, Homes, Step, NoLimit, Train);
				LongestPlanSeconds = FMath::Max(LongestPlanSeconds, FPlatformTime::Seconds() - Start);
				if (GetHasHalfBend())
				{
					++HalfBendCount;
					HalfBendInfo = FString::Printf(TEXT("order %d after %.2f s, goal %s, line %.0f, back %.0f, first bend %s, last bend %s"),
					                               static_cast<int32>(Order), Time, *Goal.ToString(), Train.GetLine().GetLength(),
					                               Train.GetBack(), *Train.GetLine().Bends[0].ToString(),
					                               *Train.GetLine().Bends.Last().ToString());
				}
				if (Pilot.GetFault() != EShieldRailTrainFault::None)
				{
					return false;
				}
			}
			return Pilot.GetIsDone();
		}

		void SetCutAt(const FVector2D& Point)
		{
			const FShieldRailSpot Spot = ShieldRailTravel::FindNearestSpot(Network, Point, false);
			const FShieldRailStretch& Stretch = *Network.FindStretch(Spot.StretchId);
			Cuts.Add({Stretch.TrackId, Network.GetSectionAt(Stretch.TrackId, Stretch.TrackStart + Spot.Distance)});
			Network.SetSectionCut(Cuts.Last().Key, Cuts.Last().Value, true);
			++Revision;
		}

		/** The base has more than one round; cuts the one the train is on until none is left, far from the train. */
		void CutAllRounds()
		{
			constexpr int32 MostCuts = 6;
			for (int32 Try = 0; Try < MostCuts; ++Try)
			{
				const FTransform Head = Train.GetSeat(0).Body;
				for (const bool bForward : {true, false})
				{
					const FShieldRailLap Lap = ShieldRailTrainRoutes::FindLap(
						Network, GetHeadingAt(Network, FVector2D(Head.GetLocation()), bForward), {}, StopBeforeCut);
					if (Lap.GetIsClosed())
					{
						SetCutAt(FVector2D(FindFarthest(Lap.Line)));
					}
				}
			}
		}

		void RepairAll()
		{
			for (const TPair<int32, int32>& Cut : Cuts)
			{
				Network.SetSectionCut(Cut.Key, Cut.Value, false);
			}
			Cuts.Reset();
			++Revision;
		}

		/** Drives until the order is done or the time is up. */
		void Run(const double Seconds)
		{
			constexpr double Step = 0.1;
			const FShieldRailJunctionSolver Solver(Network);
			for (double Time = 0.0; Time < Seconds && not Pilot.GetIsDone(); Time += Step)
			{
				TArray<FVector> Before;
				for (int32 Wagon = 0; Wagon < Train.GetWagonCount(); ++Wagon)
				{
					Before.Add(Train.GetSeat(Wagon).Body.GetLocation());
				}
				const bool bMotorLed = Train.GetIsMotorLeading();
				Pilot.Drive(Network, Revision, Homes, Step, NoLimit, Train);
				TurnCount += bMotorLed == Train.GetIsMotorLeading() ? 0 : 1;
				for (int32 Wagon = 0; Wagon < Train.GetWagonCount(); ++Wagon)
				{
					const FShieldRailWagonSeat Seat = Train.GetSeat(Wagon);
					LargestStep = FMath::Max(LargestStep, FVector::Distance(Seat.Body.GetLocation(), Before[Wagon]));
					const FVector2D Bogie(Seat.Bogies[0].GetLocation());
					const bool bIsOnTable = not Homes.IsEmpty() &&
						FVector2D::Distance(Bogie, FVector2D(Homes[0].TableCentre)) <= TableReach + 1.0;
					LargestGap = bIsOnTable ? LargestGap : FMath::Max(LargestGap, GetGapToRails(Network, Solver, Bogie));
				}
			}
		}

	private:
		TArray<TPair<int32, int32>> Cuts;

		/** @return The place on a line that is farthest from every wagon. */
		FVector FindFarthest(const FShieldRailTrainLine& Line) const
		{
			FVector Farthest = Line.Points[0];
			double LongestDistance = 0.0;
			for (const FVector& Point : Line.Points)
			{
				double Gap = NoLimit;
				for (int32 Wagon = 0; Wagon < Train.GetWagonCount(); ++Wagon)
				{
					Gap = FMath::Min(Gap, FVector::Dist2D(Train.GetSeat(Wagon).Body.GetLocation(), Point));
				}
				Farthest = Gap > LongestDistance ? Point : Farthest;
				LongestDistance = FMath::Max(LongestDistance, Gap);
			}
			return Farthest;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainHomeTest, "RTS.ShieldRail.Train.ComesHomeLastWagonFirst",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainHomeTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	// The cut lies south of the HQ, so that one of the two ways round is closed.
	for (const int32 Case : {0, 1, 2, 3})
	{
		FHomeBase Base;
		if (not TestFalse(TEXT("The plate has a way out"), Base.Homes.IsEmpty()))
		{
			return false;
		}
		const FString What = FString::Printf(TEXT("case %d"), Case);
		Base.PutTrainOnLoop(Case % 2 == 0);
		if (Case >= 2)
		{
			Base.SetCutAt(FVector2D(0.0, -2500.0));
		}
		Base.Pilot.Order(EShieldRailTrainOrder::Home);
		Base.Run(600.0);
		TestTrue(*(What + TEXT(": it is home")), Base.Pilot.GetIsDone());
		TestTrue(*FString::Printf(TEXT("%s: no wagon jumps, %.1f"), *What, Base.LargestStep), Base.LargestStep < PatrolSpeed * 0.1 * 1.1);
		TestTrue(*FString::Printf(TEXT("%s: it keeps to the rails, %.1f"), *What, Base.LargestGap), Base.LargestGap < 6.0);
		const double Gap = FVector::Dist2D(Base.Train.GetSeat(3).Body.GetLocation(), Base.Homes[0].TableCentre);
		TestTrue(*FString::Printf(TEXT("%s: its last wagon stands on the turntable, %.0f off"), *What, Gap), Gap < 15.0);
		TestTrue(*(What + TEXT(": the motor wagon is outside")),
		         FVector::Dist2D(Base.Train.GetSeat(0).Body.GetLocation(), Base.Homes[0].TableCentre) > 2000.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainExitTest, "RTS.ShieldRail.Train.UsesTheOtherExit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainExitTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	constexpr int32 ExitCount = 2;
	for (int32 CutExit = 0; CutExit < ExitCount; ++CutExit)
	{
		FHomeBase Base(true);
		if (not TestEqual(TEXT("There is a place with two exits"), Base.Homes.Num(), ExitCount))
		{
			return true;
		}
		const FString What = FString::Printf(TEXT("exit %d is cut"), CutExit);
		Base.PutTrainOnLoop(true);
		const int32 Track = Base.Homes[CutExit].TrackId;
		Base.Network.SetSectionCut(Track, 0, true);
		++Base.Revision;
		TestTrue(*(What + TEXT(": no train leaves over it")),
		         FShieldRailTrainPilot::MakeWayOut(Base.Network, Base.Homes[CutExit]).GetLength() < ShieldRailTrainKit::GetTrainLength(1));
		TestTrue(*(What + TEXT(": a train leaves over the other")), FShieldRailTrainPilot::MakeWayOut(
			         Base.Network, Base.Homes[1 - CutExit]).GetLength() > ShieldRailTrainKit::GetTrainLength(4) + TableReach);
		Base.Pilot.Order(EShieldRailTrainOrder::Home);
		Base.Run(600.0);
		TestTrue(*(What + TEXT(": it is home")), Base.Pilot.GetIsDone());
		TestEqual(*(What + TEXT(": it came in over the other")), Base.Pilot.GetHomeExit(), 1 - CutExit);
	}
	return true;
}

namespace ShieldRailTrainTests
{
	constexpr double TopHeight = 12.0;
	constexpr double LongTime = 1000.0;

	/** Buys a building on the free site nearest to a point. */
	bool AddBuilding(FShieldRailBaseState& InOutState, const EBuildingExpansionType Type, const FVector2D& Wanted)
	{
		FShieldRailSiteQuery Query;
		Query.RegionId = InOutState.GetNextRegionId();
		TArray<FShieldRailSite> Sites =
			ShieldRailSites::GetSites(*ShieldRailBuildings::Find(Type), InOutState.GetRegions(), Query);
		Sites.StableSort([&Wanted](const FShieldRailSite& A, const FShieldRailSite& B)
		{
			return FVector2D::DistSquared(A.Region.Centre, Wanted) < FVector2D::DistSquared(B.Region.Centre, Wanted);
		});
		for (const FShieldRailSite& Site : Sites)
		{
			if (InOutState.Commit(InOutState.PlanRegion({Site.Region, TopHeight}, FShieldRailTerrain())))
			{
				InOutState.Advance(LongTime, *NewObject<UShieldRailSettings>());
				return true;
			}
		}
		return false;
	}

	/** Tells which junctions there are round a plate, for a place that a train cannot leave. */
	void AddWayInfo(FAutomationTestBase& Test, const FShieldRailNetwork& Network, const FShieldRailRegion& Region)
	{
		constexpr double Around = 3600.0;
		const FShieldRailJunctionSolver Junctions(Network);
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			for (const bool bAtStart : {true, false})
			{
				const FVector2D Point = bAtStart ? Stretch.Curve.GetPoint(0.0) : Stretch.Curve.GetPoint(Stretch.Curve.GetLength());
				if (FVector2D::Distance(Point, Region.Centre) > Around)
				{
					continue;
				}
				const FShieldRailJunction* Junction = Junctions.FindJunction(bAtStart ? Stretch.StartNodeId : Stretch.EndNodeId);
				FString Routes;
				for (int32 Index = 0; Junction != nullptr && Index < Junction->Routes.Num(); ++Index)
				{
					const FShieldRailRoute& Route = Junction->Routes[Index];
					Routes += FString::Printf(TEXT(" [%d-%d trim %.0f%s]"), Junction->GetArms()[Route.FirstArm].End.StretchId,
					                          Junction->GetArms()[Route.SecondArm].End.StretchId, Route.Trim,
					                          Route.bIsTooTight ? TEXT(" tight") : TEXT(""));
				}
				Test.AddInfo(FString::Printf(TEXT("  stretch %d of track %d source %d, %.0f long, node %d at %s%s"), Stretch.Id,
				                             Stretch.TrackId, static_cast<int32>(Network.FindTrack(Stretch.TrackId)->Source),
				                             Stretch.Curve.GetLength(), bAtStart ? Stretch.StartNodeId : Stretch.EndNodeId,
				                             *Point.ToString(), *Routes));
			}
		}
	}
}

namespace ShieldRailTrainTests
{
	struct FPlaceCounts
	{
		int32 ShutIn = 0;
		// Only refused because the train could not leave.
		int32 Refused = 0;
	};

	/** Tries every place for a roundhouse in a base with the factory near a point. @return How many places there are. */
	int32 CheckPlaces(
		FAutomationTestBase& Test, const FVector2D& Factory, const FShieldRailTerrain& Terrain, FPlaceCounts& InOutCounts)
	{
		const double Room = ShieldRailTrainKit::GetTrainLength(4);
		FShieldRailBaseState Base;
		Base.SetHeadquarters({ShieldRailBuildings::MakeHQRegion(1, FVector2D::ZeroVector, 0.0), TopHeight});
		Test.TestTrue(TEXT("The barracks has a place"),
		              AddBuilding(Base, EBuildingExpansionType::BTX_RusBarracks, FVector2D(1100.0, 3700.0)));
		Test.TestTrue(TEXT("The factory has a place"), AddBuilding(Base, EBuildingExpansionType::BTX_RusFactory, Factory));
		FShieldRailSiteQuery Query;
		Query.RegionId = Base.GetNextRegionId();
		int32 PlaceCount = 0;
		for (const FShieldRailSite& Site : ShieldRailSites::GetSites(
			     *ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusRailRoundhouse), Base.GetRegions(), Query))
		{
			FShieldRailBaseState State = Base;
			FShieldRailRegion WithoutRule = Site.Region;
			WithoutRule.SecondSpur.bIsForTrain = false;
			const FShieldRailPurchase Purchase = State.PlanRegion({Site.Region, TopHeight}, Terrain);
			if (not State.Commit(Purchase))
			{
				const bool bIsForTrain = State.PlanRegion({WithoutRule, TopHeight}, Terrain).GetIsAllowed();
				InOutCounts.Refused += bIsForTrain ? 1 : 0;
				Test.TestTrue(TEXT("The player reads that the train cannot leave"),
				              not bIsForTrain || Purchase.Refusal == EShieldRailRefusal::NoWayOutForTrain);
				continue;
			}
			State.Advance(LongTime, *NewObject<UShieldRailSettings>());
			++PlaceCount;
			const double Way = FShieldRailTrainPilot::GetRoomOutside(State.GetNetwork(), Site.Region);
			if (Way >= Room)
			{
				continue;
			}
			++InOutCounts.ShutIn;
			Test.AddError(FString::Printf(TEXT("Factory %s, no way out at %s yaw %.0f: %.0f of %.0f"),
			                              *Base.GetRegions().Last().Centre.ToString(), *Site.Region.Centre.ToString(),
			                              Site.Region.YawDegrees, Way, Room));
			AddWayInfo(Test, State.GetNetwork(), Site.Region);
		}
		return PlaceCount;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainEveryPlaceTest, "RTS.ShieldRail.Train.LeavesFromEveryPlace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainEveryPlaceTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	const FVector2D WestOfBarracks(-4700.0, 350.0);
	FPlaceCounts OnOpenGround;
	int32 PlaceCount = CheckPlaces(*this, WestOfBarracks, FShieldRailTerrain(), OnOpenGround);
	AddInfo(FString::Printf(TEXT("Open ground: %d places, %d refused for the train"), PlaceCount, OnOpenGround.Refused));
	TestTrue(TEXT("Open ground has places"), PlaceCount > 0);
	TestEqual(TEXT("Every place on open ground lets a train of four out"), OnOpenGround.ShutIn, 0);
	// Rocks beside the places south of the HQ leave a gap in the loop, on one side or on the other.
	FPlaceCounts BesideRocks;
	for (const double Side : {-1.0, 1.0})
	{
		FShieldRailTerrain Rocks;
		Rocks.BlockedAreas.Add(FShieldRailObstacle::MakeBox(FVector2D(Side * 2450.0, -4000.0), 0.0, FVector2D(150.0, 700.0)));
		PlaceCount = CheckPlaces(*this, WestOfBarracks, Rocks, BesideRocks);
		TestTrue(TEXT("There are places left beside the rocks"), PlaceCount > 0);
	}
	AddInfo(FString::Printf(TEXT("Beside rocks: %d places, %d refused for the train"), PlaceCount, BesideRocks.Refused));
	TestEqual(TEXT("Every place beside rocks lets a train of four out"), BesideRocks.ShutIn, 0);
	TestTrue(TEXT("The rocks shut some places in, and those are refused"), BesideRocks.Refused > 0);
	return true;
}

namespace ShieldRailTrainTests
{
	struct FReturnCounts
	{
		int32 Plates = 0;
		int32 Goals = 0;
		int32 Reached = 0;
		int32 Lost = 0;
		double LongestPlanSeconds = 0.0;
		double LongestRefusalSeconds = 0.0;
	};

	/** With all of its exits cut there is no way in, which takes the longest to find out. */
	void CheckRefusal(FAutomationTestBase& Test, FHomeBase& Base, FReturnCounts& InOutCounts)
	{
		constexpr double Moment = 1.0;
		Base.PutTrainOnLoop(true);
		for (const FShieldRailTrainHome& Home : Base.Homes)
		{
			Base.Network.SetSectionCut(Home.TrackId, 0, true);
		}
		++Base.Revision;
		Base.LongestPlanSeconds = 0.0;
		Test.TestFalse(TEXT("There is no way in over cut track"),
		               Base.Obey(EShieldRailTrainOrder::Home, FVector2D::ZeroVector, Moment));
		Test.TestTrue(TEXT("The player hears that there is no way"), Base.Pilot.GetFault() == EShieldRailTrainFault::NoWay);
		InOutCounts.LongestRefusalSeconds = FMath::Max(InOutCounts.LongestRefusalSeconds, Base.LongestPlanSeconds);
	}

	/** Sends a train from one roundhouse to every place of its base and home again. */
	void CheckReturns(FAutomationTestBase& Test, FHomeBase& Base, const FString& What, FReturnCounts& InOutCounts)
	{
		constexpr double Spacing = 1500.0;
		constexpr double LongestDrive = 500.0;
		constexpr int32 MostErrors = 25;
		for (const FShieldRailSpot& Spot : ShieldRailTravel::GetParkingSpots(Base.Network, Spacing))
		{
			const FVector2D Goal(ShieldRailTravel::GetLocation(Base.Network, Spot));
			Base.PutTrainOutside(Base.Homes[0]);
			if (InOutCounts.Goals % 2 == 1)
			{
				// Every other time the last wagon leads out.
				Base.Train = Base.Train.GetTurnedAt(Base.Train.GetFront());
			}
			++InOutCounts.Goals;
			if (not Base.Obey(EShieldRailTrainOrder::GoTo, Goal, LongestDrive))
			{
				continue;
			}
			++InOutCounts.Reached;
			const bool bMotorLeads = Base.Train.GetIsMotorLeading();
			if (Base.Obey(EShieldRailTrainOrder::Home, Goal, LongestDrive))
			{
				continue;
			}
			++InOutCounts.Lost;
			if (InOutCounts.Lost <= MostErrors)
			{
				Test.AddError(FString::Printf(
					TEXT("%s: no way home from %s, motor %s, fault %d"), *What, *Goal.ToString(),
					bMotorLeads ? TEXT("first") : TEXT("last"), static_cast<int32>(Base.Pilot.GetFault())));
			}
		}
	}

	/** A car that works at the roundhouse stands on the loop, not on the track that only the train uses. */
	void CheckNoGoalOnExits(FAutomationTestBase& Test, const FShieldRailBaseState& State)
	{
		TArray<FShieldRailObstacle> Spurs;
		for (const FShieldRailPlatform& Platform : State.GetPlatforms())
		{
			Spurs.Append(ShieldRailSpur::GetAllKeptFree(Platform.Region));
			Spurs.Append(ShieldRailTrainRightOfWay::GetExitsKeptFree(State.GetNetwork(), Platform.Region));
		}
		for (const FShieldRailPlatform& Platform : State.GetPlatforms())
		{
			const FShieldRailSpot Spot =
				ShieldRailTravel::FindNearestSpot(State.GetNetwork(), Platform.Region.Centre, false, Spurs);
			const FShieldRailStretch* Stretch = State.GetNetwork().FindStretch(Spot.StretchId);
			const FShieldRailTrack* Exit = ShieldRailSpur::Find(State.GetNetwork(), Platform.Region);
			constexpr double AtJunction = 400.0;
			const bool bIsOnExit = Exit != nullptr && Stretch != nullptr && Stretch->TrackId == Exit->Id &&
				Stretch->Curve.GetLength() - Spot.Distance > AtJunction;
			Test.TestTrue(TEXT("A car finds a place that is not on an exit of the train"), Stretch != nullptr && not bIsOnExit);
		}
	}

	/** @param Factory Where the factory stands: as seen from the HQ, like the barracks. */
	void CheckReturnsOnTerrain(
		FAutomationTestBase& Test, const FVector2D& Factory, const FShieldRailTerrain& Terrain, FReturnCounts& InOutCounts)
	{
		// Every one of the hundreds of places would take too long.
		constexpr int32 PlaceStep = 40;
		FShieldRailBaseState Built;
		Built.SetHeadquarters({ShieldRailBuildings::MakeHQRegion(1, FVector2D::ZeroVector, 0.0), TopHeight});
		AddBuilding(Built, EBuildingExpansionType::BTX_RusBarracks, FVector2D(1100.0, 3700.0));
		AddBuilding(Built, EBuildingExpansionType::BTX_RusFactory, Factory);
		FShieldRailSiteQuery Query;
		Query.RegionId = Built.GetNextRegionId();
		const TArray<FShieldRailSite> Sites = ShieldRailSites::GetSites(
			*ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusRailRoundhouse), Built.GetRegions(), Query);
		for (int32 Index = 0; Index < Sites.Num(); Index += PlaceStep)
		{
			const FShieldRailRegion& Region = Sites[Index].Region;
			FShieldRailBaseState State = Built;
			if (not State.Commit(State.PlanRegion({Region, TopHeight}, Terrain)))
			{
				continue;
			}
			State.Advance(LongTime, *NewObject<UShieldRailSettings>());
			FHomeBase Base(State, Region.Id);
			if (Base.Homes.IsEmpty())
			{
				continue;
			}
			++InOutCounts.Plates;
			CheckNoGoalOnExits(Test, State);
			CheckReturns(Test, Base, FString::Printf(TEXT("Plate %s yaw %.0f"), *Region.Centre.ToString(), Region.YawDegrees),
			             InOutCounts);
			InOutCounts.LongestPlanSeconds = FMath::Max(InOutCounts.LongestPlanSeconds, Base.LongestPlanSeconds);
			Test.TestEqual(*(TEXT("The line of the train never ends in a bend: ") + Base.HalfBendInfo), Base.HalfBendCount, 0);
			CheckRefusal(Test, Base, InOutCounts);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainShortPieceTest, "RTS.ShieldRail.Train.DrivesOverAShortPieceBehindABend",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainShortPieceTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	// Shorter than the 1200 that the bend takes of the track behind the junction.
	constexpr double ShortEnd = 1187.0;
	constexpr double FarEnd = 6000.0;
	FShieldRailNetwork Network;
	const int32 Main = ShieldRailTestHelpers::AddStraight(Network, FVector2D(0.0, -FarEnd), FVector2D(0.0, FarEnd));
	FShieldRailNewTrack Piece = ShieldRailTestHelpers::MakeNewTrack(FShieldRailJoin::MakeTrack(Main, FarEnd));
	Piece.bAllowsTightBends = true;
	int32 PieceId = INDEX_NONE;
	Network.AddTrack(FShieldRailCurve::MakeStraight(FVector2D::ZeroVector, FVector2D(ShortEnd, 0.0)), Piece, PieceId);
	const FShieldRailStretch* PieceStretch = Network.FindStretchOnTrack(PieceId, 0.0);
	if (not TestNotNull(TEXT("The short piece is laid"), PieceStretch))
	{
		return false;
	}
	const int32 Rest = ShieldRailTestHelpers::AddStraight(
		Network, FVector2D(ShortEnd, 0.0), FVector2D(FarEnd, 0.0), FShieldRailJoin::MakeNode(PieceStretch->EndNodeId));
	TestTrue(TEXT("The rest is laid"), Rest != INDEX_NONE);
	const FVector2D OnMain(0.0, -4000.0);
	const FVector2D OnRest(5000.0, 0.0);
	for (const bool bOutward : {true, false})
	{
		const FShieldRailHeading From = GetHeadingAt(Network, bOutward ? OnMain : OnRest, bOutward);
		FShieldRailTrainLine Way;
		const FShieldRailSpot Goal = ShieldRailTravel::FindNearestSpot(Network, bOutward ? OnRest : OnMain, false);
		TestTrue(FString::Printf(TEXT("There is a way, outward %d"), bOutward ? 1 : 0),
		         ShieldRailTrainRoutes::FindWay(Network, From, Goal, {}, Way));
		const FLineCheck Check(Network, Way);
		TestTrue(FString::Printf(TEXT("It keeps to the rails, %.1f"), Check.LargestGap), Check.LargestGap < 5.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainReturnTest, "RTS.ShieldRail.Train.ComesHomeFromEveryPlace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainReturnTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	FReturnCounts Counts;
	const FVector2D WestOfHeadquarters(-4700.0, 350.0);
	CheckReturnsOnTerrain(*this, WestOfHeadquarters, FShieldRailTerrain(), Counts);
	// As on SK_Greenhouse, where the train did not come home from behind the factory.
	CheckReturnsOnTerrain(*this, FVector2D(-4217.85, 1941.34), FShieldRailTerrain(), Counts);
	for (const double Side : {-1.0, 1.0})
	{
		FShieldRailTerrain Rocks;
		Rocks.BlockedAreas.Add(FShieldRailObstacle::MakeBox(FVector2D(Side * 2450.0, -4000.0), 0.0, FVector2D(150.0, 700.0)));
		CheckReturnsOnTerrain(*this, WestOfHeadquarters, Rocks, Counts);
	}
	AddInfo(FString::Printf(TEXT("%d plates, %d goals, %d reached, %d without a way home, longest plan %.1f ms, longest refusal %.1f ms"),
	                        Counts.Plates, Counts.Goals, Counts.Reached, Counts.Lost, Counts.LongestPlanSeconds * 1000.0,
	                        Counts.LongestRefusalSeconds * 1000.0));
	TestTrue(TEXT("The train reaches places"), Counts.Reached > 0);
	TestEqual(TEXT("It comes home from every place that it reaches"), Counts.Lost, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainPatrolTest, "RTS.ShieldRail.Train.PatrolAndCuts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainPatrolTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	FHomeBase Base;
	TestTrue(TEXT("The loop is long enough"),
	         FShieldRailTrainPilot::CheckLoop(Base.Network, WestOfHQ, 4) == EShieldRailTrainFault::None);
	TestTrue(TEXT("A train of thirty wagons would be too long"),
	         FShieldRailTrainPilot::CheckLoop(Base.Network, WestOfHQ, 30) == EShieldRailTrainFault::LoopTooShort);
	Base.PutTrainOnLoop(true);
	Base.Pilot.Order(EShieldRailTrainOrder::Patrol);
	Base.Run(200.0);
	TestTrue(TEXT("It goes round without turning back"), Base.TurnCount == 0 && Base.Pilot.GetIsLapClosed());

	Base.CutAllRounds();
	TestTrue(TEXT("The player hears that the loop is cut"), FShieldRailTrainPilot::CheckLoop(
		         Base.Network, FVector2D(Base.Train.GetSeat(0).Body.GetLocation()), 4) == EShieldRailTrainFault::LoopIsCut);
	if (Base.Pilot.GetIsStuck())
	{
		AddError(TEXT("The cut of this test lies under the train; move it"));
		return false;
	}
	Base.Run(400.0);
	TestTrue(*FString::Printf(TEXT("It drives up and down, %d turns"), Base.TurnCount), Base.TurnCount >= 2);
	TestFalse(TEXT("There is no round"), Base.Pilot.GetIsLapClosed());

	Base.RepairAll();
	const int32 TurnsBefore = Base.TurnCount;
	Base.Run(200.0);
	TestTrue(TEXT("After the repair it goes round again"), Base.TurnCount <= TurnsBefore + 1 && Base.Pilot.GetIsLapClosed());
	TestTrue(*FString::Printf(TEXT("No wagon jumps, %.1f"), Base.LargestStep), Base.LargestStep < PatrolSpeed * 0.1 * 1.1);
	TestTrue(*FString::Printf(TEXT("It keeps to the rails, %.1f"), Base.LargestGap), Base.LargestGap < 6.0);

	// Track that is hit under a wagon holds it until the repair.
	const FVector Under = Base.Train.GetSeat(1).Bogies[0].GetLocation();
	FHomeBase Hit = Base;
	const FShieldRailSpot Spot = ShieldRailTravel::FindNearestSpot(Hit.Network, FVector2D(Under), true);
	const FShieldRailStretch& Stretch = *Hit.Network.FindStretch(Spot.StretchId);
	Hit.Network.SetSectionCut(Stretch.TrackId, Hit.Network.GetSectionAt(Stretch.TrackId, Stretch.TrackStart + Spot.Distance), true);
	++Hit.Revision;
	Hit.Run(20.0);
	TestTrue(TEXT("Cut track under a wagon holds the train"), Hit.Pilot.GetIsStuck() && Hit.Train.GetIsStanding());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainGoToTest, "RTS.ShieldRail.Train.GoTo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainGoToTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	FHomeBase Base;
	Base.PutTrainOnLoop(true);
	const FVector2D Ahead = FVector2D(Base.Train.GetLine().GetLocation(Base.Train.GetFront() + 3000.0));
	Base.Pilot.Order(EShieldRailTrainOrder::GoTo, Ahead);
	Base.Run(120.0);
	// No train is sent to a place inside a switch; it stops at the nearest one beside it.
	constexpr double SwitchLength = 500.0;
	const FVector2D Front(Base.Train.GetLine().GetLocation(Base.Train.GetFront()));
	TestTrue(*FString::Printf(TEXT("Its front goes to a place ahead: done %d, stuck %d, at %s for %s"), Base.Pilot.GetIsDone(),
	                          Base.Pilot.GetIsStuck(), *Front.ToString(), *Ahead.ToString()),
	         Base.Pilot.GetIsDone() && FVector2D::Distance(Front, Ahead) < SwitchLength);
	TestEqual(TEXT("It did not turn back for that"), Base.TurnCount, 0);
	// Behind the last wagon: nearer when it backs up.
	const FVector2D Behind = FVector2D(Base.Train.GetLine().GetLocation(Base.Train.GetBack() - 1000.0));
	Base.Pilot.Order(EShieldRailTrainOrder::GoTo, Behind);
	Base.Run(60.0);
	TestTrue(TEXT("It backs up to a place behind it"), Base.Pilot.GetIsDone() && Base.TurnCount == 1);
	Base.Pilot.Order(EShieldRailTrainOrder::Stand);
	const FVector Before = Base.Train.GetSeat(0).Body.GetLocation();
	Base.Pilot.Drive(Base.Network, Base.Revision, Base.Homes, 1.0, NoLimit, Base.Train);
	TestTrue(TEXT("It stands when it is told to"), Base.Train.GetSeat(0).Body.GetLocation().Equals(Before, 1.0));
	return true;
}

namespace ShieldRailTrainTests
{
	/** @return The middles of all wagons in the world, wherever they are. */
	TArray<FVector> GetWagonPlaces(const FShieldRailShunter& Shunter, const FShieldRailTrainMotion& Train, const FTransform& Site)
	{
		TArray<FVector> Places;
		for (int32 Index = 0; Index < Shunter.GetWagons().Num(); ++Index)
		{
			const FShieldRailLooseWagon& Wagon = Shunter.GetWagons()[Index];
			const FVector Loose =
				(ShieldRailRoundhouseKit::GetWagonSeat(Wagon.TrackYaw, Wagon.Radius, Wagon.WagonYaw).Body * Site).GetLocation();
			const FVector Place = Wagon.bIsCoupled ? Train.GetSeat(Index).Body.GetLocation() : Loose;
			Places.Add(FVector(Place.X, Place.Y, 0.0));
		}
		return Places;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainShunterTest, "RTS.ShieldRail.Train.CouplesAndPutsAway",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainShunterTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	constexpr double Step = 0.05;
	constexpr double LongestWork = 200.0;
	constexpr double LargestStep = 350.0 * Step * 1.1 + 2.0;
	FHomeBase Base;
	if (not TestFalse(TEXT("The plate has a way out"), Base.Homes.IsEmpty()))
	{
		return false;
	}
	const FVector Out = ShieldRailTravel::GetLocation(Base.Network, Base.Homes[0].InnerEnd) - Base.Homes[0].TableCentre;
	const FTransform Site(FRotator(0.0, Out.Rotation().Yaw - 180.0, 0.0), Base.Homes[0].TableCentre);
	const TArray<int32> Stalls = {2, 0, 3, 1};
	FShieldRailShunter Shunter;
	Shunter.StartOut(Stalls, 180.0, FShieldRailTrainPilot::MakeWayOut(Base.Network, Base.Homes[0]));
	const auto Work = [&](const FString& What)
	{
		TArray<FVector> Before = GetWagonPlaces(Shunter, Base.Train, Site);
		double Farthest = 0.0;
		double Nearest = MAX_dbl;
		double Time = 0.0;
		while (Shunter.GetIsWorking() && Time < LongestWork)
		{
			Shunter.Advance(Step, FShieldRailShunterSpeeds(), Base.Train);
			const TArray<FVector> Now = GetWagonPlaces(Shunter, Base.Train, Site);
			for (int32 Index = 0; Index < Now.Num(); ++Index)
			{
				Farthest = FMath::Max(Farthest, FVector::Distance(Now[Index], Before[Index]));
				for (int32 Other = 0; Other < Index; ++Other)
				{
					Nearest = FMath::Min(Nearest, FVector::Distance(Now[Index], Now[Other]));
				}
			}
			Before = Now;
			Time += Step;
		}
		AddInfo(FString::Printf(TEXT("%s takes %.0f seconds"), *What, Time));
		TestTrue(*FString::Printf(TEXT("%s: it gets done in time, %.0f s"), *What, Time), Time < 90.0);
		TestTrue(*FString::Printf(TEXT("%s: no wagon jumps, %.1f"), *What, Farthest), Farthest < LargestStep);
		TestTrue(*FString::Printf(TEXT("%s: the wagons stay apart, %.0f"), *What, Nearest), Nearest > 900.0);
	};
	Work(TEXT("Out"));
	TestEqual(TEXT("All wagons are coupled"), Base.Train.GetWagonCount(), 4);
	Base.Pilot.Order(EShieldRailTrainOrder::Patrol);
	Base.Run(60.0);
	Base.Pilot.Order(EShieldRailTrainOrder::Home);
	Base.Run(600.0);
	if (not TestTrue(TEXT("It comes home"), Base.Pilot.GetIsDone()))
	{
		return false;
	}
	Shunter.StartHome(Stalls, 180.0);
	Work(TEXT("Home"));
	TestEqual(TEXT("No wagon is left outside"), Base.Train.GetWagonCount(), 0);
	for (int32 Index = 0; Index < Stalls.Num(); ++Index)
	{
		const FShieldRailLooseWagon& Wagon = Shunter.GetWagons()[Index];
		TestTrue(TEXT("Each wagon is in its own stall"), Wagon.Radius > 1300.0 &&
		         FMath::IsNearlyEqual(Wagon.TrackYaw, ShieldRailRoundhouseKit::GetStallYaw(Stalls[Index]), 0.1));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRoundhouseYardTest, "RTS.ShieldRail.Train.YardAndDamage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRoundhouseYardTest::RunTest(const FString& Parameters)
{
	using EKind = EShieldRailWagonKind;
	using ERefusal = EShieldRailWagonRefusal;
	FShieldRailRoundhouseYard Yard;
	TestTrue(TEXT("The motor wagon comes first"), Yard.CheckWagon(EKind::Flak) == ERefusal::MotorFirst);
	Yard.AddWagon(EKind::Motor, 10.0);
	TestTrue(TEXT("One motor wagon is enough"), Yard.CheckWagon(EKind::Motor) == ERefusal::OneMotor);
	TestTrue(TEXT("Nothing leaves before it is built"), Yard.GetTrain().IsEmpty());
	Yard.AddWagon(EKind::Flak, 20.0);
	Yard.AddWagon(EKind::Rocket, 20.0);
	Yard.Advance(11.0);
	TestEqual(TEXT("The motor wagon can leave alone"), Yard.GetTrain().Num(), 1);
	Yard.AddWagon(EKind::Flak, 5.0);
	TestTrue(TEXT("Four stalls"), Yard.CheckWagon(EKind::Troop) == ERefusal::Full);
	Yard.Advance(20.0);
	const TArray<int32> Train = Yard.GetTrain();
	TestTrue(TEXT("The motor wagon leads"), Train.Num() == 4 && Train[0] == 0);
	Yard.SetIsOut(true);
	TestTrue(TEXT("No new wagon while it is out"), Yard.CheckWagon(EKind::Rocket) == ERefusal::TrainIsOut);
	Yard.SetIsOut(false);

	TestEqual(TEXT("A whole train burns nowhere"), ShieldRailTrainDamage::GetBurntCount(1.0, 4), 0);
	TestEqual(TEXT("A quarter gone, one wagon"), ShieldRailTrainDamage::GetBurntCount(0.74, 4), 1);
	TestEqual(TEXT("The motor wagon goes last"), ShieldRailTrainDamage::GetBurntCount(0.01, 4), 3);
	Yard.SetTrainHealth(Train, 0.6);
	const TArray<FShieldRailStall>& Stalls = Yard.GetStalls();
	TestTrue(TEXT("The last wagon came home burnt out"), Stalls[Train[3]].GetIsBurnt() && not Stalls[Train[2]].GetIsBurnt());
	TestTrue(TEXT("The others can be repaired"), Yard.GetNeedsRepair());
	Yard.Repair(10.0);
	TestTrue(TEXT("Repair does not bring guns back"), Stalls[Train[3]].GetIsBurnt() && not Yard.GetNeedsRepair());
	TestEqual(TEXT("At a step nothing more burns"), ShieldRailTrainDamage::GetBurntCount(Yard.GetTrainHealth(), 4), 1);
	const EKind Lost = Stalls[Train[3]].Kind;
	TestTrue(TEXT("A burnt wagon can be paid for in a full roundhouse"), Yard.CheckWagon(Lost) == ERefusal::None);
	TestEqual(TEXT("It goes into its own stall"), Yard.AddWagon(Lost, 1.0), Train[3]);
	Yard.Advance(2.0);
	TestTrue(TEXT("It is whole again"), FMath::IsNearlyEqual(Yard.GetTrainHealth(), 1.0));
	return true;
}

namespace ShieldRailTrainTests
{
	constexpr double AtGoal = 200.0;

	/** @brief A car that drives between places by the rules of the traffic. */
	struct FTestCar
	{
		FShieldRailCarOnTrack Car;
		FVector2D Goal = FVector2D::ZeroVector;
		bool bMakesWay = false;
		bool bIsHeld = false;
		bool bHasWay = true;
		bool bIsBriefAtGoal = false;
		int32 ArrivalCount = 0;
		double SecondsWithoutGoal = 0.0;
		double LongestWait = 0.0;
	};

	/** @brief A train on patrol with other cars on the same track, without a world. */
	struct FTrafficDrive
	{
		const FShieldRailNetwork& Network;
		FShieldRailTrainMotion Train;
		FShieldRailTrainPilot Pilot;
		TArray<FTestCar> Cars;
		TArray<FVector2D> Places;
		FRandomStream Random = FRandomStream(7);
		double Driven = 0.0;
		double HeldSeconds = 0.0;
		double LongestHold = 0.0;
		int32 TurnBackCount = 0;
		int32 OverlapCount = 0;
		FString FirstOverlap;

		explicit FTrafficDrive(const FShieldRailNetwork& InNetwork)
			: Network(InNetwork)
		{
		}

		void AddCar(const FVector2D& Place, const FVector2D& Goal)
		{
			FTestCar& Car = Cars.AddDefaulted_GetRef();
			const FShieldRailSpot Spot = ShieldRailTravel::FindNearestSpot(Network, Place, false);
			Car.Car.Mover.Location = ShieldRailTravel::GetLocation(Network, Spot);
			Car.Car.Forward = FVector2D(Network.FindStretch(Spot.StretchId)->Curve.GetDirection3D(Spot.Distance));
			Car.Goal = Goal;
		}

		static FShieldRailMover MakeOnward(const FShieldRailNetwork& Closed, const FTestCar& Car)
		{
			FShieldRailMover Onward = Car.Car.Mover;
			Onward.Distance = 0.0;
			const FShieldRailSpot From = ShieldRailTravel::FindNearestSpot(Closed, FVector2D(Onward.Location));
			const FShieldRailSpot To = ShieldRailTravel::FindNearestSpot(Closed, Car.Goal, false);
			Onward.bIsDriving = From.GetIsValid() && To.GetIsValid() &&
				ShieldRailTravel::FindRoute(Closed, From, To, Onward.Way) && Onward.Way.Points.Num() > 1;
			return Onward;
		}

		void Think(const FShieldRailTrainPresence& Presence)
		{
			TArray<FVector> CarPlaces;
			for (const FTestCar& Car : Cars)
			{
				CarPlaces.Add(Car.Car.Mover.Location);
			}
			const FShieldRailNetwork Closed = ShieldRailTrainRightOfWay::CloseTrackUnder(Network, Presence, CarPlaces);
			for (FTestCar& Car : Cars)
			{
				FShieldRailWayGivingQuery Query;
				Query.Car = Car.Car;
				Query.Onward = MakeOnward(Closed, Car);
				Query.bIsMakingWay = Car.bMakesWay;
				Query.bIsBriefAtGoal = Car.bIsBriefAtGoal;
				Query.bIsAtGoal = FVector2D::Distance(FVector2D(Car.Car.Mover.Location), Car.Goal) < AtGoal;
				if (not Car.bMakesWay && not Car.Car.Mover.bIsDriving && Query.Onward.bIsDriving)
				{
					Car.Car.Mover = Query.Onward;
					Query.Car = Car.Car;
				}
				const FShieldRailWayGiving Giving = ShieldRailTrainRightOfWay::Decide(Closed, Query, Presence);
				Car.bIsHeld = Giving.Step == EShieldRailWayGivingStep::Hold;
				if (Giving.Step == EShieldRailWayGivingStep::ToGoal)
				{
					Car.bMakesWay = false;
					Car.Car.Mover = Query.bIsAtGoal ? Car.Car.Mover : Query.Onward;
					NoteArrival(Car, Query.bIsAtGoal);
				}
				if (Giving.Step == EShieldRailWayGivingStep::MakeWay)
				{
					Car.bMakesWay = true;
					Car.Car.Mover.Way = Giving.Way;
					Car.Car.Mover.Distance = 0.0;
					Car.Car.Mover.bIsDriving = true;
				}
			}
		}

		void NoteArrival(FTestCar& Car, const bool bIsThere)
		{
			if (not bIsThere || Places.IsEmpty())
			{
				return;
			}
			++Car.ArrivalCount;
			Car.SecondsWithoutGoal = 0.0;
			while (FVector2D::Distance(FVector2D(Car.Car.Mover.Location), Car.Goal) < AtGoal)
			{
				Car.Goal = Places[Random.RandHelper(Places.Num())];
			}
		}

		void MoveCar(FTestCar& Car, const double Seconds, const FShieldRailTrainPresence& Presence)
		{
			FShieldRailMover& Mover = Car.Car.Mover;
			Car.SecondsWithoutGoal += Seconds;
			Car.LongestWait = FMath::Max(Car.LongestWait, Car.SecondsWithoutGoal);
			if (not Mover.bIsDriving || Car.bIsHeld || ShieldRailTrainRightOfWay::GetMustHold(Mover, Presence))
			{
				return;
			}
			const FVector Before = Mover.Location;
			Mover.Distance = FMath::Min(Mover.Distance + Mover.Speed * Seconds, Mover.Way.GetLength());
			Mover.Location = Mover.Way.GetLocation(Mover.Distance);
			const FVector2D Step(Mover.Location - Before);
			Car.Car.Forward = Step.IsNearlyZero(1.0) ? Car.Car.Forward : Step.GetSafeNormal();
			Mover.bIsDriving = Mover.GetLeft() > 1.0;
			NoteArrival(Car, not Mover.bIsDriving && not Car.bMakesWay);
		}

		double GetRoom(const FShieldRailTrainPresence& Presence) const
		{
			TArray<FShieldRailCarOnTrack> OnTrack;
			bool bMustLetIn = false;
			for (const FTestCar& Car : Cars)
			{
				OnTrack.Add(Car.Car);
				bMustLetIn |= Car.bMakesWay && ShieldRailMeetings::GetMustLetIn(Presence.MakeMover(), Car.Car.Mover);
			}
			return bMustLetIn ? 0.0 : ShieldRailTrainRightOfWay::GetRoomAhead(Presence, OnTrack);
		}

		void CheckOverlap(const double Time)
		{
			constexpr double HalfCarLength = 430.0;
			constexpr double HalfCarWidth = 230.0;
			for (int32 Index = 0; Index < Cars.Num(); ++Index)
			{
				const FShieldRailCarOnTrack& Car = Cars[Index].Car;
				const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Car.Forward.Y, Car.Forward.X));
				const FShieldRailObstacle Box =
					FShieldRailObstacle::MakeBox(FVector2D(Car.Mover.Location), Yaw, FVector2D(HalfCarLength, HalfCarWidth));
				for (int32 Wagon = 0; Wagon < Train.GetWagonCount(); ++Wagon)
				{
					if (not GetHull(Train.GetSeat(Wagon)).GetDoesOverlap(Box, 0.0))
					{
						continue;
					}
					++OverlapCount;
					FirstOverlap = FirstOverlap.IsEmpty()
						               ? FString::Printf(TEXT("after %.0f s: car %d with wagon %d at %s, makes way %d"), Time, Index, Wagon,
						                                 *Car.Mover.Location.ToCompactString(), Cars[Index].bMakesWay ? 1 : 0)
						               : FirstOverlap;
				}
			}
		}

		void Run(const double Seconds)
		{
			constexpr double Step = 0.1;
			constexpr int32 StepsPerThought = 10;
			constexpr double HeldBeforeTurning = 30.0;
			for (int32 Index = 0; Index * Step < Seconds; ++Index)
			{
				const FShieldRailTrainPresence Presence = FShieldRailTrainPresence::Make(Train, true);
				if (Index % StepsPerThought == 0)
				{
					Think(Presence);
				}
				for (FTestCar& Car : Cars)
				{
					MoveCar(Car, Step, Presence);
				}
				const double Room = GetRoom(Presence);
				const FVector Before = Train.GetSeat(0).Body.GetLocation();
				Pilot.Drive(Network, 1, {}, Step, Room, Train);
				Driven += FVector::Dist2D(Before, Train.GetSeat(0).Body.GetLocation());
				HeldSeconds = Train.GetIsStanding() && Room < 60.0 ? HeldSeconds + Step : 0.0;
				LongestHold = FMath::Max(LongestHold, HeldSeconds);
				if (HeldSeconds > HeldBeforeTurning)
				{
					HeldSeconds = 0.0;
					++TurnBackCount;
					Pilot.TurnBack();
				}
				CheckOverlap(Index * Step);
			}
		}
	};

	void PutOnPatrol(FTrafficDrive& Drive, const FVector2D& Place, const int32 WagonCount)
	{
		const FShieldRailLap Lap = ShieldRailTrainRoutes::FindLap(
			Drive.Network, GetHeadingAt(Drive.Network, Place), {}, StopBeforeCut);
		Drive.Train.PutOn(Lap.Line, ShieldRailTrainKit::GetTrainLength(WagonCount), WagonCount);
		Drive.Pilot.Order(EShieldRailTrainOrder::Patrol);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainRightOfWayTest, "RTS.ShieldRail.Train.RightOfWay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainRightOfWayTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	const FShieldRailNetwork Network = MakeBuiltBase(ShieldRailTestHelpers::MakeRegionsWithIsland());
	FTrafficDrive Drive(Network);
	PutOnPatrol(Drive, WestOfHQ, 4);
	for (const FShieldRailSpot& Spot : ShieldRailTravel::GetParkingSpots(Network, 900.0))
	{
		Drive.Places.Add(FVector2D(ShieldRailTravel::GetLocation(Network, Spot)));
	}
	if (not TestTrue(TEXT("There are places to go to"), Drive.Places.Num() > 8))
	{
		return false;
	}
	for (const int32 Index : {3, 6})
	{
		Drive.AddCar(Drive.Places[Drive.Places.Num() - Index], Drive.Places[Index]);
	}
	constexpr double Seconds = 1800.0;
	// This train never leaves; in the game it goes home for a car that it keeps back too long, see UShieldRailTrafficComponent.
	constexpr double LongestWait = 600.0;
	Drive.Run(Seconds);
	TestEqual(*FString::Printf(TEXT("The train drives through nobody (%s)"), *Drive.FirstOverlap), Drive.OverlapCount, 0);
	TestTrue(*FString::Printf(TEXT("The train gets on: %.0f m, longest stop %.0f s, turned back %d times"), Drive.Driven / 100.0,
	                          Drive.LongestHold, Drive.TurnBackCount), Drive.Driven > Seconds * PatrolSpeed * 0.4);
	for (const FTestCar& Car : Drive.Cars)
	{
		TestTrue(*FString::Printf(TEXT("A car gets where it has to be: %d times, longest way %.0f s"), Car.ArrivalCount,
		                          Car.LongestWait), Car.ArrivalCount > 10 && Car.LongestWait < LongestWait);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainSmallLoopTest, "RTS.ShieldRail.Train.AmmoCarOnSmallLoop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainSmallLoopTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	// The shells are beside the loop round the HQ, where the train comes by all the time; the cannon is on the island.
	const FShieldRailNetwork Network = MakeBuiltBase(ShieldRailTestHelpers::MakeRegionsWithIsland());
	const FVector2D AtShells(0.0, 3000.0);
	const FVector2D AtCannon(9500.0, 2500.0);
	constexpr double Seconds = 900.0;
	constexpr double LongestWait = 120.0;
	FTrafficDrive Drive(Network);
	PutOnPatrol(Drive, WestOfHQ, 4);
	for (const FVector2D& Place : {AtShells, AtCannon})
	{
		const FShieldRailSpot Spot = ShieldRailTravel::FindNearestSpot(Network, Place, false);
		Drive.Places.Add(FVector2D(ShieldRailTravel::GetLocation(Network, Spot)));
	}
	Drive.AddCar(Drive.Places[1], Drive.Places[0]);
	Drive.Cars[0].bIsBriefAtGoal = true;
	Drive.Run(Seconds);
	const FTestCar& Car = Drive.Cars[0];
	AddInfo(FString::Printf(TEXT("lap %.0f, %d arrivals, longest way %.0f s, train %.0f m"),
	                        Drive.Train.GetLine().GetLength(), Car.ArrivalCount, Car.LongestWait, Drive.Driven / 100.0));
	TestEqual(*FString::Printf(TEXT("The train drives through nobody (%s)"), *Drive.FirstOverlap), Drive.OverlapCount, 0);
	TestTrue(*FString::Printf(TEXT("The ammunition car gets its shells: %d ways, the longest %.0f s"), Car.ArrivalCount,
	                          Car.LongestWait), Car.ArrivalCount > 12 && Car.LongestWait < LongestWait);
	TestTrue(*FString::Printf(TEXT("The train gets on: %.0f m"), Drive.Driven / 100.0),
	         Drive.Driven > Seconds * PatrolSpeed * 0.6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrainNoRoomTest, "RTS.ShieldRail.Train.NoRoomToPass",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrainNoRoomTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTrainTests;
	// One track with two ends and nowhere to wait: the worst that a cut base can be.
	FShieldRailNetwork Network;
	constexpr double Length = 20000.0;
	ShieldRailTestHelpers::AddStraight(Network, FVector2D::ZeroVector, FVector2D(Length, 0.0));
	FTrafficDrive Drive(Network);
	PutOnPatrol(Drive, FVector2D(3000.0, 0.0), 3);
	Drive.AddCar(FVector2D(15000.0, 0.0), FVector2D(1000.0, 0.0));
	Drive.Run(600.0);
	TestEqual(*FString::Printf(TEXT("The train drives through nobody (%s)"), *Drive.FirstOverlap), Drive.OverlapCount, 0);
	TestTrue(*FString::Printf(TEXT("It turns back before the car: %d times, longest stop %.0f s"), Drive.TurnBackCount,
	                          Drive.LongestHold), Drive.TurnBackCount > 0 && Drive.Driven > 60000.0);

	// A car before the train gets to a place on its way only when the train stops for it, and never through the train.
	FTrafficDrive Fresh(Network);
	PutOnPatrol(Fresh, FVector2D(3000.0, 0.0), 3);
	const FShieldRailTrainPresence Coming = FShieldRailTrainPresence::Make(Fresh.Train, true);
	const bool bComesUp = Coming.Way.GetLocation(Coming.Length + 1000.0).X > Coming.Way.GetLocation(Coming.Length).X;
	Fresh.AddCar(FVector2D(15000.0, 0.0), FVector2D(bComesUp ? 11000.0 : 9000.0, 0.0));
	const FShieldRailCarOnTrack Kept = {FTrafficDrive::MakeOnward(Network, Fresh.Cars[0]), Fresh.Cars[0].Car.Forward};
	TestTrue(TEXT("It can go when the train stops"), ShieldRailTrainRightOfWay::GetCanLetBy(Kept, Coming));
	Fresh.Cars[0].Goal = FVector2D(500.0, 0.0);
	const FShieldRailCarOnTrack Behind = {FTrafficDrive::MakeOnward(Network, Fresh.Cars[0]), Fresh.Cars[0].Car.Forward};
	TestFalse(TEXT("Not through the train"), ShieldRailTrainRightOfWay::GetCanLetBy(Behind, Coming));
	TestTrue(TEXT("A train that stops is as long as before"),
	         FMath::IsNearlyEqual(Coming.MakeStopping().Length, Coming.Length) &&
	         Coming.MakeStopping().Way.GetLength() < Coming.Way.GetLength());

	// A car that made way and stands on its goal is done.
	FShieldRailWayGivingQuery Arrived;
	Arrived.Car.Mover.Location = FVector(100000.0, 0.0, 0.0);
	Arrived.bIsMakingWay = true;
	const FShieldRailTrainPresence Anywhere = FShieldRailTrainPresence::Make(Drive.Train, true);
	TestTrue(TEXT("Without a goal elsewhere it goes on waiting"),
	         ShieldRailTrainRightOfWay::Decide(Network, Arrived, Anywhere).Step == EShieldRailWayGivingStep::GoOn);
	Arrived.bIsAtGoal = true;
	TestTrue(TEXT("At its goal it is done"),
	         ShieldRailTrainRightOfWay::Decide(Network, Arrived, Anywhere).Step == EShieldRailWayGivingStep::ToGoal);

	// With the train standing, a car does not come up against it.
	FShieldRailCarOnTrack Car = Drive.Cars[0].Car;
	Car.Mover.Location = FVector(9000.0, 0.0, 0.0);
	Car.Mover.bIsDriving = false;
	FTrafficDrive Standing(Network);
	PutOnPatrol(Standing, FVector2D(3000.0, 0.0), 3);
	const FShieldRailTrainPresence Stands = FShieldRailTrainPresence::Make(Standing.Train, false);
	const FShieldRailTrainPresence Comes = FShieldRailTrainPresence::Make(Standing.Train, true);
	TestTrue(TEXT("A train that stands meets nobody"),
	         ShieldRailTrainRightOfWay::FindMeeting(Car, Stands) == EShieldRailTrainMeeting::None);
	TestTrue(TEXT("One that comes meets the car"),
	         ShieldRailTrainRightOfWay::FindMeeting(Car, Comes) == EShieldRailTrainMeeting::InFrontOfTrain);
	TestTrue(TEXT("It has room up to the car"), ShieldRailTrainRightOfWay::GetRoomAhead(Comes, {Car}) < 5000.0);
	return true;
}

#endif
