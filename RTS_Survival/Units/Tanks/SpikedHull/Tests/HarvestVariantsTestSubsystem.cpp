// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HarvestVariantsTestSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Subsystems/FireSubsystem/RTSFireManager/RTSFireManager.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/SpikedHull/SpikedHullComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSHarvestTest, Log, All);

namespace HarvestVariantsTest
{
	const TCHAR* const Switch = TEXT("RTSHarvestVariantsTest");
	const TCHAR* const DirectorySwitch = TEXT("RTSHarvestVariantsDir=");
	const TCHAR* const DikobrazClass = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
		"Rus_Medium/T34/Rus_Vehicle_T34E_Harvest.Rus_Vehicle_T34E_Harvest_C");
	const TCHAR* const SeyatelClass = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
		"Rus_Medium/Su122/Rus_Vehicle_Su122_Harvest.Rus_Vehicle_Su122_Harvest_C");
	const TCHAR* const TargetClass = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
		"Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F.Ger_Vehicle_PanzerII_F_C");
	const TCHAR* const SquadClass = TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser."
		"Squad_Ger_Mauser_C");
	const FName DifficultyButtonName(TEXT("NormalDifficultyButton"));
	constexpr float HudBuildSeconds = 5.f;
	constexpr float MaxStartSeconds = 240.f;
	constexpr float SpawnHeight = 60.f;
	constexpr float GroundTraceHalfHeight = 20000.f;
	constexpr int32 PictureWidth = 1600;
	constexpr int32 PictureHeight = 900;
	const TCHAR* const BaseSwitch = TEXT("RTSHarvestVariantsAt=");
	const FVector DefaultBase(16796.f, -15808.f, 0.f);
	// The human side attacks, the Soviet director's units defend.
	constexpr uint8 GermanPlayer = 1;
	constexpr uint8 SovietPlayer = 2;
}

bool UHarvestVariantsTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& (FParse::Param(FCommandLine::Get(), HarvestVariantsTest::Switch)
			|| FParse::Param(FCommandLine::Get(), TEXT("RTSHarvestBatch2Test"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RTSHarvestWallTest")));
#endif
}

void UHarvestVariantsTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	M_Directory = FPaths::ProjectSavedDir() / TEXT("HarvestVariantsTest");
	FParse::Value(FCommandLine::Get(), HarvestVariantsTest::DirectorySwitch, M_Directory);
	RTSFunctionLibrary::PushModalDialogSuppression();
	EnterStep(EHarvestVariantsTestStep::WaitingForGameStart);
}

TStatId UHarvestVariantsTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHarvestVariantsTestSubsystem, STATGROUP_Tickables);
}

void UHarvestVariantsTestSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (M_Step == EHarvestVariantsTestStep::Inactive || M_Step == EHarvestVariantsTestStep::Done)
	{
		return;
	}
	if (M_Step != EHarvestVariantsTestStep::WaitingForGameStart)
	{
		KeepGameRunning();
		RevealAll();
	}
	switch (M_Step)
	{
	case EHarvestVariantsTestStep::WaitingForGameStart:
		TickWaitingForGameStart();
		break;
	case EHarvestVariantsTestStep::Spikes:
		TickSpikes();
		break;
	case EHarvestVariantsTestStep::Ram:
		TickRam();
		break;
	case EHarvestVariantsTestStep::DriveThrough:
		TickDriveThrough();
		break;
	case EHarvestVariantsTestStep::SowerShot:
		TickSowerShot();
		break;
	case EHarvestVariantsTestStep::SowerBurn:
		TickSowerBurn();
		break;
	case EHarvestVariantsTestStep::Death:
		TickDeath();
		break;
	case EHarvestVariantsTestStep::Lineup:
		TickLineup();
		break;
	case EHarvestVariantsTestStep::Guns:
		TickGuns();
		break;
	case EHarvestVariantsTestStep::Wrecks:
		TickWrecks();
		break;
	case EHarvestVariantsTestStep::WallRam:
		TickWallRam();
		break;
	default:
		break;
	}
}

void UHarvestVariantsTestSubsystem::EnterStep(const EHarvestVariantsTestStep Step)
{
	M_Step = Step;
	M_Phase = 0;
	M_StepStartRealSeconds = FPlatformTime::Seconds();
	M_StepStartGameSeconds = GetWorld()->GetTimeSeconds();
}

float UHarvestVariantsTestSubsystem::GetStepGameSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStartGameSeconds;
}

void UHarvestVariantsTestSubsystem::Expect(const bool bCondition, const FString& What)
{
	M_Failures += bCondition ? 0 : 1;
	UE_LOG(LogRTSHarvestTest, Display, TEXT("RTS_HARVEST %s %s"), bCondition ? TEXT("PASS") : TEXT("FAIL"), *What);
}

void UHarvestVariantsTestSubsystem::Finish()
{
	UE_LOG(LogRTSHarvestTest, Display, TEXT("RTS_HARVEST RESULT %s failures=%d"),
	       M_Failures == 0 ? TEXT("PASS") : TEXT("FAIL"), M_Failures);
	EnterStep(EHarvestVariantsTestStep::Done);
	RTSFunctionLibrary::PopModalDialogSuppression();
	FPlatformMisc::RequestExit(false);
}

void UHarvestVariantsTestSubsystem::TickWaitingForGameStart()
{
	const double RealSeconds = FPlatformTime::Seconds() - M_StepStartRealSeconds;
	if (RealSeconds > HarvestVariantsTest::MaxStartSeconds)
	{
		Expect(false, TEXT("the game starts"));
		Finish();
		return;
	}
	if (RealSeconds < HarvestVariantsTest::HudBuildSeconds || not TryStartGame())
	{
		return;
	}
	FindBase();
	if (FParse::Param(FCommandLine::Get(), TEXT("RTSHarvestWallTest")))
	{
		EnterStep(EHarvestVariantsTestStep::WallRam);
		return;
	}
	EnterStep(FParse::Param(FCommandLine::Get(), TEXT("RTSHarvestBatch2Test"))
		          ? EHarvestVariantsTestStep::Lineup
		          : EHarvestVariantsTestStep::Spikes);
}

bool UHarvestVariantsTestSubsystem::TryStartGame()
{
	M_PlayerController = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not M_PlayerController.IsValid())
	{
		return false;
	}
	UPlayerStartGameControl* StartGameControl = M_PlayerController->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	KeepGameRunning();
	return true;
}

void UHarvestVariantsTestSubsystem::KeepGameRunning() const
{
	TArray<UUserWidget*> Pickers;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Pickers, UW_GameDifficultyPicker::StaticClass(), false);
	for (UUserWidget* const Picker : Pickers)
	{
		if (not IsValid(Picker) || not IsValid(Picker->WidgetTree) || not Picker->IsInViewport())
		{
			continue;
		}
		UButton* const NormalButton = Cast<UButton>(
			Picker->WidgetTree->FindWidget(HarvestVariantsTest::DifficultyButtonName));
		if (IsValid(NormalButton))
		{
			NormalButton->OnClicked.Broadcast();
		}
	}
	if (M_PlayerController.IsValid() && M_PlayerController->GetIsGameOnPause())
	{
		M_PlayerController->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

void UHarvestVariantsTestSubsystem::FindBase()
{
	M_Base = HarvestVariantsTest::DefaultBase;
	FString At;
	FString X;
	FString Y;
	if (FParse::Value(FCommandLine::Get(), HarvestVariantsTest::BaseSwitch, At, false) && At.Split(TEXT(","), &X, &Y))
	{
		M_Base = FVector(FCString::Atof(*X), FCString::Atof(*Y), 0.f);
	}
	M_Base = OnGround(M_Base);
	UE_LOG(LogRTSHarvestTest, Display, TEXT("RTS_HARVEST base %s"), *M_Base.ToCompactString());
}

FVector UHarvestVariantsTestSubsystem::OnGround(const FVector& Location) const
{
	const FVector Up(0.f, 0.f, HarvestVariantsTest::GroundTraceHalfHeight);
	const FCollisionObjectQueryParams Landscape(ECC_WorldStatic);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Location + Up, Location - Up, Landscape))
	{
		return Hit.ImpactPoint;
	}
	return Location;
}

ATankMaster* UHarvestVariantsTestSubsystem::SpawnTank(const TCHAR* ClassPath, const FVector& Location,
                                                      const float Yaw, const uint8 Player) const
{
	UClass* const TankClass = LoadClass<ATankMaster>(nullptr, ClassPath);
	if (not IsValid(TankClass))
	{
		return nullptr;
	}
	const FVector SpawnLocation = OnGround(Location) + FVector(0.f, 0.f, HarvestVariantsTest::SpawnHeight);
	ATankMaster* const Tank = Cast<ATankMaster>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), TankClass, FTransform(FRotator(0.f, Yaw, 0.f), SpawnLocation), Player));
	if (IsValid(Tank) && not IsValid(Tank->GetController()))
	{
		Tank->SpawnDefaultController();
	}
	return Tank;
}

void UHarvestVariantsTestSubsystem::DisableGuns(const ATankMaster* Tank) const
{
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

void UHarvestVariantsTestSubsystem::RevealAll() const
{
	TArray<ATankMaster*> Shown = {M_Dikobraz.Get(), M_Seyatel.Get(), M_RamTarget.Get(), M_GunTarget.Get()};
	for (const TWeakObjectPtr<ATankMaster>& Version : M_Versions)
	{
		Shown.Add(Version.Get());
	}
	for (ATankMaster* const Tank : Shown)
	{
		if (not IsValid(Tank))
		{
			continue;
		}
		if (UFowComp* const Fow = Tank->FindComponentByClass<UFowComp>())
		{
			Fow->StopFowParticipation();
		}
		Tank->SetActorHiddenInGame(false);
	}
}

void UHarvestVariantsTestSubsystem::KillActor(AActor* Actor) const
{
	if (not IsValid(Actor))
	{
		return;
	}
	constexpr float LethalDamage = 1000000.f;
	FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	Actor->TakeDamage(LethalDamage, DamageEvent, nullptr, nullptr);
}

void UHarvestVariantsTestSubsystem::TickSpikes()
{
	constexpr float SquadSpawnSeconds = 1.f;
	constexpr float TouchSeconds = 6.f;
	constexpr float EndSeconds = 10.f;
	if (M_Phase == 0)
	{
		M_SpikeSpot = M_Base + FVector(0.f, 7000.f, 0.f);
		M_Dikobraz = SpawnTank(HarvestVariantsTest::DikobrazClass, M_SpikeSpot, 0.f,
		                       HarvestVariantsTest::SovietPlayer);
		Expect(M_Dikobraz.IsValid(), TEXT("the Dikobraz spawns"));
		if (not M_Dikobraz.IsValid())
		{
			Finish();
			return;
		}
		++M_Phase;
	}
	if (M_Phase == 1 && GetStepGameSeconds() > SquadSpawnSeconds)
	{
		UClass* const SquadClass = LoadClass<ASquadController>(nullptr, HarvestVariantsTest::SquadClass);
		M_Squad = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), SquadClass, FTransform(M_SpikeSpot + FVector(0.f, 700.f, 100.f)),
			HarvestVariantsTest::GermanPlayer));
		Expect(M_Squad.IsValid(), TEXT("a German squad spawns"));
		++M_Phase;
	}
	if (GetStepGameSeconds() < TouchSeconds)
	{
		DisableGuns(M_Dikobraz.Get());
		return;
	}
	DisableGuns(M_Dikobraz.Get());
	HoldSoldiersAgainstHull();
	// The map's German guns find the tank once soldiers reveal it; it has to outlive the check.
	if (UHealthComponent* const Health = M_Dikobraz.IsValid()
		                                     ? M_Dikobraz->FindComponentByClass<UHealthComponent>()
		                                     : nullptr)
	{
		constexpr float TestHealth = 100000.f;
		Health->SetMaxHealth(TestHealth);
		Health->SetCurrentHealth(TestHealth);
	}
	constexpr float AimSeconds = 8.f;
	if (M_Phase == 2 && GetStepGameSeconds() > AimSeconds)
	{
		AimCamera(M_SpikeSpot, FVector(750.f, -650.f, 450.f));
		++M_Phase;
	}
	const USpikedHullComponent* const Spikes = M_Dikobraz.IsValid()
		                                           ? M_Dikobraz->FindComponentByClass<USpikedHullComponent>()
		                                           : nullptr;
	if (GetStepGameSeconds() < EndSeconds)
	{
		return;
	}
	const float Damage = IsValid(Spikes) ? Spikes->GetTotalContactDamage() : 0.f;
	UE_LOG(LogRTSHarvestTest, Display, TEXT("RTS_HARVEST spikes: soldiers %d, tank at %s"),
	       M_Squad.IsValid() ? M_Squad->GetSquadUnitsChecked().Num() : -1,
	       M_Dikobraz.IsValid() ? *M_Dikobraz->GetActorLocation().ToCompactString() : TEXT("gone"));
	Expect(Damage > 0.f, FString::Printf(TEXT("soldiers touching the spikes are hurt (%.0f damage)"), Damage));
	SavePicture(TEXT("Dikobraz_Spikes"));
	if (M_Squad.IsValid())
	{
		for (ASquadUnit* const Soldier : M_Squad->GetSquadUnitsChecked())
		{
			KillActor(Soldier);
		}
	}
	EnterStep(EHarvestVariantsTestStep::Ram);
}

void UHarvestVariantsTestSubsystem::HoldSoldiersAgainstHull()
{
	if (not M_Squad.IsValid() || not M_Dikobraz.IsValid())
	{
		return;
	}
	const FRTSVehicleFootprint Footprint = RTSVehicleFootprint::BuildFromChassisMesh(M_Dikobraz->GetTankMesh());
	if (not Footprint.GetIsValid())
	{
		return;
	}
	const FVector2D Forward = FVector2D(M_Dikobraz->GetActorForwardVector()).GetSafeNormal();
	const FVector2D Right(-Forward.Y, Forward.X);
	const FVector2D Center = Footprint.GetWorldCenter(FVector2D(M_Dikobraz->GetActorLocation()), Forward);
	int32 Index = 0;
	for (ASquadUnit* const Soldier : M_Squad->GetSquadUnitsChecked())
	{
		if (not IsValid(Soldier))
		{
			continue;
		}
		// Soldiers of a spawned squad match their squad's owner only once asked to.
		FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner(Soldier, HarvestVariantsTest::GermanPlayer);
		Soldier->Force_TerminateMovement();
		constexpr float Spacing = 90.f;
		constexpr float Outside = 30.f;
		const float Side = (Index % 2 == 0) ? 1.f : -1.f;
		const float Along = (Index / 2 - 1) * Spacing;
		const FVector2D Spot = Center + Forward * Along + Right * Side * (Footprint.HalfWidth + Outside);
		Soldier->SetActorLocation(FVector(Spot.X, Spot.Y, Soldier->GetActorLocation().Z), false, nullptr,
		                          ETeleportType::TeleportPhysics);
		++Index;
	}
}

int32 UHarvestVariantsTestSubsystem::GetRamCount() const
{
	const USpikedHullComponent* const Spikes = M_Dikobraz.IsValid()
		                                           ? M_Dikobraz->FindComponentByClass<USpikedHullComponent>()
		                                           : nullptr;
	return IsValid(Spikes) ? Spikes->GetRamCount() : 0;
}

float UHarvestVariantsTestSubsystem::GetRamTargetHealth() const
{
	const UHealthComponent* const Health = M_RamTarget.IsValid()
		                                       ? M_RamTarget->FindComponentByClass<UHealthComponent>()
		                                       : nullptr;
	return IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
}

float UHarvestVariantsTestSubsystem::GetRamGap() const
{
	if (not M_Dikobraz.IsValid() || not M_RamTarget.IsValid())
	{
		return -1.f;
	}
	const FRTSVehicleFootprint Rammer = RTSVehicleFootprint::BuildFromChassisMesh(M_Dikobraz->GetTankMesh());
	const FRTSVehicleFootprint Target = RTSVehicleFootprint::BuildFromChassisMesh(M_RamTarget->GetTankMesh());
	const FVector2D Forward = FVector2D(M_Dikobraz->GetActorForwardVector()).GetSafeNormal();
	const FVector2D TargetForward = FVector2D(M_RamTarget->GetActorForwardVector()).GetSafeNormal();
	const FVector2D Between = FVector2D(M_RamTarget->GetActorLocation())
		- Rammer.GetWorldCenter(FVector2D(M_Dikobraz->GetActorLocation()), Forward);
	const FVector2D Direction = Between.GetSafeNormal();
	return Between.Size() - Rammer.GetReachAlong(Forward, Direction)
		- Target.GetReachAlong(TargetForward, -Direction);
}

void UHarvestVariantsTestSubsystem::PutRamTargetInFront()
{
	if (not M_Dikobraz.IsValid() || not M_RamTarget.IsValid())
	{
		return;
	}
	const FRTSVehicleFootprint Rammer = RTSVehicleFootprint::BuildFromChassisMesh(M_Dikobraz->GetTankMesh());
	const FVector Forward = M_Dikobraz->GetActorForwardVector().GetSafeNormal2D();
	constexpr float TargetHalfWidth = 130.f;
	constexpr float Gap = 30.f;
	FVector Spot = M_Dikobraz->GetActorLocation() + Forward * (Rammer.HalfLength + TargetHalfWidth + Gap);
	Spot.Z = M_RamTarget->GetActorLocation().Z;
	const FRotator Across(0.f, M_Dikobraz->GetActorRotation().Yaw + 90.f, 0.f);
	M_RamTarget->SetActorLocationAndRotation(Spot, Across, false, nullptr, ETeleportType::TeleportPhysics);
}

void UHarvestVariantsTestSubsystem::TickRam()
{
	constexpr float OrderSeconds = 3.f;
	constexpr float PlaceSeconds = 8.f;
	constexpr float CheckSeconds = 10.f;
	constexpr float DriveDistance = 3600.f;
	const FVector Start = M_Base + FVector(0.f, 2500.f, 0.f);
	if (M_Phase == 0)
	{
		if (M_Dikobraz.IsValid())
		{
			M_Dikobraz->Destroy();
		}
		// The target waits aside and is put into the driving tank's path: the mechanic alone, without steering.
		M_Dikobraz = SpawnTank(HarvestVariantsTest::DikobrazClass, Start, 0.f, HarvestVariantsTest::SovietPlayer);
		M_RamTarget = SpawnTank(HarvestVariantsTest::TargetClass, Start + FVector(1000.f, 1500.f, 0.f), 90.f,
		                        HarvestVariantsTest::GermanPlayer);
		Expect(M_Dikobraz.IsValid() && M_RamTarget.IsValid(), TEXT("rammer and light tank spawn"));
		++M_Phase;
	}
	DisableGuns(M_Dikobraz.Get());
	DisableGuns(M_RamTarget.Get());
	if (M_Phase == 1 && GetStepGameSeconds() > OrderSeconds)
	{
		M_RamTargetHealth = GetRamTargetHealth();
		ICommands* const Commands = Cast<ICommands>(M_Dikobraz.Get());
		Expect(Commands && Commands->MoveToLocation(OnGround(Start + FVector(DriveDistance, 0.f, 0.f)), true,
		                                            FRotator::ZeroRotator) == ECommandQueueError::NoError,
		       TEXT("the move order is accepted"));
		++M_Phase;
	}
	if (M_Phase == 2 && GetStepGameSeconds() > PlaceSeconds)
	{
		UE_LOG(LogRTSHarvestTest, Display, TEXT("RTS_HARVEST ram: speed %.0f when the target appears"),
		       M_Dikobraz.IsValid() ? M_Dikobraz->GetVelocity().Size2D() : -1.f);
		PutRamTargetInFront();
		++M_Phase;
	}
	if (M_Phase != 3 || GetStepGameSeconds() < CheckSeconds)
	{
		return;
	}
	Expect(GetRamCount() > 0, FString::Printf(TEXT("hitting a light tank rams it (rams %d, health lost %.0f)"),
	                                          GetRamCount(), M_RamTargetHealth - GetRamTargetHealth()));
	if (M_Dikobraz.IsValid())
	{
		M_Dikobraz->Destroy();
	}
	if (M_RamTarget.IsValid())
	{
		M_RamTarget->Destroy();
	}
	EnterStep(EHarvestVariantsTestStep::DriveThrough);
}

void UHarvestVariantsTestSubsystem::TickDriveThrough()
{
	constexpr float OrderSeconds = 3.f;
	constexpr float EndSeconds = 25.f;
	const FVector Start = M_Base + FVector(0.f, 4500.f, 0.f);
	if (M_Phase == 0)
	{
		M_Dikobraz = SpawnTank(HarvestVariantsTest::DikobrazClass, Start, 0.f, HarvestVariantsTest::SovietPlayer);
		M_RamTarget = SpawnTank(HarvestVariantsTest::TargetClass, Start + FVector(1500.f, 0.f, 0.f), 90.f,
		                        HarvestVariantsTest::GermanPlayer);
		++M_Phase;
	}
	DisableGuns(M_Dikobraz.Get());
	DisableGuns(M_RamTarget.Get());
	if (M_Phase == 1 && GetStepGameSeconds() > OrderSeconds)
	{
		M_RamTargetHealth = GetRamTargetHealth();
		M_ClosestGap = TNumericLimits<float>::Max();
		if (ICommands* const Commands = Cast<ICommands>(M_Dikobraz.Get()))
		{
			Commands->MoveToLocation(OnGround(Start + FVector(3600.f, 0.f, 0.f)), true, FRotator::ZeroRotator);
		}
		++M_Phase;
	}
	if (M_Phase < 2)
	{
		return;
	}
	const float Gap = GetRamGap();
	M_ClosestGap = FMath::Min(M_ClosestGap, Gap);
	if (GetStepGameSeconds() < EndSeconds)
	{
		return;
	}
	// The movement steers around other vehicles; the spikes have to reach across that margin.
	Expect(GetRamCount() > 0, FString::Printf(
		       TEXT("a tank ordered through a light tank rakes it (closest gap %.0f cm, rams %d, health lost %.0f)"),
		       M_ClosestGap, GetRamCount(), M_RamTargetHealth - GetRamTargetHealth()));
	if (M_RamTarget.IsValid())
	{
		M_RamTarget->Destroy();
	}
	EnterStep(EHarvestVariantsTestStep::SowerShot);
}

int32 UHarvestVariantsTestSubsystem::GetActiveGroundFireCount() const
{
	for (TActorIterator<ARTSFireManager> It(GetWorld()); It; ++It)
	{
		return It->GetActiveGroundFireCount();
	}
	return 0;
}

void UHarvestVariantsTestSubsystem::TickSowerShot()
{
	constexpr float OrderSeconds = 4.f;
	constexpr float GiveUpSeconds = 40.f;
	constexpr float ShotDistance = 2500.f;
	const FVector Start = M_Base + FVector(0.f, -2500.f, 0.f);
	if (M_Phase == 0)
	{
		M_Seyatel = SpawnTank(HarvestVariantsTest::SeyatelClass, Start, 0.f, HarvestVariantsTest::SovietPlayer);
		Expect(M_Seyatel.IsValid(), TEXT("the Seyatel spawns"));
		if (not M_Seyatel.IsValid())
		{
			Finish();
			return;
		}
		++M_Phase;
	}
	if (M_Phase == 1 && GetStepGameSeconds() > OrderSeconds)
	{
		bool bHasSowerGun = false;
		for (const UWeaponState* const Weapon : FRTSWeaponHelpers::GetWeaponsMountedOnTank(M_Seyatel.Get()))
		{
			bHasSowerGun |= IsValid(Weapon)
				&& Weapon->GetRawWeaponData().WeaponName == EWeaponName::M_30S_122MM_Seyatel;
		}
		Expect(bHasSowerGun, TEXT("the Seyatel carries its own gun"));
		M_BurnTarget = OnGround(Start + FVector(ShotDistance, 0.f, 0.f));
		ICommands* const Commands = Cast<ICommands>(M_Seyatel.Get());
		Expect(Commands && Commands->AttackGround(M_BurnTarget, true) == ECommandQueueError::NoError,
		       TEXT("it accepts an attack on the ground"));
		++M_Phase;
	}
	const bool bIsBurning = GetActiveGroundFireCount() > 0;
	if (M_Phase == 2 && GetStepGameSeconds() > M_NextShotLogSeconds)
	{
		M_NextShotLogSeconds = GetStepGameSeconds() + 5.f;
		for (const UWeaponState* const Weapon : FRTSWeaponHelpers::GetWeaponsMountedOnTank(M_Seyatel.Get()))
		{
			if (IsValid(Weapon))
			{
				UE_LOG(LogRTSHarvestTest, Display, TEXT("RTS_HARVEST weapon %d mag %d range %.0f fire radius %.0f"),
				       static_cast<int32>(Weapon->GetRawWeaponData().WeaponName), Weapon->GetCurrentMagCapacity(),
				       Weapon->GetRange(), Weapon->GetRawWeaponData().GroundFire.RadiusCm);
			}
		}
	}
	if (not bIsBurning && GetStepGameSeconds() < GiveUpSeconds)
	{
		return;
	}
	Expect(bIsBurning, TEXT("its shell leaves a burning patch"));
	EnterStep(EHarvestVariantsTestStep::SowerBurn);
}

void UHarvestVariantsTestSubsystem::TickSowerBurn()
{
	constexpr float AimSeconds = 0.5f;
	constexpr float PictureSeconds = 3.f;
	constexpr float UnitPictureSeconds = 5.f;
	if (M_Phase == 0 && GetStepGameSeconds() > AimSeconds)
	{
		AimCamera(M_BurnTarget, FVector(-900.f, -900.f, 1100.f));
		++M_Phase;
	}
	if (M_Phase == 1 && GetStepGameSeconds() > PictureSeconds)
	{
		SavePicture(TEXT("Seyatel_Patch"));
		if (M_Seyatel.IsValid())
		{
			AimCamera(M_Seyatel->GetActorLocation(), FVector(800.f, -700.f, 450.f));
		}
		++M_Phase;
	}
	if (M_Phase == 2 && GetStepGameSeconds() > UnitPictureSeconds)
	{
		SavePicture(TEXT("Seyatel_InGame"));
		EnterStep(EHarvestVariantsTestStep::Death);
	}
}

void UHarvestVariantsTestSubsystem::TickDeath()
{
	constexpr float KillSeconds = 1.f;
	constexpr float PictureSeconds = 8.f;
	constexpr float SecondKillSeconds = 9.f;
	constexpr float SecondPictureSeconds = 16.f;
	if (M_Phase == 0 && GetStepGameSeconds() > KillSeconds)
	{
		if (M_Seyatel.IsValid())
		{
			const FVehicleDeathBlastVariant& Blast = M_Seyatel->GetDeathBlastVariant();
			Expect(Blast.ReachMultiplier > 1.f && Blast.DamageMultiplier > 1.f && IsValid(Blast.ExtraExplosion),
			       TEXT("the Seyatel has the bigger death blast"));
			AimCamera(M_Seyatel->GetActorLocation(), FVector(900.f, -800.f, 650.f));
			KillActor(M_Seyatel.Get());
		}
		++M_Phase;
	}
	if (M_Phase == 1 && GetStepGameSeconds() > PictureSeconds)
	{
		Expect(not M_Seyatel.IsValid() || not M_Seyatel->IsUnitAlive(), TEXT("the Seyatel dies"));
		SavePicture(TEXT("Seyatel_Wreck"));
		++M_Phase;
	}
	if (M_Phase == 2 && GetStepGameSeconds() > SecondKillSeconds)
	{
		if (M_Dikobraz.IsValid())
		{
			AimCamera(M_Dikobraz->GetActorLocation(), FVector(900.f, -800.f, 650.f));
			KillActor(M_Dikobraz.Get());
		}
		++M_Phase;
	}
	if (M_Phase == 3 && GetStepGameSeconds() > SecondPictureSeconds)
	{
		Expect(not M_Dikobraz.IsValid() || not M_Dikobraz->IsUnitAlive(), TEXT("the Dikobraz dies"));
		SavePicture(TEXT("Dikobraz_Wreck"));
		Finish();
	}
}

void UHarvestVariantsTestSubsystem::AimCamera(const FVector& LookAt, const FVector& Offset)
{
	if (not IsValid(M_Capture))
	{
		M_RenderTarget = UKismetRenderingLibrary::CreateRenderTarget2D(
			this, HarvestVariantsTest::PictureWidth, HarvestVariantsTest::PictureHeight, RTF_RGBA8_SRGB);
		M_Capture = GetWorld()->SpawnActor<ASceneCapture2D>();
		USceneCaptureComponent2D* const Component = M_Capture->GetCaptureComponent2D();
		Component->TextureTarget = M_RenderTarget;
		Component->CaptureSource = SCS_FinalColorLDR;
		Component->FOVAngle = 50.f;
		Component->bCaptureEveryFrame = true;
		Component->bAlwaysPersistRenderingState = true;
		// The fog of war is a post-process material; the pictures show the units.
		Component->ShowFlags.SetPostProcessMaterial(false);
		FPostProcessSettings& Settings = Component->PostProcessSettings;
		Settings.bOverride_DynamicGlobalIlluminationMethod = true;
		Settings.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
		Settings.bOverride_ReflectionMethod = true;
		Settings.ReflectionMethod = EReflectionMethod::Lumen;
		Settings.bOverride_AutoExposureSpeedUp = true;
		Settings.AutoExposureSpeedUp = 10.f;
		Settings.bOverride_AutoExposureSpeedDown = true;
		Settings.AutoExposureSpeedDown = 10.f;
		Component->PostProcessBlendWeight = 1.f;
	}
	const FVector Eye = LookAt + Offset;
	M_Capture->SetActorLocationAndRotation(Eye, (LookAt + FVector(0.f, 0.f, 80.f) - Eye).Rotation());
}

void UHarvestVariantsTestSubsystem::SavePicture(const FString& Name) const
{
	if (not IsValid(M_Capture) || not IsValid(M_RenderTarget))
	{
		return;
	}
	UKismetRenderingLibrary::ExportRenderTarget(GetWorld(), M_RenderTarget, M_Directory, Name + TEXT(".png"));
}
