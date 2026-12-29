// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailHarvestCartSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailWheelArm.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailDepot.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailMenus.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"

namespace ShieldRailHarvestCartTests
{
	constexpr double TickSeconds = 1.0 / 30.0;

	/** Ticks until the machine is at a step. @return How long that took; negative when it never came. */
	double RunUntil(FShieldRailWheelArm& Arm, const EShieldRailWheelStep Step, const double Longest = 60.0)
	{
		for (double Seconds = 0.0; Seconds < Longest; Seconds += TickSeconds)
		{
			if (Arm.GetStep() == Step)
			{
				return Seconds;
			}
			Arm.Tick(TickSeconds);
		}
		return -1.0;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailWheelReachTest, "RTS.ShieldRail.HarvestCart.Reach",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailWheelReachTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailWheelLayout;
	const double Largest = FShieldRailWheelArm::GetLargestReach();
	int32 Reached = 0;
	for (double Angle = -180.0; Angle < 180.0; Angle += 5.0)
	{
		for (double Distance = 100.0; Distance < Largest + 300.0; Distance += 50.0)
		{
			const FVector2D Target = FVector2D(PivotAlong, 0.0) + FVector2D(Distance, 0.0).GetRotated(Angle);
			const TOptional<FShieldRailWheelPose> Pose = FShieldRailWheelArm::FindPose(Target);
			if (not Pose.IsSet())
			{
				continue;
			}
			++Reached;
			const FVector Hub = Pose->GetHub();
			const FString Where = FString::Printf(TEXT(" at %.0f degrees, %.0f away"), Angle, Distance);
			TestTrue(TEXT("The rim gets to the ore") + Where, FVector2D::Distance(FVector2D(Hub), Target) < WheelRadius + 1.0);
			TestTrue(TEXT("The boom is long enough") + Where, Pose->Slide >= 0.0 && Pose->Slide <= LongestSlide);
			TestTrue(TEXT("The wheel is clear of the car") + Where, FMath::Abs(Hub.Y) > 230.0);
			TestTrue(TEXT("The hub is where it was asked") + Where, FMath::IsNearlyEqual(Hub.Z, DiggingHubHeight, 0.1));
		}
	}
	TestTrue(TEXT("It reaches a good part of the ground beside the track"), Reached > 100);
	TestTrue(TEXT("Left of the track"), FShieldRailWheelArm::FindPose(FVector2D(0.0, 700.0)).IsSet());
	TestTrue(TEXT("Right of the track"), FShieldRailWheelArm::FindPose(FVector2D(0.0, -700.0)).IsSet());
	TestFalse(TEXT("Not on the track before it"), FShieldRailWheelArm::FindPose(FVector2D(700.0, 0.0)).IsSet());
	TestFalse(TEXT("Not too far"), FShieldRailWheelArm::FindPose(FVector2D(0.0, Largest + 50.0)).IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailWheelMotionTest, "RTS.ShieldRail.HarvestCart.Motion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailWheelMotionTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailHarvestCartTests;
	FShieldRailWheelArm Arm;
	Arm.Tick(1.0);
	TestTrue(TEXT("Without work it stays stowed"), Arm.GetIsStowed());
	Arm.DigAt(FVector2D(900.0, 0.0));
	Arm.Tick(1.0);
	TestTrue(TEXT("What it cannot reach does not wake it"), Arm.GetIsStowed());
	Arm.DigAt(FVector2D(0.0, 800.0));
	const double Out = RunUntil(Arm, EShieldRailWheelStep::Dig);
	TestTrue(TEXT("It starts to dig"), Out > 0.0 && Out < 20.0);
	TestTrue(TEXT("On its jacks"), FMath::IsNearlyEqual(Arm.GetPose().Jacks, 1.0, 0.01));
	const double Turn = Arm.GetPose().Turn;
	for (int32 Tick = 0; Tick < 300; ++Tick)
	{
		const FVector Before = Arm.GetPose().GetHub();
		Arm.Tick(TickSeconds);
		TestTrue(TEXT("It goes on digging"), Arm.GetIsDigging());
		TestTrue(TEXT("The wheel does not jump"), FVector::Dist(Before, Arm.GetPose().GetHub()) < 8.0);
	}
	TestFalse(TEXT("The wheel turns"), FMath::IsNearlyEqual(Turn, Arm.GetPose().Turn, 1.0));
	Arm.DigAt(FVector2D(0.0, -800.0));
	TestFalse(TEXT("It does not dig on the way to the other side"), Arm.GetIsDigging());
	Arm.Tick(TickSeconds);
	bool bIsLow = false;
	while (Arm.GetStep() != EShieldRailWheelStep::Dig && Arm.GetPose().Yaw < 200.0)
	{
		Arm.Tick(TickSeconds);
		const FVector Hub = Arm.GetPose().GetHub();
		bIsLow |= FMath::Abs(Hub.Y) < 200.0 && Hub.Z < ShieldRailWheelLayout::StowedHubHeight - 1.0;
	}
	TestFalse(TEXT("It goes over the car, not through it"), bIsLow);
	TestTrue(TEXT("It digs on the other side"), Arm.GetPose().GetHub().Y < -230.0);
	Arm.Stow();
	const double In = RunUntil(Arm, EShieldRailWheelStep::Stowed);
	TestTrue(TEXT("It comes home"), In > 0.0 && In < 25.0);
	TestTrue(TEXT("Along the car, as it was"), FMath::IsNearlyZero(Arm.GetPose().Yaw, 0.01) &&
	         FMath::IsNearlyZero(Arm.GetPose().Slide, 0.01) && FMath::IsNearlyZero(Arm.GetPose().Jacks, 0.01));
	TestTrue(TEXT("The wheel lies where the hall has room for it"),
	         FMath::IsNearlyEqual(Arm.GetPose().HubHeight, ShieldRailWheelLayout::StowedHubHeight, 0.1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailWheelRecallTest, "RTS.ShieldRail.HarvestCart.Recall",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailWheelRecallTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailHarvestCartTests;
	// Called home at any moment, also in between, it always ends stowed and can go out again.
	for (double After = 0.1; After < 16.0; After += 0.7)
	{
		FShieldRailWheelArm Arm;
		Arm.DigAt(FVector2D(200.0, 750.0));
		for (double Seconds = 0.0; Seconds < After; Seconds += TickSeconds)
		{
			Arm.Tick(TickSeconds);
		}
		Arm.Stow();
		const FString When = FString::Printf(TEXT(" when called home after %.1f s"), After);
		TestTrue(TEXT("It comes home") + When, RunUntil(Arm, EShieldRailWheelStep::Stowed) >= 0.0);
		TestTrue(TEXT("In one piece") + When, FMath::IsNearlyZero(Arm.GetPose().Yaw, 0.01) &&
		         FMath::IsNearlyZero(Arm.GetPose().Slide, 0.01));
		Arm.DigAt(FVector2D(200.0, 750.0));
		TestTrue(TEXT("It digs again") + When, RunUntil(Arm, EShieldRailWheelStep::Dig) > 0.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailWheelRulesTest, "RTS.ShieldRail.HarvestCart.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailWheelRulesTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailWheelRules;
	const FTransform Car(FRotator(0.0, 90.0, 0.0), FVector(1000.0, 2000.0, 100.0));
	const auto Beside = [&Car](const double Along, const double Across, const double Up = 0.0)
	{
		return Car.TransformPositionNoScale(FVector(Along, Across, Up));
	};
	const TArray<FShieldRailOre> Ore = {
		{Beside(0.0, 3000.0), 5000}, {Beside(0.0, 800.0), 300}, {Beside(0.0, -650.0), 200}, {Beside(0.0, 600.0), 0},
		{Beside(0.0, 600.0, 600.0), 900}
	};
	TestEqual(TEXT("The nearest that has something left, on its own level"), FindOre(Car, Ore), 2);
	TestEqual(TEXT("All that it can get to"), GetAmountInReach(Car, Ore), 500);
	TestEqual(TEXT("Nothing to dig"), FindOre(Car, {}), static_cast<int32>(INDEX_NONE));

	const FTransform Poor(FRotator::ZeroRotator, FVector(0.0, 0.0, 0.0));
	const FTransform Rich(FRotator::ZeroRotator, FVector(9000.0, 0.0, 0.0));
	const TArray<FTransform> Places = {Poor, Rich, FTransform(FVector(4000.0, 0.0, 0.0))};
	const TArray<FShieldRailOre> Fields = {{FVector(0.0, 700.0, 0.0), 100}, {FVector(9000.0, 700.0, 0.0), 5000}};
	TestEqual(TEXT("It goes where the most is"), FindBestPlace(Places, Fields, 900, FVector::ZeroVector), 1);
	TestEqual(TEXT("With little room the way counts"), FindBestPlace(Places, Fields, 50, FVector::ZeroVector), 0);
	TestEqual(TEXT("No place has ore"), FindBestPlace({Places[2]}, Fields, 900, FVector::ZeroVector),
	          static_cast<int32>(INDEX_NONE));

	double Debt = 0.0;
	int32 Dug = 0;
	for (int32 Tick = 0; Tick < 3000; ++Tick)
	{
		Debt += 0.37;
		Dug += TakeWholePart(Debt);
	}
	TestTrue(TEXT("Rounding loses nothing"), FMath::Abs(Dug - 1110) <= 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailHarvestCartMenuTest, "RTS.ShieldRail.HarvestCart.Menu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailHarvestCartMenuTest::RunTest(const FString& Parameters)
{
	constexpr EBuildingExpansionType Type = EBuildingExpansionType::BTX_RusRailWheelCart;
	TMap<ERTSResourceType, int32> Costs;
	TestTrue(TEXT("It is a cart"), ShieldRailDepot::GetItem(Type) == EShieldRailDepotItem::WheelCart);
	TestTrue(TEXT("It has a price"), ShieldRailDepot::TryGetCosts(Type, Costs) && Costs.Num() == 2);
	TestTrue(TEXT("It takes a while to build"), ShieldRailDepot::GetBuildSeconds(Type) > 0.f);
	TestTrue(TEXT("It is for sale"), ShieldRailMenus::GetDepotEntries().Contains(Type));
	TestEqual(TEXT("Its name for the tables"), Global_GetBxpTypeEnumAsString(Type), FString(TEXT("BTX_RusRailWheelCart")));

	const UShieldRailHarvestCartSettings& Settings = *GetDefault<UShieldRailHarvestCartSettings>();
	const TArray<FSoftObjectPath> Listed = GetDefault<UShieldRailSettings>()->GetAssets();
	for (const FSoftObjectPath& Asset : Settings.GetAssets())
	{
		TestTrue(TEXT("It exists: ") + Asset.ToString(), FPackageName::DoesPackageExist(Asset.GetLongPackageName()));
		TestTrue(TEXT("It is cooked: ") + Asset.ToString(), Listed.Contains(Asset));
	}
	TestTrue(TEXT("Its gun stands where the model has a seat for it"), Settings.Car.TurretOffset.Equals(
		         ShieldRailWheelLayout::TurretSeat + FVector(ShieldRailWheelLayout::PivotAlong, 0.0, 0.0), 0.1));
	return true;
}

#endif
