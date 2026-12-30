// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/Navigation/NavigationTypes.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/ClimbableRuinComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/ClimbableRuinSubsystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/RuinWalkMeshComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleField.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

namespace ClimbableRuinTests
{
	constexpr float FloorZ = 360.f;

	FWallHoleField MakeWall()
	{
		FWallHoleField Field;
		constexpr float Thickness = 60.f;
		constexpr float TexelSize = 6.f;
		constexpr int32 MaxTexels = 512;
		Field.Init({FVector2D(0., -600.), FVector2D(0., 600.)}, Thickness, 0.f, 800.f, TexelSize, MaxTexels);
		return Field;
	}

	FClimbableRuinZone MakeFloor()
	{
		FClimbableRuinZone Floor;
		Floor.StandBox = FBox(FVector(-350., -300., FloorZ), FVector(-30., 300., FloorZ));
		Floor.Supports = {FVector2D(300., 900.)};
		Floor.SupportZ = FloorZ - 20.f;
		return Floor;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClimbableRuinSupportTest, "RTS.Environment.ClimbableRuin.SupportShare",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FClimbableRuinSupportTest::RunTest(const FString&)
{
	using namespace ClimbableRuinTests;
	FWallHoleField Field = MakeWall();
	const FClimbableRuinZone Floor = MakeFloor();
	TestEqual(TEXT("an intact wall holds all"), UClimbableRuinComponent::GetLostSupportShare(Field, Floor), 0.f);
	constexpr bool bFront = true;
	Field.AddHole({450.f, 340.f, 70.f, 70.f}, bFront);
	TestTrue(TEXT("one shell hole does not bring a floor down"), UClimbableRuinComponent::GetLostSupportShare(Field, Floor) < 0.35f);
	FWallHoleFieldBreach Breach;
	Breach.UMin = 400.f;
	Breach.UMax = 850.f;
	Breach.GroundZ = 0.f;
	Breach.HullHeight = 300.f;
	Breach.TopCollapse = 1.f;
	Breach.VSlope = 0.15f;
	Breach.EdgeBand = 110.f;
	Field.AddBreach(Breach);
	TestTrue(TEXT("a tank's gap does"), UClimbableRuinComponent::GetLostSupportShare(Field, Floor) > 0.35f);
	FClimbableRuinZone Stairs;
	TestEqual(TEXT("stairs without a wall lose nothing"), UClimbableRuinComponent::GetLostSupportShare(Field, Stairs), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClimbableRuinOrderTest, "RTS.Environment.ClimbableRuin.FallOrder",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FClimbableRuinOrderTest::RunTest(const FString&)
{
	// Stairs, first floor, upper stairs, second floor; the upper floor takes the lower one along, and round again.
	TArray<FClimbableRuinZone> Zones;
	Zones.SetNum(4);
	Zones[0].FallsWith = {1};
	Zones[1].FallsWith = {0, 2};
	Zones[2].FallsWith = {3};
	Zones[3].FallsWith = {1, 9};
	const TArray<int32> FromStairs = UClimbableRuinComponent::GetFallOrder(Zones, 0);
	TestEqual(TEXT("everything over the stairs comes down once"), FromStairs, TArray<int32>({0, 1, 2, 3}));
	TestEqual(TEXT("the top starts with itself"), UClimbableRuinComponent::GetFallOrder(Zones, 3)[0], 3);
	TestEqual(TEXT("no such zone"), UClimbableRuinComponent::GetFallOrder(Zones, 7).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClimbableRuinStandingTest, "RTS.Environment.ClimbableRuin.StandingOnZone",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FClimbableRuinStandingTest::RunTest(const FString&)
{
	using namespace ClimbableRuinTests;
	constexpr float Deadly = 150.f;
	const FClimbableRuinZone Floor = MakeFloor();
	TestTrue(TEXT("on the floor"), UClimbableRuinComponent::GetIsStandingOnZone(Floor, FVector(-100., 0., 362.), Deadly));
	TestFalse(TEXT("under the floor"), UClimbableRuinComponent::GetIsStandingOnZone(Floor, FVector(-100., 0., 2.), Deadly));
	TestFalse(TEXT("one storey higher"), UClimbableRuinComponent::GetIsStandingOnZone(Floor, FVector(-100., 0., 722.), Deadly));
	TestFalse(TEXT("beside it"), UClimbableRuinComponent::GetIsStandingOnZone(Floor, FVector(-100., 480., 362.), Deadly));
	FClimbableRuinZone Stairs;
	Stairs.StandBox = FBox(FVector(-200., 0., 0.), FVector(-40., 500., FloorZ));
	TestFalse(TEXT("on the lowest steps he only drops"), UClimbableRuinComponent::GetIsStandingOnZone(Stairs, FVector(-100., 60., 60.), Deadly));
	TestTrue(TEXT("high on the stairs"), UClimbableRuinComponent::GetIsStandingOnZone(Stairs, FVector(-100., 400., 290.), Deadly));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClimbableRuinShooterTest, "RTS.Environment.ClimbableRuin.ShotFromFloor",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FClimbableRuinShooterTest::RunTest(const FString&)
{
	using namespace ClimbableRuinTests;
	constexpr float Upstairs = 150.f;
	const FClimbableRuinZone Floor = MakeFloor();
	// At a window: the muzzle is already out over the street.
	const FVector DownToStreet = FVector(1., 0., -0.4).GetSafeNormal();
	const auto GetIsShotFromFloor = [&](const double MuzzleZ)
	{
		return UClimbableRuinComponent::GetIsStandingOnZone(
			Floor, UClimbableRuinSubsystem::GetFeetOfShooter(FVector(10., 0., MuzzleZ), DownToStreet), Upstairs);
	};
	TestTrue(TEXT("standing at the window"), GetIsShotFromFloor(FloorZ + 155.));
	TestTrue(TEXT("kneeling behind the sill"), GetIsShotFromFloor(FloorZ + 95.));
	TestFalse(TEXT("standing in the yard below"), GetIsShotFromFloor(155.));
	TestFalse(TEXT("one storey higher"), GetIsShotFromFloor(2. * FloorZ + 155.));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClimbableRuinWalkMeshTest, "RTS.Environment.ClimbableRuin.WalkMeshIsForInfantry",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FClimbableRuinWalkMeshTest::RunTest(const FString&)
{
	const FNavDataConfig Soldier(35.f, 144.f);
	const FNavDataConfig LightTank(120.f, 180.f);
	const FNavDataConfig HeavyTank(200.f, 300.f);
	TestTrue(TEXT("soldiers"), URuinWalkMeshComponent::GetIsInfantryNavigation(&Soldier));
	TestFalse(TEXT("light tanks"), URuinWalkMeshComponent::GetIsInfantryNavigation(&LightTank));
	TestFalse(TEXT("heavy tanks"), URuinWalkMeshComponent::GetIsInfantryNavigation(&HeavyTank));
	const URuinWalkMeshComponent* const Walk = GetDefault<URuinWalkMeshComponent>();
	TestTrue(TEXT("no physics shape for a chassis to strike"), Walk->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
	TestTrue(TEXT("carries the player's soldiers"), Walk->GetCollisionResponseToChannel(COLLISION_OBJ_PLAYER) == ECR_Block);
	TestTrue(TEXT("carries the enemy's soldiers"), Walk->GetCollisionResponseToChannel(COLLISION_OBJ_ENEMY) == ECR_Block);
	TestTrue(TEXT("a click lands on it"), Walk->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block);
	TestTrue(TEXT("no ground for vehicles and falling pieces"), Walk->GetCollisionResponseToChannel(COLLISION_TRACE_LANDSCAPE) == ECR_Ignore);
	TestTrue(TEXT("shells pass"), Walk->GetCollisionResponseToChannel(COLLISION_TRACE_ENEMY) == ECR_Ignore
	         && Walk->GetCollisionResponseToChannel(COLLISION_OBJ_PROJECTILE) == ECR_Ignore);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClimbableRuinStepsTest, "RTS.Environment.ClimbableRuin.NobodyStaysOnTheSteps",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FClimbableRuinStepsTest::RunTest(const FString& Parameters)
{
	// The second flight and the second floor of C4.
	FClimbableRuinZone Stairs;
	Stairs.StandBox = FBox(FVector(-500.0, -110.0, 360.0), FVector(-320.0, 390.0, 720.0));
	FClimbableRuinZone Floor;
	Floor.StandBox = FBox(FVector(-500.0, -270.0, 720.0), FVector(-30.0, 540.0, 720.0));
	const FVector HalfWayUp(-418.0, 119.0, 575.0);
	TestTrue(TEXT("Half-way up is on the steps"), UClimbableRuinComponent::GetIsOnStepsOfZone(Stairs, HalfWayUp));
	TestFalse(TEXT("The floor below the stairs is not"), UClimbableRuinComponent::GetIsOnStepsOfZone(Stairs, FVector(-400.0, 300.0, 365.0)));
	TestFalse(TEXT("Nor is the floor above them"), UClimbableRuinComponent::GetIsOnStepsOfZone(Stairs, FVector(-370.0, -80.0, 720.0)));
	TestFalse(TEXT("Nor what is beside them"), UClimbableRuinComponent::GetIsOnStepsOfZone(Stairs, FVector(-237.0, 160.0, 575.0)));
	TestFalse(TEXT("A floor has no steps"), UClimbableRuinComponent::GetIsOnStepsOfZone(Floor, FVector(-237.0, 160.0, 720.0)));
	return true;
}

#endif
