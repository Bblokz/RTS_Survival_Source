// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "RTS_Survival/Enemy/EnemyUnitAbilityAI/EnemyUnitAbilityAIComponent.h"
#include "RTS_Survival/Enemy/EnemyUnitAbilityAI/EnemyAbilityUsageProfiles.h"
#include "RTS_Survival/Enemy/EnemyUnitAbilityAI/EnemyUnitAbilityAISettings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVehicleMolotovAITest, "RTS.EnemyAI.VehicleMolotov",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVehicleMolotovAITest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ATankMaster* Tank = World->SpawnActorDeferred<ATankMaster>(ATankMaster::StaticClass(), FTransform::Identity);
	// Deferred tanks have no registered movement root. Supply one for deterministic location and yaw changes.
	Tank->SetRootComponent(NewObject<USceneComponent>(Tank));
	Tank->GetRootComponent()->RegisterComponent();
	URTSComponent* Owner = Tank->FindComponentByClass<URTSComponent>();
	if (not IsValid(Owner))
	{
		Owner = NewObject<URTSComponent>(Tank);
	}
	// Deferred tanks have not cached their components in PostInitializeComponents yet.
	FindFProperty<FObjectProperty>(AHpPawnMaster::StaticClass(), TEXT("RTSComponent"))
		->SetObjectPropertyValue_InContainer(Tank, Owner);
	Owner->SetOwningPlayerRuntime(RTSPlayers::HumanPlayer);
	TestTrue(TEXT("Player tank is hostile to enemy AI"),
	         FRTSPlayers::IsActorHostileToPlayer(Tank, RTSPlayers::FirstAIPlayer));
	AActor* Squad = World->SpawnActor<AActor>();
	Squad->SetRootComponent(NewObject<USceneComponent>(Squad));
	Squad->GetRootComponent()->RegisterComponent();
	UGrenadeComponent* Grenade = NewObject<UGrenadeComponent>(Squad);
	Grenade->ConfigureVehicleMolotov();
	const auto Usage = FEnemyAbilityUsageProfiles::GetGrenadeUsage(Grenade->GetGrenadeAbilityType());
	TestTrue(TEXT("Vehicle only"), Usage == EEnemyGrenadeUsage::AntiArmor);
	TestEqual(TEXT("Cooldown seconds"), Grenade->M_Settings.Cooldown, 60.f);
	TestEqual(TEXT("Single impact"), Grenade->M_Settings.Damage, 100.f);
	TestNotNull(TEXT("Bottle"), Grenade->M_Settings.GrenadeMesh.Get());
	TestNotNull(TEXT("Flame"), Grenade->M_Settings.ExplosionEffect.Get());

	UEnemyUnitAbilityAIComponent* AI = NewObject<UEnemyUnitAbilityAIComponent>(Squad);
	FEnemyAbilityUnitContext Context;
	Context.UnitActor = Squad;
	Context.CombatTarget = Tank;
	Context.bIsOnHoldPosition = true;
	FVector Aim = FVector::ZeroVector;
	EEnemyGrenadeRejection Reason{};
	auto CanAim = [&]()
	{
		return AI->TryFindGrenadeAimLocation(Context, *Grenade, Usage, *GetDefault<UEnemyUnitAbilityAISettings>(),
		                                     Aim, Reason);
	};
	const FTransform Hull = Tank->GetActorTransform();
	const float Range = Grenade->GetThrowRange();
	const FVector Rear = UGrenadeComponent::GetVehicleMolotovApproach(Hull, Range);
	Squad->SetActorLocation(Rear);
	TestTrue(TEXT("Enemy AI can target player tank from rear"), CanAim());
	TestTrue(TEXT("Aim is on player tank"), Aim.Equals(Tank->GetActorLocation()));
	for (const float Angle : {-31.f, -30.f, 30.f, 31.f, 180.f})
	{
		Squad->SetActorLocation(Rear.RotateAngleAxis(Angle, FVector::UpVector));
		TestEqual(FString::Printf(TEXT("Holding position at %.0f degrees"), Angle), CanAim(), FMath::Abs(Angle) <= 30.f);
	}
	Context.bIsOnHoldPosition = false;
	TestTrue(TEXT("Mobile squad can order a flank"), CanAim());

	Squad->SetActorLocation(Rear);
	UGrenadeComponent* Regular = NewObject<UGrenadeComponent>(Squad);
	Regular->M_Settings.GrenadeAbility = EGrenadeAbilityType::RusMolotov;
	const auto RegularUsage = FEnemyAbilityUsageProfiles::GetGrenadeUsage(Regular->GetGrenadeAbilityType());
	TestTrue(TEXT("Regular Molotov targets infantry"), RegularUsage == EEnemyGrenadeUsage::AntiInfantry);
	TestFalse(TEXT("Regular Molotov rejects player tank"),
	          AI->TryFindGrenadeAimLocation(Context, *Regular, RegularUsage,
	                                        *GetDefault<UEnemyUnitAbilityAISettings>(), Aim, Reason));
	TestTrue(TEXT("Rejected because target is armor"), Reason == EEnemyGrenadeRejection::WrongTargetKind);

	TestTrue(TEXT("Can start in range"), CanAim());
	Grenade->M_OwningPlayer = RTSPlayers::FirstAIPlayer;
	Grenade->M_ThrowSequenceState.TargetVehicle = Tank;
	const FVector Forward = Hull.GetRotation().GetForwardVector();
	for (const float Distance : {0.5f, 1.f, 3.f})
	{
		Tank->SetActorLocation(Hull.GetLocation() + Forward * Range * Distance);
		TestTrue(TEXT("Tank moved beyond original range"), FVector::Dist2D(Rear, Tank->GetActorLocation()) > Range);
		TestTrue(TEXT("Committed throw stays valid as tank drives away"), Grenade->CanReleaseAtVehicle(Rear));
	}
	TestFalse(TEXT("AI cannot start a new throw this far away"), CanAim());
	Tank->SetActorRotation((-Forward).Rotation());
	TestFalse(TEXT("Tank turning around prevents release"), Grenade->CanReleaseAtVehicle(Rear));
	Tank->SetActorTransform(Hull);
	Owner->SetOwningPlayerRuntime(RTSPlayers::FirstAIPlayer);
	TestFalse(TEXT("Cannot release at a captured tank"), Grenade->CanReleaseAtVehicle(Rear));
	TestFalse(TEXT("Reject captured tank"), CanAim());
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

#endif
