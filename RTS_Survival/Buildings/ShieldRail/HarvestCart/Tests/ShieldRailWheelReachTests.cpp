// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailWheelArm.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailWheelReach.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"
#include "RTS_Survival/Buildings/ShieldRail/Tests/ShieldRailTestHelpers.h"

namespace ShieldRailWheelReachTests
{
	// As the traffic of a base spaces its cars.
	constexpr double Spacing = 900.0;

	/** @return The id of a straight track that is planned and not built. */
	int32 AddPlanned(FShieldRailNetwork& InOutNetwork, const FVector2D& From, const FVector2D& To,
	                 const EShieldRailTrackSource Source = EShieldRailTrackSource::HandLaid)
	{
		FShieldRailNewTrack NewTrack;
		NewTrack.Source = Source;
		int32 TrackId = INDEX_NONE;
		InOutNetwork.AddTrack(FShieldRailCurve::MakeStraight(From, To), NewTrack, TrackId);
		return TrackId;
	}

	/** @return The places that the preview shows. */
	TArray<FTransform> GetShown(const FShieldRailNetwork& Network, const int32 NewTrackId, const FVector2D& Near)
	{
		const FShieldRailNetwork Finished = ShieldRailWheelReach::MakeFinished(Network);
		return ShieldRailWheelReach::PickPlaces(
			Finished, ShieldRailTravel::GetParkingSpots(Finished, Spacing), NewTrackId, Near);
	}

	bool GetIsMarked(const TArray<FTransform>& Places, const FVector2D& Point, const double Edge = 0.0)
	{
		return Places.ContainsByPredicate([&Point, Edge](const FTransform& Place)
		{
			return ShieldRailWheelReach::GetDistance(Place, Point) < Edge;
		});
	}

	/** @return Whether a cart would find ore there. */
	bool GetWouldDig(const TArray<FTransform>& Places, const FVector2D& Point)
	{
		return ShieldRailWheelRules::FindBestPlace(
			Places, {{FVector(Point, 0.0), 100}}, 1, FVector::ZeroVector) != INDEX_NONE;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailWheelReachShapeTest, "RTS.ShieldRail.HarvestCart.ReachShape",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailWheelReachShapeTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailWheelReachTests;
	// The border is this wide on the ground; within it either answer is right.
	constexpr double Border = 25.0;
	FShieldRailNetwork Network;
	const int32 TrackId = AddPlanned(Network, FVector2D(1000.0, 500.0), FVector2D(5000.0, 3500.0));
	const TArray<FTransform> Places = GetShown(Network, TrackId, FVector2D::ZeroVector);
	TestTrue(TEXT("Planned track has places"), Places.Num() >= 4);
	int32 InsideCount = 0;
	int32 WrongCount = 0;
	for (double X = -500.0; X < 6500.0; X += 40.0)
	{
		for (double Y = -1000.0; Y < 5000.0; Y += 40.0)
		{
			const FVector2D Point(X, Y);
			const bool bWouldDig = GetWouldDig(Places, Point);
			InsideCount += bWouldDig ? 1 : 0;
			const bool bIsWrong = bWouldDig ? not GetIsMarked(Places, Point, Border) : GetIsMarked(Places, Point, -Border);
			WrongCount += bIsWrong ? 1 : 0;
		}
	}
	TestTrue(TEXT("There is ground in reach"), InsideCount > 1000);
	TestEqual(TEXT("What is marked is where a cart digs, and nothing else"), WrongCount, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailWheelReachPlacesTest, "RTS.ShieldRail.HarvestCart.ReachPlaces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailWheelReachPlacesTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailWheelReachTests;
	const FVector2D Origin = FVector2D::ZeroVector;
	{
		FShieldRailNetwork Network;
		const int32 TrackId = AddPlanned(Network, Origin, FVector2D(6000.0, 0.0));
		TestEqual(TEXT("A cart does not stop on track that is not built"),
		          ShieldRailTravel::GetParkingSpots(Network, Spacing).Num(), 0);
		const TArray<FTransform> Places = GetShown(Network, TrackId, Origin);
		FShieldRailNetwork Built = Network;
		Built.SetTrackBuilt(TrackId, true);
		const TArray<FShieldRailSpot> Spots = ShieldRailTravel::GetParkingSpots(Built, Spacing);
		TestTrue(TEXT("The preview shows the places of the finished track"), Places.Num() > 0 && Places.Num() == Spots.Num());
		for (const FShieldRailSpot& Spot : Spots)
		{
			const FVector Location = ShieldRailTravel::GetLocation(Built, Spot);
			TestTrue(TEXT("Each of them"), Places.ContainsByPredicate([&Location](const FTransform& Place)
			{
				return Place.GetLocation().Equals(Location, 0.1);
			}));
		}
		TestTrue(TEXT("Beside the middle of the track"), GetIsMarked(Places, FVector2D(3000.0, 700.0)));
		TestFalse(TEXT("Not beside its dead end"), GetIsMarked(Places, FVector2D(6000.0, 700.0)));
		TestFalse(TEXT("Not on the track"), GetIsMarked(Places, FVector2D(3000.0, 0.0)));
		TestFalse(TEXT("The network itself stays as it was"), Network.FindTrack(TrackId)->bIsBuilt);
	}
	{
		FShieldRailNetwork Network;
		const int32 TrackId = AddPlanned(Network, Origin, FVector2D(1300.0, 0.0));
		TestTrue(TEXT("Short track is allowed"), TrackId != INDEX_NONE);
		TestEqual(TEXT("But has no room for a cart"), GetShown(Network, TrackId, Origin).Num(), 0);
	}
	{
		FShieldRailNetwork Network;
		const int32 TrackId = AddPlanned(Network, Origin, FVector2D(6000.0, 0.0), EShieldRailTrackSource::Passing);
		TestEqual(TEXT("Passing track stays free"), GetShown(Network, TrackId, Origin).Num(), 0);
	}
	{
		FShieldRailNetwork Network;
		ShieldRailTestHelpers::AddStraight(Network, Origin, FVector2D(40000.0, 0.0));
		const FVector2D Mouse(20000.0, 0.0);
		TArray<FTransform> Places = GetShown(Network, INDEX_NONE, Mouse);
		TestTrue(TEXT("Of long track only the part at the mouse"), Places.Num() > 0 && Places.Num() < 15);
		const int32 TrackId = AddPlanned(Network, FVector2D(0.0, 9000.0), FVector2D(40000.0, 9000.0));
		Places = GetShown(Network, TrackId, Mouse);
		TestEqual(TEXT("Never more than the material takes"), Places.Num(), ShieldRailWheelReach::MostPlaces);
		TestTrue(TEXT("Only the new track shows, so that the player sees what it adds"), Places.ContainsByPredicate([](const FTransform& Place)
		{
			return Place.GetLocation().Y < 8000.0;
		}) == false);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailWheelReachOreTest, "RTS.ShieldRail.HarvestCart.ReachOre",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailWheelReachOreTest::RunTest(const FString& Parameters)
{
	const TArray<FTransform> Places = {FTransform(FVector(0.0, 0.0, 0.0)), FTransform(FVector(5000.0, 0.0, 0.0))};
	TArray<FShieldRailOre> Ore = {
		{FVector(5000.0, 750.0, 0.0), 100}, {FVector(0.0, -750.0, 0.0), 100}, {FVector(2500.0, 700.0, 0.0), 100},
		{FVector(0.0, 700.0, 0.0), 0}, {FVector(0.0, 700.0, 900.0), 100}
	};
	const TArray<FVector> Found = ShieldRailWheelReach::FindOre(Places, Ore, FVector2D::ZeroVector);
	TestEqual(TEXT("Only what a cart can dig: near, not empty and on its level"), Found.Num(), 2);
	TestTrue(TEXT("The nearest first"), Found.Num() == 2 && Found[0].Equals(Ore[1].Location) && Found[1].Equals(Ore[0].Location));
	for (int32 Index = 0; Index < 40; ++Index)
	{
		Ore.Add({FVector(Index * 5.0, 700.0, 0.0), 100});
	}
	TestEqual(TEXT("Never more than the material takes"),
	          ShieldRailWheelReach::FindOre(Places, Ore, FVector2D::ZeroVector).Num(), ShieldRailWheelReach::MostOre);
	return true;
}

#endif
