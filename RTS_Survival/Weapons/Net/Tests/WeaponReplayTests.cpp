// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Weapons/Net/WeaponReplayMath.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSWeaponFlightTest, "RTS.Net.Weapons.Flight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSWeaponFlightTest::RunTest(const FString& Parameters)
{
	using namespace RTSWeaponReplay;
	const FVector Start(50, -20, 200);
	const FVector Velocity(100, 20, 500);
	constexpr double Gravity = -1000;
	const FVector Apex = Position(Start, Velocity, Gravity, 0.5);
	TestEqual(TEXT("Host arc at apex"), Apex, FVector(100, -10, 325));
	const FVector AtImpact = Position(Apex, FVector(100, 20, 0), Gravity, 0.5);
	TestEqual(TEXT("Late join and two half steps agree"), AtImpact, Position(Start, Velocity, Gravity, 1));
	const double Stop = StopTime(20, 1250);
	TestEqual(TEXT("No extrapolation past fuse"), DrawTime(22, Stop), 21.25);
	TestEqual(TEXT("Still in flight"), DrawTime(21, Stop), 21.0);
	TestFalse(TEXT("At grace boundary"), Expired(22.25, Stop));
	TestTrue(TEXT("Lost impact retires shell"), Expired(22.26, Stop));
	TestTrue(TEXT("No fuse is not an immediate expiration"), StopTime(20, 0) > Stop);
	TestTrue(TEXT("Wait for resend"), HoldImpact(false, 0.299, HoldSeconds));
	TestFalse(TEXT("Deadline plays orphan"), HoldImpact(false, 0.3, HoldSeconds));
	TestFalse(TEXT("Resend releases hit immediately"), HoldImpact(true, 0.01, HoldSeconds));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSWeaponCourseTest, "RTS.Net.Weapons.Course",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSWeaponCourseTest::RunTest(const FString& Parameters)
{
	using enum ERTSNetShellResult;
	using namespace RTSWeaponReplay;
	for (const auto Result : {Bounced, PassedWall, OverPenetrated})
	{
		FRTSNetShellImpact Hit;
		Hit.ShotId = 19;
		Hit.Position = FVector(100, 200, 300);
		Hit.Normal = FVector::UpVector;
		Hit.NewDirection = FRotator(20, -145, 0);
		Hit.Result = Result;
		Hit.Surface = 3;
		Hit.Flags = 33;
		FRTSNetEvent Event;
		FRTSNetShellImpact Copy;
		if (not TestTrue(TEXT("Encode continuation"), FRTSNetEventWire::Impact(Hit, Event))
			|| not TestTrue(TEXT("Decode continuation"), FRTSNetEventWire::ReadImpact(Event, Copy)))
		{
			return false;
		}
		TestTrue(TEXT("Keep the same shell"), Continues(Copy.Result) && Copy.ShotId == Hit.ShotId);
		TestTrue(TEXT("Outgoing course survives quantization"), Hit.NewDirection.Equals(Copy.NewDirection, 0.02));
		TestTrue(TEXT("Material and plate flags survive"), Copy.Surface == Hit.Surface && Copy.Flags == Hit.Flags);
	}
	for (const auto Result : {Shattered, ShieldAbsorbed, Penetrated, ExplodedActor, ExplodedGround, AirBurst, Faded})
	{
		TestFalse(TEXT("Return to pool"), Continues(Result));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSWeaponBurstTest, "RTS.Net.Weapons.BurstAndAim",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSWeaponBurstTest::RunTest(const FString& Parameters)
{
	using namespace RTSWeaponReplay;
	TestEqual(TEXT("Single round"), FirstRound(1, 0.f, 0.1f), 0);
	TestEqual(TEXT("Begin at the current round"), FirstRound(4, 0.05f, 0.11f), 2);
	TestEqual(TEXT("Elapsed burst stays quiet"), FirstRound(4, 0.05f, 0.25f), 4);
	TestFalse(TEXT("Yaw wraps at north"), CorrectYaw(359, 2));
	TestFalse(TEXT("At tolerance"), CorrectYaw(10, 18));
	TestTrue(TEXT("Drift beyond tolerance"), CorrectYaw(-5, 5));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSWeaponLateTest, "RTS.Net.Weapons.LateLaunch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSWeaponLateTest::RunTest(const FString& Parameters)
{
	FRTSNetShellLaunch Launch;
	Launch.Kind = ERTSNetShellKind::Arced;
	Launch.ShotId = 31;
	Launch.Position = FVector(-320.5, 616.2, 148.9);
	Launch.Direction = FRotator(42.15, -57.27, 0);
	Launch.Speed = 4200.8;
	Launch.FlightMs = 1800;
	FRTSNetShellLaunch Copy;
	FRTSNetEvent Event;
	if (not FRTSNetEventWire::Launch(Launch, Event) || not FRTSNetEventWire::ReadLaunch(Event, Copy))
	{
		AddError(TEXT("Arced launch failed to round trip"));
		return false;
	}
	const FVector Error = (Copy.Position - Launch.Position).GetAbs();
	TestTrue(TEXT("Half a grid cell"), Error.X <= 1 && Error.Y <= 1 && Error.Z <= 2);
	TestTrue(TEXT("Angle precision"), Copy.Direction.Equals(Launch.Direction, 0.006));
	TestTrue(TEXT("Speed precision"), FMath::Abs(Copy.Speed - Launch.Speed) <= 1);
	constexpr double Gravity = -980;
	constexpr double Duration = 1.8;
	const FVector Initial = Copy.Direction.Vector() * Copy.Speed;
	const FVector Expected = RTSWeaponReplay::Position(Launch.Position, Launch.Direction.Vector() * Launch.Speed, Gravity, Duration);
	for (const double Late : {0.0, 0.03, 0.12})
	{
		const FVector Start = RTSWeaponReplay::Position(Copy.Position, Initial, Gravity, Late);
		const FVector Velocity = Initial + FVector::UpVector * Gravity * Late;
		const FVector End = RTSWeaponReplay::Position(Start, Velocity, Gravity, Duration - Late);
		TestTrue(TEXT("Late copy within five centimetres"), FVector::Dist(Expected, End) <= 5);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSWeaponMountTest, "RTS.Net.Weapons.Mount",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSWeaponMountTest::RunTest(const FString& Parameters)
{
	using namespace RTSWeaponReplay;
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::MountAim;
	Event.Address.Id = 42;
	FRTSNetAddress Target;
	Target.Kind = ERTSNetAddressKind::Runtime;
	Target.Id = 4;
	constexpr uint8 Index = 1;
	auto Out = MakeArrayView(Event.Body);
	Event.Size = uint8(PackAim(Out, ActorGoal, Target, FVector::ZeroVector, 11.25f, false, false));
	Event.Body[0] |= Index;
	TestTrue(TEXT("Valid mount"), FRTSNetEventWire::Valid(Event));
	TestTrue(TEXT("Model vector 89 12 08"), Event.Size == 3 && Event.Body[0] == 0x89 &&
		Event.Body[1] == 0x12 && Event.Body[2] == 8);
	const FRTSNetEvent Previous = Event;
	Event.Size = uint8(PackAim(Out, ActorGoal, Target, FVector::ZeroVector, 90.f, false, false));
	Event.Body[0] |= Index;
	TestTrue(TEXT("Same goal prefix while turning"), Event.Size == 3 &&
		FMemory::Memcmp(Previous.Body, Event.Body, 2) == 0 && Previous.Body[2] != Event.Body[2]);
	Event.Size = uint8(PackAim(Out, PointGoal, {}, FVector(50, 20, 100), 0.f, true, true));
	TestTrue(TEXT("Loop and alignment with point"), Event.Size == 9 && (Event.Body[0] & Loop) &&
		(Event.Body[0] & Aligned) && FRTSNetEventWire::Valid(Event));
	TestEqual(TEXT("Short destination rejected"), PackAim(Out.Left(1), PointGoal, {}, FVector::ZeroVector,
		0.f, false, false), 0);
	return true;
}

#endif
