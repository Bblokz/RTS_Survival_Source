// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailMeetings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPassing.h"
#include "ShieldRailTestHelpers.h"

namespace ShieldRailPassingTests
{
	using EKind = EShieldRailPassingKind;

	constexpr double LineLength = 20000.0;

	FShieldRailNetwork MakeLine()
	{
		FShieldRailNetwork Network;
		ShieldRailTestHelpers::AddStraight(Network, FVector2D(0.0, 0.0), FVector2D(LineLength, 0.0));
		return Network;
	}

	FShieldRailTrackPlan PlanAt(
		const FShieldRailNetwork& Network, const EKind Kind, const FVector2D& Point, const bool bIsFlipped = false,
		const FShieldRailTerrain& Terrain = FShieldRailTerrain())
	{
		FShieldRailPassingRequest Request;
		Request.Kind = Kind;
		Request.Point = Point;
		Request.bIsFlipped = bIsFlipped;
		return ShieldRailPassing::Plan(Network, Request, Terrain);
	}

	/** @return The line with a built passing track in its middle. */
	FShieldRailNetwork MakeLineWith(const EKind Kind, const bool bIsFlipped)
	{
		FShieldRailTrackPlan Plan = PlanAt(MakeLine(), Kind, FVector2D(LineLength * 0.5, 100.0), bIsFlipped);
		Plan.Network.SetTrackBuilt(Plan.TrackId, true);
		return Plan.Network;
	}

	/** @brief Two cars that drive with the rules of the traffic, without a world. */
	struct FDrive
	{
		const FShieldRailNetwork& Network;
		FShieldRailMover Cars[2];
		FVector2D Goals[2];
		int32 Waiter = INDEX_NONE;
		FVector Place = FVector::ZeroVector;
		double SmallestGap = 1.0e9;
		bool bHasWaited = false;

		void Send(const int32 Index, const FVector2D& To)
		{
			FShieldRailMover& Car = Cars[Index];
			Car.bIsDriving = ShieldRailTravel::FindRoute(
				Network, ShieldRailTravel::FindNearestSpot(Network, FVector2D(Car.Location)),
				ShieldRailTravel::FindNearestSpot(Network, To), Car.Way);
			Car.Distance = 0.0;
		}

		void Put(const int32 Index, const FVector2D& From, const FVector2D& To)
		{
			Cars[Index].Location = FVector(From, 0.0);
			Goals[Index] = To;
			Send(Index, To);
			Cars[Index].bIsDriving &= not From.Equals(To, 1.0);
		}

		void Think()
		{
			if (Waiter == INDEX_NONE)
			{
				FShieldRailWaitingPlace Places[2];
				const bool bWillMeet = ShieldRailMeetings::GetWillMeet(Cars[0], Cars[1]);
				for (int32 Index = 0; Index < 2 && bWillMeet && Waiter == INDEX_NONE; ++Index)
				{
					const FShieldRailMover& Passer = Cars[1 - Index];
					if (Passer.bIsDriving &&
						ShieldRailMeetings::FindWaitingPlace(Network, Cars[Index], Passer, {}, Places[Index]))
					{
						Waiter = Index;
						Place = Places[Index].Location;
						Cars[Index].Way = Places[Index].Way;
						Cars[Index].Distance = 0.0;
						Cars[Index].bIsDriving = true;
						bHasWaited = true;
					}
				}
				return;
			}
			if (Cars[Waiter].bIsDriving)
			{
				return;
			}
			FDrive Trial = *this;
			Trial.Send(Waiter, Goals[Waiter]);
			if (ShieldRailMeetings::GetCanGoOn(Trial.Cars[Waiter], Cars[1 - Waiter]))
			{
				Send(Waiter, Goals[Waiter]);
				Waiter = INDEX_NONE;
			}
		}

		bool Run()
		{
			constexpr double Step = 0.1;
			constexpr int32 StepCount = 2000;
			for (int32 StepIndex = 0; StepIndex < StepCount; ++StepIndex)
			{
				if (StepIndex % 10 == 0)
				{
					Think();
				}
				for (int32 Index = 0; Index < 2; ++Index)
				{
					FShieldRailMover& Car = Cars[Index];
					const bool bIsHeld = Waiter == 1 - Index && ShieldRailMeetings::GetMustLetIn(Car, Cars[Waiter]);
					if (not Car.bIsDriving || bIsHeld)
					{
						continue;
					}
					Car.Distance = FMath::Min(Car.Distance + Car.Speed * Step, Car.Way.GetLength());
					Car.Location = Car.Way.GetLocation(Car.Distance);
					Car.bIsDriving = Car.GetLeft() > 1.0;
				}
				SmallestGap = FMath::Min(SmallestGap, FVector::Dist2D(Cars[0].Location, Cars[1].Location));
			}
			return FVector2D::Distance(FVector2D(Cars[0].Location), Goals[0]) < 50.0 &&
				FVector2D::Distance(FVector2D(Cars[1].Location), Goals[1]) < 50.0;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailPassingPlanTest, "RTS.ShieldRail.Passing.Plan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailPassingPlanTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailPassingTests;
	const FShieldRailNetwork Line = MakeLine();
	for (const EKind Kind : {EKind::Bay, EKind::Siding})
	{
		const FString Name = Kind == EKind::Bay ? TEXT("bay") : TEXT("siding");
		const FShieldRailTrackPlan Plan = PlanAt(Line, Kind, FVector2D(LineLength * 0.5, 100.0));
		if (not TestTrue(FString::Printf(TEXT("The %s fits, refusal %d"), *Name, static_cast<int32>(Plan.Refusal)),
		                 Plan.GetIsAllowed()))
		{
			continue;
		}
		const double Length = Plan.Curve.GetLength();
		TestTrue(FString::Printf(TEXT("The price of the %s is about right, %.0f"), *Name, Length),
		         FMath::Abs(Length / ShieldRailPassing::GetTrackLength(Kind) - 1.0) < 0.05);
		TestTrue(TEXT("It is smooth"), ShieldRailTestHelpers::GetIsSmooth(Plan.Curve));
		TestTrue(TEXT("Its bends are wide enough"),
		         Plan.Curve.GetSmallestRadius() >= ShieldRailKit::SmallestRadius * 0.995);
		TestFalse(TEXT("Its switches fit"), ShieldRailTestHelpers::GetHasBadJunction(Plan.Network));
		TestTrue(TEXT("It lies on the side of the mouse"), Plan.Curve.GetPoint(Length * 0.5).Y > 300.0);
		TestEqual(TEXT("Ends on the line"), Plan.EndJoin.GetIsJoined(), Kind == EKind::Bay);
		TestTrue(TEXT("It has frogs"),
		         ShieldRailTestHelpers::CountFrogs(ShieldRailLayout::MakeLayout(Plan.Network)) > 0);
		const FShieldRailNetwork Built = MakeLineWith(Kind, false);
		TestFalse(TEXT("Nobody parks on it"), ShieldRailTravel::GetParkingSpots(Built, 900.0).ContainsByPredicate(
			[&Built](const FShieldRailSpot& Spot) { return ShieldRailTravel::GetLocation(Built, Spot).Y > 100.0; }));

		FShieldRailTerrain Blocked;
		Blocked.BlockedAreas.Add(FShieldRailObstacle::MakeBox(
			FVector2D(LineLength * 0.5, 2000.0), 0.0, FVector2D(LineLength, 1500.0)));
		const FShieldRailTrackPlan Other = PlanAt(Line, Kind, FVector2D(LineLength * 0.5, 100.0), false, Blocked);
		TestTrue(TEXT("It goes to the free side"),
		         Other.GetIsAllowed() && Other.Curve.GetPoint(Length * 0.5).Y < -300.0);
	}
	FShieldRailNetwork Short;
	ShieldRailTestHelpers::AddStraight(Short, FVector2D(0.0, 0.0), FVector2D(3600.0, 0.0));
	TestTrue(TEXT("A bay needs a longer line"),
	         PlanAt(Short, EKind::Bay, FVector2D(1800.0, 0.0)).Refusal == EShieldRailRefusal::NoStraightTrack);
	TestTrue(TEXT("A siding fits there"), PlanAt(Short, EKind::Siding, FVector2D(1800.0, 0.0)).GetIsAllowed());
	TestTrue(TEXT("Far from track there is nothing"),
	         PlanAt(Line, EKind::Bay, FVector2D(0.0, 9000.0)).Refusal == EShieldRailRefusal::NotConnected);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailPassingTurnBackTest, "RTS.ShieldRail.Passing.OutOfSiding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailPassingTurnBackTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailPassingTests;
	const FShieldRailNetwork Network = MakeLineWith(EKind::Siding, false);
	const FShieldRailSpot Siding = ShieldRailTravel::FindNearestSpot(Network, FVector2D(LineLength * 0.5 + 400.0, 650.0));
	FShieldRailWay Direct;
	FShieldRailWay Back;
	const bool bHasDirect = ShieldRailTravel::FindRoute(
		Network, Siding, ShieldRailTravel::FindNearestSpot(Network, FVector2D(1000.0, 0.0)), Direct);
	const bool bHasBack = ShieldRailTravel::FindRoute(
		Network, Siding, ShieldRailTravel::FindNearestSpot(Network, FVector2D(LineLength - 1000.0, 0.0)), Back);
	if (not TestTrue(TEXT("Both ends can be reached"), bHasDirect && bHasBack))
	{
		return false;
	}
	TestEqual(TEXT("Straight out on its open side"), Direct.Turns.Num(), 0);
	if (not TestEqual(TEXT("Once back for the other side"), Back.Turns.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("It stops there"), Back.GetNextStop(0.0), Back.Turns[0]);
	for (double Distance = 0.0; Distance < Back.GetLength(); Distance += 50.0)
	{
		const TPair<FVector, FVector> Wheels = Back.GetWheels(Distance, 270.0);
		TestTrue(TEXT("The wheels stay apart"), FVector::Dist2D(Wheels.Key, Wheels.Value) > 200.0);
	}
	FShieldRailWay Along;
	(void)ShieldRailTravel::FindRoute(
		Network, ShieldRailTravel::FindNearestSpot(Network, FVector2D(1000.0, 0.0)),
		ShieldRailTravel::FindNearestSpot(Network, FVector2D(LineLength - 1000.0, 0.0)), Along);
	TestEqual(TEXT("Nobody drives back without need"), Along.Turns.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailPassingMeetTest, "RTS.ShieldRail.Passing.CarsPass",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailPassingMeetTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailPassingTests;
	const FVector2D Left(1500.0, 0.0);
	const FVector2D Right(LineLength - 1500.0, 0.0);
	constexpr double CarWidth = 532.0;
	const auto Check = [this](const FString& Name, FDrive& Drive)
	{
		const bool bHaveArrived = Drive.Run();
		TestTrue(Name + TEXT(": one waits"), Drive.bHasWaited);
		TestTrue(Name + TEXT(": both arrive"), bHaveArrived);
		TestTrue(FString::Printf(TEXT("%s: they never touch, %.0f"), *Name, Drive.SmallestGap), Drive.SmallestGap > CarWidth);
	};
	for (const EKind Kind : {EKind::Bay, EKind::Siding})
	{
		for (const bool bIsFlipped : {false, true})
		{
			const FShieldRailNetwork Network = MakeLineWith(Kind, bIsFlipped);
			const FString Name = FString::Printf(TEXT("%s%s"), Kind == EKind::Bay ? TEXT("Bay") : TEXT("Siding"),
			                                     bIsFlipped ? TEXT(" flipped") : TEXT(""));
			FDrive HeadOn{Network};
			HeadOn.Put(0, Left, Right);
			HeadOn.Put(1, Right, Left);
			Check(Name + TEXT(" head-on"), HeadOn);
			FDrive OffCentre{Network};
			OffCentre.Put(0, Left, Right);
			OffCentre.Put(1, FVector2D(LineLength * 0.5 + 4500.0, 0.0), Left);
			Check(Name + TEXT(" off centre"), OffCentre);
			// It makes way and comes back.
			const FVector2D Post(LineLength * 0.5 + (bIsFlipped ? 3500.0 : -3500.0), 0.0);
			FDrive Parked{Network};
			Parked.Put(0, bIsFlipped ? Right : Left, bIsFlipped ? Left : Right);
			Parked.Put(1, Post, Post);
			Check(Name + TEXT(" parked"), Parked);
		}
	}
	const FShieldRailNetwork Line = MakeLine();
	FDrive Follow{Line};
	Follow.Put(0, Left, FVector2D(15000.0, 0.0));
	Follow.Put(1, FVector2D(4000.0, 0.0), Right);
	TestFalse(TEXT("Cars that follow each other do not wait"), ShieldRailMeetings::GetWillMeet(Follow.Cars[0], Follow.Cars[1]));
	FDrive NoPlace{Line};
	NoPlace.Put(0, Left, Right);
	NoPlace.Put(1, Right, Left);
	FShieldRailWaitingPlace Place;
	TestTrue(TEXT("Without a second track they meet"), ShieldRailMeetings::GetWillMeet(NoPlace.Cars[0], NoPlace.Cars[1]));
	TestFalse(TEXT("And there is nowhere to wait"),
	          ShieldRailMeetings::FindWaitingPlace(Line, NoPlace.Cars[0], NoPlace.Cars[1], {}, Place));
	return true;
}

#endif
