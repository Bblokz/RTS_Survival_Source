// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Units/Tanks/TrackedTank/RunningGear/SprungWheelAnimInstance.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/RunningGear/TrackLinkPath.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/RunningGear/TrackSuspensionSolver.h"

namespace TrackRunningGearTestsPrivate
{
	constexpr float StepSeconds = 0.01f;

	// Axles of the Tiger H1 mesh seen from the side.
	const TArray<FVector2f> TigerAxles = {
		{247.45f, 75.53f}, {181.19f, 53.14f}, {128.32f, 48.86f}, {75.16f, 48.86f}, {21.89f, 48.86f},
		{-30.87f, 48.86f}, {-84.55f, 48.86f}, {-136.89f, 48.86f}, {-190.99f, 48.86f}, {-250.19f, 54.37f}};

	FTrackAxle MakeAxle(const ETrackAxleRole Role, const float Radius)
	{
		FTrackAxle Axle;
		Axle.Role = Role;
		Axle.Radius = Radius;
		return Axle;
	}

	FTrackRunningGearLayout GetTigerLayout()
	{
		FTrackRunningGearLayout Layout;
		Layout.Axles.Add(MakeAxle(ETrackAxleRole::End, 40.2f));
		for (int32 AxleIndex = 1; AxleIndex < TigerAxles.Num() - 1; ++AxleIndex)
		{
			Layout.Axles.Add(MakeAxle(ETrackAxleRole::Road, 38.75f));
		}
		Layout.Axles.Add(MakeAxle(ETrackAxleRole::End, 34.2f));
		return Layout;
	}

	TArray<FVector> GetBothSides()
	{
		TArray<FVector> Axles;
		for (const float SideOffset : {-125.f, 125.f})
		{
			for (const FVector2f& Axle : TigerAxles)
			{
				Axles.Emplace(Axle.X, SideOffset, Axle.Y);
			}
		}
		return Axles;
	}

	FTrackRunningGearLayout GetEightWheelLayout()
	{
		FTrackRunningGearLayout Layout;
		Layout.LinksPerSide = 0;
		Layout.TrackThickness = 0.f;
		Layout.Axles.Init(MakeAxle(ETrackAxleRole::Steered, 55.9f), 4);
		return Layout;
	}

	TArray<FVector> GetEightWheelCentres(const double Scale)
	{
		TArray<FVector> Centres;
		for (const double SideOffset : {-108.0, 108.0})
		{
			for (const double AxleX : {210.0, 80.0, -50.0, -180.0})
			{
				Centres.Add(FVector(AxleX, SideOffset, 54.65) * Scale);
			}
		}
		return Centres;
	}

	/** A free hull on its springs, with the mass spread like a box of the Tiger's size. */
	struct FFreeHull
	{
		FTrackSuspensionSolver Solver;
		FTrackHullState State;
		FVector LocalCentreOfMass = FVector(8.f, 2.f, 50.f);
		FVector InertiaPerMass = FVector(9000.f, 28000.f, 35000.f);
		FTrackSuspensionResult LastResult;

		void Init()
		{
			Solver.Init(GetTigerLayout(), FTrackSuspensionTuning(), GetBothSides(), LocalCentreOfMass);
		}

		void Step(TFunctionRef<float(const FVector&)> GetGroundHeight, const FVector& GroundNormal = FVector::UpVector)
		{
			State.CentreOfMass = State.Location + State.Rotation.RotateVector(LocalCentreOfMass);
			TArray<FTrackGroundSample> Samples;
			for (int32 PointIndex = 0; PointIndex < Solver.GetNumPoints(); ++PointIndex)
			{
				FTrackGroundSample& Sample = Samples.AddDefaulted_GetRef();
				Sample.Point = State.Location + State.Rotation.RotateVector(Solver.GetContactPoint(PointIndex));
				Sample.Point.Z = GetGroundHeight(Sample.Point);
				Sample.Normal = GroundNormal;
				Sample.bHasGround = true;
			}
			LastResult = Solver.Solve(State, Samples);
			const FVector Gravity(0.f, 0.f, -FTrackSuspensionSolver::GravityAcceleration);
			// The parked grip balances gravity along the slope and the springs carry the normal load.
			const FVector NormalGravity = GroundNormal * FVector::DotProduct(Gravity, GroundNormal);
			State.LinearVelocity += (LastResult.ForcePerMass + NormalGravity) * StepSeconds;
			const FVector LocalTorque = State.Rotation.UnrotateVector(LastResult.TorquePerMass);
			State.AngularVelocity += State.Rotation.RotateVector(LocalTorque / InertiaPerMass) * StepSeconds;
			State.CentreOfMass += State.LinearVelocity * StepSeconds;
			State.Rotation = FQuat::MakeFromRotationVector(State.AngularVelocity * StepSeconds) * State.Rotation;
			State.Rotation.Normalize();
			State.Location = State.CentreOfMass - State.Rotation.RotateVector(LocalCentreOfMass);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrackLinkPathTest,
	"RTS.Vehicles.RunningGear.LinkPath",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTrackLinkPathTest::RunTest(const FString& Parameters)
{
	using namespace TrackRunningGearTestsPrivate;
	const FTrackRunningGearLayout Layout = GetTigerLayout();
	FTrackLoop Loop;
	RTSTrackLinkPath::BuildLoop(Layout, TigerAxles, Loop);
	const float Pitch = Loop.Length / Layout.LinksPerSide;
	AddInfo(FString::Printf(TEXT("loop=%.1f cm pitch=%.2f cm points=%d"), Loop.Length, Pitch, Loop.Points.Num()));
	TestTrue(TEXT("A Tiger link is about 13 cm"), Pitch > 11.f && Pitch < 14.f);

	// Every wheel at a different height, as on broken ground.
	TArray<FVector2f> BumpyAxles = TigerAxles;
	for (int32 AxleIndex = 1; AxleIndex < BumpyAxles.Num() - 1; ++AxleIndex)
	{
		BumpyAxles[AxleIndex].Y += AxleIndex % 2 == 0 ? Layout.MaxCompression : -Layout.MaxDroop;
	}
	for (const TArray<FVector2f>& Axles : {TigerAxles, BumpyAxles})
	{
		RTSTrackLinkPath::BuildLoop(Layout, Axles, Loop);
		const float LoopPitch = Loop.Length / Layout.LinksPerSide;
		TArray<FTrackLinkPose> Links;
		Links.SetNum(Layout.LinksPerSide);
		for (const double Travelled : {0.0, 7.0, -3.0, 5000.5, -98765.4})
		{
			RTSTrackLinkPath::PlaceLinks(Loop, Travelled, Links);
			float LargestGap = 0.f;
			float DeepestInWheel = 0.f;
			for (int32 LinkIndex = 0; LinkIndex < Links.Num(); ++LinkIndex)
			{
				const FTrackLinkPose& Link = Links[LinkIndex];
				const FTrackLinkPose& Next = Links[(LinkIndex + 1) % Links.Num()];
				LargestGap = FMath::Max(LargestGap, FVector2f::Distance(
					Link.Middle + Link.Direction * LoopPitch * 0.5f,
					Next.Middle - Next.Direction * LoopPitch * 0.5f));
				for (int32 AxleIndex = 0; AxleIndex < Axles.Num(); ++AxleIndex)
				{
					DeepestInWheel = FMath::Max(DeepestInWheel,
						Layout.GetTrackRadius(AxleIndex) - FVector2f::Distance(Link.Middle, Axles[AxleIndex]));
				}
			}
			TestTrue(FString::Printf(TEXT("Links stay joined (gap %.2f)"), LargestGap), LargestGap < 1.5f);
			TestTrue(FString::Printf(TEXT("Links stay out of the wheels (%.2f)"), DeepestInWheel), DeepestInWheel < 1.5f);
		}
	}

	RTSTrackLinkPath::BuildLoop(Layout, TigerAxles, Loop);
	TArray<FTrackLinkPose> Before;
	TArray<FTrackLinkPose> After;
	Before.SetNum(Layout.LinksPerSide);
	After.SetNum(Layout.LinksPerSide);
	RTSTrackLinkPath::PlaceLinks(Loop, 0.0, Before);
	RTSTrackLinkPath::PlaceLinks(Loop, 1.0, After);
	for (int32 LinkIndex = 0; LinkIndex < Before.Num(); ++LinkIndex)
	{
		const bool bIsOnGround = Before[LinkIndex].Middle.Y < 10.f;
		if (bIsOnGround && After[LinkIndex].Middle.X > Before[LinkIndex].Middle.X)
		{
			AddError(TEXT("Driving forward must carry the links on the ground to the back"));
			break;
		}
	}
	const FQuat4f Rotation = FTrackLinkPose{FVector2f::ZeroVector, FVector2f(0.6f, 0.8f)}.GetRotation();
	TestTrue(TEXT("Link points along its direction"),
		Rotation.RotateVector(FVector3f(1.f, 0.f, 0.f)).Equals(FVector3f(0.6f, 0.f, 0.8f), 0.001f));
	const FQuat4f BackRotation = FTrackLinkPose{FVector2f::ZeroVector, FVector2f(-0.6f, 0.8f)}.GetRotation();
	TestTrue(TEXT("Link points along its direction on the way back"),
		BackRotation.RotateVector(FVector3f(1.f, 0.f, 0.f)).Equals(FVector3f(-0.6f, 0.f, 0.8f), 0.001f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrackSuspensionSolverTest,
	"RTS.Vehicles.RunningGear.Suspension",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTrackSuspensionSolverTest::RunTest(const FString& Parameters)
{
	using namespace TrackRunningGearTestsPrivate;
	constexpr int32 SettleSteps = 500;
	const float RestHeight = -GetTigerLayout().GetAxleToGround(5) + 48.86f;
	const auto FlatGround = [](const FVector&) { return 0.f; };

	FFreeHull Hull;
	Hull.Init();
	Hull.State.Location.Z = 40.f;
	float LowestHeight = MAX_flt;
	for (int32 StepIndex = 0; StepIndex < SettleSteps; ++StepIndex)
	{
		Hull.Step(FlatGround);
		LowestHeight = FMath::Min(LowestHeight, static_cast<float>(Hull.State.Location.Z));
	}
	AddInfo(FString::Printf(TEXT("dropped 45 cm: lowest=%.1f rest=%.2f tilt=%.3f"),
		LowestHeight, Hull.State.Location.Z, Hull.State.Rotation.Rotator().Pitch));
	TestTrue(TEXT("Rests at the height it was drawn in"), FMath::Abs(Hull.State.Location.Z + RestHeight) < 0.5f);
	TestTrue(TEXT("Rests level"), Hull.State.Rotation.GetUpVector().Z > 0.99999f);
	TestTrue(TEXT("Comes to rest"), Hull.State.LinearVelocity.Size() < 0.1f);
	TestTrue(TEXT("The fall does not go through the ground"), LowestHeight > -RestHeight - 35.f);
	TestTrue(TEXT("Knows the ground is flat"), Hull.LastResult.GroundNormal.Z > 0.9999f);

	const auto Slope = [](const FVector& Point) { return static_cast<float>(Point.X * 0.2 + 100.0); };
	FFreeHull SlopeHull;
	SlopeHull.Init();
	SlopeHull.State.Location.Z = 110.f;
	SlopeHull.State.Rotation = FRotator(11.31f, 0.f, 0.f).Quaternion();
	for (int32 StepIndex = 0; StepIndex < SettleSteps / 5; ++StepIndex)
	{
		SlopeHull.Step(Slope);
	}
	const FVector ExpectedNormal = FVector(-0.2f, 0.f, 1.f).GetSafeNormal();
	TestTrue(TEXT("Finds the plane of a slope"),
		FVector::DotProduct(SlopeHull.LastResult.GroundNormal, ExpectedNormal) > 0.999f);

	// A dent under one front wheel: the hull must barely follow it, that is what the springs are for.
	const auto Dent = [](const FVector& Point) { return Point.X > 170.0 && Point.X < 200.0 && Point.Y < 0.0 ? -9.f : 0.f; };
	for (int32 StepIndex = 0; StepIndex < SettleSteps; ++StepIndex)
	{
		Hull.Step(Dent);
	}
	const FRotator DentTilt = Hull.State.Rotation.Rotator();
	AddInfo(FString::Printf(TEXT("dent: pitch=%.2f roll=%.2f"), DentTilt.Pitch, DentTilt.Roll));
	TestTrue(TEXT("One wheel in a dent hardly tilts the hull"),
		FMath::Abs(DentTilt.Pitch) < 1.5f && FMath::Abs(DentTilt.Roll) < 1.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrackPlacedHullTest,
	"RTS.Vehicles.RunningGear.PlacedHull",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTrackPlacedHullTest::RunTest(const FString& Parameters)
{
	using namespace TrackRunningGearTestsPrivate;
	// As a guest gets it: over the middle of a slope at the right height, but still level.
	FFreeHull Hull;
	Hull.Init();
	Hull.State.Location.Z = 100.f;
	const auto Slope = [](const FVector& Point) { return Point.X * 0.35 + Point.Y * 0.1 + 100.0; };
	const FVector ExpectedNormal = FVector(-0.35, -0.1, 1.0).GetSafeNormal();
	TArray<FTrackGroundSample> Samples;
	for (int32 PointIndex = 0; PointIndex < Hull.Solver.GetNumPoints(); ++PointIndex)
	{
		FTrackGroundSample& Sample = Samples.AddDefaulted_GetRef();
		Sample.Point = Hull.State.Location + Hull.Solver.GetContactPoint(PointIndex);
		Sample.Point.Z = Slope(Sample.Point);
		Sample.Normal = ExpectedNormal;
		Sample.bHasGround = true;
	}
	FVector Normal = FVector::UpVector;
	TestTrue(TEXT("Finds the slope under a level hull"),
		Hull.Solver.TryGetGroundPlane(Hull.State, Samples, false, Normal));
	TestTrue(TEXT("The plane is the slope"), FVector::DotProduct(Normal, ExpectedNormal) > 0.9999);

	// Leaning with the slope already, while the ground under one end is that of a pit.
	Hull.State.Rotation = FRotationMatrix::MakeFromZX(ExpectedNormal, FVector::ForwardVector).ToQuat();
	for (FTrackGroundSample& Sample : Samples)
	{
		Sample.Point.Z -= Sample.Point.X > 150.0 ? 140.0 : 0.0;
	}
	TestTrue(TEXT("Still finds a plane at a ledge"),
		Hull.Solver.TryGetGroundPlane(Hull.State, Samples, true, Normal));
	TestTrue(TEXT("Does not tip into the pit"), FVector::DotProduct(Normal, ExpectedNormal) > 0.999);

	for (FTrackGroundSample& Sample : Samples)
	{
		Sample.bHasGround = false;
	}
	const FVector LastNormal = Normal;
	TestFalse(TEXT("No plane without ground"), Hull.Solver.TryGetGroundPlane(Hull.State, Samples, false, Normal));
	TestEqual(TEXT("Leaves the normal alone then"), Normal, LastNormal);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrackGroundMemoryTest,
	"RTS.Vehicles.RunningGear.GroundMemory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTrackGroundMemoryTest::RunTest(const FString& Parameters)
{
	FTrackGroundMemory Memory;
	double Seconds = 0.0;
	TestNull(TEXT("Knows nothing at first"), Memory.FindNear(FVector::ZeroVector, 1000.f, -1.0, Seconds));
	for (int32 SpotIndex = 0; SpotIndex < 40; ++SpotIndex)
	{
		FTrackGroundSample Sample;
		Sample.Point = FVector(SpotIndex * 25.0, 0.0, SpotIndex);
		Memory.Remember(Sample, SpotIndex);
	}
	const FTrackGroundSample* const Found = Memory.FindNear(FVector(760.0, 0.0, 500.0), 15.f, 0.0, Seconds);
	TestTrue(TEXT("Finds the nearest spot, whatever the height"), Found != nullptr && Found->Point.Z == 30.0);
	TestEqual(TEXT("Tells when the spot was looked up"), Seconds, 30.0);
	TestNull(TEXT("A spot too far to the side does not count"),
		Memory.FindNear(FVector(760.0, 20.0, 0.0), 15.f, 0.0, Seconds));
	TestNull(TEXT("An old spot does not count"), Memory.FindNear(FVector(760.0, 0.0, 0.0), 15.f, 31.0, Seconds));
	TestNull(TEXT("Lets go of the oldest spots"), Memory.FindNear(FVector::ZeroVector, 15.f, -1.0, Seconds));

	FTrackGroundMemory WheelMemory;
	for (int32 SpotIndex = 0; SpotIndex <= 16; ++SpotIndex)
	{
		FTrackGroundSample Sample;
		Sample.Point = FVector(SpotIndex * 25.0, 0.0, 0.0);
		WheelMemory.Remember(Sample, SpotIndex * 0.05);
	}
	const FTrackGroundSample* const FollowingAxle = WheelMemory.FindNear(FVector(270.0, 0.0, 0.0), 15.f, 0.0, Seconds);
	TestTrue(TEXT("A wheel 130 cm behind the leader reuses the nearest 25 cm sample"),
		FollowingAxle && FollowingAxle->Point.X == 275.0);
	TestNull(TEXT("A wheel too far off the leader's path needs its own ray"),
		WheelMemory.FindNear(FVector(270.0, 20.0, 0.0), 15.f, 0.0, Seconds));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrackReturnRollerTest,
	"RTS.Vehicles.RunningGear.ReturnRollers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTrackReturnRollerTest::RunTest(const FString& Parameters)
{
	using namespace TrackRunningGearTestsPrivate;
	// The KV-1: six road wheels and three rollers, with a steered wheel in front as on a half-track.
	const TArray<FVector2f> Centres = {{299.f, 78.f}, {215.f, 36.f}, {118.f, 36.f}, {22.f, 36.f}, {-68.f, 34.f},
		{-157.f, 34.f}, {-237.f, 36.f}, {-317.f, 74.f}, {420.f, 45.f}, {149.f, 96.f}, {-40.f, 96.f}, {-221.f, 96.f}};
	FTrackRunningGearLayout Layout;
	for (int32 AxleIndex = 0; AxleIndex < Centres.Num(); ++AxleIndex)
	{
		const bool bIsEnd = AxleIndex == 0 || AxleIndex == 7;
		Layout.Axles.Add(AxleIndex == 8
			? MakeAxle(ETrackAxleRole::Steered, 45.f)
			: AxleIndex > 8
				? MakeAxle(ETrackAxleRole::ReturnRoller, 20.f)
				: MakeAxle(bIsEnd ? ETrackAxleRole::End : ETrackAxleRole::Road, bIsEnd ? 36.f : 32.f));
	}
	TestTrue(TEXT("The layout is valid"), Layout.GetIsValid());
	TestEqual(TEXT("Axles in the lower run"), Layout.GetNumLowerRunAxles(), 8);
	TestEqual(TEXT("Axles that meet the ground"), Layout.GetNumGroundAxles(), 9);
	FTrackLoop Loop;
	RTSTrackLinkPath::BuildLoop(Layout, Centres, Loop);
	float LowestUpperRun = MAX_flt;
	float FurthestForward = -MAX_flt;
	for (const FVector2f& Point : Loop.Points)
	{
		FurthestForward = FMath::Max(FurthestForward, Point.X);
		if (Point.Y > 80.f && FMath::Abs(Point.X) < 230.f)
		{
			LowestUpperRun = FMath::Min(LowestUpperRun, Point.Y);
		}
	}
	AddInfo(FString::Printf(TEXT("loop=%.1f lowest upper run=%.1f front=%.1f"), Loop.Length, LowestUpperRun, FurthestForward));
	TestTrue(TEXT("The upper run hangs just under the tops of the rollers"), LowestUpperRun > 105.f && LowestUpperRun < 118.f);
	TestTrue(TEXT("The steered wheel is outside the track"), FurthestForward < 345.f);
	const FTrackRunningGearLayout Large = Layout.GetScaled(1.4f);
	TestEqual(TEXT("Radius grows with the vehicle"), Large.GetTrackRadius(1), Layout.GetTrackRadius(1) * 1.4f, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSprungWheelLayoutTest,
	"RTS.Vehicles.RunningGear.WheeledLayout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSprungWheelLayoutTest::RunTest(const FString& Parameters)
{
	using namespace TrackRunningGearTestsPrivate;
	FTrackRunningGearLayout Layout = GetEightWheelLayout();
	TestTrue(TEXT("Zero links select the wheeled layout"), Layout.GetIsWheeled());
	TestTrue(TEXT("Four steered axles are valid without end axles"), Layout.GetIsValid());
	TestEqual(TEXT("Four axles have ground samples on each side"), Layout.GetNumGroundAxles(), 4);
	TestEqual(TEXT("All-steered layout has no lower run axles"), Layout.GetNumLowerRunAxles(), 0);
	FTrackLoop Loop;
	const FVector2f Centres[] = {{210.f, 0.f}, {80.f, 0.f}, {-50.f, 0.f}, {-180.f, 0.f}};
	RTSTrackLinkPath::BuildLoop(Layout, MakeArrayView(Centres), Loop);
	TestTrue(TEXT("The all-steered hull has no track loop"), Loop.Points.IsEmpty());
	RTSTrackLinkPath::PlaceLinks(Loop, 100.0, TArrayView<FTrackLinkPose>());

	constexpr float Scale = 1.4f;
	const FTrackRunningGearLayout Larger = Layout.GetScaled(Scale);
	TestTrue(TEXT("Scaling retains a valid wheeled layout"), Larger.GetIsWheeled() && Larger.GetIsValid());
	TestEqual(TEXT("Tyre radius scales"), Larger.GetAxleToGround(0), Layout.Axles[0].Radius * Scale, 0.001f);
	TestEqual(TEXT("Suspension travel scales"), Larger.MaxDroop, Layout.MaxDroop * Scale, 0.001f);
	TestEqual(TEXT("Steering lock stays the same"), Larger.MaxSteerAngle, Layout.MaxSteerAngle);

	Layout.Axles[0].Role = ETrackAxleRole::Road;
	TestTrue(TEXT("Road axles can precede steered axles"), Layout.GetIsValid());
	Layout.Axles.Swap(0, 1);
	TestFalse(TEXT("Road axles cannot follow steered axles"), Layout.GetIsValid());
	Layout.Axles[1].Role = ETrackAxleRole::Steered;
	Layout.Axles[0].Role = ETrackAxleRole::End;
	TestFalse(TEXT("Wheeled layouts have no track end axles"), Layout.GetIsValid());
	Layout.Axles[0].Role = ETrackAxleRole::ReturnRoller;
	TestFalse(TEXT("Wheeled layouts have no return rollers"), Layout.GetIsValid());
	Layout = GetEightWheelLayout();
	Layout.Axles.SetNum(2);
	TestTrue(TEXT("Two axles are enough"), Layout.GetIsValid());
	Layout.Axles.SetNum(1);
	TestFalse(TEXT("One axle is too few"), Layout.GetIsValid());
	Layout = GetEightWheelLayout();
	Layout.TrackThickness = 4.f;
	TestFalse(TEXT("Wheeled layouts have zero track thickness"), Layout.GetIsValid());
	Layout.TrackThickness = 0.f;
	Layout.Axles[0].Radius = 0.f;
	TestFalse(TEXT("A tyre needs a positive radius"), Layout.GetIsValid());
	Layout = GetEightWheelLayout();
	Layout.LinksPerSide = -1;
	TestFalse(TEXT("Negative link count is invalid"), Layout.GetIsWheeled() || Layout.GetIsValid());

	const FTrackRunningGearLayout Tracked = GetTigerLayout();
	TestTrue(TEXT("A tracked layout with links and both ends is still valid"),
		not Tracked.GetIsWheeled() && Tracked.GetIsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSprungWheelSteeringTest,
	"RTS.Vehicles.RunningGear.WheelSteering",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSprungWheelSteeringTest::RunTest(const FString& Parameters)
{
	const double AllSteered[] = {210.0, 80.0, -50.0, -180.0};
	const double Mixed[] = {80.0, -50.0, -180.0, 210.0};
	TestEqual(TEXT("All-steered pivot lies between the first and last axles"),
		FSprungWheelMotion::GetPivotX(MakeArrayView(AllSteered), 0), 15.0);
	TestEqual(TEXT("Mixed pivot is at the mean of the three Road axles"),
		FSprungWheelMotion::GetPivotX(MakeArrayView(Mixed), 3), -50.0);

	constexpr float Lock = 0.55f;
	const FVector2D FrontLeft(195.0, -108.0);
	const FVector2D FrontRight(195.0, 108.0);
	const FVector2D RearRight(-195.0, 108.0);
	const FSprungWheelMotion Forward{FVector2D(50.0, 0.0), 0.1};
	const float FrontInner = Forward.GetSteerAngle(FrontRight, Lock, 0.f);
	const float FrontOuter = Forward.GetSteerAngle(FrontLeft, Lock, 0.f);
	TestTrue(TEXT("The front steers right on a right turn and the inner wheel steers more"),
		FrontInner > FrontOuter && FrontOuter > 0.f);
	TestTrue(TEXT("The rear steers left on a right turn"), Forward.GetSteerAngle(RearRight, Lock, 0.f) < 0.f);

	const FSprungWheelMotion Reverse{FVector2D(-50.0, 0.0), Forward.Yaw};
	const float ReverseInner = Reverse.GetSteerAngle(FrontLeft, Lock, 0.f);
	const float ReverseOuter = Reverse.GetSteerAngle(FrontRight, Lock, 0.f);
	TestTrue(TEXT("In reverse the front steers left and the inner wheel is on the other side"),
		ReverseInner < ReverseOuter && ReverseOuter < 0.f);
	TestTrue(TEXT("In reverse the rear steers right"), Reverse.GetSteerAngle(RearRight, Lock, 0.f) > 0.f);

	for (const double Drift : {-0.01, 0.0, 0.01})
	{
		const FSprungWheelMotion Pivot{FVector2D(Drift, 0.0), 0.01};
		TestEqual(TEXT("Front wheels keep right lock through a pivot"), Pivot.GetSteerAngle(FrontRight, Lock, 0.f), Lock);
		TestEqual(TEXT("An axle near the pivot still holds lock"), Pivot.GetSteerAngle(FVector2D(65.0, -108.0), Lock, 0.f), Lock);
		TestEqual(TEXT("Rear wheels keep left lock through a pivot"), Pivot.GetSteerAngle(RearRight, Lock, 0.f), -Lock);
	}
	const FSprungWheelMotion Parked{FVector2D(0.01, 0.0), 0.00001};
	TestEqual(TEXT("A parked wheel keeps its last angle"), Parked.GetSteerAngle(FrontRight, Lock, FrontInner), FrontInner);
	const FSprungWheelMotion TightTurn{FVector2D(0.5, 0.0), 0.06};
	TestEqual(TEXT("The inner wheel holds lock when its forward component crosses zero"),
		TightTurn.GetSteerAngle(FrontRight, Lock, 0.f), Lock);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSprungWheelRollTest,
	"RTS.Vehicles.RunningGear.WheelRoll",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSprungWheelRollTest::RunTest(const FString& Parameters)
{
	const FSprungWheelMotion Turn{FVector2D(50.0, 0.0), 0.1};
	const FVector2D Outer(195.0, -108.0);
	const FVector2D Inner(195.0, 108.0);
	TestEqual(TEXT("Outer rigid wheel rolls 60.8 cm"), Turn.GetRolledDistance(Outer, 0.f), 60.8, 0.001);
	TestEqual(TEXT("Inner rigid wheel rolls 39.2 cm"), Turn.GetRolledDistance(Inner, 0.f), 39.2, 0.001);

	const float Angle = Turn.GetSteerAngle(Inner, 0.55f, 0.f);
	const double Expected = FVector2D(39.2, 19.5).Size();
	TestEqual(TEXT("The steered wheel rolls along its own arc"), Turn.GetRolledDistance(Inner, Angle), Expected, 0.001);
	const FSprungWheelMotion Reverse{FVector2D(-50.0, 0.0), -0.1};
	TestEqual(TEXT("Reversing along the same curve unwinds the spin"), Reverse.GetRolledDistance(Inner, Angle), -Expected, 0.001);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSprungWheelSuspensionTest,
	"RTS.Vehicles.RunningGear.WheelSuspension",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSprungWheelSuspensionTest::RunTest(const FString& Parameters)
{
	using namespace TrackRunningGearTestsPrivate;
	constexpr int32 SettleSteps = 500;
	const FTrackSuspensionTuning Tuning;
	const FTrackRunningGearLayout Layout = GetEightWheelLayout();
	FFreeHull FlatHull;
	FlatHull.Solver.Init(Layout, Tuning, GetEightWheelCentres(1.0), FlatHull.LocalCentreOfMass);
	FlatHull.State.Location.Z = 30.0;
	for (int32 StepIndex = 0; StepIndex < SettleSteps; ++StepIndex)
	{
		FlatHull.Step([](const FVector&) { return 0.f; });
	}
	TestEqual(TEXT("All eight wheels carry the level hull"), FlatHull.LastResult.NumLoadedWheels, 8);
	TestTrue(TEXT("The hull settles level at its mesh ride height"),
		FlatHull.State.Rotation.GetUpVector().Z > 0.99999 && FMath::Abs(FlatHull.State.Location.Z - 1.25) < 0.5);
	TestTrue(TEXT("The flat hull comes to rest with its weight on the springs"),
		FlatHull.State.LinearVelocity.Size() < 0.1 && FlatHull.LastResult.ForcePerMass.Equals(
			FVector::UpVector * FTrackSuspensionSolver::GravityAcceleration, 0.5));

	constexpr float Scale = 1.4f;
	const FVector SlopeNormal = FVector(-0.2, 0.0, 1.0).GetSafeNormal();
	const auto SlopeHeight = [](const FVector& Point) { return static_cast<float>(Point.X * 0.2 + 100.0); };
	FFreeHull SlopeHull;
	SlopeHull.LocalCentreOfMass *= Scale;
	SlopeHull.Solver.Init(Layout.GetScaled(Scale), Tuning, GetEightWheelCentres(Scale), SlopeHull.LocalCentreOfMass);
	SlopeHull.State.Location.Z = 120.0;
	SlopeHull.State.Rotation = FRotationMatrix::MakeFromZX(SlopeNormal, FVector::ForwardVector).ToQuat();
	for (int32 StepIndex = 0; StepIndex < SettleSteps; ++StepIndex)
	{
		SlopeHull.Step(SlopeHeight, SlopeNormal);
	}
	TestEqual(TEXT("All eight wheels carry the scaled hull on the slope"), SlopeHull.LastResult.NumLoadedWheels, 8);
	TestTrue(TEXT("The slope plane is fitted and the hull settles along it"), SlopeHull.LastResult.bHasGroundPlane &&
		SlopeHull.LastResult.GroundNormal.Equals(SlopeNormal, 0.001) &&
		FVector::DotProduct(SlopeHull.State.Rotation.GetUpVector(), SlopeNormal) > 0.99999);
	const FVector NormalLoad = SlopeNormal * (FTrackSuspensionSolver::GravityAcceleration * SlopeNormal.Z);
	TestTrue(TEXT("The slope hull comes to rest with the springs carrying the normal load"),
		SlopeHull.State.LinearVelocity.Size() < 0.1 && SlopeHull.LastResult.ForcePerMass.Equals(NormalLoad, 0.5));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
