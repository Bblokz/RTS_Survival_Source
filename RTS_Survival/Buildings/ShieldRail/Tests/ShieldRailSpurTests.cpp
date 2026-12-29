// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ShieldRail/RailGunMotionComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseState.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailExit.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSites.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSpur.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"
#include "ShieldRailTestHelpers.h"

namespace ShieldRailSpurTests
{
	constexpr double LongTime = 1000.0;
	constexpr double TopHeight = 12.0;
	constexpr double PlaceTolerance = 60.0;

	/** Buys the building at the first of its sites that takes it. */
	int32 Buy(FShieldRailBaseState& InOutState, const FShieldRailBuilding& Building, const bool bOnIsland)
	{
		FShieldRailSiteQuery Query;
		Query.RegionId = InOutState.GetNextRegionId();
		const FShieldRailRegion HQ = InOutState.FindHQ()->Region;
		for (const FShieldRailSite& Site : ShieldRailSites::GetSites(Building, InOutState.GetRegions(), Query))
		{
			FShieldRailRegion Region = Site.Region;
			if (bOnIsland)
			{
				Region.Centre = HQ.Centre + (Region.Centre - HQ.Centre).GetSafeNormal() * 11000.0;
			}
			const FShieldRailPurchase Purchase = InOutState.PlanRegion({Region, TopHeight}, FShieldRailTerrain());
			if (InOutState.Commit(Purchase))
			{
				return Region.Id;
			}
		}
		return INDEX_NONE;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSpurTest, "RTS.ShieldRail.Spur.CarReachesTheGun",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSpurTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailSpurTests;
	const UShieldRailSettings* Settings = NewObject<UShieldRailSettings>();
	int32 GunCount = 0;
	for (const FShieldRailBuilding& Building : ShieldRailBuildings::GetAll())
	{
		if (not Building.GetHasOwnAmmoCar())
		{
			continue;
		}
		++GunCount;
		for (const bool bOnIsland : {false, true})
		{
			const FString What = FString::Printf(TEXT("%s %s"), *Building.GetClassPath(),
			                                     bOnIsland ? TEXT("on an island") : TEXT("beside the loop"));
			FShieldRailBaseState State;
			State.SetHeadquarters({ShieldRailBuildings::MakeHQRegion(1, FVector2D(3000.0, -2000.0), 90.0), TopHeight});
			const int32 RegionId = Buy(State, Building, bOnIsland);
			if (not TestTrue(*(What + TEXT(": there is a place for it")), RegionId != INDEX_NONE))
			{
				continue;
			}
			State.Advance(LongTime, *Settings);
			const FShieldRailNetwork& Network = State.GetNetwork();
			const FShieldRailRegion& Region = State.FindPlatform(RegionId)->Region;
			const FShieldRailTrack* Spur = ShieldRailSpur::Find(Network, Region);
			if (not TestNotNull(*(What + TEXT(": it has a spur")), Spur))
			{
				continue;
			}
			const FVector2D Place = ShieldRailSpur::GetCarPlace(Region);
			const FShieldRailSpot AtGun = ShieldRailTravel::FindNearestSpot(Network, Place, true);
			TestTrue(*(What + TEXT(": a car can stand at the gun")), FVector2D(
				         ShieldRailTravel::GetLocation(Network, AtGun)).Equals(Place, PlaceTolerance));
			FShieldRailWay Way;
			const FShieldRailSpot Start = ShieldRailExit::FindCarSpot(Network);
			TestTrue(*(What + TEXT(": the car drives from the hall to the gun")),
			         ShieldRailTravel::FindRoute(Network, Start, AtGun, Way));
			TestTrue(*(What + TEXT(": and back")), ShieldRailTravel::FindRoute(Network, AtGun, Start, Way));
			const TArray<FShieldRailObstacle> KeptFree = {ShieldRailSpur::GetKeptFree(Region)};
			for (const FShieldRailSpot& Spot : ShieldRailTravel::GetParkingSpots(Network, 900.0, KeptFree))
			{
				TestFalse(*(What + TEXT(": no gun car parks there")),
				          FVector2D(ShieldRailTravel::GetLocation(Network, Spot)).Equals(Place, 500.0));
			}
		}
	}
	TestEqual(TEXT("Four guns need an ammunition car"), GunCount, 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSpurStraightTest, "RTS.ShieldRail.Spur.StraightPastTheGun",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSpurStraightTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailSpurTests;
	FShieldRailBaseState Start;
	Start.SetHeadquarters({ShieldRailBuildings::MakeHQRegion(1, FVector2D::ZeroVector, 90.0), TopHeight});
	const FShieldRailBuilding* Mound = ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusRailB4Mound);
	FShieldRailSiteQuery Query;
	Query.RegionId = Start.GetNextRegionId();
	const TArray<FShieldRailSite> Sites = ShieldRailSites::GetSites(*Mound, Start.GetRegions(), Query);
	if (not TestFalse(TEXT("There are places"), Sites.IsEmpty()))
	{
		return false;
	}
	int32 TriedCount = 0;
	int32 AllowedCount = 0;
	TMap<EShieldRailRefusal, int32> Refusals;
	for (const double Distance : {6500.0, 8000.0, 10000.0})
	{
		for (double Direction = 0.0; Direction < 360.0; Direction += 30.0)
		{
			for (double Turn = 0.0; Turn < 360.0; Turn += 60.0)
			{
				FShieldRailRegion Region = Sites[0].Region;
				Region.Centre = FVector2D(Distance, 0.0).GetRotated(Direction);
				Region.YawDegrees = Direction + Turn;
				const FShieldRailPurchase Purchase = Start.PlanRegion({Region, TopHeight}, FShieldRailTerrain());
				++TriedCount;
				if (not Purchase.GetIsAllowed())
				{
					++Refusals.FindOrAdd(Purchase.Refusal);
					continue;
				}
				++AllowedCount;
				FShieldRailNetwork Built = Purchase.Network;
				for (const FShieldRailTrack& Track : Purchase.Network.GetTracks())
				{
					Built.SetTrackBuilt(Track.Id, true);
				}
				const FVector2D Place = ShieldRailSpur::GetCarPlace(Region);
				const FShieldRailSpot AtGun = ShieldRailTravel::FindNearestSpot(Built, Place, true);
				TestTrue(FString::Printf(TEXT("Track at the gun, %.0f away at %.0f, turned %.0f"), Distance, Direction, Turn),
				         FVector2D(ShieldRailTravel::GetLocation(Built, AtGun)).Equals(Place, PlaceTolerance));
			}
		}
	}
	FString Reasons;
	for (const TPair<EShieldRailRefusal, int32>& Refusal : Refusals)
	{
		Reasons += FString::Printf(TEXT(" %s=%d"),
			*StaticEnum<EShieldRailRefusal>()->GetNameStringByValue(static_cast<int64>(Refusal.Key)), Refusal.Value);
	}
	AddInfo(FString::Printf(TEXT("%d of %d places allowed%s"), AllowedCount, TriedCount, *Reasons));
	TestTrue(TEXT("Many places take the gun"), AllowedCount > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSecondSpurTest, "RTS.ShieldRail.Spur.SecondDeadEnd",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSecondSpurTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailSpurTests;
	const FShieldRailBuilding* Building = ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusRailMagazine);
	if (not TestNotNull(TEXT("A building with a dead end"), Building))
	{
		return true;
	}
	FShieldRailBaseState Start;
	Start.SetHeadquarters({ShieldRailBuildings::MakeHQRegion(1, FVector2D(3000.0, -2000.0), 90.0), TopHeight});
	FShieldRailSiteQuery Query;
	Query.RegionId = Start.GetNextRegionId();
	constexpr double SecondLength = 1120.0;
	int32 SecondCount = 0;
	for (const FShieldRailSite& Site : ShieldRailSites::GetSites(*Building, Start.GetRegions(), Query))
	{
		FShieldRailRegion Region = Site.Region;
		const bool bFitsWithOne = Start.PlanRegion({Region, TopHeight}, FShieldRailTerrain()).GetIsAllowed();
		Region.SecondSpur = {FVector2D(0.0, Region.HalfExtent.Y - SecondLength), 90.0, SecondLength};
		const FShieldRailPurchase Purchase = Start.PlanRegion({Region, TopHeight}, FShieldRailTerrain());
		TestEqual(TEXT("The second dead end refuses nothing"), Purchase.GetIsAllowed(), bFitsWithOne);
		if (not Purchase.GetIsAllowed() || ShieldRailSpur::FindSecond(Purchase.Network, Region) == nullptr)
		{
			continue;
		}
		++SecondCount;
		FShieldRailBaseState Built = Start;
		TestTrue(TEXT("It can be bought"), Built.Commit(Purchase));
		// Cars drive on built track only.
		Built.Advance(LongTime, *NewObject<UShieldRailSettings>());
		const FShieldRailNetwork& Network = Built.GetNetwork();
		TestTrue(TEXT("The first one is there too"), ShieldRailSpur::Find(Network, Region) != nullptr);
		FShieldRailWay Way;
		const FShieldRailSpot Hall = ShieldRailExit::FindCarSpot(Network);
		const FVector2D Inside = ShieldRailSpur::GetSecondInnerEnd(Region) +
			FVector2D(0.0, SecondLength - ShieldRailSpur::CarPlace).GetRotated(Region.YawDegrees);
		const FShieldRailSpot AtEnd = ShieldRailTravel::FindNearestSpot(Network, Inside, true);
		TestTrue(TEXT("A car can stand in it"), FVector2D(
			         ShieldRailTravel::GetLocation(Network, AtEnd)).Equals(Inside, PlaceTolerance));
		TestTrue(TEXT("There is a way in"), ShieldRailTravel::FindRoute(Network, Hall, AtEnd, Way));
		TestTrue(TEXT("There is a way out"), ShieldRailTravel::FindRoute(Network, AtEnd, Hall, Way));
		TestEqual(TEXT("Both are kept free"), ShieldRailSpur::GetAllKeptFree(Region).Num(), 2);
		FShieldRailNetwork Without = Network;
		ShieldRailSpur::RemoveLoose(Start.GetRegions(), Without);
		TestTrue(TEXT("It goes with its plate"), ShieldRailSpur::FindSecond(Without, Region) == nullptr);
	}
	TestTrue(TEXT("It is laid at some of the places beside the loop"), SecondCount > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRailGunMotionTest, "RTS.ShieldRail.GunMotion.Sample",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRailGunMotionTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Keys = {FVector2D(0.2, 10.0), FVector2D(0.6, 30.0), FVector2D(1.0, 0.0)};
	const auto Get = [&Keys](const float Share, const bool bIsStep = false)
	{
		return URailGunMotionComponent::Sample(Keys, Share, bIsStep);
	};
	TestEqual(TEXT("Before the first key"), Get(0.f), 10.f);
	TestEqual(TEXT("Halfway"), Get(0.4f), 20.f, 0.01f);
	TestEqual(TEXT("On a key"), Get(0.6f), 30.f, 0.01f);
	TestEqual(TEXT("At the end"), Get(1.f), 0.f);
	TestEqual(TEXT("A step keeps its value until the next key"), Get(0.59f, true), 10.f);
	TestEqual(TEXT("No keys"), URailGunMotionComponent::Sample({}, 0.5f, false), 0.f);
	return true;
}

#endif
