// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailExit.h"
#include "RTS_Survival/Buildings/ShieldRail/Storage/ShieldRailPartsHoist.h"
#include "RTS_Survival/Buildings/ShieldRail/Storage/ShieldRailStorageLayout.h"
#include "RTS_Survival/Buildings/ShieldRail/Storage/ShieldRailStorageSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/Storage/ShieldRailStorageStation.h"

namespace ShieldRailStorageTests
{
	// The HQ's plate (SM_ShieldRail_ShedHQ and the loop round it).
	constexpr double PlateHalf = 2000.0;
	constexpr double CornerCut = 300.0;
	constexpr double HallHalfWidth = 760.0;
	constexpr double CommandFront = 430.0;
	// The inside of the ground that cars on the loop sweep.
	constexpr double LoopInside = 2185.0;
	constexpr double CarHalfWidth = 265.0;
	constexpr double ExitRadius = 1200.0;

	/** @return The hull of a T-34 Breaker in a bay: its hopper is right of its middle. */
	FBox2D GetHull(const FUnloadBaySettings& Bay)
	{
		const FVector2D Pick(Bay.PickPoint);
		return FBox2D(Pick + FVector2D(-360.0, -262.0), Pick + FVector2D(302.0, 46.0));
	}

	/** @return How far to the side a car on the exit reaches at this distance to the front of the HQ. */
	double GetExitReach(const double Forward)
	{
		const double IntoBend = FMath::Clamp(Forward - ShieldRailExit::FloorEnd, 0.0, ExitRadius);
		return ExitRadius - FMath::Sqrt(FMath::Square(ExitRadius) - FMath::Square(IntoBend)) + CarHalfWidth;
	}

	bool GetIsOnPlate(const FVector2D& Point)
	{
		return Point.GetAbsMax() <= PlateHalf && FMath::Abs(Point.X) + FMath::Abs(Point.Y) <= 2.0 * PlateHalf - CornerCut;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailStorageLayoutTest, "RTS.ShieldRail.Storage.KeepsClear",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailStorageLayoutTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailStorageTests;
	using namespace ShieldRailStorageLayout;
	double LastRight = HallHalfWidth;
	for (const FStore& Store : GetStores())
	{
		TestTrue(TEXT("A store stands beside the hall and the one before it"), Store.Left >= LastRight);
		TestTrue(TEXT("A store stands on the plate"), GetIsOnPlate(FVector2D(StoresFront, Store.Right)));
		LastRight = Store.Right;
	}
	TestTrue(TEXT("The door of the command block can be reached"), StoresBack - CommandFront >= 150.0);
	TArray<FBox2D> Hulls;
	for (const FUnloadBaySettings& Bay : GetBays())
	{
		const FBox2D Hull = GetHull(Bay);
		TestTrue(TEXT("A docked harvester keeps off the stores"), Hull.Min.X > StoresFront);
		TestTrue(TEXT("A docked harvester stands on the plate"), GetIsOnPlate(Hull.Max));
		TestTrue(TEXT("A docked harvester keeps off the loop"), Hull.Max.X + 200.0 < LoopInside);
		TestTrue(TEXT("A docked harvester keeps off the exit"), Hull.Min.Y > GetExitReach(Hull.Max.X) + 200.0);
		TestTrue(TEXT("It lines up beyond the loop"), Hull.Min.X + Bay.ApproachDistance > 2450.0);
		for (const FBox2D& Other : Hulls)
		{
			TestFalse(TEXT("Two harvesters fit side by side"), Other.Intersect(Hull.ExpandBy(80.0)));
		}
		Hulls.Add(Hull);
	}
	for (const FRTSNavKeepClearLane& Lane : GetBayLanes(FTransform::Identity))
	{
		TestTrue(TEXT("The lane of a bay is valid"), Lane.GetIsValid());
		TestTrue(TEXT("The lane of a bay does not cut through a store"), Lane.Start.X >= StoresFront);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailStorageRailTest, "RTS.ShieldRail.Storage.RailPassesStores",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailStorageRailTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailStorageLayout;
	const TArray<FVector> Rail = GetRail();
	const TArray<FUnloadBaySettings> Bays = GetBays();
	if (not TestEqual(TEXT("Two bays"), Bays.Num(), 2))
	{
		return false;
	}
	const auto FindPoint = [&Rail](const FVector& Point)
	{
		return Rail.IndexOfByPredicate([&Point](const FVector& Candidate)
		{
			return FVector::Dist2D(Candidate, Point) < 1.0;
		});
	};
	const int32 Inner = FindPoint(Bays[0].PickPoint);
	const int32 Outer = FindPoint(Bays[1].PickPoint);
	TestTrue(TEXT("The rail passes right over both bays, the inner one first"), Inner > 0 && Outer > Inner);
	TestTrue(TEXT("The two cranes run away from each other"),
	         Bays[0].RunDirection == EUnloadTrolleyRunDirection::AgainstRail &&
	         Bays[1].RunDirection == EUnloadTrolleyRunDirection::AlongRail);
	for (const FUnloadBinSettings& Bin : GetBins())
	{
		const FStore* Store = FindStore(Bin.Resource);
		if (not TestNotNull(TEXT("A bin belongs to a store"), Store))
		{
			continue;
		}
		const auto GetIsOver = [Store](const FVector& Point)
		{
			return Point.X > StoresBack && Point.X < StoresFront && Point.Y > Store->Left && Point.Y < Store->Right;
		};
		TestTrue(TEXT("The inner crane reaches the store"), Rail.IndexOfByPredicate(GetIsOver) < Inner);
		TestTrue(TEXT("The outer crane reaches the store"), Rail.FindLastByPredicate(GetIsOver) > Outer);
	}
	const AShieldRailStorageStation* Station = GetDefault<AShieldRailStorageStation>();
	FVector WaitingPoint;
	TestTrue(TEXT("Harvesters wait somewhere else"), Station->GetOverflowDropOffPointLocal(WaitingPoint));
	TestTrue(TEXT("They wait beyond the loop"), WaitingPoint.X > 2715.0);
	TestEqual(TEXT("The station has the bays"), Station->GetBaySettings().Num(), Bays.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailStoragePileTest, "RTS.ShieldRail.Storage.PilesAndHoist",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailStoragePileTest::RunTest(const FString& Parameters)
{
	for (const ShieldRailStorageLayout::FStore& Store : ShieldRailStorageLayout::GetStores())
	{
		double LastDepth = AShieldRailStorageStation::GetPileDepth(Store.Resource, 0.0);
		TestTrue(TEXT("An empty store shows no pile"), LastDepth > 100.0);
		for (double Fill = 0.1; Fill < 1.05; Fill += 0.1)
		{
			const double Depth = AShieldRailStorageStation::GetPileDepth(Store.Resource, Fill);
			TestTrue(TEXT("A pile grows with the storage"), Depth <= LastDepth);
			LastDepth = Depth;
		}
		TestEqual(TEXT("A full store shows the whole pile"), LastDepth, 0.0, 0.01);
	}
	FShieldRailPartsHoist Hoist;
	TestFalse(TEXT("The hoist rests"), Hoist.GetIsBusy());
	Hoist.AddCrate();
	TestTrue(TEXT("A crate waits on the pad"), Hoist.GetIsCrateOnPad());
	bool bHasCarried = false;
	constexpr double Step = 0.1;
	for (double Seconds = 0.0; Seconds < FShieldRailPartsHoist::GetCycleSeconds() + Step; Seconds += Step)
	{
		Hoist.Tick(Step);
		bHasCarried |= Hoist.GetPose().bCarriesCrate;
	}
	TestTrue(TEXT("It carried the crate"), bHasCarried);
	TestFalse(TEXT("It rests again"), Hoist.GetIsBusy() || Hoist.GetIsCrateOnPad());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailStorageAssetTest, "RTS.ShieldRail.Storage.Assets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailStorageAssetTest::RunTest(const FString& Parameters)
{
	const UShieldRailStorageSettings* Settings = NewObject<UShieldRailStorageSettings>();
	for (const FSoftObjectPath& Path : Settings->GetAssets())
	{
		TestNotNull(*(TEXT("Loads: ") + Path.ToString()), Cast<UStaticMesh>(Path.TryLoad()));
	}
	const auto GetHasMaterial = [](const UStaticMesh* Mesh, const FString& Name)
	{
		return IsValid(Mesh) && Mesh->GetStaticMaterials().ContainsByPredicate([&Name](const FStaticMaterial& Slot)
		{
			return IsValid(Slot.MaterialInterface) && Slot.MaterialInterface->GetName() == Name;
		});
	};
	const UStaticMesh* Bins = Settings->Bins.LoadSynchronous();
	const UStaticMesh* Gantry = Settings->Gantry.LoadSynchronous();
	TestTrue(TEXT("The beams wear the paint of the owner"), GetHasMaterial(Gantry, TEXT("MI_CraneTeam_RailStore")));
	TestTrue(TEXT("The trolleys wear it too"),
	         GetHasMaterial(Settings->TrolleyBody.LoadSynchronous(), TEXT("MI_CraneTeam_HQTrolley")));
	TestTrue(TEXT("So do the stores"), GetHasMaterial(Bins, TEXT("MI_ShieldRail_Team")));
	if (not IsValid(Bins) || not IsValid(Gantry))
	{
		return false;
	}
	const FBox Box = Bins->GetBoundingBox();
	TestEqual(TEXT("The mesh of the stores has the front of the layout"), Box.Max.X, ShieldRailStorageLayout::StoresFront, 15.0);
	TestEqual(TEXT("The mesh of the cranes has its beams over the rail"), Gantry->GetBoundingBox().Max.Z,
	          ShieldRailStorageLayout::RailHeight + 87.0, 3.0);
	return true;
}

#endif
