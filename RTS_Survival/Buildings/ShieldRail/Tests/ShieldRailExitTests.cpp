// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseState.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailExit.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSites.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailWire.h"
#include "ShieldRailTestHelpers.h"

namespace ShieldRailExitTests
{
	constexpr double LongTime = 1000.0;
	constexpr double Yaw = 90.0;
	constexpr double TopHeight = 12.0;
	const FVector2D Home(3000.0, -2000.0);

	FShieldRailBaseState MakeState()
	{
		FShieldRailBaseState State;
		State.SetHeadquarters({ShieldRailBuildings::MakeHQRegion(1, Home, Yaw), TopHeight});
		return State;
	}

	/** Buys every building that fits, one after another. */
	int32 AddBuildings(FShieldRailBaseState& InOutState)
	{
		int32 Count = 0;
		for (const FShieldRailBuilding& Building : ShieldRailBuildings::GetAll())
		{
			FShieldRailSiteQuery Query;
			Query.RegionId = InOutState.GetNextRegionId();
			constexpr int32 LargestTryCount = 12;
			const TArray<FShieldRailSite> Sites = ShieldRailSites::GetSites(Building, InOutState.GetRegions(), Query);
			const int32 Step = FMath::Max(1, Sites.Num() / LargestTryCount);
			for (int32 Index = 0; Index < Sites.Num(); Index += Step)
			{
				if (InOutState.Commit(InOutState.PlanRegion({Sites[Index].Region, TopHeight}, FShieldRailTerrain())))
				{
					++Count;
					break;
				}
			}
		}
		return Count;
	}

	FVector2D GetPoint(const double Forward, const double Right)
	{
		return Home + FVector2D(Forward, Right).GetRotated(Yaw);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailExitTest, "RTS.ShieldRail.Exit.StaysWhileTheBaseGrows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailExitTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailExitTests;
	const UShieldRailSettings* Settings = NewObject<UShieldRailSettings>();
	FShieldRailBaseState State = MakeState();
	TestTrue(TEXT("Several buildings fit"), AddBuildings(State) >= 4);
	const FShieldRailTrack* Exit = ShieldRailExit::Find(State.GetNetwork());
	if (not TestNotNull(TEXT("There is an exit after all of them"), Exit))
	{
		return false;
	}
	TestFalse(TEXT("No car starts on planned track"), ShieldRailExit::FindCarSpot(State.GetNetwork()).GetIsValid());
	State.Advance(LongTime, *Settings);
	const FShieldRailNetwork& Network = State.GetNetwork();
	const FShieldRailSpot Start = ShieldRailExit::FindCarSpot(Network);
	if (not TestTrue(TEXT("A car can start on the built exit"), Start.GetIsValid()))
	{
		return false;
	}
	const FVector StartPoint = ShieldRailTravel::GetLocation(Network, Start);
	TestTrue(TEXT("It starts at its place in the hall"),
	         FVector2D(StartPoint).Equals(GetPoint(ShieldRailExit::CarPlace, 0.0), 1.0));
	TestEqual(TEXT("It stands on the platform"), StartPoint.Z, TopHeight, 1.0);
	TestEqual(TEXT("The plates are drawn at their height"),
	          State.GetTerrainWithPlatforms(FShieldRailTerrain()).GetGroundHeight(Home), TopHeight, 0.01);
	TestTrue(TEXT("The hall knows it"),
	         ShieldRailExit::GetIsInHall(State.FindHQ()->Region, FVector2D(StartPoint)));
	const TArray<FShieldRailSpot> Parking = ShieldRailTravel::GetParkingSpots(Network, 900.0);
	int32 ReachedCount = 0;
	for (const FShieldRailSpot& Spot : Parking)
	{
		FShieldRailWay Route;
		ReachedCount += ShieldRailTravel::FindRoute(Network, Start, Spot, Route) ? 1 : 0;
		TestFalse(TEXT("Nobody parks in the hall"), ShieldRailExit::GetIsInHall(
			          State.FindHQ()->Region, FVector2D(ShieldRailTravel::GetLocation(Network, Spot))));
	}
	TestEqual(TEXT("Every parking place can be reached from the hall"), ReachedCount, Parking.Num());
	const FShieldRailBaseResult Again = ShieldRailBaseBuilder::UpdateBase(
		State.GetRegions(), State.GetTerrainWithPlatforms(FShieldRailTerrain()), Network);
	const FShieldRailTrack* Same = ShieldRailExit::Find(Again.Network);
	TestTrue(TEXT("Another update leaves it alone"),
	         Same != nullptr && Same->Id == ShieldRailExit::Find(Network)->Id && Same->bIsBuilt);
	const FShieldRailSpot Goal = ShieldRailTravel::FindNearestSpot(Network, GetPoint(0.0, 0.0), false);
	TestFalse(TEXT("No car is sent into the hall"), ShieldRailExit::GetIsInHall(
		          State.FindHQ()->Region, FVector2D(ShieldRailTravel::GetLocation(Network, Goal))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailExitCutTest, "RTS.ShieldRail.Exit.CutAndBlocked",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailExitCutTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailExitTests;
	const UShieldRailSettings* Settings = NewObject<UShieldRailSettings>();
	FShieldRailBaseState State = MakeState();
	const FVector2D HalfExtent(1300.0, 1300.0);
	const auto MakeRegion = [&State, &HalfExtent](const double Forward, const double Right)
	{
		return FShieldRailPlatform{ShieldRailTestHelpers::MakeRegion(
			State.GetNextRegionId(), GetPoint(Forward, Right), Yaw, HalfExtent), TopHeight};
	};
	const double Beside = State.FindHQ()->Region.HalfExtent.X + HalfExtent.X;
	TestTrue(TEXT("Nothing goes before the door"),
	         State.PlanRegion(MakeRegion(Beside, 0.0), FShieldRailTerrain()).Refusal == EShieldRailRefusal::BlocksExit);
	const FShieldRailPurchase Purchase = State.PlanRegion(MakeRegion(-Beside, 0.0), FShieldRailTerrain());
	if (not TestTrue(TEXT("Behind the HQ is fine"), State.Commit(Purchase)))
	{
		return false;
	}
	State.Advance(LongTime, *Settings);
	const FShieldRailTrack* Exit = ShieldRailExit::Find(State.GetNetwork());
	if (not TestNotNull(TEXT("There is an exit"), Exit))
	{
		return false;
	}
	const FShieldRailSectionId Section{Exit->Id, Exit->GetSectionCount() - 2};
	State.ApplyBlast({FVector2D(State.GetSectionLocation(Section)), 200.0, 5000.0}, *Settings);
	TestFalse(TEXT("No car starts on a cut exit"), ShieldRailExit::FindCarSpot(State.GetNetwork()).GetIsValid());
	TestTrue(TEXT("The building behind keeps its supply"),
	         State.GetHasSupply(Purchase.Platform.Region.Id, *Settings));

	TArray<TArray<uint8>> Parts;
	for (const FShieldRailWirePart& Part : ShieldRailWire::Write(State))
	{
		Parts.Add(Part.Bytes);
	}
	TArray<FShieldRailPlatform> Platforms;
	FShieldRailNetwork Copy;
	ShieldRailWire::Read(Parts, Platforms, Copy);
	const FShieldRailTrack* Copied = ShieldRailExit::Find(Copy);
	TestTrue(TEXT("A guest gets the exit with its cut"), Copied != nullptr && not Copied->CutSections.IsEmpty());
	return true;
}

#endif
