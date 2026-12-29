// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Units/TeamWeapons/TowPhysics/TowedCarriageSolver.h"

namespace TowedCarriageTests
{
	constexpr float Frame = 1.f / 30.f;
	constexpr float HookHeight = 70.f;

	FTowedCarriageLayout MakeGun()
	{
		FTowedCarriageLayout Layout;
		FTowedCarriageAxle& Axle = Layout.Axles.AddDefaulted_GetRef();
		Axle.LeftBone = TEXT("L");
		Axle.RightBone = TEXT("R");
		Axle.LeftCentre = FVector(0.0, -78.0, 37.0);
		Axle.RightCentre = FVector(0.0, 78.0, 37.0);
		Axle.Radius = 37.f;
		Layout.TowEye = FVector(-230.0, 0.0, 30.0);
		Layout.CentreOfMass = FVector(-15.0, 0.0, 55.0);
		Layout.HullSize = FVector(300.0, 140.0, 90.0);
		return Layout;
	}

	FTowedCarriageLayout MakeWagon()
	{
		FTowedCarriageLayout Layout = MakeGun();
		Layout.TowEye = FVector(-340.0, 0.0, 50.0);
		Layout.CentreOfMass = FVector(10.0, 0.0, 90.0);
		Layout.DrawbarPlay = 40.f;
		Layout.Axles[0].LeftCentre.X = Layout.Axles[0].RightCentre.X = -245.0;
		Layout.Axles[0].Role = ETowedAxleRole::Steered;
		FTowedCarriageAxle Rear = Layout.Axles[0];
		Rear.LeftCentre.X = Rear.RightCentre.X = 275.0;
		Rear.Role = ETowedAxleRole::Fixed;
		Layout.Axles.Add(Rear);
		return Layout;
	}

	/** A truck without a body: the hook goes where the test says, and the ground is a formula. */
	struct FTow
	{
		explicit FTow(const FTowedCarriageLayout& Layout, TFunction<double(double, double)> InHeight)
			: Height(MoveTemp(InHeight))
		{
			Solver.Init(Layout, FTowedCarriageTuning());
			Hook = FVector(0.0, 0.0, Height(0.0, 0.0) + HookHeight);
			// The truck drives to +X, so the gun trails with its muzzle to -X.
			Solver.Place(Hook, FQuat(FVector::UpVector, UE_DOUBLE_PI));
			Drive(FVector::ZeroVector, 0.f, 2.f);
		}

		void Drive(const FVector& Velocity, const float YawRate, const float Seconds)
		{
			FVector Speed = Velocity;
			for (float Time = 0.f; Time < Seconds; Time += Frame)
			{
				Yaw += YawRate * Frame;
				Speed = Speed.RotateAngleAxisRad(YawRate * Frame, FVector::UpVector);
				FTowHookMotion Motion;
				Motion.Start = Hook;
				Hook += Speed * Frame;
				Hook.Z = Height(Hook.X, Hook.Y) + HookHeight;
				Motion.End = Hook;
				Motion.Backwards = FVector(-FMath::Cos(Yaw), -FMath::Sin(Yaw), 0.0);
				Motion.YawRate = YawRate;
				const FVector Before = Solver.GetBodyTransform().GetLocation();
				Solver.Step(Motion, Sample(), Frame);
				LargestJump = FMath::Max(LargestJump,
					((Solver.GetBodyTransform().GetLocation() - Before) - (Motion.End - Motion.Start)).Size());
				LargestAngle = FMath::Max(LargestAngle, FMath::Abs(Solver.GetYawAngle(Motion.Backwards)));
				Angle = Solver.GetYawAngle(Motion.Backwards);
				LowestUp = FMath::Min(LowestUp, Solver.GetBodyTransform().GetRotation().GetUpVector().Z);
				for (int32 Wheel = 0; Wheel < Solver.GetNumWheels(); ++Wheel)
				{
					const FVector Contact = Solver.GetWheelContact(Wheel);
					DeepestWheel = FMath::Max(DeepestWheel, Height(Contact.X, Contact.Y) - Contact.Z);
				}
			}
		}

		TArray<FTrackGroundSample> Sample() const
		{
			TArray<FTrackGroundSample> Samples;
			for (int32 Wheel = 0; Wheel < Solver.GetNumWheels(); ++Wheel)
			{
				const FVector Contact = Solver.GetWheelContact(Wheel);
				FTrackGroundSample& Ground = Samples.AddDefaulted_GetRef();
				Ground.bHasGround = true;
				Ground.Point = FVector(Contact.X, Contact.Y, Height(Contact.X, Contact.Y));
				Ground.Normal = FVector(Height(Contact.X - 1.0, Contact.Y) - Height(Contact.X + 1.0, Contact.Y),
					Height(Contact.X, Contact.Y - 1.0) - Height(Contact.X, Contact.Y + 1.0), 2.0).GetSafeNormal();
			}
			return Samples;
		}

		void ResetExtremes()
		{
			LargestJump = 0.0;
			LargestAngle = 0.f;
			DeepestWheel = 0.0;
			LowestUp = 1.0;
		}

		TFunction<double(double, double)> Height;
		FTowedCarriageSolver Solver;
		FVector Hook;
		double Yaw = 0.0;
		float Angle = 0.f;
		float LargestAngle = 0.f;
		double LargestJump = 0.0;
		double DeepestWheel = 0.0;
		double LowestUp = 1.0;
	};

	double Flat(double, double) { return 0.0; }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTowedCarriageRestTest, "RTS.TowPhysics.StandsOnItsWheels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FTowedCarriageRestTest::RunTest(const FString&)
{
	using namespace TowedCarriageTests;
	for (const FTowedCarriageLayout& Layout : {MakeGun(), MakeWagon()})
	{
		FTow Tow(Layout, &Flat);
		for (int32 Wheel = 0; Wheel < Tow.Solver.GetNumWheels(); ++Wheel)
		{
			TestNearlyEqual(TEXT("wheel on level ground"), Tow.Solver.GetWheelContact(Wheel).Z, 0.0, 1.5);
			TestNearlyEqual(TEXT("load at rest"), Tow.Solver.GetLoadShare(Wheel), 1.f, 0.15f);
		}
		TestTrue(TEXT("stands still"), Tow.Solver.GetVelocity().Size() < 1.0);
	}
	const auto Slope = [](const double X, const double Y) { return 0.25 * X + 0.15 * Y; };
	FTow Tow(MakeGun(), Slope);
	for (int32 Wheel = 0; Wheel < 2; ++Wheel)
	{
		const FVector Contact = Tow.Solver.GetWheelContact(Wheel);
		TestNearlyEqual(TEXT("wheel on a slope"), Contact.Z, Slope(Contact.X, Contact.Y), 3.0);
	}
	const FVector Before = Tow.Solver.GetBodyTransform().GetLocation();
	Tow.Drive(FVector::ZeroVector, 0.f, 5.f);
	TestTrue(TEXT("does not creep down"), FVector::Dist(Before, Tow.Solver.GetBodyTransform().GetLocation()) < 3.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTowedCarriageTurnTest, "RTS.TowPhysics.TrailsInTurns",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FTowedCarriageTurnTest::RunTest(const FString&)
{
	using namespace TowedCarriageTests;
	FTow Tow(MakeGun(), &Flat);
	// A circle with a radius of 8 m. A trailer that rolls without sliding hangs at asin(length / radius) to it.
	constexpr float Speed = 400.f;
	constexpr float Radius = 800.f;
	Tow.Drive(FVector(Speed, 0.0, 0.0), Speed / Radius, 8.f);
	TestNearlyEqual(TEXT("angle in the circle"), FMath::Abs(Tow.Angle), FMath::Asin(230.f / Radius), 0.05f);
	Tow.Drive(FVector(FMath::Cos(Tow.Yaw), FMath::Sin(Tow.Yaw), 0.0) * Speed, 0.f, 5.f);
	TestNearlyEqual(TEXT("straight again"), Tow.Angle, 0.f, 0.03f);

	Tow.ResetExtremes();
	Tow.Drive(FVector(-FMath::Cos(Tow.Yaw), -FMath::Sin(Tow.Yaw), 0.0) * 300.f, 0.05f, 6.f);
	TestTrue(TEXT("does not fold up in reverse"), Tow.LargestAngle < 0.35f);

	Tow.ResetExtremes();
	Tow.Drive(FVector::ZeroVector, 1.2f, 4.f);
	TestTrue(TEXT("trail stops against the truck"), Tow.LargestAngle < FMath::DegreesToRadians(70.f));

	FTow Wagon(MakeWagon(), &Flat);
	Wagon.Drive(FVector(Speed, 0.0, 0.0), Speed / Radius, 8.f);
	TestTrue(TEXT("wagon follows"), FMath::Abs(Wagon.Angle) > 0.2f && FMath::Abs(Wagon.Angle) < 0.9f);
	TestTrue(TEXT("front axle steers"), FMath::Abs(Wagon.Solver.GetSteerAngle()) > 0.1f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTowedCarriageBumpTest, "RTS.TowPhysics.RidesOverCraters",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FTowedCarriageBumpTest::RunTest(const FString&)
{
	using namespace TowedCarriageTests;
	// A field of craters, 40 cm deep and 3 m wide, under one wheel at a time.
	const auto Craters = [](const double X, const double Y)
	{
		return -20.0 * (1.0 - FMath::Cos(FMath::Max(X, 0.0) * UE_DOUBLE_TWO_PI / 300.0)) * (Y > 0.0 ? 1.0 : 0.2);
	};
	for (const FTowedCarriageLayout& Layout : {MakeGun(), MakeWagon()})
	{
		FTow Tow(Layout, Craters);
		Tow.ResetExtremes();
		Tow.Drive(FVector(500.0, 0.0, 0.0), 0.f, 8.f);
		TestTrue(FString::Printf(TEXT("wheel no deeper than its springs: %.1f"), Tow.DeepestWheel), Tow.DeepestWheel < 25.0);
		TestTrue(FString::Printf(TEXT("no jumps: %.1f"), Tow.LargestJump), Tow.LargestJump < 25.0);
		TestTrue(TEXT("stays upright"), Tow.Solver.GetBodyTransform().GetRotation().GetUpVector().Z > 0.85);
		TestFalse(TEXT("no broken numbers"), Tow.Solver.GetBodyTransform().ContainsNaN());
	}
	// A ledge of half a metre, and frames that take half a second.
	FTow Ledge(MakeGun(), [](const double X, double) { return X > 500.0 ? -50.0 : 0.0; });
	Ledge.Drive(FVector(800.0, 0.0, 0.0), 0.f, 3.f);
	TestFalse(TEXT("no broken numbers off a ledge"), Ledge.Solver.GetBodyTransform().ContainsNaN());
	TestNearlyEqual(TEXT("lands"), Ledge.Solver.GetWheelContact(0).Z, -50.0, 5.0);

	// Up the wall of a deep crater, steeper than any gun can stand, a little askew.
	FTow Wall(MakeGun(), [](const double X, const double Y) { return FMath::Clamp(X + 0.2 * Y - 300.0, 0.0, 150.0) * 4.0; });
	Wall.ResetExtremes();
	Wall.Drive(FVector(150.0, 20.0, 0.0), 0.f, 8.f);
	TestTrue(FString::Printf(TEXT("does not turn over on a wall: %.2f"), Wall.LowestUp), Wall.LowestUp > 0.45);
	TestTrue(FString::Printf(TEXT("does not swing round on a wall: %.2f"), Wall.LargestAngle), Wall.LargestAngle < 0.6f);
	return true;
}

#endif
