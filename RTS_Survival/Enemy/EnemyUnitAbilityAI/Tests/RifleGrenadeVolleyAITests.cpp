// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "RTS_Survival/Enemy/EnemyUnitAbilityAI/EnemyUnitAbilityAIComponent.h"
#include "RTS_Survival/Enemy/EnemyUnitAbilityAI/EnemyUnitAbilityAISettings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/RifleGrenade/RifleGrenadeBalance.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRifleGrenadeVolleyAITest, "RTS.EnemyAI.RifleGrenadeVolley",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace RifleGrenadeVolleyAITestPrivate
{
	ATankMaster* SpawnTankOf(UWorld& World, const int32 Player)
	{
		ATankMaster* Tank = World.SpawnActorDeferred<ATankMaster>(ATankMaster::StaticClass(), FTransform::Identity);
		// Deferred tanks have no registered root; supply one for deterministic locations.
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
		Owner->SetOwningPlayerRuntime(Player);
		return Tank;
	}
}

bool FRifleGrenadeVolleyAITest::RunTest(const FString& Parameters)
{
	using namespace RifleGrenadeVolleyAITestPrivate;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ATankMaster* PlayerTank = SpawnTankOf(*World, RTSPlayers::HumanPlayer);
	ATankMaster* EnemyKitTank = SpawnTankOf(*World, RTSPlayers::FirstAIPlayer);
	UEnemyUnitAbilityAIComponent* AI = NewObject<UEnemyUnitAbilityAIComponent>(EnemyKitTank);
	const UEnemyUnitAbilityAISettings& Settings = *GetDefault<UEnemyUnitAbilityAISettings>();

	FEnemyAbilityUnitContext Context;
	Context.UnitActor = EnemyKitTank;
	Context.CombatTarget = PlayerTank;
	Context.bIsOnHoldPosition = true;
	const float Range = RifleGrenadeBalance::VolleyFireRange;
	const float Radius = RifleGrenadeBalance::AntiPersonnelRadius;
	FVector Aim = FVector::ZeroVector;
	auto CanAim = [&]()
	{
		return AI->TryFindRifleGrenadeVolleyAim(Context, Range, Radius, Settings, Aim);
	};

	EnemyKitTank->SetActorLocation(FVector(Range * 0.6f, 0.f, 0.f));
	TestTrue(TEXT("Volley at the player vehicle it fights"), CanAim());
	TestTrue(TEXT("Aimed at the vehicle: shaped charges"), Aim.Equals(PlayerTank->GetActorLocation()));

	EnemyKitTank->SetActorLocation(FVector(Range * 1.2f, 0.f, 0.f));
	TestFalse(TEXT("Holding position: no volley beyond range"), CanAim());
	Context.bIsOnHoldPosition = false;
	TestEqual(TEXT("Free to move: drives into range within the walk margin"), CanAim(),
	          1.2f <= Settings.GrenadeWalkRangeMultiplier);
	EnemyKitTank->SetActorLocation(FVector(Range * (Settings.GrenadeWalkRangeMultiplier + 0.2f), 0.f, 0.f));
	TestFalse(TEXT("No volley far beyond the walk margin"), CanAim());

	EnemyKitTank->SetActorLocation(FVector(Range * 0.6f, 0.f, 0.f));
	FEnemyGrenadeTargetClaim Claim;
	Claim.Location = PlayerTank->GetActorLocation();
	Claim.Radius = Radius;
	Claim.ExpireSeconds = TNumericLimits<float>::Max();
	AI->M_GrenadeClaims.Add(Claim);
	TestFalse(TEXT("No volley on a spot another grenade claimed"), CanAim());
	AI->M_GrenadeClaims.Reset();
	TestTrue(TEXT("Volley again once the claim is gone"), CanAim());

	AActor* Building = World->SpawnActor<AActor>();
	Building->SetRootComponent(NewObject<USceneComponent>(Building));
	Building->GetRootComponent()->RegisterComponent();
	Context.CombatTarget = Building;
	TestFalse(TEXT("No volley at a structure"), CanAim());

	Context.CombatTarget = PlayerTank;
	PlayerTank->FindComponentByClass<URTSComponent>()->SetOwningPlayerRuntime(RTSPlayers::FirstAIPlayer);
	TestFalse(TEXT("No volley at a friendly vehicle"), CanAim());
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

#endif
