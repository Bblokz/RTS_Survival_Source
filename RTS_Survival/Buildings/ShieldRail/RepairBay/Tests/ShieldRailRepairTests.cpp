// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ShieldRail/RepairBay/ShieldRailRepairCycle.h"
#include "RTS_Survival/Buildings/ShieldRail/RepairBay/ShieldRailRepairLayout.h"
#include "RTS_Survival/Buildings/ShieldRail/RepairBay/ShieldRailRepairPath.h"
#include "RTS_Survival/Buildings/ShieldRail/RepairBay/ShieldRailRepairSettings.h"

namespace ShieldRailRepairTests
{
	using namespace ShieldRailRepairLayout;

	constexpr double StepSeconds = 1.0 / 30.0;
	constexpr double OutsideX = 1790.0;
	constexpr double ParkX = -45.0;
	constexpr double LongestSeconds = 60.0;

	/** Where the cycle can be broken off. */
	enum class EMoment : uint8
	{
		DrivingIn,
		Clamping,
		Rolling,
		MenComing,
		Welding,
		Count
	};

	bool GetIsAt(const EMoment Moment, const FShieldRailRepairCycle& Cycle)
	{
		const FShieldRailRepairPose& Pose = Cycle.GetPose();
		switch (Moment)
		{
		case EMoment::DrivingIn:
			return Pose.VehicleX < 900.0;
		case EMoment::Clamping:
			return Pose.Clamps > 0.5;
		case EMoment::Rolling:
			return Pose.Roll > 0.5;
		case EMoment::MenComing:
			return Pose.Stand > 0.5;
		default:
			return Cycle.GetIsWelding();
		}
	}

	/** @return What is wrong between two steps, or null: the safety rules of the bay. */
	const TCHAR* FindFault(const FShieldRailRepairPose& Before, const FShieldRailRepairPose& Now)
	{
		if (Now.Roll > 0.0 && (Now.Clamps < 1.0 || Now.VehicleX != ParkX))
		{
			return TEXT("the rings turn a vehicle that is not held");
		}
		if (Now.Clamps > 0.0 && Now.VehicleX != ParkX)
		{
			return TEXT("the clamps close round a vehicle that drives");
		}
		if (Now.Stand > 0.0 && Now.Roll < 1.0)
		{
			return TEXT("the men are at the vehicle while it turns");
		}
		if (FMath::Abs(Now.GetRollDegrees() - Before.GetRollDegrees()) > 1.0)
		{
			return TEXT("the vehicle jumps while it turns");
		}
		return FMath::Abs(Now.VehicleX - Before.VehicleX) > 15.0 ? TEXT("the vehicle jumps on its way") : nullptr;
	}

	/** Lets time pass until something is so. @return False when it took too long or a rule was broken. */
	bool Run(FAutomationTestBase& Test, FShieldRailRepairCycle& Cycle, TFunctionRef<bool()> GetIsDone)
	{
		for (double Seconds = 0.0; Seconds < LongestSeconds; Seconds += StepSeconds)
		{
			if (GetIsDone())
			{
				return true;
			}
			const FShieldRailRepairPose Before = Cycle.GetPose();
			Cycle.Advance(StepSeconds);
			if (const TCHAR* Fault = FindFault(Before, Cycle.GetPose()))
			{
				Test.AddError(FString::Printf(TEXT("After %.2f s: %s"), Seconds, Fault));
				return false;
			}
		}
		return false;
	}

	FShieldRailRepairHull MakeHull(const FVector& Size, const FVector& Middle = FVector::ZeroVector)
	{
		FShieldRailRepairHull Hull;
		Hull.Box = FBox::BuildAABB(Middle, Size * 0.5);
		return Hull;
	}

	/** Corners of a hull that stands somewhere in the bay. */
	TArray<FVector> GetCorners(const FShieldRailRepairHull& Hull, const FTransform& Place)
	{
		FVector Corners[8];
		Hull.Box.GetVertices(Corners);
		TArray<FVector> Result;
		for (const FVector& Corner : Corners)
		{
			Result.Add(Place.TransformPosition(Corner));
		}
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRepairCycleTest, "RTS.ShieldRail.RepairBay.WholeCycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRepairCycleTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailRepairTests;
	FShieldRailRepairCycle Cycle;
	TestTrue(TEXT("At rest without a vehicle"), Cycle.GetIsAtRest());
	Cycle.Start(OutsideX, ParkX);
	TestTrue(TEXT("It gets to the welding"), Run(*this, Cycle, [&] { return Cycle.GetIsWelding(); }));
	TestEqual(TEXT("On its side"), Cycle.GetPose().GetRollDegrees(), RollDegrees);
	Cycle.Finish();
	TestTrue(TEXT("It comes out"), Run(*this, Cycle, [&] { return Cycle.GetIsOut(); }));
	TestEqual(TEXT("Level"), Cycle.GetPose().GetRollDegrees(), 0.0);
	Cycle.LoseVehicle();
	TestTrue(TEXT("Everything is at rest once it is gone"), Cycle.GetIsAtRest());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRepairBreakOffTest, "RTS.ShieldRail.RepairBay.BrokenOffAtAnyMoment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRepairBreakOffTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailRepairTests;
	for (int32 Index = 0; Index < static_cast<int32>(EMoment::Count); ++Index)
	{
		const EMoment Moment = static_cast<EMoment>(Index);
		const FString Name = FString::Printf(TEXT("Moment %d: "), Index);
		FShieldRailRepairCycle Ordered;
		Ordered.Start(OutsideX, ParkX);
		TestTrue(Name + TEXT("reached"), Run(*this, Ordered, [&] { return GetIsAt(Moment, Ordered); }));
		FShieldRailRepairCycle Lost = Ordered;
		Ordered.Finish();
		TestTrue(Name + TEXT("the vehicle comes out"), Run(*this, Ordered, [&] { return Ordered.GetIsOut(); }));
		TestEqual(Name + TEXT("level"), Ordered.GetPose().Roll, 0.0);

		Lost.LoseVehicle();
		TestTrue(Name + TEXT("the bay comes to rest without it"), Run(*this, Lost, [&]
		{
			// Without a vehicle nothing drives any more.
			return Lost.GetIsAtRest() || (Lost.GetPose().Roll <= 0.0 && Lost.GetPose().Clamps <= 0.0);
		}));
		Lost.Start(OutsideX, ParkX);
		TestTrue(Name + TEXT("the next one is served"), Run(*this, Lost, [&] { return Lost.GetIsWelding(); }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRepairWayOutTest, "RTS.ShieldRail.RepairBay.WaitsForItsWayOut",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRepairWayOutTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailRepairTests;
	FShieldRailRepairCycle Cycle;
	Cycle.Start(OutsideX, ParkX);
	Run(*this, Cycle, [&] { return Cycle.GetIsWelding(); });
	Cycle.Finish();
	Cycle.SetIsWayOutFree(false);
	TestFalse(TEXT("It stays while something is in the way"), Run(*this, Cycle, [&] { return Cycle.GetIsOut(); }));
	TestEqual(TEXT("It stands in the bay"), Cycle.GetPose().VehicleX, ParkX);
	Cycle.SetIsWayOutFree(true);
	TestTrue(TEXT("Then it comes out"), Run(*this, Cycle, [&] { return Cycle.GetIsOut(); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRepairFitTest, "RTS.ShieldRail.RepairBay.VehiclesInTheRings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRepairFitTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailRepairTests;
	// As measured on the Blueprints: BA-11, T-34/85, KV-1, IS-1, with their middles off the origin.
	const FShieldRailRepairHull Fitting[] = {
		MakeHull(FVector(537.0, 278.0, 277.0), FVector(0.0, 0.0, 135.0)),
		MakeHull(FVector(640.0, 359.0, 314.0), FVector(12.0, 3.0, 157.0)),
		MakeHull(FVector(741.0, 394.0, 300.0), FVector(-20.0, 0.0, 150.0)),
		MakeHull(FVector(738.0, 394.0, 355.0), FVector(0.0, 0.0, 178.0))
	};
	FShieldRailRepairPath Path;
	Path.Build([](double) { return -PlateHeight; });
	for (const FShieldRailRepairHull& Hull : Fitting)
	{
		const FString Name = Hull.Box.GetSize().ToCompactString();
		TestTrue(Name + TEXT(" fits"), Hull.GetFitsRings());
		for (double Roll = 0.0; Roll <= RollDegrees; Roll += 4.0)
		{
			for (const FVector& Corner : GetCorners(Hull, Path.GetVehiclePlace(Hull, Hull.GetParkX(), Roll)))
			{
				// The box is wider at the top than the vehicle; its lower corners are the real ones.
				const double Radius = FVector2D(Corner.Y, Corner.Z - Axis).Size();
				const bool bIsLow = Roll > 0.0 || Corner.Z < Axis;
				TestTrue(Name + TEXT(" stays above the plate"), Corner.Z > -1.0 || Radius < RingInside);
				TestTrue(Name + TEXT(" stays in its place"), Corner.X > HullBack - 1.0 && Corner.X < HullFront + 1.0);
				TestTrue(Name + TEXT(" clears the rings"), not bIsLow || Radius < RingInside + 1.0);
			}
		}
	}
	TestFalse(TEXT("A T-35 is too long"), MakeHull(FVector(1055.0, 404.0, 330.0)).GetFitsRings());
	TestFalse(TEXT("An IS-3 is too wide"), MakeHull(FVector(912.0, 521.0, 250.0)).GetFitsRings());
	TestFalse(TEXT("Nothing measured does not fit"), FShieldRailRepairHull().GetFitsRings());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRepairPathTest, "RTS.ShieldRail.RepairBay.WayOverTheRamp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRepairPathTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailRepairTests;
	constexpr double GroundHeight = -30.0;
	const FShieldRailRepairHull Hull = MakeHull(FVector(640.0, 359.0, 314.0), FVector(12.0, 3.0, 157.0));
	FShieldRailRepairPath Path;
	Path.Build([](double) { return GroundHeight; });
	TOptional<FTransform> Before;
	for (double X = Hull.GetOutsideX(); X >= Hull.GetParkX(); X -= 5.0)
	{
		const FTransform Place = Path.GetVehiclePlace(Hull, X, 0.0);
		for (const double End : {-1.0, 0.0, 1.0})
		{
			const FVector Track = Hull.Box.GetCenter() + FVector(End * Hull.GetHalfLength() * 0.8, 0.0, Hull.Box.Min.Z - Hull.Box.GetCenter().Z);
			const FVector Point = Place.TransformPosition(Track);
			if (Point.Z < Path.GetHeight(Point.X) - 4.0)
			{
				AddError(FString::Printf(TEXT("At %.0f the tracks are %.1f cm in the ground"), X, Path.GetHeight(Point.X) - Point.Z));
				return false;
			}
		}
		const FVector Step = Before.IsSet() ? Place.GetLocation() - Before->GetLocation() : FVector::ZeroVector;
		TestTrue(TEXT("It does not jump"), Step.Size() < 12.0);
		TestTrue(TEXT("It does not climb steeply"), FMath::Abs(Place.Rotator().Pitch) < 20.0);
		Before = Place;
	}
	const FTransform Outside = Path.GetVehiclePlace(Hull, Hull.GetOutsideX(), 0.0);
	TestTrue(TEXT("It ends level"), Outside.Rotator().IsNearlyZero(0.1));
	TestTrue(TEXT("It ends on the ground"), FMath::IsNearlyEqual(Outside.GetLocation().Z + Hull.Box.Min.Z, GroundHeight, 0.5));
	TestTrue(TEXT("It ends clear of the track"), Hull.GetOutsideX() - Hull.GetHalfLength() > TrackEnd);
	const FVector Top = Path.GetVehiclePlace(Hull, Hull.GetParkX(), RollDegrees).GetRotation().GetUpVector();
	TestTrue(TEXT("Its top leans towards the work stand"), Top.Y > 0.7);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRepairAssetsTest, "RTS.ShieldRail.RepairBay.AssetsExist",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRepairAssetsTest::RunTest(const FString& Parameters)
{
	for (const FSoftObjectPath& Asset : GetDefault<UShieldRailRepairSettings>()->GetAssets())
	{
		TestNotNull(Asset.ToString(), Asset.TryLoad());
	}
	return true;
}

#endif
