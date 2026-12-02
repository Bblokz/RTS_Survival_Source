// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SniperWeaponTestSubsystem.h"

#if RTS_WITH_MAP_TESTS

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraActor.h"
#include "Kismet/KismetMathLibrary.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Components/Button.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/SniperWeapon/SniperAimLaserComponent.h"
#include "RTS_Survival/Weapons/SniperWeapon/WeaponStateSniper.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSSniperTest, Log, All);

namespace SniperWeaponTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("SniperWeaponTest");
	const TCHAR* const LocationSwitch = TEXT("SniperWeaponTestAt=");
	const TCHAR* const SniperSquadClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/FemaleSniper/"
			"Squad_Ger_FemaleSniper.Squad_Ger_FemaleSniper_C");
	const TCHAR* const TargetSquadClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const TankClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/"
			"Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C");
	const FName DifficultyButtonName(TEXT("M_NormalDifficultyButton"));
	// The flat field the vehicle duel bench and the vehicle crush test use on RTS_ToCopySmall.
	const FVector DefaultArenaLocation(16796.f, -15808.f, 0.f);

	constexpr double HudBuildSeconds = 5.0;
	constexpr float SquadLoadTimeoutSeconds = 40.f;
	constexpr float InfantryPhaseSeconds = 60.f;
	constexpr float TankPhaseSeconds = 20.f;
	constexpr int32 MinInfantryKills = 3;
	constexpr float TargetDistanceCm = 2500.f;
	constexpr float SpawnLiftCm = 150.f;
	// A soldier below this fraction of max health while alive took a hit that should have killed it.
	constexpr float WoundedHealthFraction = 0.999f;
	constexpr float GroundTraceUpCm = 5000.f;
	constexpr float GroundTraceDownCm = 20000.f;
	const FVector CameraOffset(TargetDistanceCm * 0.5f, -1500.f, 650.f);
	const FVector CameraTargetOffset(TargetDistanceCm * 0.5f, 150.f, 60.f);
}

bool USniperWeaponTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() &&
		FParse::Param(FCommandLine::Get(), SniperWeaponTestPrivate::TestSwitch);
}

TStatId USniperWeaponTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USniperWeaponTestSubsystem, STATGROUP_Tickables);
}

void USniperWeaponTestSubsystem::Tick(const float DeltaTime)
{
	using namespace SniperWeaponTestPrivate;
	UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step == ESniperWeaponTestStep::Done)
	{
		return;
	}
	const double RealSeconds = FPlatformTime::Seconds();
	if (M_StartRealSeconds < 0.0)
	{
		M_StartRealSeconds = RealSeconds;
	}
	if (M_Step != ESniperWeaponTestStep::StartGame)
	{
		KeepGameRunning();
		HoldTargetFire();
		UpdateCamera();
	}
	switch (M_Step)
	{
	case ESniperWeaponTestStep::StartGame:
		if (RealSeconds - M_StartRealSeconds >= HudBuildSeconds && TryStartGame())
		{
			KeepGameRunning();
			SpawnSquads();
		}
		return;
	case ESniperWeaponTestStep::WaitSquads:
		TickWaitSquads();
		return;
	case ESniperWeaponTestStep::ShootInfantry:
		TickShootInfantry();
		return;
	case ESniperWeaponTestStep::ShootTank:
		TickShootTank();
		return;
	case ESniperWeaponTestStep::Done:
		return;
	}
}

bool USniperWeaponTestSubsystem::TryStartGame() const
{
	ACPPController* const PlayerController = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not IsValid(PlayerController))
	{
		return false;
	}
	UPlayerStartGameControl* const StartGameControl = PlayerController->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	return true;
}

void USniperWeaponTestSubsystem::KeepGameRunning() const
{
	TArray<UUserWidget*> Pickers;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Pickers, UW_GameDifficultyPicker::StaticClass(), false);
	for (UUserWidget* const Picker : Pickers)
	{
		if (not IsValid(Picker) || not IsValid(Picker->WidgetTree) || not Picker->IsInViewport())
		{
			continue;
		}
		if (UButton* const NormalButton = Cast<UButton>(
			Picker->WidgetTree->FindWidget(SniperWeaponTestPrivate::DifficultyButtonName)))
		{
			NormalButton->OnClicked.Broadcast();
		}
	}
	ACPPController* const PlayerController = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (IsValid(PlayerController) && PlayerController->GetIsGameOnPause())
	{
		PlayerController->PauseAndLockGame(false);
		PlayerController->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

void USniperWeaponTestSubsystem::SpawnSquads()
{
	using namespace SniperWeaponTestPrivate;
	M_Arena = DefaultArenaLocation;
	FString At;
	if (FParse::Value(FCommandLine::Get(), LocationSwitch, At, false))
	{
		FString X, Y;
		if (At.Split(TEXT(","), &X, &Y))
		{
			M_Arena = FVector(FCString::Atof(*X), FCString::Atof(*Y), 0.f);
		}
	}
	float GroundZ = 0.f;
	if (not TryGetGroundZ(M_Arena, GroundZ))
	{
		Finish(TEXT("no_ground"));
		return;
	}
	M_Arena.Z = GroundZ;
	FRTSPlayers::ResetToFreeForAll();

	UClass* const SniperSquadClass = LoadClass<AActor>(nullptr, SniperSquadClassPath);
	UClass* const TargetSquadClass = LoadClass<AActor>(nullptr, TargetSquadClassPath);
	if (not IsValid(SniperSquadClass) || not IsValid(TargetSquadClass))
	{
		Finish(TEXT("classes_not_found"));
		return;
	}
	M_SniperSquad = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), SniperSquadClass, FTransform(M_Arena + FVector(0.f, 0.f, SpawnLiftCm)),
		RTSPlayers::HumanPlayer));
	M_TargetSquad = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), TargetSquadClass, FTransform(M_Arena + FVector(TargetDistanceCm, 0.f, SpawnLiftCm)), 2));
	FActorSpawnParameters CameraSpawnParams;
	CameraSpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	M_Camera = GetWorld()->SpawnActor<ACameraActor>(M_Arena + CameraOffset, FRotator::ZeroRotator, CameraSpawnParams);
	UE_LOG(LogRTSSniperTest, Display, TEXT("RTS_SNIPER spawned snipers=%d targets=%d arena=%s"),
	       M_SniperSquad.IsValid() ? 1 : 0, M_TargetSquad.IsValid() ? 1 : 0, *M_Arena.ToCompactString());
	M_Step = ESniperWeaponTestStep::WaitSquads;
	M_StepStartSeconds = GetGameSeconds();
}

void USniperWeaponTestSubsystem::TickWaitSquads()
{
	using namespace SniperWeaponTestPrivate;
	const bool bLoaded = M_SniperSquad.IsValid() && M_SniperSquad->GetIsSquadFullyLoadedAndInitialized() &&
		M_TargetSquad.IsValid() && M_TargetSquad->GetIsSquadFullyLoadedAndInitialized();
	if (bLoaded && GetGameSeconds() - M_StepStartSeconds > 2.f)
	{
		BeginShootInfantry();
		return;
	}
	if (GetGameSeconds() - M_StepStartSeconds > SquadLoadTimeoutSeconds)
	{
		Check(false, TEXT("squads_loaded"), TEXT("timeout"));
		Finish(TEXT("squads_not_loaded"));
	}
}

void USniperWeaponTestSubsystem::BeginShootInfantry()
{
	for (ASquadUnit* const Sniper : M_SniperSquad->GetSquadUnitsChecked())
	{
		const UWeaponStateSniper* const SniperState =
			IsValid(Sniper) ? Cast<UWeaponStateSniper>(Sniper->GetWeaponState()) : nullptr;
		if (SniperState != nullptr)
		{
			++M_SniperRifles;
		}
	}
	Check(M_SniperRifles > 0, TEXT("gebirgsjager_rifles_fire_as_sniper"), FString::Printf(TEXT("%d"), M_SniperRifles));
	for (ASquadUnit* const Target : M_TargetSquad->GetSquadUnitsChecked())
	{
		if (IsValid(Target))
		{
			M_Targets.Add({Target, false, false});
		}
	}
	HoldTargetFire();
	UE_LOG(LogRTSSniperTest, Display, TEXT("RTS_SNIPER infantry phase rifles=%d targets=%d"),
	       M_SniperRifles, M_Targets.Num());
	M_Step = ESniperWeaponTestStep::ShootInfantry;
	M_StepStartSeconds = GetGameSeconds();
}

void USniperWeaponTestSubsystem::TickShootInfantry()
{
	using namespace SniperWeaponTestPrivate;
	TrackTargetHealth();
	bool bLaserOnInfantry = false;
	if (SampleSniperLasers(bLaserOnInfantry))
	{
		bM_SawLaser = true;
		bM_SawLaserOnInfantry |= bLaserOnInfantry;
		if (bLaserOnInfantry && not bM_ShotInfantryLaser)
		{
			bM_ShotInfantryLaser = true;
			Screenshot(TEXT("laser_on_infantry"));
		}
	}
	int32 Kills = 0;
	int32 Wounded = 0;
	for (const FTrackedTarget& Target : M_Targets)
	{
		Kills += Target.bDied ? 1 : 0;
		Wounded += Target.bWasWoundedAlive ? 1 : 0;
	}
	const bool bAllDead = Kills == M_Targets.Num() && M_Targets.Num() > 0;
	if (not bAllDead && GetGameSeconds() - M_StepStartSeconds < InfantryPhaseSeconds)
	{
		return;
	}
	const FString Detail = FString::Printf(TEXT("kills=%d of %d after_s=%.1f"), Kills, M_Targets.Num(),
	                                       GetGameSeconds() - M_StepStartSeconds);
	Check(Kills >= FMath::Min(MinInfantryKills, M_Targets.Num()), TEXT("snipers_kill_infantry"), Detail);
	Check(Wounded == 0, TEXT("no_soldier_survives_a_sniper_hit"), FString::Printf(TEXT("wounded=%d"), Wounded));
	Check(bM_SawLaser, TEXT("aim_laser_shown"), TEXT(""));
	Check(bM_SawLaserOnInfantry, TEXT("aim_laser_rests_on_infantry"), TEXT(""));
	BeginShootTank();
}

void USniperWeaponTestSubsystem::TrackTargetHealth()
{
	using namespace SniperWeaponTestPrivate;
	for (FTrackedTarget& Target : M_Targets)
	{
		if (Target.bDied)
		{
			continue;
		}
		ASquadUnit* const Soldier = Target.Soldier.Get();
		if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
		{
			Target.bDied = true;
			UE_LOG(LogRTSSniperTest, Display, TEXT("RTS_SNIPER soldier died at_s=%.1f"),
			       GetGameSeconds() - M_StepStartSeconds);
			continue;
		}
		const UHealthComponent* const Health = Soldier->GetHealthComponent();
		if (IsValid(Health) && Health->GetCurrentHealth() < Health->GetMaxHealth() * WoundedHealthFraction &&
			not Target.bWasWoundedAlive)
		{
			Target.bWasWoundedAlive = true;
			UE_LOG(LogRTSSniperTest, Display, TEXT("RTS_SNIPER soldier wounded but alive hp=%.1f of %.1f"),
			       Health->GetCurrentHealth(), Health->GetMaxHealth());
		}
	}
}

void USniperWeaponTestSubsystem::BeginShootTank()
{
	using namespace SniperWeaponTestPrivate;
	UClass* const TankClass = LoadClass<AActor>(nullptr, TankClassPath);
	if (not IsValid(TankClass))
	{
		Finish(TEXT("tank_class_not_found"));
		return;
	}
	M_Tank = Cast<ATankMaster>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), TankClass,
		FTransform(FRotator::ZeroRotator, M_Arena + FVector(TargetDistanceCm, 600.f, SpawnLiftCm)), 2));
	const UHealthComponent* const TankHealth = M_Tank.IsValid() ? M_Tank->GetHealthComponent() : nullptr;
	M_TankStartHealth = IsValid(TankHealth) ? TankHealth->GetCurrentHealth() : 0.f;
	UE_LOG(LogRTSSniperTest, Display, TEXT("RTS_SNIPER tank phase tank=%d hp=%.0f"), M_Tank.IsValid() ? 1 : 0,
	       M_TankStartHealth);
	M_Step = ESniperWeaponTestStep::ShootTank;
	M_StepStartSeconds = GetGameSeconds();
}

void USniperWeaponTestSubsystem::TickShootTank()
{
	using namespace SniperWeaponTestPrivate;
	bool bLaserOnInfantry = false;
	if (SampleSniperLasers(bLaserOnInfantry) && not bLaserOnInfantry)
	{
		bM_SawLaserOnTank = true;
		if (not bM_ShotTankLaser)
		{
			bM_ShotTankLaser = true;
			Screenshot(TEXT("laser_on_tank"));
		}
	}
	if (GetGameSeconds() - M_StepStartSeconds < TankPhaseSeconds)
	{
		return;
	}
	ATankMaster* const Tank = M_Tank.Get();
	const bool bTankAlive = IsValid(Tank) && RTSFunctionLibrary::RTSIsValid(Tank);
	const UHealthComponent* const TankHealth = bTankAlive ? Tank->GetHealthComponent() : nullptr;
	const float TankHealthNow = IsValid(TankHealth) ? TankHealth->GetCurrentHealth() : 0.f;
	Check(bTankAlive, TEXT("tank_survives_sniper_fire"),
	      FString::Printf(TEXT("hp=%.0f of %.0f"), TankHealthNow, M_TankStartHealth));
	Check(bM_SawLaserOnTank, TEXT("aim_laser_shown_on_tank"), TEXT(""));
	Finish(TEXT("done"));
}

void USniperWeaponTestSubsystem::HoldTargetFire() const
{
	if (M_TargetSquad.IsValid())
	{
		for (ASquadUnit* const Target : M_TargetSquad->GetSquadUnitsChecked())
		{
			AInfantryWeaponMaster* const Weapon = IsValid(Target) ? Target->GetInfantryWeapon() : nullptr;
			if (IsValid(Weapon))
			{
				Weapon->DisableAllWeapons();
			}
		}
	}
	const ATankMaster* const Tank = M_Tank.Get();
	if (not IsValid(Tank))
	{
		return;
	}
	for (ACPPTurretsMaster* const Turret : Tank->GetTurrets())
	{
		if (IsValid(Turret))
		{
			Turret->DisableTurret();
		}
	}
	for (UHullWeaponComponent* const HullWeapon : Tank->GetHullWeapons())
	{
		if (IsValid(HullWeapon))
		{
			HullWeapon->DisableHullWeapon();
		}
	}
}

bool USniperWeaponTestSubsystem::SampleSniperLasers(bool& bOutOnInfantry)
{
	bOutOnInfantry = false;
	bool bAnyVisible = false;
	if (not M_SniperSquad.IsValid())
	{
		return false;
	}
	for (ASquadUnit* const Sniper : M_SniperSquad->GetSquadUnitsChecked())
	{
		const AInfantryWeaponMaster* const Weapon = IsValid(Sniper) ? Sniper->GetInfantryWeapon() : nullptr;
		const USniperAimLaserComponent* const Laser =
			IsValid(Weapon) ? Weapon->FindComponentByClass<USniperAimLaserComponent>() : nullptr;
		if (not IsValid(Laser) || not Laser->GetIsLaserVisible())
		{
			continue;
		}
		bAnyVisible = true;
		bOutOnInfantry |= Laser->GetLastAimHitsInfantry();
	}
	return bAnyVisible;
}

void USniperWeaponTestSubsystem::UpdateCamera()
{
	using namespace SniperWeaponTestPrivate;
	APlayerController* const PlayerController = GetWorld()->GetFirstPlayerController();
	ACameraActor* const Camera = M_Camera.Get();
	if (not IsValid(PlayerController) || not IsValid(Camera))
	{
		return;
	}
	Camera->SetActorLocation(M_Arena + CameraOffset);
	Camera->SetActorRotation(UKismetMathLibrary::FindLookAtRotation(
		Camera->GetActorLocation(), M_Arena + CameraTargetOffset));
	// The game's camera takes the view back; it is handed to the test camera every frame.
	PlayerController->SetViewTarget(Camera);
}

void USniperWeaponTestSubsystem::Screenshot(const FString& Label) const
{
	const FString FileName = FPaths::ProjectSavedDir() / TEXT("SniperWeaponTest") / Label + TEXT(".png");
	FScreenshotRequest::RequestScreenshot(FileName, false, false);
	UE_LOG(LogRTSSniperTest, Display, TEXT("RTS_SNIPER screenshot %s"), *FileName);
}

void USniperWeaponTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Detail)
{
	(bCondition ? M_Passed : M_Failed)++;
	UE_LOG(LogRTSSniperTest, Display, TEXT("RTS_SNIPER CHECK %s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Name, *Detail);
}

void USniperWeaponTestSubsystem::Finish(const FString& Reason)
{
	M_Step = ESniperWeaponTestStep::Done;
	const bool bPass = M_Failed == 0 && M_Passed > 0;
	UE_LOG(LogRTSSniperTest, Display, TEXT("RTS_SNIPER RESULT %s reason=%s passed=%d failed=%d"),
	       bPass ? TEXT("PASS") : TEXT("FAIL"), *Reason, M_Passed, M_Failed);
	FPlatformMisc::RequestExit(false, TEXT("SniperWeaponTest"));
}

bool USniperWeaponTestSubsystem::TryGetGroundZ(const FVector& Location, float& OutGroundZ) const
{
	using namespace SniperWeaponTestPrivate;
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SniperWeaponTestGround), false);
	FHitResult GroundHit;
	const FVector TraceStart(Location.X, Location.Y, Location.Z + GroundTraceUpCm);
	const FVector TraceEnd(Location.X, Location.Y, Location.Z - GroundTraceDownCm);
	if (not GetWorld()->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE,
	                                             QueryParams))
	{
		return false;
	}
	OutGroundZ = GroundHit.ImpactPoint.Z;
	return true;
}

float USniperWeaponTestSubsystem::GetGameSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

#else

bool USniperWeaponTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void USniperWeaponTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId USniperWeaponTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USniperWeaponTestSubsystem, STATGROUP_Tickables);
}

#endif
