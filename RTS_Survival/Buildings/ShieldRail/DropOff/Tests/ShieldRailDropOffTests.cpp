// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCartRules.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailDropOffLayout.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailGrab.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailDepot.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailMenus.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseState.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailNetwork.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/Tests/ShieldRailTestHelpers.h"

namespace ShieldRailDropOffTests
{
	constexpr ERTSResourceType Radixite = ERTSResourceType::Resource_Radixite;
	constexpr ERTSResourceType Metal = ERTSResourceType::Resource_Metal;
	constexpr double TickSeconds = 1.0 / 30.0;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailCartCargoTest, "RTS.ShieldRail.DropOff.Cargo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailCartCargoTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailDropOffTests;
	FShieldRailCartCargo Cargo;
	TestEqual(TEXT("Two loads of radixite fit"), Cargo.GetRoom(Radixite), 1800);
	TestEqual(TEXT("Or two of metal"), Cargo.GetRoom(Metal), 900);
	TestEqual(TEXT("All of a load goes in"), Cargo.Add(Radixite, 900), 0);
	TestEqual(TEXT("The other bin takes metal"), Cargo.GetRoom(Metal), 450);
	TestFalse(TEXT("One load is not full"), Cargo.GetIsFull());
	TestEqual(TEXT("What does not fit comes back"), Cargo.Add(Metal, 500), 50);
	TestTrue(TEXT("Two loads are"), Cargo.GetIsFull());
	TestEqual(TEXT("Nothing more goes in"), Cargo.GetRoom(Radixite) + Cargo.GetRoom(Metal), 0);
	TestEqual(TEXT("A part comes out"), Cargo.Take(0, 400), 400);
	TestEqual(TEXT("The rest stays"), Cargo.GetAmount(Radixite), 500);
	TestEqual(TEXT("No more than there is"), Cargo.Take(0, 9999), 500);
	TestEqual(TEXT("An empty bin takes the other resource"), Cargo.GetRoom(Metal), 450);
	TestEqual(TEXT("No such bin"), Cargo.Take(7, 10), 0);

	FShieldRailCartCargo Halves;
	Halves.Add(Radixite, 500);
	Halves.Add(Radixite, 900);
	TestEqual(TEXT("A load may lie in two bins"), Halves.GetAmount(Radixite), 1400);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailCartRulesTest, "RTS.ShieldRail.DropOff.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailCartRulesTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailDropOffTests;
	FShieldRailCartCargo Cargo;
	FShieldRailCartView View;
	View.Cargo = &Cargo;
	View.SecondsSinceLastLoad = 999.0;
	TestFalse(TEXT("An empty cart waits"), ShieldRailCartRules::GetIsReadyToLeave(View));
	Cargo.Add(Radixite, 900);
	View.SecondsSinceLastLoad = 5.0;
	TestFalse(TEXT("One load waits for a second"), ShieldRailCartRules::GetIsReadyToLeave(View));
	View.SecondsSinceLastLoad = 21.0;
	TestTrue(TEXT("Not for ever"), ShieldRailCartRules::GetIsReadyToLeave(View));
	View.bIsHarvesterComing = true;
	TestFalse(TEXT("Longer when a harvester comes"), ShieldRailCartRules::GetIsReadyToLeave(View));
	Cargo.Add(Metal, 450);
	View.SecondsSinceLastLoad = 0.0;
	TestTrue(TEXT("A full cart leaves"), ShieldRailCartRules::GetIsReadyToLeave(View));
	View.bIsHarvesterAtCart = true;
	TestFalse(TEXT("Never from under a harvester"), ShieldRailCartRules::GetIsReadyToLeave(View));

	TestTrue(TEXT("It stays without room"), ShieldRailCartRules::FindGoalOfLoad(View) == EShieldRailCartGoal::Stop);
	View.HeadquartersMetalRoom = 500;
	TestTrue(TEXT("Metal goes to the HQ"), ShieldRailCartRules::FindGoalOfLoad(View) == EShieldRailCartGoal::Headquarters);
	View.CraneYardRoom = 1600;
	TestTrue(TEXT("Radixite goes to the yard first"),
	         ShieldRailCartRules::FindGoalOfLoad(View) == EShieldRailCartGoal::CraneYard);
	View.CraneYardRoom = 3;
	View.HeadquartersMetalRoom = 0;
	TestTrue(TEXT("No trip for a handful"), ShieldRailCartRules::FindGoalOfLoad(View) == EShieldRailCartGoal::Stop);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailGrabTest, "RTS.ShieldRail.DropOff.Grab",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailGrabTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailDropOffTests;
	FShieldRailGrab Grab;
	FShieldRailGrabPose Rest;
	Rest.Along = ShieldRailCartLayout::PickAlong;
	Rest.Height = ShieldRailCartLayout::TravelHeight;
	Grab.SetPose(Rest);
	FShieldRailGrabJob Job;
	Job.PickAlong = ShieldRailCartLayout::PickAlong;
	Job.PickAcross = ShieldRailCartLayout::PickAcross;
	Job.PickHeight = 330.0;
	Job.DropAlong = ShieldRailCartLayout::BinCentres[1];
	Job.DropHeight = ShieldRailCartLayout::DropHeight;
	Job.TravelHeight = ShieldRailCartLayout::TravelHeight;
	Grab.StartJob(Job);
	int32 BiteCount = 0;
	int32 ReleaseCount = 0;
	double BiteAt = 0.0;
	double Seconds = 0.0;
	while (not Grab.GetIsIdle() && Seconds < 60.0)
	{
		const EShieldRailGrabEvent Event = Grab.Tick(TickSeconds);
		Seconds += TickSeconds;
		if (Event == EShieldRailGrabEvent::Bite)
		{
			++BiteCount;
			BiteAt = Seconds;
			TestTrue(TEXT("It bites over the hold"), FMath::IsNearlyEqual(Grab.GetPose().Across, Job.PickAcross, 1.0));
			Grab.SetIsCarrying(true);
		}
		if (Event == EShieldRailGrabEvent::Release)
		{
			++ReleaseCount;
			TestTrue(TEXT("It lets go over the bin"), FMath::IsNearlyEqual(Grab.GetPose().Along, Job.DropAlong, 1.0) &&
			         FMath::IsNearlyZero(Grab.GetPose().Across, 1.0));
		}
	}
	TestEqual(TEXT("One bite"), BiteCount, 1);
	TestEqual(TEXT("One release"), ReleaseCount, 1);
	AddInfo(FString::Printf(TEXT("bite after %.1f s, done after %.1f s"), BiteAt, Seconds));
	TestTrue(TEXT("The harvester is free within four seconds"), BiteAt < 4.0);
	TestTrue(TEXT("Ready for the next one soon"), Seconds < 9.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailCraneYardLayoutTest, "RTS.ShieldRail.DropOff.CraneYard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailCraneYardLayoutTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailCraneYardLayout;
	TestEqual(TEXT("The first bay first"), GetBayToFill(0, 400), 0);
	TestEqual(TEXT("Then the next"), GetBayToFill(400, 400), 1);
	TestEqual(TEXT("A full yard has no fifth"), GetBayToFill(1600, 400), 3);
	TestEqual(TEXT("Half a bay"), GetBayFill(1, 600, 400), 0.5);

	const FTransform Yard = FTransform(FRotator(0.0, 90.0, 0.0), FVector(5000.0, 2000.0, 0.0));
	const auto FindStop = [&Yard](const double Across)
	{
		FShieldRailNetwork Network;
		const FVector From = Yard.TransformPosition(FVector(-3000.0, Across, 0.0));
		const FVector To = Yard.TransformPosition(FVector(3000.0, Across, 0.0));
		ShieldRailTestHelpers::AddStraight(Network, FVector2D(From), FVector2D(To));
		return FindCartStop(Network, Yard);
	};
	const TOptional<FShieldRailCartStop> OnStrip = FindStop(-1000.0);
	if (TestTrue(TEXT("The strip of the plate is in reach"), OnStrip.IsSet()))
	{
		TestFalse(TEXT("With the short girder"), OnStrip->bNeedsLongGirder);
		TestTrue(TEXT("In the middle of the yard"),
		         FMath::Abs(Yard.InverseTransformPosition(OnStrip->Location).X) < 250.0);
	}
	const TOptional<FShieldRailCartStop> Outside = FindStop(-1900.0);
	TestTrue(TEXT("Track beside the plate needs the long one"), Outside.IsSet() && Outside->bNeedsLongGirder);
	TestFalse(TEXT("Not through the legs of the crane"), FindStop(-1400.0).IsSet());
	TestFalse(TEXT("Not on the lane of the harvesters"), FindStop(400.0).IsSet());

	const FShieldRailBuilding* Design = ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusRailCraneYard);
	if (TestNotNull(TEXT("It has a plate"), Design))
	{
		const FBox2D Plate = Design->GetPlate();
		AddInfo(FString::Printf(TEXT("plate %s"), *Plate.ToString()));
		TestTrue(TEXT("The outer legs stand on the plate or just past it"), Plate.Min.Y < -1300.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailCraneYardTrackTest, "RTS.ShieldRail.DropOff.YardTrack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailCraneYardTrackTest::RunTest(const FString& Parameters)
{
	const FShieldRailBuilding* Design = ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusRailCraneYard);
	if (not TestNotNull(TEXT("It has a plate"), Design))
	{
		return false;
	}
	const UShieldRailSettings* Settings = NewObject<UShieldRailSettings>();
	int32 PlacedCount = 0;
	int32 ReachedCount = 0;
	for (const double Distance : {4500.0, 6000.0, 8000.0})
	{
		for (int32 Turn = 0; Turn < 32; ++Turn)
		{
			// Eight directions, four ways round.
			const FVector2D Place = FVector2D(Distance, 0.0).GetRotated((Turn / 4) * 45.0 + 10.0);
			const double Yaw = (Turn % 4) * 90.0;
			FShieldRailBaseState State;
			State.SetHeadquarters({ShieldRailBuildings::MakeHQRegion(1, FVector2D::ZeroVector, 0.0), 0.0});
			const FShieldRailRegion Region = Design->MakeRegion(State.GetNextRegionId(), Place, Yaw);
			if (not State.Commit(State.PlanRegion({Region, 0.0}, FShieldRailTerrain())))
			{
				continue;
			}
			State.Advance(1000.0, *Settings);
			++PlacedCount;
			const FTransform Yard(FRotator(0.0, Yaw, 0.0), FVector(Place, 0.0));
			if (ShieldRailCraneYardLayout::FindCartStop(State.GetNetwork(), Yard).IsSet())
			{
				++ReachedCount;
				continue;
			}
			FString Track;
			for (const FShieldRailStretch& Stretch : State.GetNetwork().GetStretches())
			{
				for (double Along = 0.0; Along < Stretch.Curve.GetLength(); Along += 200.0)
				{
					const FVector Local = Yard.InverseTransformPosition(FVector(Stretch.Curve.GetPoint(Along), 0.0));
					Track += FMath::Abs(Local.X) < 700.0 && Local.Y < 0.0 && Local.Y > -4000.0
						         ? FString::Printf(TEXT(" %d:(%.0f,%.0f)"), Stretch.Id, Local.X, Local.Y)
						         : FString();
				}
			}
			AddInfo(FString::Printf(TEXT("no stop: distance %.0f direction %d yaw %.0f, track%s"), Distance,
			                        (Turn / 4) * 45 + 10, Yaw, *Track));
		}
	}
	AddInfo(FString::Printf(TEXT("the crane reaches the track in %d of %d yards"), ReachedCount, PlacedCount));
	TestTrue(TEXT("Yards can be placed"), PlacedCount > 20);
	TestEqual(TEXT("Every yard gets its track within reach"), ReachedCount, PlacedCount);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailDropOffMenuTest, "RTS.ShieldRail.DropOff.Menu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailDropOffMenuTest::RunTest(const FString& Parameters)
{
	using EBuilding = EBuildingExpansionType;
	TestTrue(TEXT("Cart"), ShieldRailDepot::GetItem(EBuilding::BTX_RusRailDropCart) == EShieldRailDepotItem::DropCart);
	TestTrue(TEXT("Yard"), ShieldRailDepot::GetItem(EBuilding::BTX_RusRailCraneYard) == EShieldRailDepotItem::Building);
	for (const EBuilding Type : {EBuilding::BTX_RusRailDropCart, EBuilding::BTX_RusRailCraneYard})
	{
		TMap<ERTSResourceType, int32> Costs;
		TestTrue(TEXT("It has a price"), ShieldRailDepot::TryGetCosts(Type, Costs) && Costs.Num() == 2);
		TestTrue(TEXT("It is for sale"), ShieldRailMenus::GetDepotEntries().Contains(Type));
	}
	return true;
}

#endif
