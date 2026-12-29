// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/BodySetup.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailDerrick.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailExit.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBays.h"
#include "RTS_Survival/Buildings/ShieldRail/MedBay/ShieldRailMedBaySettings.h"
#include "RTS_Survival/Buildings/ShieldRail/RepairBay/ShieldRailRepairSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace ShieldRailRotundaTests
{
	bool GetIsInWall(const UBodySetup& Body, const FVector& Point)
	{
		return Body.AggGeom.ConvexElems.ContainsByPredicate([&Point](const FKConvexElem& Wall)
		{
			return Wall.GetShortestDistanceToPoint(Point, Wall.GetTransform()) <= 0.f;
		});
	}

	/** @return How many points of a box, half a metre apart, lie inside a wall. */
	int32 CountInWalls(const UBodySetup& Body, const FBox& Box, const FTransform& Place)
	{
		constexpr double Step = 50.0;
		int32 Count = 0;
		for (double X = Box.Min.X; X <= Box.Max.X; X += Step)
		{
			for (double Y = Box.Min.Y; Y <= Box.Max.Y; Y += Step)
			{
				for (double Z = Box.Min.Z; Z <= Box.Max.Z; Z += Step)
				{
					Count += GetIsInWall(Body, Place.TransformPosition(FVector(X, Y, Z))) ? 1 : 0;
				}
			}
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRotundaMeshTest, "RTS.ShieldRail.Rotunda.Mesh",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRotundaMeshTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailRotundaTests;
	const UStaticMesh* Mesh = GetDefault<UShieldRailSettings>()->ShedBuilding.LoadSynchronous();
	const UBodySetup* Body = IsValid(Mesh) ? Mesh->GetBodySetup() : nullptr;
	if (not TestNotNull(TEXT("The HQ has a mesh with collision"), Body))
	{
		return false;
	}
	for (const TCHAR* Socket : {TEXT("Train"), TEXT("WayPoint"), TEXT("TrainingPreview"), TEXT("Banner"), TEXT("Hatch")})
	{
		TestNotNull(FString::Printf(TEXT("Socket %s"), Socket), Mesh->FindSocket(Socket));
	}
	TestTrue(TEXT("The walls stop shells"), GetIsInWall(*Body, FVector(1000.0, 670.0, 300.0)));
	// The cars drive through the hall and come out of the door.
	const FBox Hall(FVector(-1400.0, -340.0, 40.0), FVector(ShieldRailExit::FloorEnd, 340.0, 600.0));
	TestEqual(TEXT("Nothing stands in the way of the cars"), CountInWalls(*Body, Hall, FTransform::Identity), 0);
	for (const FShieldRailHQBayPlace& Bay : ShieldRailHQBays::GetPlaces())
	{
		const FVector Half(Bay.Size.X / 2.0, Bay.Size.Y / 2.0, 0.0);
		const FBox Room(-Half + FVector(0.0, 0.0, 20.0), Half + FVector(0.0, 0.0, 900.0));
		TestEqual(TEXT("The place of a bay is free"), CountInWalls(*Body, Room, Bay.GetSite(FTransform::Identity)), 0);
	}
	return true;
}

namespace ShieldRailRotundaTests
{
	struct FPace
	{
		double Turned = 0.0;
		double FastestTurn = 0.0;
		double Hoisted = 0.0;
	};

	/** @return What the derrick does in three minutes of only work, or of none. */
	FPace MeasurePace(const bool bWorks)
	{
		constexpr double Step = 1.0 / 30.0;
		constexpr int32 StepCount = 30 * 180;
		FShieldRailDerrickMotion Motion;
		FPace Pace;
		for (int32 Index = 0; Index < StepCount; ++Index)
		{
			const double Yaw = Motion.GetYawDegrees();
			const double Rope = Motion.GetRopeLength();
			Motion.Advance(Step, bWorks);
			const double Turn = FMath::Abs(Motion.GetYawDegrees() - Yaw);
			Pace.Turned += Turn;
			Pace.FastestTurn = FMath::Max(Pace.FastestTurn, Turn);
			Pace.Hoisted += FMath::Abs(Motion.GetRopeLength() - Rope);
		}
		return Pace;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailDerrickMotionTest, "RTS.ShieldRail.Rotunda.Derrick",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailDerrickMotionTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailRotundaTests;
	constexpr double Step = 1.0 / 30.0;
	constexpr double LargestTurn = 15.0 * Step;
	constexpr double LargestHoist = 150.0 * Step;
	// Above a bay of nine metres: the tip is at 2564 and the load hangs 316 below the hook.
	constexpr double LongestRopeOverBays = 2564.0 - 316.0 - 912.0;
	FShieldRailDerrickMotion Motion;
	double LowestLoad = 0.0;
	bool bIsSmooth = true;
	bool bIsInsideArc = true;
	bool bIsClearOfBays = true;
	for (int32 Index = 0; Index < 30 * 60 * 8; ++Index)
	{
		// Work comes and goes at any moment.
		const bool bWorks = (Index / 1700) % 2 == 1;
		const double Yaw = Motion.GetYawDegrees();
		const double Rope = Motion.GetRopeLength();
		Motion.Advance(Step, bWorks);
		const double Turn = FMath::Abs(Motion.GetYawDegrees() - Yaw);
		bIsSmooth &= Turn <= LargestTurn && FMath::Abs(Motion.GetRopeLength() - Rope) <= LargestHoist;
		bIsInsideArc &= Motion.GetYawDegrees() >= FShieldRailDerrickMotion::SmallestYaw - 0.01 &&
			Motion.GetYawDegrees() <= FShieldRailDerrickMotion::LargestYaw + 0.01;
		bIsClearOfBays &= Motion.GetYawDegrees() < -95.0 || Motion.GetRopeLength() <= LongestRopeOverBays;
		LowestLoad = FMath::Max(LowestLoad, Motion.GetRopeLength());
	}
	TestTrue(TEXT("It never jumps"), bIsSmooth);
	TestTrue(TEXT("It stays between the mast and the roof"), bIsInsideArc);
	TestTrue(TEXT("The load stays above the bays"), bIsClearOfBays);
	const FPace Idle = MeasurePace(false);
	const FPace Work = MeasurePace(true);
	TestTrue(TEXT("It also swings when there is nothing to do"), Idle.Turned > 100.0 && Idle.Hoisted < 1.0);
	TestTrue(TEXT("With work it turns faster and moves its load up and down"),
	         Work.FastestTurn > Idle.FastestTurn * 1.5 && Work.Hoisted > 2000.0);
	TestTrue(TEXT("It picks something up in the yard"), LowestLoad > 1500.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailHatchSoldiersTest, "RTS.ShieldRail.Rotunda.HatchSoldiers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailHatchSoldiersTest::RunTest(const FString& Parameters)
{
	int32 Rifles = 0;
	int32 Rockets = 0;
	const TArray<FSoftObjectPath> Assets = GetDefault<UShieldRailSettings>()->GetAssets();
	for (const TSoftClassPtr<ACPPTurretsMaster>& Soldier : GetDefault<UShieldRailSettings>()->HQHatchSoldiers)
	{
		TestNotNull(TEXT("The class of a soldier exists"), Soldier.LoadSynchronous());
		TestTrue(TEXT("It is loaded before a co-op match"), Assets.Contains(Soldier.ToSoftObjectPath()));
		Rifles += Soldier.ToString().Contains(TEXT("SVT")) ? 1 : 0;
		Rockets += Soldier.ToString().Contains(TEXT("Bazooka")) ? 1 : 0;
	}
	TestEqual(TEXT("Three with an SVT-40"), Rifles, 3);
	TestEqual(TEXT("One with a bazooka"), Rockets, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailBayAssetsTest, "RTS.ShieldRail.HQBays.AssetsAreLoadedBeforeAMatch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailBayAssetsTest::RunTest(const FString& Parameters)
{
	const TArray<FSoftObjectPath> Listed = GetDefault<UShieldRailSettings>()->GetAssets();
	TArray<FSoftObjectPath> Needed = GetDefault<UShieldRailRepairSettings>()->GetAssets();
	Needed.Append(GetDefault<UShieldRailMedBaySettings>()->GetAssets());
	for (const FSoftObjectPath& Path : Needed)
	{
		TestTrue(FString::Printf(TEXT("%s is in the list of the rail base"), *Path.ToString()), Listed.Contains(Path));
	}
	return true;
}

#endif
