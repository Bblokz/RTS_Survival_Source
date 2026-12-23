#include "../Claims/CoopVehicleRescue.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Animation/SkeletalMeshActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "PhysicsEngine/BodyInstance.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleAvoidanceTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopVehicleRescueTest, "RTS.Coop.Enemy.VehicleRescue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** In a match the rescue logged success, but the hull's body stayed behind and pulled the tank back. */
bool FCoopVehicleRescueTest::RunTest(const FString& Parameters)
{
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Transient world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	// The chassis of the first tank seen standing at the station.
	auto* const Chassis = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/"
		"TrackBasedVehicle/Rus_Light/BT-7/Meshes/SK_BT-7_Tracks.SK_BT-7_Tracks"));
	auto* const Tank = World->SpawnActor<ASkeletalMeshActor>();
	if (not TestNotNull(TEXT("Chassis"), Chassis) || not TestNotNull(TEXT("Tank"), Tank))
	{
		return false;
	}
	auto* const Hull = Tank->GetSkeletalMeshComponent();
	Hull->SetMobility(EComponentMobility::Movable);
	Hull->SetSkeletalMesh(Chassis);
	Hull->SetCollisionProfileName(TEXT("PhysicsActor"));
	Hull->SetSimulatePhysics(true);
	const FBodyInstance* const Body = Hull->GetBodyInstance();
	if (not TestTrue(TEXT("The hull is simulated"), Body && Body->IsInstanceSimulatingPhysics()))
	{
		return false;
	}
	const FVector Before = Body->GetUnrealWorldTransform().GetLocation();
	const FVector Step(900., 300., 100.);
	// Shows why the rescue has its own way of moving: this is how it did it before.
	Tank->SetActorLocation(Tank->GetActorLocation() + Step, false, nullptr, ETeleportType::ResetPhysics);
	constexpr float Stayed = 1.f;
	TestEqual(TEXT("ResetPhysics leaves the body behind"), Body->GetUnrealWorldTransform().GetLocation(), Before, Stayed);
	Tank->SetActorLocation(Before, false, nullptr, ETeleportType::TeleportPhysics);
	TestTrue(TEXT("Moved"), FCoopVehicleRescue::Move(*Tank, Tank->GetActorLocation() + Step, FRotator::ZeroRotator));
	constexpr float ToleranceCm = 1.f;
	TestEqual(TEXT("The simulated body went along"), Body->GetUnrealWorldTransform().GetLocation() - Before, Step, ToleranceCm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParkedHullTest, "RTS.Coop.Enemy.ParkedHull",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Places and headings of an SU-76 that jammed against a dug-in T-34 at the station. */
bool FCoopParkedHullTest::RunTest(const FString& Parameters)
{
	const FVector2D Tank(-2548., 16145.);
	const FVector2D Guard(-2239., 15705.);
	const FVector2D Way = (FVector2D(-1995., 16302.) - Tank).GetSafeNormal();
	const FVector2D Right(-Way.Y, Way.X);
	constexpr float Reach = 780.f;
	constexpr float IntoTheGuard = -1.48f;
	TestTrue(TEXT("The guard takes up the left side"),
		RTSVehicleAvoidance::GetIsHullOnSide(Guard - Tank, Right, IntoTheGuard, Reach));
	TestFalse(TEXT("The right side is free of hulls"),
		RTSVehicleAvoidance::GetIsHullOnSide(Guard - Tank, Right, -IntoTheGuard, Reach));
	const FVector2D FarGuard = Guard + FVector2D(0., -Reach);
	TestFalse(TEXT("A hull out of reach does not count"),
		RTSVehicleAvoidance::GetIsHullOnSide(FarGuard - Tank, Right, IntoTheGuard, Reach));
	return true;
}
#endif
