// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"
#include "ShieldRailTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTravelTest, "RTS.ShieldRail.Travel.Routes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTravelTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailTestHelpers;
	FShieldRailBaseResult Base = ShieldRailBaseBuilder::UpdateBase(
		MakeRegionsWithIsland(), FShieldRailTerrain(), FShieldRailNetwork());
	FShieldRailNetwork& Network = Base.Network;
	TestFalse(TEXT("There is no way over planned track"),
	          ShieldRailTravel::FindNearestSpot(Network, FVector2D::ZeroVector).GetIsValid());
	TArray<int32> TrackIds;
	for (const FShieldRailTrack& Track : Network.GetTracks())
	{
		TrackIds.Add(Track.Id);
	}
	for (const int32 TrackId : TrackIds)
	{
		Network.SetTrackBuilt(TrackId, true);
	}
	const FShieldRailSpot Home = ShieldRailTravel::FindNearestSpot(Network, FVector2D(-3000.0, 0.0));
	const FShieldRailSpot Island = ShieldRailTravel::FindNearestSpot(Network, FVector2D(9500.0, 500.0));
	FShieldRailWay Route;
	if (not TestTrue(TEXT("There is a way to the island"), ShieldRailTravel::FindRoute(Network, Home, Island, Route)))
	{
		return false;
	}
	TestTrue(TEXT("It starts at the car"), Route.Points[0].Equals(ShieldRailTravel::GetLocation(Network, Home), 1.0));
	TestTrue(TEXT("It ends at the goal"), Route.Points.Last().Equals(ShieldRailTravel::GetLocation(Network, Island), 1.0));
	double SharpestTurn = 0.0;
	double LargestGap = 0.0;
	for (int32 Index = 1; Index + 1 < Route.Points.Num(); ++Index)
	{
		const FVector2D Before(Route.Points[Index] - Route.Points[Index - 1]);
		const FVector2D After(Route.Points[Index + 1] - Route.Points[Index]);
		const double Turn = FMath::Abs(ShieldRailMath::WrapAngle(FMath::Atan2(After.Y, After.X) - FMath::Atan2(Before.Y, Before.X)));
		SharpestTurn = FMath::Max(SharpestTurn, FMath::RadiansToDegrees(Turn));
		double Gap = UE_DOUBLE_BIG_NUMBER;
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			Gap = FMath::Min(Gap, Stretch.Curve.GetGapTo(FVector2D(Route.Points[Index])));
		}
		LargestGap = FMath::Max(LargestGap, Gap);
	}
	TestTrue(FString::Printf(TEXT("The car never jerks, %.1f degrees"), SharpestTurn), SharpestTurn < 35.0);
	TestTrue(FString::Printf(TEXT("It stays near the track, %.0f"), LargestGap), LargestGap < 400.0);

	const FShieldRailTrack* Link = Network.GetTracks().FindByPredicate([](const FShieldRailTrack& Track)
	{
		return Track.Source == EShieldRailTrackSource::Link;
	});
	const int32 LinkId = Link->Id;
	Network.SetSectionCut(LinkId, Link->GetSectionCount() / 2, true);
	TestFalse(TEXT("A cut link is no way"), ShieldRailTravel::FindRoute(Network, Home, Island, Route));
	Network.SetSectionCut(LinkId, Network.FindTrack(LinkId)->GetSectionCount() / 2, false);
	TestTrue(TEXT("A repaired one is"), ShieldRailTravel::FindRoute(Network, Home, Island, Route));
	TestTrue(TEXT("There is room to park"), ShieldRailTravel::GetParkingSpots(Network, 900.0).Num() >= 6);
	return true;
}

#endif
