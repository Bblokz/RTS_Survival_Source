// Copyright (C) Bas Blokzijl - All rights reserved.

// The crane of the repair truck: which way it turns, and a load that swings out and comes to rest.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/RTSComponents/AOEBehaviourComponent/RadiusAOEBehaviourComponent/RepairAura/RepairCrane/RepairCraneMotion.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRepairCraneMotionTest, "RTS.Units.BreakthroughVariants.RepairCraneMotion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRepairCraneMotionTest::RunTest(const FString& Parameters)
{
	using namespace RepairCraneMotion;
	constexpr float MinAngle = 58.f;
	constexpr float Tolerance = 0.01f;
	TestEqual(TEXT("Straight behind"), GetSlewAngleTowards(FVector2D(-100.0, 0.0), MinAngle), 180.f, Tolerance);
	TestEqual(TEXT("Right side"), GetSlewAngleTowards(FVector2D(0.0, 100.0), MinAngle), 90.f, Tolerance);
	TestEqual(TEXT("Left side"), GetSlewAngleTowards(FVector2D(0.0, -100.0), MinAngle), 270.f, Tolerance);
	TestEqual(TEXT("In front, a little right"), GetSlewAngleTowards(FVector2D(100.0, 1.0), MinAngle), 58.f, Tolerance);
	TestEqual(TEXT("In front, a little left"), GetSlewAngleTowards(FVector2D(100.0, -1.0), MinAngle), 302.f, Tolerance);

	float Angle = 300.f;
	bool bPassedBehind = false;
	for (int32 Frame = 0; Frame < 1200; ++Frame)
	{
		Angle = StepSlew(Angle, 60.f, 24.f, 1.f / 60.f);
		bPassedBehind |= FMath::IsNearlyEqual(Angle, 180.f, 1.f);
	}
	TestEqual(TEXT("Arrives on the other side"), Angle, 60.f, Tolerance);
	TestTrue(TEXT("Goes round behind the truck"), bPassedBehind);

	constexpr float Rope = 60.f;
	constexpr float Damping = 1.4f;
	constexpr float MaxSwing = 4.f;
	constexpr float FrameSeconds = 1.f / 60.f;
	FRepairCraneSwing Swing;
	Swing.Advance(FVector2D::ZeroVector, FrameSeconds, Rope, Damping, MaxSwing);
	TestTrue(TEXT("Hangs still at first"), Swing.GetIsAtRest());
	double TipX = 0.0;
	double LargestOffset = 0.0;
	for (int32 Frame = 0; Frame < 60; ++Frame)
	{
		TipX += 5.0;
		Swing.Advance(FVector2D(TipX, 0.0), FrameSeconds, Rope, Damping, MaxSwing);
		LargestOffset = FMath::Max(LargestOffset, Swing.GetOffset().Size());
	}
	const double Limit = Rope * FMath::Sin(FMath::DegreesToRadians(MaxSwing));
	TestTrue(TEXT("Swings when the truck starts"), LargestOffset > 1.0);
	TestTrue(TEXT("Never past its limit"), LargestOffset <= Limit + Tolerance);
	for (int32 Frame = 0; Frame < 900; ++Frame)
	{
		Swing.Advance(FVector2D(TipX, 0.0), FrameSeconds, Rope, Damping, MaxSwing);
	}
	TestTrue(TEXT("Comes to rest"), Swing.GetIsAtRest());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
