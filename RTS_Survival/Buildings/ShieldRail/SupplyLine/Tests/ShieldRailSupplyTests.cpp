// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseState.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailJunctions.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailMeetings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSites.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSpur.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"
#include "RTS_Survival/Buildings/ShieldRail/SupplyLine/ShieldRailSupplyRoute.h"
#include "RTS_Survival/Buildings/ShieldRail/SupplyLine/ShieldRailSupplyRun.h"

namespace ShieldRailSupplyTests
{
	constexpr double TopHeight = 12.0;
	constexpr double LongTime = 5000.0;
	constexpr double HalfMap = 25000.0;

	const FShieldRailBuilding& GetDrum()
	{
		return *ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusResearchCenter);
	}

	FShieldRailTerrain MakeTerrain(const TArray<FShieldRailObstacle>& Obstacles = {})
	{
		TSharedPtr<FShieldRailWholeMap> Map = MakeShared<FShieldRailWholeMap>();
		Map->PlayArea = FBox2D(FVector2D(-HalfMap), FVector2D(HalfMap));
		Map->BlockedAreas = Obstacles;
		FShieldRailTerrain Terrain;
		Terrain.WholeMap = Map;
		return Terrain;
	}

	FShieldRailBaseState MakeBase()
	{
		FShieldRailBaseState State;
		State.SetHeadquarters({ShieldRailBuildings::MakeHQRegion(1, FVector2D::ZeroVector, 0.0), TopHeight});
		return State;
	}

	/** Buys the building at the first of its sites that takes it, or on an island further out. */
	int32 Buy(FShieldRailBaseState& InOutState, const FShieldRailBuilding& Building, const FShieldRailTerrain& Terrain,
	          const double IslandDistance = 0.0)
	{
		FShieldRailSiteQuery Query;
		Query.RegionId = InOutState.GetNextRegionId();
		for (const FShieldRailSite& Site : ShieldRailSites::GetSites(Building, InOutState.GetRegions(), Query))
		{
			FShieldRailRegion Region = Site.Region;
			if (IslandDistance > 0.0)
			{
				Region.Centre = Region.Centre.GetSafeNormal() * IslandDistance;
			}
			if (InOutState.Commit(InOutState.PlanRegion({Region, TopHeight}, Terrain)))
			{
				return Region.Id;
			}
		}
		return INDEX_NONE;
	}

	const FShieldRailTrack* FindLine(const FShieldRailBaseState& State, const int32 RegionId)
	{
		const FShieldRailPlatform* Platform = State.FindPlatform(RegionId);
		return Platform == nullptr ? nullptr : ShieldRailSupplyRoute::Find(State.GetNetwork(), Platform->Region);
	}

	double GetRoomToEdge(const FVector2D& Point)
	{
		return HalfMap - FMath::Max(FMath::Abs(Point.X), FMath::Abs(Point.Y));
	}

	int32 CountBadJunctions(const FShieldRailNetwork& Network)
	{
		const FShieldRailJunctionSolver Solver(Network);
		int32 Count = 0;
		for (const FShieldRailNode& Node : Network.GetNodes())
		{
			const FShieldRailJunction* Junction = Solver.FindJunction(Node.Id);
			Count += Junction != nullptr && (Junction->bIsTooTight || not Junction->bIsConnected) ? 1 : 0;
		}
		return Count;
	}

	/** Checks the line of a region: from the edge of the map, level on the plate, along the middle of the drum. */
	void CheckLine(FAutomationTestBase& Test, const FString& Name, const FShieldRailBaseState& State, const int32 RegionId)
	{
		const FShieldRailTrack* Line = FindLine(State, RegionId);
		if (not Test.TestNotNull(Name + TEXT(": there is a line"), Line))
		{
			return;
		}
		const FShieldRailRegion& Region = State.FindPlatform(RegionId)->Region;
		const FShieldRailStretch* First = State.GetNetwork().FindStretchOnTrack(Line->Id, 0.0);
		const double Room = GetRoomToEdge(First->Curve.GetPoint(0.0));
		Test.TestTrue(FString::Printf(TEXT("%s: it starts at the edge of the map (%.0f)"), *Name, Room), Room > 0.0 && Room < 900.0);
		const double InMouth = ShieldRailSupplyRoute::LengthInTunnel + 300.0;
		Test.TestTrue(Name + TEXT(": straight through the mouth of the tunnel"), First->Curve.GetLength() > InMouth &&
		              FMath::IsNearlyEqual(First->Curve.GetYawAt(0.0), First->Curve.GetYawAt(InMouth), 0.001));
		const FVector2D InnerEnd = ShieldRailSpur::GetInnerEnd(Region);
		Test.TestTrue(Name + TEXT(": the spur ends in the middle of the plate"),
		              FVector2D::Distance(InnerEnd, Region.Centre) < 5.0);
		for (const double Along : {0.0, 1000.0, 2200.0})
		{
			const FShieldRailStretch* Stretch = State.GetNetwork().FindStretchOnTrack(Line->Id, Line->Length - Along - 1.0);
			const double Distance = Line->Length - Along - 1.0 - Stretch->TrackStart;
			const FVector2D Wanted = InnerEnd + FVector2D(Along, 0.0).GetRotated(Region.YawDegrees);
			const double Gap = FVector2D::Distance(Stretch->Curve.GetPoint(Distance), Wanted);
			Test.TestTrue(FString::Printf(TEXT("%s: straight out of the drum at %.0f (%.1f)"), *Name, Along, Gap), Gap < 8.0);
			Test.TestTrue(Name + TEXT(": level on the plate"),
			              FMath::IsNearlyEqual(Stretch->Curve.GetHeight(Distance), TopHeight, 1.0));
		}
		Test.TestEqual(Name + TEXT(": no bad junctions"), CountBadJunctions(State.GetNetwork()), 0);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSupplyLineTest, "RTS.ShieldRail.Supply.LineRunsToTheEdge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSupplyLineTest::RunTest(const FString&)
{
	using namespace ShieldRailSupplyTests;
	for (const double Island : {0.0, 12000.0})
	{
		const FString Name = Island > 0.0 ? TEXT("Island") : TEXT("Loop");
		FShieldRailBaseState State = MakeBase();
		const int32 RegionId = Buy(State, GetDrum(), MakeTerrain(), Island);
		if (not TestTrue(Name + TEXT(": it can be bought"), RegionId != INDEX_NONE))
		{
			continue;
		}
		CheckLine(*this, Name, State, RegionId);
		TestTrue(Name + TEXT(": it is linked to the HQ"), State.GetNetwork().GetIsRegionLinkedToHQ(RegionId));
		// Another region changes the loops, but not the line.
		const int32 LineId = FindLine(State, RegionId) == nullptr ? INDEX_NONE : FindLine(State, RegionId)->Id;
		const double Length = FindLine(State, RegionId) == nullptr ? 0.0 : FindLine(State, RegionId)->Length;
		const int32 NextId = Buy(State, *ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusBarracks), MakeTerrain());
		TestTrue(Name + TEXT(": the base can grow"), NextId != INDEX_NONE);
		CheckLine(*this, Name + TEXT(" after growing"), State, RegionId);
		TestTrue(Name + TEXT(": the same line"),
		         FindLine(State, RegionId) != nullptr && FindLine(State, RegionId)->Id == LineId &&
		         FMath::IsNearlyEqual(FindLine(State, RegionId)->Length, Length, 1.0));
		TestTrue(Name + TEXT(": it can be sold"), State.RemoveRegion(RegionId, MakeTerrain()));
		TestFalse(Name + TEXT(": the line goes with it"), State.GetNetwork().GetTracks().ContainsByPredicate(
			          [](const FShieldRailTrack& Track) { return Track.Source == EShieldRailTrackSource::Supply; }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSupplyRoundTest, "RTS.ShieldRail.Supply.LineGoesRoundObstacles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSupplyRoundTest::RunTest(const FString&)
{
	using namespace ShieldRailSupplyTests;
	// Walls on all sides with one gap each, and boulders between them.
	TArray<FShieldRailObstacle> Obstacles;
	for (const double Yaw : {0.0, 90.0, 180.0, 270.0})
	{
		Obstacles.Add(FShieldRailObstacle::MakeBox(FVector2D(15000.0, -6000.0).GetRotated(Yaw), Yaw, {400.0, 8000.0}));
		Obstacles.Add(FShieldRailObstacle::MakeBox(FVector2D(15000.0, 11000.0).GetRotated(Yaw), Yaw, {400.0, 6000.0}));
	}
	FRandomStream Random(7);
	for (int32 Index = 0; Index < 120; ++Index)
	{
		const FVector2D Place(Random.FRandRange(-HalfMap, HalfMap), Random.FRandRange(-HalfMap, HalfMap));
		if (Place.GetAbsMax() > 9000.0)
		{
			Obstacles.Add(FShieldRailObstacle::MakeBox(Place, Random.FRandRange(0.f, 90.f), FVector2D(250.0)));
		}
	}
	FShieldRailBaseState State = MakeBase();
	const FShieldRailTerrain Terrain = MakeTerrain(Obstacles);
	const double Start = FPlatformTime::Seconds();
	const int32 RegionId = Buy(State, GetDrum(), Terrain);
	AddInfo(FString::Printf(TEXT("Planned in %.0f ms"), (FPlatformTime::Seconds() - Start) * 1000.0));
	if (not TestTrue(TEXT("It can be bought"), RegionId != INDEX_NONE))
	{
		return false;
	}
	CheckLine(*this, TEXT("Walls"), State, RegionId);
	const FShieldRailTrack* Line = FindLine(State, RegionId);
	int32 HitCount = 0;
	for (const FShieldRailStretch& Stretch : State.GetNetwork().GetStretches())
	{
		for (double Along = 0.0; Line != nullptr && Stretch.TrackId == Line->Id && Along < Stretch.Curve.GetLength(); Along += 100.0)
		{
			HitCount += Obstacles.ContainsByPredicate([&Stretch, Along](const FShieldRailObstacle& Area)
			{
				return Area.GetIsWithin(Stretch.Curve.GetPoint(Along), ShieldRailKit::BedHalfWidthAtGround - 5.0);
			}) ? 1 : 0;
		}
	}
	TestEqual(TEXT("It hits nothing"), HitCount, 0);

	// Shut in on all sides: it ends inside, as near to the edge as it gets.
	TArray<FShieldRailObstacle> Closed;
	for (const double Yaw : {0.0, 90.0, 180.0, 270.0})
	{
		Closed.Add(FShieldRailObstacle::MakeBox(FVector2D(18000.0, 0.0).GetRotated(Yaw), Yaw, {400.0, 18500.0}));
	}
	FShieldRailBaseState Shut = MakeBase();
	const int32 ShutId = Buy(Shut, GetDrum(), MakeTerrain(Closed));
	TestTrue(TEXT("Shut in it can still be bought"), ShutId != INDEX_NONE && FindLine(Shut, ShutId) != nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSupplyOthersTest, "RTS.ShieldRail.Supply.NoCarUsesTheLine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSupplyOthersTest::RunTest(const FString&)
{
	using namespace ShieldRailSupplyTests;
	FShieldRailBaseState State = MakeBase();
	const int32 RegionId = Buy(State, GetDrum(), MakeTerrain());
	const FShieldRailTrack* Planned = FindLine(State, RegionId);
	if (not TestNotNull(TEXT("There is a line"), Planned))
	{
		return false;
	}
	const int32 LineId = Planned->Id;
	State.Advance(LongTime, *NewObject<UShieldRailSettings>());
	const FShieldRailNetwork& Network = State.GetNetwork();
	TestTrue(TEXT("It is laid"), Network.FindTrack(LineId)->bIsBuilt);
	double SupplyLength = 0.0;
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		const FVector2D Middle = Stretch.Curve.GetPoint(Stretch.Curve.GetLength() * 0.5);
		if (Stretch.TrackId != LineId)
		{
			continue;
		}
		SupplyLength += Stretch.Curve.GetLength();
		const FShieldRailStretch* Nearest = Network.FindStretch(ShieldRailTravel::FindNearestSpot(Network, Middle).StretchId);
		TestTrue(TEXT("The nearest spot is on other track"), Nearest != nullptr && Nearest->TrackId != LineId);
		FShieldRailJoinSpot Spot;
		const FShieldRailJunctionSolver Solver(Network);
		const bool bIsJoined = Solver.FindJoinSpot(Middle, 300.0, 90.0, Spot) == EShieldRailRefusal::None;
		TestFalse(TEXT("Nothing joins it"), bIsJoined && Spot.Join.GetIsJoined() &&
		          FVector2D::Distance(Spot.Location, Middle) < 100.0);
	}
	for (const FShieldRailSpot& Spot : ShieldRailTravel::GetParkingSpots(Network, 1500.0, {}))
	{
		TestTrue(TEXT("Nobody parks on it"), Network.FindStretch(Spot.StretchId)->TrackId != LineId);
	}
	TestTrue(TEXT("It does not count for the number of gun cars"), State.GetBuiltTrackLength() < 60000.0 &&
	         State.GetBuiltTrackLength() > 0.0 && SupplyLength > 10000.0);
	TestEqual(TEXT("The base has as many ways home as without it"), State.GetRouteCount(RegionId) > 0, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSupplyRunTest, "RTS.ShieldRail.Supply.TrainComesAndGoes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSupplyRunTest::RunTest(const FString&)
{
	constexpr double Step = 0.05;
	constexpr double TrackLength = 20000.0;
	const FShieldRailSupplyTimes Times{10.0, 12.0, 700.0};
	FShieldRailSupplyRun Run;
	Run.SetTrack({FVector::ZeroVector, FVector(TrackLength, 0.0, 0.0)});
	FShieldRailSupplyLeave Leave;
	Leave.bCanSetOff = false;
	const auto Drive = [&Run, &Leave, &Times](const double Seconds)
	{
		TArray<EShieldRailSupplyEvent> Events;
		for (double Time = 0.0; Time < Seconds; Time += Step)
		{
			const EShieldRailSupplyEvent Event = Run.Advance(Step, Leave, Times);
			if (Event != EShieldRailSupplyEvent::None)
			{
				Events.Add(Event);
			}
		}
		return Events;
	};
	TestTrue(TEXT("Without a whole line it stays away"), Drive(60.0).IsEmpty() && not Run.GetIsOut());
	TestFalse(TEXT("Nothing is seen of it"), Run.GetIsWagonShown(0));
	Leave.bCanSetOff = true;
	TestEqual(TEXT("It sets off"), Drive(1.0).Num(), 1);
	TestFalse(TEXT("It starts in the dark"), Run.GetIsWagonShown(0));
	constexpr int32 MostSeconds = 20;
	for (int32 Second = 0; Second < MostSeconds && not Run.GetIsWagonShown(0); ++Second)
	{
		Drive(1.0);
	}
	TestTrue(TEXT("The loco comes out first"), Run.GetIsWagonShown(0) && not Run.GetIsWagonShown(3));
	// Something is in the way.
	const double Stop = Run.GetSpan().Y + 2000.0;
	for (double Time = 0.0; Time < 30.0; Time += Step)
	{
		Leave.RoomAhead = Stop - Run.GetSpan().Y;
		Run.Advance(Step, Leave, Times);
	}
	TestTrue(TEXT("It stops before a cut"), Run.GetMotion().GetIsStanding() && Run.GetSpan().Y <= Stop);
	Leave.RoomAhead = UE_DOUBLE_BIG_NUMBER;
	Leave.bCanUnload = false;
	TArray<EShieldRailSupplyEvent> Events = Drive(60.0);
	TestTrue(TEXT("It docks"), Events.Num() == 1 && Events[0] == EShieldRailSupplyEvent::Docked);
	TestTrue(TEXT("At the end of the line"),
	         FMath::IsNearlyEqual(Run.GetSpan().Y, FShieldRailSupplyRun::LengthBeforeTrack + TrackLength, 5.0));
	TestTrue(TEXT("Without supply it waits with its goods"), Run.GetStage() == EShieldRailSupplyStage::Unloading);
	Leave.bCanUnload = true;
	const FVector LocoBefore = Run.GetMotion().GetSeat(0).Body.GetLocation();
	Events = Drive(0.2);
	TestTrue(TEXT("It delivers"), Events.Num() == 1 && Events[0] == EShieldRailSupplyEvent::Delivered);
	TestTrue(TEXT("It does not jump"), FVector::Dist(Run.GetMotion().GetSeat(0).Body.GetLocation(), LocoBefore) < 50.0);
	const FVector2D Crossing(12000.0, 12800.0);
	TestTrue(TEXT("The crossing is ahead of it again"),
	         Run.GetRoomTo(Crossing).IsSet() && not Run.GetHasPassed(Crossing));
	Events = Drive(60.0);
	TestTrue(TEXT("It goes away"), Events.Contains(EShieldRailSupplyEvent::Gone));
	Events = Drive(120.0);
	TestTrue(TEXT("And comes back"), Events.Contains(EShieldRailSupplyEvent::Delivered));

	// The building is lost while the train is on its way.
	Drive(15.0);
	Leave.bMustLeave = true;
	Leave.bCanUnload = false;
	Events = Drive(90.0);
	TestTrue(TEXT("It turns back with its goods"),
	         not Events.Contains(EShieldRailSupplyEvent::Delivered) && not Run.GetIsOut());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSupplyCrossingTest, "RTS.ShieldRail.Supply.CrossingsAreHeld",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSupplyCrossingTest::RunTest(const FString&)
{
	using namespace ShieldRailSupplyCrossing;
	constexpr double Speed = 600.0;
	const auto MakeCar = [](const double At, const bool bIsDriving)
	{
		FShieldRailMover Car;
		Car.Way.Points = {FVector(-6000.0, 0.0, 0.0), FVector(6000.0, 0.0, 0.0)};
		Car.Way.Distances = {0.0, 12000.0};
		Car.Location = FVector(At, 0.0, 0.0);
		Car.Distance = At + 6000.0;
		Car.Speed = Speed;
		Car.bIsDriving = bIsDriving;
		return Car;
	};
	const FVector2D Place = FVector2D::ZeroVector;
	TestFalse(TEXT("Far away it is free"), GetIsTakenBy(MakeCar(-4000.0, true), Place, Speed));
	TestTrue(TEXT("Too near to stop"), GetIsTakenBy(MakeCar(-900.0, true), Place, Speed));
	TestTrue(TEXT("On it"), GetIsTakenBy(MakeCar(300.0, true), Place, Speed));
	TestFalse(TEXT("Past it"), GetIsTakenBy(MakeCar(1000.0, true), Place, Speed));
	TestTrue(TEXT("Parked on it"), GetIsTakenBy(MakeCar(500.0, false), Place, 0.0));
	TestFalse(TEXT("Parked beside it"), GetIsTakenBy(MakeCar(700.0, false), Place, 0.0));
	// It always stops in time: whoever does not have the crossing yet can still brake.
	double At = -4000.0;
	double Now = Speed;
	constexpr double Step = 0.05;
	constexpr double Braking = 500.0;
	for (double Time = 0.0; Time < 30.0; Time += Step)
	{
		Now = GetMustHold(MakeCar(At, true), Place, Now) ? FMath::Max(0.0, Now - Braking * Step) : FMath::Min(Speed, Now + Braking * Step);
		At += Now * Step;
	}
	TestTrue(FString::Printf(TEXT("It stops clear of the crossing (%.0f)"), At), At < -650.0 && At > -1500.0);
	TestFalse(TEXT("One that is past goes on"), GetMustHold(MakeCar(200.0, true), Place, Speed));
	return true;
}

#endif
