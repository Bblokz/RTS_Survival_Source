// Copyright (C) Bas Blokzijl - All rights reserved.

// -FieldDefenseValidateMGTower: the MG tower (BTX_GerTwinMG42Pit since 2026-12-15), see BuildingMGTower.

#include "FieldDefenseTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/CameraActor.h"
#include "EngineUtils.h"
#include "Components/ChildActorComponent.h"
#include "NavigationSystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpBonuses/MGTowerRange/BehaviourWeaponMGTowerRange.h"
#include "RTS_Survival/Game/GameState/BxpDataHelpers/BxpWeaponRangeHelpers.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicDeployAnimation/NomadicDeployAnimationComponent.h"
#include "RTS_Survival/Weapons/BulletStream/WeaponStateBulletStream.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSMGTowerTest, Log, All);

namespace FieldDefenseMGTowerTestPrivate
{
	const FTrainingOption MGTowerOption(EAllUnitType::UNType_BuildingExpansion,
	                                    static_cast<uint8>(EBuildingExpansionType::BTX_GerTwinMG42Pit));
	const TCHAR* const TowerClassFragment = TEXT("Ger_BXP_GerMGTower");
	const TCHAR* const TowerMeshName = TEXT("SM_GerMGTower");
	// Paused this far into the build; the deploy may lead the last sync by the lead window, then must stand.
	constexpr float PauseAtProgress = 0.3f;
	constexpr float PauseSettleSeconds = 1.6f;
	constexpr float PauseHoldSeconds = 2.f;
	constexpr float HeldProgressTolerance = 0.002f;
	constexpr float CancelAtProgress = 0.15f;
	constexpr float CancelCleanupSeconds = 1.5f;
	constexpr int32 ExpectedMGs = 3;
	constexpr float ExpectedRangeMlt = 3.f;
	constexpr float RangeMltTolerance = 0.15f;
	constexpr int32 PlayerOne = 1;
	// The enemy stands this far beyond the HQ, on the line from the tower through the HQ.
	constexpr float EnemyBeyondHQCm = 1500.f;
	const TCHAR* const EnemySquadClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_ArmoredMosin.Rus_Squad_ArmoredMosin_C");
	constexpr float FiringTimeoutSeconds = 30.f;
	// Time on target before the firing capture, so the streams are in the air.
	constexpr float FiringCaptureDelaySeconds = 0.7f;
	// After the first hit the step watches a little longer, then ends.
	constexpr float FiringWatchSeconds = 4.f;

	enum EMGTowerStep : int32
	{
		PlaceTower = 0,
		WaitForConstruction,
		PauseHoldsDeploy,
		WaitForBuilt,
		CheckBuilt,
		SideView,
		SpawnEnemyBehindHQ,
		WatchFiringOverHQ,
		CancelSecond
	};

	UNomadicDeployAnimationComponent* FindDeployComponent(const ABuildingExpansion& Tower)
	{
		return Tower.FindComponentByClass<UNomadicDeployAnimationComponent>();
	}

	ACPPTurretsMaster* FindTurret(const ABuildingExpansion& Tower)
	{
		TArray<UChildActorComponent*> Children;
		Tower.GetComponents<UChildActorComponent>(Children);
		for (const UChildActorComponent* Child : Children)
		{
			if (ACPPTurretsMaster* Turret = Cast<ACPPTurretsMaster>(Child->GetChildActor()))
			{
				return Turret;
			}
		}
		return nullptr;
	}
}

UStaticMeshComponent* UFieldDefenseTestSubsystem::FindMGTowerDeployMesh(const ABuildingExpansion& Tower)
{
	TArray<UStaticMeshComponent*> Meshes;
	Tower.GetComponents<UStaticMeshComponent>(Meshes);
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (IsValid(Mesh) && IsValid(Mesh->GetStaticMesh()) && Mesh->GetStaticMesh()->GetName().EndsWith(TEXT("_Deploy")))
		{
			return Mesh;
		}
	}
	return nullptr;
}

float UFieldDefenseTestSubsystem::GetMGTowerDeployProgress(const ABuildingExpansion& Tower)
{
	const UNomadicDeployAnimationComponent* Deploy = FieldDefenseMGTowerTestPrivate::FindDeployComponent(Tower);
	return IsValid(Deploy) ? Deploy->GetProgress() : -1.f;
}

void UFieldDefenseTestSubsystem::TickBuildingMGTower()
{
	using namespace FieldDefenseMGTowerTestPrivate;
	switch (M_PhaseStep)
	{
	case PlaceTower:
		{
			GivePlayerResources();
			const bool bPlaced = PlacePitAtValidSpot(M_MGTower.TowerSpot, MGTowerOption);
			Check(bPlaced, TEXT("mgtower_placed"), M_MGTower.TowerSpot.ToString());
			Check(GetQueuedCount(MGTowerOption) == 1, TEXT("mgtower_queued"));
			CheckFootprintFitsMesh(M_MGTower.TowerSpot, TEXT("mgtower_footprint_fits_mesh"));
			if (not bPlaced)
			{
				Finish();
				return;
			}
			M_MGTower.StepStartSeconds = GetWorld()->GetTimeSeconds();
			++M_PhaseStep;
			return;
		}
	case WaitForConstruction:
		TickMGTower_WaitForConstruction();
		return;
	case PauseHoldsDeploy:
		TickMGTower_PauseHoldsDeploy();
		return;
	case WaitForBuilt:
		{
			ABuildingExpansion* Tower = M_MGTower.Tower.Get();
			if (not IsValid(Tower))
			{
				Check(false, TEXT("mgtower_alive_while_building"));
				Finish();
				return;
			}
			const float Progress = GetMGTowerDeployProgress(*Tower);
			if (not M_MGTower.bCapturedMidDeploy && Progress >= 0.55f)
			{
				M_MGTower.bCapturedMidDeploy = true;
				ScheduleCapture(TEXT("mgtower_deploy_mid"), Tower->GetActorLocation() + FVector(0.f, 0.f, 400.f), 0.f);
			}
			if (Tower->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_Built)
			{
				return;
			}
			++M_PhaseStep;
			M_MGTower.StepStartSeconds = GetWorld()->GetTimeSeconds();
			return;
		}
	case CheckBuilt:
		// Child actors and the behaviour settle a moment after the finish.
		if (GetWorld()->GetTimeSeconds() - M_MGTower.StepStartSeconds < 1.f)
		{
			return;
		}
		TickMGTower_CheckBuilt();
		return;
	case SideView:
		{
			// The built tower from the side, so its height shows; the top-down game camera hides it.
			const ABuildingExpansion* Tower = M_MGTower.Tower.Get();
			const float StepSeconds = GetWorld()->GetTimeSeconds() - M_MGTower.StepStartSeconds;
			if (M_MGTower.StepStartSeconds < 0.f && IsValid(Tower))
			{
				const FVector Base = Tower->GetActorLocation();
				AimMGTowerSideCamera(Base + FVector(0.f, 0.f, 450.f), Base + FVector(-1500.f, -1100.f, 650.f));
				ScheduleCapture(TEXT("mgtower_built_side"), Base, 0.6f, false);
				M_MGTower.StepStartSeconds = GetWorld()->GetTimeSeconds();
				return;
			}
			if (StepSeconds < 1.2f)
			{
				return;
			}
			RestoreMGTowerView();
			++M_PhaseStep;
			return;
		}
	case SpawnEnemyBehindHQ:
		TickMGTower_SpawnEnemyBehindHQ();
		return;
	case WatchFiringOverHQ:
		TickMGTower_WatchFiringOverHQ();
		return;
	case CancelSecond:
		TickMGTower_CancelSecond();
		return;
	default:
		Finish();
	}
}

void UFieldDefenseTestSubsystem::TickMGTower_WaitForConstruction()
{
	using namespace FieldDefenseMGTowerTestPrivate;
	ABuildingExpansion* Tower = FindPitNear(M_MGTower.TowerSpot);
	if (not IsValid(Tower) || Tower->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_BeingBuild)
	{
		return;
	}
	const float Progress = GetMGTowerDeployProgress(*Tower);
	if (not M_MGTower.Tower.IsValid())
	{
		M_MGTower.Tower = Tower;
		Check(Tower->GetClass()->GetName().Contains(TowerClassFragment), TEXT("mgtower_class"),
		      Tower->GetClass()->GetName());
		const UStaticMeshComponent* DeployMesh = FindMGTowerDeployMesh(*Tower);
		Check(IsValid(DeployMesh) && DeployMesh->IsVisible(), TEXT("mgtower_deploy_mesh_shown"));
		const UStaticMeshComponent* BuildingMesh = Tower->GetBuildingMeshComponent();
		Check(IsValid(BuildingMesh) && not BuildingMesh->IsVisible(), TEXT("mgtower_building_mesh_hidden"));
		Check(IsValid(BuildingMesh) && IsValid(BuildingMesh->GetStaticMesh())
		      && BuildingMesh->GetStaticMesh()->GetName() == TowerMeshName, TEXT("mgtower_building_mesh_set"),
		      IsValid(BuildingMesh) && IsValid(BuildingMesh->GetStaticMesh())
			      ? BuildingMesh->GetStaticMesh()->GetName()
			      : FString(TEXT("none")));
		Check(Progress >= 0.f && Progress < 0.1f, TEXT("mgtower_deploy_starts_low"), FString::SanitizeFloat(Progress));
	}
	if (M_MGTower.LastDeployProgress >= 0.f && Progress > M_MGTower.LastDeployProgress)
	{
		M_MGTower.bSawDeployRise = true;
	}
	M_MGTower.LastDeployProgress = Progress;
	if (Progress < PauseAtProgress)
	{
		return;
	}
	Check(M_MGTower.bSawDeployRise, TEXT("mgtower_deploy_follows_queue"));
	ScheduleCapture(TEXT("mgtower_deploy_early"), Tower->GetActorLocation() + FVector(0.f, 0.f, 300.f), 0.f);
	UTrainerComponent* Trainer = M_Trainer.Get();
	if (not IsValid(Trainer))
	{
		Check(false, TEXT("mgtower_trainer_for_pause"));
		Finish();
		return;
	}
	Trainer->SetPauseQueue(true);
	M_MGTower.PauseStartSeconds = GetWorld()->GetTimeSeconds();
	M_MGTower.ProgressAtPause = -1.f;
	++M_PhaseStep;
}

void UFieldDefenseTestSubsystem::TickMGTower_PauseHoldsDeploy()
{
	using namespace FieldDefenseMGTowerTestPrivate;
	const ABuildingExpansion* Tower = M_MGTower.Tower.Get();
	if (not IsValid(Tower))
	{
		Check(false, TEXT("mgtower_alive_while_paused"));
		Finish();
		return;
	}
	const float PausedFor = GetWorld()->GetTimeSeconds() - M_MGTower.PauseStartSeconds;
	if (PausedFor < PauseSettleSeconds)
	{
		return;
	}
	const float Progress = GetMGTowerDeployProgress(*Tower);
	if (M_MGTower.ProgressAtPause < 0.f)
	{
		M_MGTower.ProgressAtPause = Progress;
		return;
	}
	if (PausedFor < PauseSettleSeconds + PauseHoldSeconds)
	{
		return;
	}
	Check(FMath::Abs(Progress - M_MGTower.ProgressAtPause) <= HeldProgressTolerance, TEXT("mgtower_deploy_holds_on_pause"),
	      FString::Printf(TEXT("%.4f -> %.4f"), M_MGTower.ProgressAtPause, Progress));
	if (UTrainerComponent* Trainer = M_Trainer.Get())
	{
		Trainer->SetPauseQueue(false);
	}
	++M_PhaseStep;
}

void UFieldDefenseTestSubsystem::TickMGTower_CheckBuilt()
{
	using namespace FieldDefenseMGTowerTestPrivate;
	ABuildingExpansion* Tower = M_MGTower.Tower.Get();
	if (not IsValid(Tower))
	{
		Check(false, TEXT("mgtower_alive_when_built"));
		Finish();
		return;
	}
	const UStaticMeshComponent* BuildingMesh = Tower->GetBuildingMeshComponent();
	Check(IsValid(BuildingMesh) && BuildingMesh->IsVisible(), TEXT("mgtower_built_mesh_shown"));
	const UStaticMeshComponent* DeployMesh = FindMGTowerDeployMesh(*Tower);
	Check(not IsValid(DeployMesh) || not DeployMesh->IsVisible(), TEXT("mgtower_deploy_mesh_gone"));
	const UBehaviourComp* Behaviours = Tower->FindComponentByClass<UBehaviourComp>();
	Check(IsValid(Behaviours) && IsValid(Behaviours->GetBehaviourByClass(UBehaviourWeaponMGTowerRange::StaticClass())),
	      TEXT("mgtower_range_behaviour"));
	ACPPTurretsMaster* Turret = FindTurret(*Tower);
	Check(IsValid(Turret), TEXT("mgtower_turret"));
	if (IsValid(Turret))
	{
		const TArray<UWeaponState*> Weapons = Turret->GetWeapons();
		int32 Streams = 0;
		ACPPGameState* GameState = GetWorld()->GetGameState<ACPPGameState>();
		const FWeaponData* Base = IsValid(GameState)
			                          ? GameState->GetWeaponDataOfPlayer(PlayerOne, EWeaponName::Ger_PitMG42_7_92MM)
			                          : nullptr;
		FString Ranges;
		bool bAllTripled = Base != nullptr && Weapons.Num() > 0;
		for (const UWeaponState* Weapon : Weapons)
		{
			Streams += IsValid(Weapon) && Weapon->IsA<UWeaponStateBulletStream>() ? 1 : 0;
			const float Mlt = Base && Base->Range > 0.f && IsValid(Weapon) ? Weapon->GetRange() / Base->Range : 0.f;
			Ranges += FString::Printf(TEXT("%.0f(x%.2f) "), IsValid(Weapon) ? Weapon->GetRange() : 0.f, Mlt);
			bAllTripled &= FMath::Abs(Mlt - ExpectedRangeMlt) <= RangeMltTolerance;
		}
		Check(Weapons.Num() == ExpectedMGs, TEXT("mgtower_three_mgs"), FString::FromInt(Weapons.Num()));
		Check(Streams == ExpectedMGs, TEXT("mgtower_bullet_streams"), FString::FromInt(Streams));
		Check(bAllTripled, TEXT("mgtower_range_tripled"), Ranges + FString::Printf(TEXT("base %.0f"), Base ? Base->Range : 0.f));
		Check(Base && Turret->GetMaxWeaponRange() >= Base->Range * (ExpectedRangeMlt - RangeMltTolerance),
		      TEXT("mgtower_turret_reach_follows"), FString::SanitizeFloat(Turret->GetMaxWeaponRange()));
		// The ring around the placement preview is drawn before the tower has its range behaviour.
		FLongestWeaponRange PreviewedRange;
		BxpWeaponRange::TryGetLongestRangeOfType(this, PlayerOne, EBuildingExpansionType::BTX_GerTwinMG42Pit,
		                                         PreviewedRange);
		const FLongestWeaponRange BuiltRange = BxpWeaponRange::GetLongestRangeOfExpansion(*Tower);
		constexpr float RangeToleranceCm = 1.f;
		Check(BuiltRange.GetHasWeapon()
		      && FMath::IsNearlyEqual(PreviewedRange.Range, BuiltRange.Range, RangeToleranceCm),
		      TEXT("mgtower_previewed_range_is_built_range"),
		      FString::Printf(TEXT("previewed=%.0f built=%.0f"), PreviewedRange.Range, BuiltRange.Range));
		UE_LOG(LogRTSMGTowerTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST mgtower weapons=%d streams=%d ranges=%s turret=%.0f"),
		       Weapons.Num(), Streams, *Ranges, Turret->GetMaxWeaponRange());
	}
	ScheduleCapture(TEXT("mgtower_built"), Tower->GetActorLocation() + FVector(0.f, 0.f, 400.f), 0.5f);
	M_MGTower.StepStartSeconds = -1.f;
	++M_PhaseStep;
}

void UFieldDefenseTestSubsystem::AimMGTowerSideCamera(const FVector& LookAt, const FVector& CameraLocation)
{
	ACPPController* Controller = GetController();
	if (not IsValid(Controller))
	{
		return;
	}
	if (not M_MGTower.SideCamera.IsValid())
	{
		M_MGTower.SideCamera = GetWorld()->SpawnActor<ACameraActor>();
	}
	ACameraActor* Camera = M_MGTower.SideCamera.Get();
	if (not IsValid(Camera))
	{
		return;
	}
	Camera->SetActorLocationAndRotation(CameraLocation, (LookAt - CameraLocation).Rotation());
	Controller->SetViewTarget(Camera);
}

void UFieldDefenseTestSubsystem::RestoreMGTowerView() const
{
	ACPPController* Controller = GetController();
	if (IsValid(Controller))
	{
		Controller->SetViewTarget(Controller->GetPawn());
	}
}

void UFieldDefenseTestSubsystem::GetMGTowerEnemyHealth(ASquadController& Squad, int32& OutSoldiers, float& OutHealth)
{
	OutSoldiers = 0;
	OutHealth = 0.f;
	for (ASquadUnit* Soldier : Squad.GetSquadUnitsChecked())
	{
		const UHealthComponent* Health = IsValid(Soldier) ? Soldier->GetHealthComponent() : nullptr;
		if (IsValid(Health) && Health->GetCurrentHealth() > 0.f)
		{
			++OutSoldiers;
			OutHealth += Health->GetCurrentHealth();
		}
	}
}

void UFieldDefenseTestSubsystem::TickMGTower_SpawnEnemyBehindHQ()
{
	using namespace FieldDefenseMGTowerTestPrivate;
	const ABuildingExpansion* Tower = M_MGTower.Tower.Get();
	const ANomadicVehicle* HQ = M_HQ.Get();
	UClass* EnemyClass = LoadClass<ASquadController>(nullptr, EnemySquadClassPath);
	UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(Tower) || not IsValid(HQ) || not IsValid(EnemyClass) || not IsValid(NavSystem))
	{
		Check(false, TEXT("mgtower_fire_setup"));
		EndMGTowerFiringStep();
		return;
	}
	const FVector TowerBase = Tower->GetActorLocation();
	const FVector HQLocation = HQ->GetActorLocation();
	const FVector Along = (HQLocation - TowerBase).GetSafeNormal2D();
	FNavLocation Projected;
	const FVector Wanted = HQLocation + Along * EnemyBeyondHQCm;
	if (not NavSystem->ProjectPointToNavigation(Wanted, Projected, FVector(400.f, 400.f, 1000.f)))
	{
		Check(false, TEXT("mgtower_enemy_spot_on_navmesh"), Wanted.ToString());
		EndMGTowerFiringStep();
		return;
	}
	M_MGTower.EnemySpot = Projected.Location;
	// A rifleman's eye line from the tower's foot to the enemy must run into the HQ: the enemy is behind a building.
	FHitResult GroundHit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MGTowerGroundLine), false, Tower);
	const FVector GroundEye = TowerBase + FVector(0.f, 0.f, 170.f);
	const bool bGroundBlocked = GetWorld()->LineTraceSingleByChannel(
		GroundHit, GroundEye, M_MGTower.EnemySpot + FVector(0.f, 0.f, 120.f), ECC_Visibility, Params);
	const AActor* GroundBlocker = bGroundBlocked ? GroundHit.GetActor() : nullptr;
	Check(GroundBlocker == HQ, TEXT("mgtower_enemy_hidden_behind_hq_at_ground_level"),
	      IsValid(GroundBlocker) ? GroundBlocker->GetName() : FString(TEXT("nothing")));
	// The map's own enemy tanks stand within the tower's 116 m: they go, so the squad is the tower's only target.
	int32 RemovedEnemies = 0;
	for (TActorIterator<AActor> ActorIterator(GetWorld()); ActorIterator; ++ActorIterator)
	{
		AActor* Actor = *ActorIterator;
		const URTSComponent* RTSComponent = IsValid(Actor) ? Actor->FindComponentByClass<URTSComponent>() : nullptr;
		if (IsValid(RTSComponent) && RTSComponent->GetOwningPlayer() == RTSPlayers::FirstAIPlayer)
		{
			Actor->Destroy();
			++RemovedEnemies;
		}
	}
	UE_LOG(LogRTSMGTowerTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST mgtower removed %d map enemies"), RemovedEnemies);
	ASquadController* Enemy = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), EnemyClass, FTransform(M_MGTower.EnemySpot), RTSPlayers::FirstAIPlayer));
	Check(IsValid(Enemy), TEXT("mgtower_enemy_spawned"), M_MGTower.EnemySpot.ToString());
	if (not IsValid(Enemy))
	{
		EndMGTowerFiringStep();
		return;
	}
	M_MGTower.Enemy = Enemy;
	M_MGTower.MagAtEnemySpawn.Reset();
	if (ACPPTurretsMaster* Turret = FindTurret(*Tower))
	{
		for (const UWeaponState* Weapon : Turret->GetWeapons())
		{
			M_MGTower.MagAtEnemySpawn.Add(IsValid(Weapon) ? Weapon->GetCurrentMagCapacity() : 0);
		}
	}
	// The side camera sees the tower, the HQ and the enemy: the streams arc over the building.
	const FVector Middle = (TowerBase + M_MGTower.EnemySpot) * 0.5f;
	const FVector Side = FVector::CrossProduct(Along, FVector::UpVector);
	const float Span = FVector::Dist2D(TowerBase, M_MGTower.EnemySpot);
	AimMGTowerSideCamera(Middle + FVector(0.f, 0.f, 300.f), Middle + Side * Span * 0.85f + FVector(0.f, 0.f, Span * 0.35f));
	M_MGTower.EnemySoldiersAtSpawn = 0;
	M_MGTower.EnemyHealthAtSpawn = 0.f;
	M_MGTower.FirstTargetSeconds = -1.f;
	M_MGTower.bTargetedEnemy = false;
	M_MGTower.bCapturedFiring = false;
	M_MGTower.StepStartSeconds = GetWorld()->GetTimeSeconds();
	UE_LOG(LogRTSMGTowerTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST mgtower enemy at %s, tower %s, hq %s, span %.0f"),
	       *M_MGTower.EnemySpot.ToString(), *TowerBase.ToString(), *HQLocation.ToString(), Span);
	++M_PhaseStep;
}

void UFieldDefenseTestSubsystem::TickMGTower_WatchFiringOverHQ()
{
	using namespace FieldDefenseMGTowerTestPrivate;
	const float Now = GetWorld()->GetTimeSeconds();
	const float StepSeconds = Now - M_MGTower.StepStartSeconds;
	ASquadController* Enemy = M_MGTower.Enemy.Get();
	const ABuildingExpansion* Tower = M_MGTower.Tower.Get();
	ACPPTurretsMaster* Turret = IsValid(Tower) ? FindTurret(*Tower) : nullptr;
	int32 Soldiers = 0;
	float Health = 0.f;
	if (IsValid(Enemy))
	{
		GetMGTowerEnemyHealth(*Enemy, Soldiers, Health);
	}
	// The soldiers arrive over some frames: the baseline is the largest squad seen before the first shot.
	if (not M_MGTower.bTargetedEnemy && Health > M_MGTower.EnemyHealthAtSpawn)
	{
		M_MGTower.EnemySoldiersAtSpawn = Soldiers;
		M_MGTower.EnemyHealthAtSpawn = Health;
	}
	// The enemy squad is the only thing near its spot; the turret may hold a soldier or the squad's own actor.
	constexpr float TargetNearEnemySpotCm = 2500.f;
	const AActor* Target = IsValid(Turret) ? Turret->GetCurrentTargetActor() : nullptr;
	bool bAnyMGFired = false;
	if (IsValid(Turret))
	{
		const TArray<UWeaponState*> Weapons = Turret->GetWeapons();
		for (int32 Index = 0; Index < Weapons.Num() && Index < M_MGTower.MagAtEnemySpawn.Num(); ++Index)
		{
			bAnyMGFired |= IsValid(Weapons[Index]) && (Weapons[Index]->GetIsReloading()
				|| Weapons[Index]->GetCurrentMagCapacity() != M_MGTower.MagAtEnemySpawn[Index]);
		}
	}
	if (Target != M_MGTower.LastTarget.Get())
	{
		M_MGTower.LastTarget = const_cast<AActor*>(Target);
		UE_LOG(LogRTSMGTowerTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST mgtower target_change %s dist_to_enemy_spot=%.0f at %.1fs"),
		       IsValid(Target) ? *Target->GetName() : TEXT("none"),
		       IsValid(Target) ? FVector::Dist2D(Target->GetActorLocation(), M_MGTower.EnemySpot) : -1.f, StepSeconds);
	}
	if (not M_MGTower.bTargetedEnemy && IsValid(Target)
		&& FVector::Dist2D(Target->GetActorLocation(), M_MGTower.EnemySpot) < TargetNearEnemySpotCm)
	{
		M_MGTower.bTargetedEnemy = true;
		UE_LOG(LogRTSMGTowerTest, Display, TEXT("RTS_FIELD_DEFENSE_TEST mgtower target %s (%s) after %.1fs"),
		       *Target->GetName(), *Target->GetClass()->GetName(), StepSeconds);
	}
	if (M_MGTower.FirstTargetSeconds < 0.f && (M_MGTower.bTargetedEnemy || bAnyMGFired))
	{
		M_MGTower.FirstTargetSeconds = Now;
	}
	if (M_MGTower.FirstTargetSeconds >= 0.f && not M_MGTower.bCapturedFiring
		&& Now - M_MGTower.FirstTargetSeconds >= FiringCaptureDelaySeconds)
	{
		M_MGTower.bCapturedFiring = true;
		ScheduleCapture(TEXT("mgtower_firing_over_hq"), M_MGTower.EnemySpot, 0.f, false);
	}
	const bool bWatchedLongEnough = M_MGTower.FirstTargetSeconds >= 0.f
		&& Now - M_MGTower.FirstTargetSeconds >= FiringCaptureDelaySeconds + FiringWatchSeconds;
	const bool bEnemyGone = M_MGTower.EnemySoldiersAtSpawn > 0 && Soldiers == 0;
	if (not bWatchedLongEnough && not bEnemyGone && StepSeconds < FiringTimeoutSeconds)
	{
		return;
	}
	int32 WeaponsFired = 0;
	if (IsValid(Turret))
	{
		const TArray<UWeaponState*> Weapons = Turret->GetWeapons();
		for (int32 Index = 0; Index < Weapons.Num() && Index < M_MGTower.MagAtEnemySpawn.Num(); ++Index)
		{
			const UWeaponState* Weapon = Weapons[Index];
			const bool bFired = IsValid(Weapon) && (Weapon->GetIsReloading()
				|| Weapon->GetCurrentMagCapacity() != M_MGTower.MagAtEnemySpawn[Index]);
			WeaponsFired += bFired ? 1 : 0;
		}
	}
	const FString Details = FString::Printf(TEXT("soldiers %d->%d health %.0f->%.0f after %.1fs"),
	                                        M_MGTower.EnemySoldiersAtSpawn, Soldiers, M_MGTower.EnemyHealthAtSpawn,
	                                        Health, StepSeconds);
	Check(M_MGTower.bTargetedEnemy, TEXT("mgtower_targets_enemy_behind_hq"), Details);
	Check(WeaponsFired == ExpectedMGs, TEXT("mgtower_all_three_mgs_fire"), FString::FromInt(WeaponsFired));
	Check(Soldiers < M_MGTower.EnemySoldiersAtSpawn || Health < M_MGTower.EnemyHealthAtSpawn,
	      TEXT("mgtower_hits_enemy_behind_hq"), Details);
	EndMGTowerFiringStep();
}

void UFieldDefenseTestSubsystem::EndMGTowerFiringStep()
{
	using namespace FieldDefenseMGTowerTestPrivate;
	if (ASquadController* Enemy = M_MGTower.Enemy.Get())
	{
		for (ASquadUnit* Soldier : Enemy->GetSquadUnitsChecked())
		{
			if (IsValid(Soldier))
			{
				Soldier->Destroy();
			}
		}
		Enemy->Destroy();
	}
	// The capture is taken on the next frame; the view goes back to the pawn a moment later.
	FTimerHandle RestoreHandle;
	GetWorld()->GetTimerManager().SetTimer(RestoreHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		RestoreMGTowerView();
	}), 0.5f, false);
	// A second tower, cancelled while it builds: the deploy and the expansion go with it.
	const bool bPlaced = PlacePitAtValidSpot(M_MGTower.CancelSpot, MGTowerOption);
	Check(bPlaced, TEXT("mgtower_second_placed"), M_MGTower.CancelSpot.ToString());
	M_MGTower.Tower.Reset();
	M_MGTower.StepStartSeconds = -1.f;
	M_PhaseStep = CancelSecond;
}

void UFieldDefenseTestSubsystem::TickMGTower_CancelSecond()
{
	using namespace FieldDefenseMGTowerTestPrivate;
	if (M_MGTower.StepStartSeconds < 0.f)
	{
		ABuildingExpansion* Second = FindPitNear(M_MGTower.CancelSpot);
		if (not IsValid(Second) || Second->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_BeingBuild
			|| GetMGTowerDeployProgress(*Second) < CancelAtProgress)
		{
			return;
		}
		M_MGTower.Tower = Second;
		Check(CancelLastQueuedPit(MGTowerOption), TEXT("mgtower_second_cancelled"));
		M_MGTower.StepStartSeconds = GetWorld()->GetTimeSeconds();
		return;
	}
	if (GetWorld()->GetTimeSeconds() - M_MGTower.StepStartSeconds < CancelCleanupSeconds)
	{
		return;
	}
	ABuildingExpansion* Second = M_MGTower.Tower.Get();
	Check(not RTSFunctionLibrary::RTSIsValid(Second) || Second->IsActorBeingDestroyed(), TEXT("mgtower_cancel_removes_tower"));
	Check(not IsValid(FindPitNear(M_MGTower.CancelSpot)), TEXT("mgtower_cancel_leaves_nothing"));
	Check(GetQueuedCount(MGTowerOption) == 0, TEXT("mgtower_queue_empty"));
	Finish();
}

#endif
