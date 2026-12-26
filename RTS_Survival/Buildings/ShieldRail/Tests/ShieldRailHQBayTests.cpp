// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailDepot.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailMenus.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBays.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTypes.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintGeometry.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

namespace ShieldRailHQBayTests
{
	using EBuilding = EBuildingExpansionType;

	FShieldRailObstacle GetOutline(const FShieldRailHQBayPlace& Place)
	{
		return FShieldRailObstacle::MakeBox(FVector2D(Place.Middle), Place.YawDegrees, Place.Size * 0.5);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailHQBayPlacesTest, "RTS.ShieldRail.HQBays.Places",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailHQBayPlacesTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailHQBayTests;
	const FShieldRailRegion Plate = ShieldRailBuildings::MakeHQRegion(1, FVector2D::ZeroVector, 0.0);
	const FShieldRailHQBayPlace* Repair = ShieldRailHQBays::Find(EBuilding::BTX_RusRailRepairBay);
	const FShieldRailHQBayPlace* Med = ShieldRailHQBays::Find(EBuilding::BTX_RusRailMedBay);
	if (not TestNotNull(TEXT("Repair bay"), Repair) || not TestNotNull(TEXT("Medical bay"), Med))
	{
		return false;
	}
	TestNull(TEXT("A barracks is no bay"), ShieldRailHQBays::Find(EBuilding::BTX_RusBarracks));
	// Through the middle of the plate, as wide as the cars and the doors.
	const FShieldRailObstacle Hall = FShieldRailObstacle::MakeBox(FVector2D(1000.0, 0.0), 0.0, FVector2D(1000.0, 500.0));
	for (const FShieldRailHQBayPlace& Place : ShieldRailHQBays::GetPlaces())
	{
		TestFalse(TEXT("Clear of the hall and its door"), GetOutline(Place).GetDoesOverlap(Hall, 0.0));
		TestFalse(TEXT("No tenant with a plate of its own"), ShieldRailBuildings::Find(Place.Type) != nullptr);
		const FTransform Site = Place.GetSite(FTransform::Identity);
		for (const FVector2D& Corner : {FVector2D(1, 1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(-1, -1)})
		{
			const FVector Point = Site.TransformPosition(FVector(Corner * Place.Size * 0.5, 0.0));
			TestTrue(TEXT("Inside the plate"), FMath::Abs(Point.X) <= Plate.HalfExtent.X &&
			         FMath::Abs(Point.Y) <= Plate.HalfExtent.Y);
		}
		const FVector Open = Site.TransformVectorNoScale(FVector::ForwardVector);
		TestTrue(TEXT("Open away from the drop-off"), Open.Y < -0.99);
	}
	TestFalse(TEXT("Clear of each other"), GetOutline(*Repair).GetDoesOverlap(GetOutline(*Med), 0.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailHQBayWayInTest, "RTS.ShieldRail.HQBays.WayIn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailHQBayWayInTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailHQBayTests;
	const FTransform Building(FRotator(0.0, 30.0, 0.0), FVector(5000.0, -2000.0, 100.0));
	const TArray<FRTSNavKeepClearLane> OfHQ = ShieldRailHQBays::GetWaysIn(Building);
	const FShieldRailHQBayPlace* Repair = ShieldRailHQBays::Find(EBuilding::BTX_RusRailRepairBay);
	if (not TestEqual(TEXT("Only tanks need a lane"), OfHQ.Num(), 1) || not TestNotNull(TEXT("Repair bay"), Repair))
	{
		return false;
	}
	const FVector Middle = Repair->GetSite(Building).GetLocation();
	TestTrue(TEXT("Wide enough for the heaviest"), OfHQ[0].HalfWidth > 200.f + 100.f);
	TestTrue(TEXT("Inside the bay"), OfHQ[0].HalfWidth <= Repair->Size.Y * 0.5);
	const FVector2D End = FVector2D(Building.InverseTransformPosition(FVector(OfHQ[0].End, Middle.Z)));
	TestTrue(TEXT("Out over the edge of the plate"), End.Y < -ShieldRailBuildings::HQHalfExtent.Y - 500.0);
	const TArray<FRTSNavKeepClearLane> OfBay =
		ShieldRailHQBays::GetWayIntoBay(EBuilding::BTX_RusRailRepairBay, Repair->GetSite(Building));
	if (TestEqual(TEXT("The bay itself lets tanks in too"), OfBay.Num(), 1))
	{
		TestTrue(TEXT("Over the same ground"), OfBay[0].Start.Equals(OfHQ[0].Start, 1.0) &&
		         OfBay[0].End.Equals(OfHQ[0].End, 1.0));
	}
	TestTrue(TEXT("Other buildings keep their footprint"),
	         ShieldRailHQBays::GetWayIntoBay(EBuilding::BTX_RusBarracks, Building).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailHQBayDepotTest, "RTS.ShieldRail.HQBays.Depot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailHQBayDepotTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailHQBayTests;
	TestEqual(TEXT("Saved number of the repair bay"), static_cast<int32>(EBuilding::BTX_RusRailRepairBay), 140);
	TestEqual(TEXT("Saved number of the medical bay"), static_cast<int32>(EBuilding::BTX_RusRailMedBay), 141);
	const TArray<EBuilding> Entries = ShieldRailMenus::GetDepotEntries();
	for (const EBuilding Type : {EBuilding::BTX_RusRailRepairBay, EBuilding::BTX_RusRailMedBay})
	{
		TestTrue(TEXT("In the menu"), Entries.Contains(Type));
		TestTrue(TEXT("Bought without a placement"), ShieldRailDepot::GetItem(Type) == EShieldRailDepotItem::HQBay);
		TMap<ERTSResourceType, int32> Costs;
		TestTrue(TEXT("Has a price"), ShieldRailDepot::TryGetCosts(Type, Costs) &&
		         Costs.FindRef(ERTSResourceType::Resource_Radixite) > 0 && Costs.FindRef(ERTSResourceType::Resource_Metal) > 0);
		TestTrue(TEXT("Takes time"), ShieldRailDepot::GetBuildSeconds(Type) > 1.f);
		TestFalse(TEXT("Has a name"), Global_GetBxpDisplayString(Type).IsEmpty());
	}
	TestTrue(TEXT("The crane yard is still sold"), Entries.Contains(EBuilding::BTX_RusRailCraneYard));
	return true;
}

#endif
