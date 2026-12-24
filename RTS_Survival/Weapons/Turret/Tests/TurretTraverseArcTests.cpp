// Copyright (C) Bas Blokzijl - All rights reserved.

// The limited traverse arc of an ordinary turret: which facing it takes for a target and which way it turns there.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace TurretTraverseArcTests
{
	FTurretTraverseArc MakeArc(const float MinYaw, const float MaxYaw)
	{
		FTurretTraverseArc Arc;
		Arc.bLimitTraverseArc = true;
		Arc.MinYaw = MinYaw;
		Arc.MaxYaw = MaxYaw;
		return Arc;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTurretTraverseArcTest, "RTS.Weapons.Turret.TraverseArc",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTurretTraverseArcTest::RunTest(const FString& Parameters)
{
	using namespace TurretTraverseArcTests;
	const FTurretTraverseArc FullCircle;
	TestEqual(TEXT("No limit keeps any yaw"), FullCircle.GetYawInsideArc(-170.f), -170.f);

	const FTurretTraverseArc LeftTurret = MakeArc(-165.f, 15.f);
	TestEqual(TEXT("Left turret keeps -100"), LeftTurret.GetYawInsideArc(-100.f), -100.f);
	TestEqual(TEXT("Left turret keeps 14"), LeftTurret.GetYawInsideArc(14.f), 14.f);
	TestEqual(TEXT("Left turret stops at 15 for 20"), LeftTurret.GetYawInsideArc(20.f), 15.f);
	TestEqual(TEXT("Left turret stops at -165 for -170"), LeftTurret.GetYawInsideArc(-170.f), -165.f);
	TestEqual(TEXT("Left turret takes the nearer end across 180"), LeftTurret.GetYawInsideArc(170.f), -165.f);

	const FTurretTraverseArc RightTurret = MakeArc(-15.f, 165.f);
	TestEqual(TEXT("Right turret keeps 100"), RightTurret.GetYawInsideArc(100.f), 100.f);
	TestEqual(TEXT("Right turret stops at -15 for -100"), RightTurret.GetYawInsideArc(-100.f), -15.f);

	// The shortest way from 140 to -140 leads through the closed side at 180; the turret has to pass the front.
	float Yaw = 140.f;
	float SmallestYawOffFront = 180.f;
	constexpr float StepDegrees = 10.f;
	constexpr int32 StepsNeeded = 28;
	for (int32 StepIndex = 0; StepIndex < StepsNeeded; ++StepIndex)
	{
		Yaw = FTurretTraverseArc::StepInsideArc(Yaw, -140.f, StepDegrees);
		SmallestYawOffFront = FMath::Min(SmallestYawOffFront, FMath::Abs(Yaw));
	}
	TestEqual(TEXT("The turn ends at the target"), Yaw, -140.f);
	TestTrue(TEXT("The turn passes the front"), SmallestYawOffFront < StepDegrees);
	return true;
}

#endif
