// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "FieldKitRoofGrenadeTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Components/DirectionalLightComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Subsystems/FireSubsystem/RTSFireManager/RTSFireManager.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/Turret/EmbeddedInfantry/EmbeddedGrenadeLauncherTurret.h"
#include "RTS_Survival/Weapons/Turret/EmbeddedInfantry/EmbeddedTurretMountComponent.h"
#include "RTS_Survival/Weapons/WeaponData/FieldKits/FieldKitWeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSRoofGrenadeTest, Log, All);

namespace FieldKitRoofGrenadeTestPrivate
{
	bool IsShrapnelKit()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("FieldKitRoofShrapnelValidate"));
	}

	ETechnology GetKitTechnology()
	{
		return IsShrapnelKit() ? ETechnology::Tech_FieldKit_RoofShrapnel : ETechnology::Tech_FieldKit_RoofGrenadeLauncher;
	}

	float GetKitRange()
	{
		constexpr float RoofShrapnelRange = 1050.f;
		return IsShrapnelKit() ? RoofShrapnelRange : FieldKitWeapons::RoofGrenadeLauncherRange;
	}
	constexpr uint8 HostPlayer = 1;
	constexpr uint8 EnemyPlayer = 2;
	constexpr float StartDelaySeconds = 2.f;
	constexpr float BeforeResearchSeconds = 2.f;
	// The controller fills its tech map after async loads that take wall-clock time, while -benchmark game time runs
	// faster; wait in real seconds for the kit entry before researching.
	constexpr double TechMapTimeoutRealSeconds = 90.0;
	constexpr float MountTimeoutSeconds = 8.f;
	constexpr float MountSettleSeconds = 1.5f;
	// Long enough for several auto-engage searches with the vehicle and far infantry in sight.
	constexpr float NotEngagingSeconds = 7.f;
	constexpr float EngageTimeoutSeconds = 30.f;
	// After every gunner fired: time for the grenades to land and the ground to burn.
	// Grenade flight, burn and a second clip after the reload.
	constexpr float BurnSettleSeconds = 8.f;
	constexpr float GroundTraceHalfHeight = 100000.f;
	constexpr float UnitLift = 100.f;
	constexpr float SquadLift = 120.f;
	// Hosts stand far enough apart that no gunner reaches another host's enemies (range 10 m, far squad 15 m out).
	constexpr int32 HostsPerRow = 4;
	constexpr float HostSpacing = 3500.f;
	constexpr float EnemyVehicleDistance = 800.f;
	constexpr float FarSquadDistance = 1500.f;
	// Enemy squads walk toward the hosts; a far soldier that comes closer than this is put back at FarSquadDistance.
	constexpr float FarSquadHoldDistance = 1300.f;
	// A target may be acquired at the range edge and move a little before the next sample.
	constexpr float TargetRangeSlack = 60.f;
	constexpr float NearSquadDistance = 800.f;
	constexpr float RangeTolerance = 1.f;
	FName GetKitSocketName()
	{
		return IsShrapnelKit() ? TEXT("KitRoofShrapnel") : TEXT("KitGrenadeLauncher");
	}
	const FString LauncherMeshMarker = TEXT("GrenadeRifle");
	const FString WeaponMeshComponentName = TEXT("WeaponMesh");
	const FVector2D DefaultAnchor = FVector2D(16796.f, -15808.f);
	const TCHAR* const EnemyVehicleClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const EnemySquadClassPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");

	const TCHAR* GetMountName(const EFieldKitRoofGrenadeMount Mount)
	{
		switch (Mount)
		{
		case EFieldKitRoofGrenadeMount::None:
			return TEXT("none");
		case EFieldKitRoofGrenadeMount::Turret:
			return TEXT("turret");
		case EFieldKitRoofGrenadeMount::Hull:
			return TEXT("hull");
		}
		return TEXT("?");
	}

	const UMeshComponent* GetGunnerMountMesh(const AEmbeddedInfantryTurret* Gunner)
	{
		const USceneComponent* MountComponent = IsValid(Gunner) ? Gunner->GetParentComponent() : nullptr;
		return IsValid(MountComponent) ? Cast<UMeshComponent>(MountComponent->GetAttachParent()) : nullptr;
	}

	FString GetMeshAssetName(const UMeshComponent* Mesh)
	{
		if (const UStaticMeshComponent* StaticMesh = Cast<UStaticMeshComponent>(Mesh))
		{
			return GetNameSafe(StaticMesh->GetStaticMesh());
		}
		if (const USkinnedMeshComponent* SkinnedMesh = Cast<USkinnedMeshComponent>(Mesh))
		{
			return GetNameSafe(SkinnedMesh->GetSkinnedAsset());
		}
		return TEXT("?");
	}
}

bool UFieldKitRoofGrenadeTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FieldKitRoofGrenadeTestPrivate::IsShrapnelKit() || FParse::Param(FCommandLine::Get(), TEXT("FieldKitRoofGrenadeValidate"));
}

TStatId UFieldKitRoofGrenadeTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitRoofGrenadeTestSubsystem, STATGROUP_Tickables);
}

void UFieldKitRoofGrenadeTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Phase)
	{
	case EFieldKitRoofGrenadeTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EFieldKitRoofGrenadeTestPhase::BeforeResearch:
		TickBeforeResearch();
		return;
	case EFieldKitRoofGrenadeTestPhase::WaitingForMounts:
		TickWaitingForMounts();
		return;
	case EFieldKitRoofGrenadeTestPhase::NotEngagingOthers:
		TickNotEngagingOthers();
		return;
	case EFieldKitRoofGrenadeTestPhase::EngagingInfantry:
		TickEngagingInfantry();
		return;
	case EFieldKitRoofGrenadeTestPhase::Finished:
		return;
	}
}

void UFieldKitRoofGrenadeTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSRoofGrenadeTest, Display, TEXT("RTS_ROOFGRENADE_TEST CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSRoofGrenadeTest, Error, TEXT("RTS_ROOFGRENADE_TEST CHECK FAIL %s %s"), *Description, *Details);
}

float UFieldKitRoofGrenadeTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

void UFieldKitRoofGrenadeTestSubsystem::EnterPhase(const EFieldKitRoofGrenadeTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = GetNow();
}

void UFieldKitRoofGrenadeTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSRoofGrenadeTest, Display, TEXT("RTS_ROOFGRENADE_TEST RESULT %s passed=%d failed=%d research_path=%s"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount,
	       bM_ResearchedThroughTechManager ? TEXT("tech_manager") : TEXT("direct"));
	M_Phase = EFieldKitRoofGrenadeTestPhase::Finished;
	if (APlayerController* Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UFieldKitRoofGrenadeTestSubsystem::InitHostList()
{
	const bool bShrapnel = FieldKitRoofGrenadeTestPrivate::IsShrapnelKit();
	const FString Root = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/");
	const auto Add = [this, &Root, bShrapnel](const TCHAR* Label, const FString& RelativePackage,
	                               const EFieldKitRoofGrenadeMount ExpectedMount)
	{
		FFieldKitRoofGrenadeHostUnderTest Host;
		Host.Label = Label;
		const FString AssetName = FPaths::GetBaseFilename(RelativePackage);
		Host.ClassPath = Root + (bShrapnel ? TEXT("") : TEXT("Ger_ArmoredCar/")) + RelativePackage + TEXT(".") + AssetName + TEXT("_C");
		Host.ExpectedMount = ExpectedMount;
		M_Hosts.Add(Host);
	};
	constexpr EFieldKitRoofGrenadeMount Turret = EFieldKitRoofGrenadeMount::Turret;
	constexpr EFieldKitRoofGrenadeMount Hull = EFieldKitRoofGrenadeMount::Hull;
	if (bShrapnel)
	{
		const FString Jagd = TEXT("Ger_Medium/JagdPanzerIV70/Ger_Vehicle_JagdPanzerIV70");
		Add(TEXT("Jagdpanzer"), Jagd, Hull);
		Add(TEXT("Ambush"), Jagd + TEXT("_Ambush"), Hull);
		Add(TEXT("Siege"), Jagd + TEXT("_Siege"), Hull);
		Add(TEXT("Hetzer"), TEXT("Ger_Light/Hetzer/Ger_Vehicle_Hetzer"), Hull);
		Add(TEXT("Flame"), TEXT("Ger_Light/Hetzer/Flame/Ger_Vehicle_Hetzer_Flame"), Hull);
		Add(TEXT("Mortar"), TEXT("Ger_Light/Hetzer/Mortar/Ger_Vehicle_Hetzer_Mortar"), Hull);
		Add(TEXT("Control"), TEXT("Ger_ArmoredCar/Sdkfz231/Ger_ArmoredCar_Sdkfz_231"), EFieldKitRoofGrenadeMount::None);
		Add(TEXT("BuiltAfterResearch"), Jagd, Hull);
		M_Hosts.Last().bSpawnedAfterResearch = true;
		return;
	}
	Add(TEXT("Puma"), TEXT("Puma/Ger_ArmoredCar_Puma"), Turret);
	Add(TEXT("Puma_DualBarrel"), TEXT("Puma/Ger_ArmoredCar_Puma_DualBarrel"), Turret);
	Add(TEXT("Puma_OverchargedBeam"), TEXT("Puma/Ger_ArmoredCar_Puma_OverchargedBeam"), Turret);
	Add(TEXT("Puma_RadixiteSniper"), TEXT("Puma/Ger_ArmoredCar_Puma_RadixiteSniper"), Turret);
	Add(TEXT("FlamePuma"), TEXT("Puma/Ger_ArmoredCar_FlamePuma"), Turret);
	Add(TEXT("Sdkfz234_3"), TEXT("Sdkfz_234_3/Ger_ArmoredCar_Sdkfz_234_3"), Hull);
	Add(TEXT("Sdkfz234_3_IncendiarySupport"),
	    TEXT("Sdkfz_234_3/IncendiarySupport/Ger_ArmoredCar_Sdkfz_234_3_IncendiarySupport"), Hull);
	Add(TEXT("Sdkfz234_3_StummelAssault"),
	    TEXT("Sdkfz_234_3/StummelAssault/Ger_ArmoredCar_Sdkfz_234_3_StummelAssault"), Hull);
	// Control: an armoured car outside the kit.
	Add(TEXT("Control_Sdkfz231"), TEXT("Sdkfz231/Ger_ArmoredCar_Sdkfz_231"), EFieldKitRoofGrenadeMount::None);
	// Built after the research: the kit must reach new vehicles too.
	Add(TEXT("Puma_BuiltAfterResearch"), TEXT("Puma/Ger_ArmoredCar_Puma"), Turret);
	M_Hosts.Last().bSpawnedAfterResearch = true;
}

void UFieldKitRoofGrenadeTestSubsystem::TickWaitingForStart()
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return;
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	if (M_PhaseStartSeconds < 0.f)
	{
		M_PhaseStartSeconds = GetNow();
		return;
	}
	if (GetNow() - M_PhaseStartSeconds < StartDelaySeconds)
	{
		return;
	}
	if (not GetGroundAt(DefaultAnchor, M_Anchor))
	{
		Check(false, TEXT("found_ground_anchor"), DefaultAnchor.ToString());
		Finish();
		return;
	}
	FString CaptureDirectory;
	if (FParse::Value(FCommandLine::Get(), TEXT("FKCapture="), CaptureDirectory))
	{
		M_CaptureRig.Init(*GetWorld(), CaptureDirectory);
		if (FieldKitRoofGrenadeTestPrivate::IsShrapnelKit())
		{
			// Fill the dark side of the roof in offscreen contact sheets only.
			auto* Fill = NewObject<UDirectionalLightComponent>(Controller);
			Fill->SetWorldRotation(FRotator(-27., 52., 0.));
			Fill->SetIntensity(3.2f);
			Fill->SetLightColor(FLinearColor(.71f, .82f, 1.f));
			Fill->SetCastShadows(false);
			Fill->RegisterComponent();
		}
	}
	InitHostList();
	for (int32 HostIndex = 0; HostIndex < M_Hosts.Num(); ++HostIndex)
	{
		if (not M_Hosts[HostIndex].bSpawnedAfterResearch)
		{
			Check(SpawnHost(M_Hosts[HostIndex], HostIndex), TEXT("spawned_host"), M_Hosts[HostIndex].Label);
		}
	}
	UE_LOG(LogRTSRoofGrenadeTest, Display, TEXT("RTS_ROOFGRENADE_TEST START hosts=%d anchor=%s"), M_Hosts.Num(),
	       *M_Anchor.ToCompactString());
	EnterPhase(EFieldKitRoofGrenadeTestPhase::BeforeResearch);
}

bool UFieldKitRoofGrenadeTestSubsystem::SpawnHost(FFieldKitRoofGrenadeHostUnderTest& Host, const int32 SlotIndex)
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	const int32 Row = SlotIndex / HostsPerRow;
	const int32 Column = SlotIndex % HostsPerRow;
	const FVector2D Spot(M_Anchor.X - Row * HostSpacing, M_Anchor.Y + Column * HostSpacing);
	FVector Ground;
	if (not GetGroundAt(Spot, Ground))
	{
		Ground = FVector(Spot.X, Spot.Y, M_Anchor.Z);
	}
	Host.Vehicle = SpawnUnitForPlayer(Host.ClassPath, FTransform(Ground + FVector(0.f, 0.f, UnitLift)), HostPlayer);
	if (Host.Vehicle.IsValid() && M_CaptureRig.GetIsEnabled())
	{
		constexpr float CaptureDuration = 90.f;
		Host.Vehicle->PrestreamTextures(CaptureDuration, true);
	}
	return Host.Vehicle.IsValid();
}

void UFieldKitRoofGrenadeTestSubsystem::TickBeforeResearch()
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	KeepHostsAlive();
	if (GetNow() - M_PhaseStartSeconds < BeforeResearchSeconds)
	{
		return;
	}
	if (not GetIsTechMapReadyOrTimedOut())
	{
		return;
	}
	for (const FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		if (Host.Vehicle.IsValid())
		{
			LogHostMeshes(Host);
			CheckHostBeforeResearch(Host);
		}
	}
	ResearchKit();
	for (int32 HostIndex = 0; HostIndex < M_Hosts.Num(); ++HostIndex)
	{
		if (M_Hosts[HostIndex].bSpawnedAfterResearch)
		{
			Check(SpawnHost(M_Hosts[HostIndex], HostIndex), TEXT("spawned_host_after_research"),
			      M_Hosts[HostIndex].Label);
		}
	}
	EnterPhase(EFieldKitRoofGrenadeTestPhase::WaitingForMounts);
}

bool UFieldKitRoofGrenadeTestSubsystem::GetIsTechMapReadyOrTimedOut()
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	const double NowRealSeconds = FPlatformTime::Seconds();
	if (M_TechMapWaitStartRealSeconds < 0.0)
	{
		M_TechMapWaitStartRealSeconds = NowRealSeconds;
	}
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(GetKitTechnology()))
	{
		UE_LOG(LogRTSRoofGrenadeTest, Display, TEXT("RTS_ROOFGRENADE_TEST tech map ready after %.1f real s"),
		       NowRealSeconds - M_TechMapWaitStartRealSeconds);
		return true;
	}
	return NowRealSeconds - M_TechMapWaitStartRealSeconds > TechMapTimeoutRealSeconds;
}

void UFieldKitRoofGrenadeTestSubsystem::CheckHostBeforeResearch(const FFieldKitRoofGrenadeHostUnderTest& Host)
{
	const bool bIsControl = Host.ExpectedMount == EFieldKitRoofGrenadeMount::None;
	const int32 KitMountCount = GetKitMounts(Host.Vehicle.Get()).Num();
	Check(bIsControl ? KitMountCount == 0 : KitMountCount == 1, TEXT("kit_mount_count"),
	      FString::Printf(TEXT("%s kit_mounts=%d"), *Host.Label, KitMountCount));
	Check(GetMountedRoofGunners(Host.Vehicle.Get()).IsEmpty(), TEXT("no_gunner_before_research"), Host.Label);
}

void UFieldKitRoofGrenadeTestSubsystem::ResearchKit()
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	const bool bInControllerMap = IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(GetKitTechnology());
	Check(bInControllerMap, TEXT("kit_in_controller_tech_map"));
	Check(IsValid(TechManager), TEXT("tech_manager"));
	if (bInControllerMap && IsValid(TechManager))
	{
		TechManager->OnTechResearched(GetKitTechnology());
		bM_ResearchedThroughTechManager = true;
		return;
	}
	// Without the map entry, mount directly so the placement checks still run.
	for (const FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		for (UEmbeddedTurretMountComponent* Mount : GetKitMounts(Host.Vehicle.Get()))
		{
			Mount->RequestMount();
		}
	}
}

void UFieldKitRoofGrenadeTestSubsystem::TickWaitingForMounts()
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	KeepHostsAlive();
	bool bAllMounted = true;
	for (const FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		if (Host.ExpectedMount != EFieldKitRoofGrenadeMount::None && Host.Vehicle.IsValid())
		{
			bAllMounted &= not GetMountedRoofGunners(Host.Vehicle.Get()).IsEmpty();
		}
	}
	const float Elapsed = GetNow() - M_PhaseStartSeconds;
	if ((not bAllMounted || Elapsed < MountSettleSeconds) && Elapsed < MountTimeoutSeconds)
	{
		return;
	}
	for (FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		CheckHostAfterResearch(Host);
	}
	for (const FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		CheckRepeatedMountRequestAddsNothing(Host);
		CaptureHost(Host);
	}
	StartNotEngagingOthers();
}

void UFieldKitRoofGrenadeTestSubsystem::CheckHostAfterResearch(FFieldKitRoofGrenadeHostUnderTest& Host)
{
	if (not Host.Vehicle.IsValid())
	{
		Check(false, TEXT("host_alive"), Host.Label);
		return;
	}
	const TArray<AEmbeddedInfantryTurret*> Gunners = GetMountedRoofGunners(Host.Vehicle.Get());
	if (Host.ExpectedMount == EFieldKitRoofGrenadeMount::None)
	{
		Check(Gunners.IsEmpty(), TEXT("control_has_no_gunner"), Host.Label);
		return;
	}
	if (Host.bSpawnedAfterResearch && not bM_ResearchedThroughTechManager)
	{
		// The direct-mount fallback never researches the kit, so a tank built afterwards has nothing to mount.
		UE_LOG(LogRTSRoofGrenadeTest, Warning, TEXT("RTS_ROOFGRENADE_TEST SKIP %s: kit not researched (direct path)"),
		       *Host.Label);
		return;
	}
	Check(Gunners.Num() == 1, TEXT("one_gunner"), FString::Printf(TEXT("%s count=%d"), *Host.Label, Gunners.Num()));
	if (Gunners.IsEmpty())
	{
		LogHostMeshes(Host);
		return;
	}
	Host.Gunner = Gunners[0];
	CheckGunnerMountMesh(Host);
	const ATankMaster* Tank = Cast<ATankMaster>(Host.Vehicle.Get());
	Check(IsValid(Tank) && Tank->GetTurrets().Contains(Gunners[0]), TEXT("registered_with_host_turrets"), Host.Label);
	CheckGunnerHoldsLauncher(Host);
	CheckGunnerWeapon(Host);
	CheckGunnerIsClean(Host);
}

void UFieldKitRoofGrenadeTestSubsystem::CheckGunnerMountMesh(const FFieldKitRoofGrenadeHostUnderTest& Host)
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	const UMeshComponent* MountMesh = GetGunnerMountMesh(Host.Gunner.Get());
	const AActor* MeshOwner = IsValid(MountMesh) ? MountMesh->GetOwner() : nullptr;
	const EFieldKitRoofGrenadeMount ActualMount = not IsValid(MeshOwner)
		                                              ? EFieldKitRoofGrenadeMount::None
		                                              : MeshOwner == Host.Vehicle.Get()
		                                              ? EFieldKitRoofGrenadeMount::Hull
		                                              : EFieldKitRoofGrenadeMount::Turret;
	const FVector LocalGunner = Host.Vehicle->GetActorTransform().InverseTransformPosition(
		Host.Gunner->GetActorLocation());
	Check(ActualMount == Host.ExpectedMount && MountMesh->DoesSocketExist(GetKitSocketName()), TEXT("mounted_on_expected_mesh"),
	      FString::Printf(TEXT("%s mount=%s expected=%s mesh=%s owner=%s gunner_local=%s"), *Host.Label,
	                      GetMountName(ActualMount), GetMountName(Host.ExpectedMount), *GetMeshAssetName(MountMesh),
	                      *GetNameSafe(MeshOwner ? MeshOwner->GetClass() : nullptr), *LocalGunner.ToCompactString()));
	if (ActualMount != Host.ExpectedMount)
	{
		LogHostMeshes(Host);
	}
}

void UFieldKitRoofGrenadeTestSubsystem::CheckGunnerHoldsLauncher(const FFieldKitRoofGrenadeHostUnderTest& Host)
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	TArray<UStaticMeshComponent*> StaticMeshes;
	Host.Gunner->GetComponents<UStaticMeshComponent>(StaticMeshes);
	FString WeaponMeshName = TEXT("none");
	for (const UStaticMeshComponent* StaticMesh : StaticMeshes)
	{
		if (StaticMesh->GetName() == WeaponMeshComponentName)
		{
			WeaponMeshName = GetNameSafe(StaticMesh->GetStaticMesh());
		}
	}
	Check(WeaponMeshName.Contains(IsShrapnelKit() ? FString(TEXT("RoofShrapnel")) : LauncherMeshMarker), TEXT("gunner_holds_launcher"),
	      FString::Printf(TEXT("%s weapon_mesh=%s"), *Host.Label, *WeaponMeshName));
}

void UFieldKitRoofGrenadeTestSubsystem::CheckGunnerWeapon(const FFieldKitRoofGrenadeHostUnderTest& Host)
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	TArray<UWeaponState*> Weapons = Host.Gunner->GetWeapons();
	Check(Weapons.Num() == 1, TEXT("one_weapon"), FString::Printf(TEXT("%s weapons=%d"), *Host.Label, Weapons.Num()));
	const float Range = Host.Gunner->GetMaxWeaponRange();
	Check(FMath::IsNearlyEqual(Range, GetKitRange(), RangeTolerance), TEXT("kit_range"),
	      FString::Printf(TEXT("%s range=%.0f"), *Host.Label, Range));
	if (Weapons.IsEmpty() || not IsValid(Weapons[0]))
	{
		return;
	}
	const FWeaponData& Raw = Weapons[0]->GetRawWeaponData();
	const FWeaponData Fired = Weapons[0]->GetWeaponDataAdjustedForShellType();
	Check(IsShrapnelKit() ? Raw.WeaponName == EWeaponName::RoofShrapnel && not Raw.GroundFire.GetIsEnabled()
	                      : Raw.WeaponName == EWeaponName::RoofGrenadeLauncher_30MM_Incendiary && Raw.GroundFire.GetIsEnabled(),
	      TEXT("correct_roof_weapon"), Host.Label);
	UE_LOG(LogRTSRoofGrenadeTest, Display,
	       TEXT("RTS_ROOFGRENADE_TEST WEAPON %s fired_damage=%.1f fired_tnt=%.1f shrapnel_dmg=%.1f shrapnel_range=%.0f "
		       "shrapnel_count=%d pen=%.1f mag=%d cooldown=%.2f reload=%.2f accuracy=%d fire_radius=%.0f fire_seconds=%.1f "
		       "fire_dps=%.1f class=%s"),
	       *Host.Label, Fired.BaseDamage, Fired.TNTExplosiveGrams, Fired.ShrapnelDamage, Fired.ShrapnelRange,
	       Fired.ShrapnelParticles, Fired.ArmorPen, Raw.MagCapacity, Raw.BaseCooldown, Raw.ReloadSpeed, Raw.Accuracy,
	       Raw.GroundFire.RadiusCm, Raw.GroundFire.DurationSeconds, Raw.GroundFire.DamagePerSecond,
	       *Host.Gunner->GetClass()->GetName());
}

void UFieldKitRoofGrenadeTestSubsystem::CheckGunnerIsClean(const FFieldKitRoofGrenadeHostUnderTest& Host)
{
	TArray<UPrimitiveComponent*> PrimitiveComponents;
	Host.Gunner->GetComponents<UPrimitiveComponent>(PrimitiveComponents);
	FString Offenders;
	for (const UPrimitiveComponent* PrimitiveComponent : PrimitiveComponents)
	{
		const bool bClean = PrimitiveComponent->GetCollisionEnabled() == ECollisionEnabled::NoCollision
			&& not PrimitiveComponent->CanEverAffectNavigation();
		if (not bClean)
		{
			Offenders += PrimitiveComponent->GetName() + TEXT(" ");
		}
	}
	Check(Offenders.IsEmpty(), TEXT("no_collision_or_navigation"),
	      FString::Printf(TEXT("%s offenders=%s"), *Host.Label, *Offenders));
}

void UFieldKitRoofGrenadeTestSubsystem::CheckRepeatedMountRequestAddsNothing(
	const FFieldKitRoofGrenadeHostUnderTest& Host)
{
	if (not Host.Vehicle.IsValid() || Host.ExpectedMount == EFieldKitRoofGrenadeMount::None)
	{
		return;
	}
	for (UEmbeddedTurretMountComponent* Mount : GetKitMounts(Host.Vehicle.Get()))
	{
		Mount->RequestMount();
	}
	const int32 GunnerCount = GetMountedRoofGunners(Host.Vehicle.Get()).Num();
	Check(GunnerCount == 1, TEXT("repeated_request_adds_nothing"),
	      FString::Printf(TEXT("%s count=%d"), *Host.Label, GunnerCount));
}

void UFieldKitRoofGrenadeTestSubsystem::StartNotEngagingOthers()
{
	M_BaselineGroundFires = GetActiveGroundFireCount();
	SilenceHostWeapons();
	for (FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		if (Host.Gunner.IsValid())
		{
			PlaceOthersAroundGunner(Host);
		}
	}
	EnterPhase(EFieldKitRoofGrenadeTestPhase::NotEngagingOthers);
}

void UFieldKitRoofGrenadeTestSubsystem::PlaceOthersAroundGunner(FFieldKitRoofGrenadeHostUnderTest& Host)
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	const FVector GunnerLocation = Host.Gunner->GetActorLocation();
	const FVector Right = Host.Vehicle->GetActorRightVector();
	const FVector VehicleSpot = GetGroundNear(GunnerLocation + Right * EnemyVehicleDistance);
	Host.EnemyVehicle = SpawnUnitForPlayer(EnemyVehicleClassPath, FTransform(VehicleSpot + FVector(0.f, 0.f, UnitLift)),
	                                       EnemyPlayer);
	Host.FarSquad = SpawnEnemySquad(GetGroundNear(GunnerLocation - Right * FarSquadDistance));
	Check(Host.EnemyVehicle.IsValid() && Host.FarSquad.IsValid(), TEXT("spawned_vehicle_and_far_infantry"), Host.Label);
	// What the host does for an attack order on the vehicle; the gunner must refuse both and keep auto-engaging.
	if (Host.EnemyVehicle.IsValid())
	{
		Host.Gunner->SetEngageSpecificTarget(Host.EnemyVehicle.Get());
		Host.Gunner->SetEngageGroundLocation(Host.EnemyVehicle->GetActorLocation());
	}
	Host.LastMagazineCount = INDEX_NONE;
}

void UFieldKitRoofGrenadeTestSubsystem::TickNotEngagingOthers()
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	KeepHostsAlive();
	SilenceHostWeapons();
	MatchEnemySoldiersToSquadOwner();
	HoldFarSquadsAway();
	for (FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		SampleGunner(Host, Host.ShotsBeforeInfantry, false);
	}
	if (GetNow() - M_PhaseStartSeconds < NotEngagingSeconds)
	{
		return;
	}
	for (const FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		if (not Host.Gunner.IsValid())
		{
			continue;
		}
		Check(Host.ShotsBeforeInfantry == 0 && not Host.bTargetedVehicle, TEXT("ignores_vehicle_and_far_infantry"),
		      FString::Printf(TEXT("%s shots=%d targeted_vehicle=%d targeted_far_infantry=%d"), *Host.Label,
		                      Host.ShotsBeforeInfantry, Host.bTargetedVehicle ? 1 : 0, Host.bTargetedFarSquad ? 1 : 0));
	}
	Check(GetActiveGroundFireCount() == M_BaselineGroundFires, TEXT("no_fire_before_infantry"),
	      FString::Printf(TEXT("fires=%d baseline=%d"), GetActiveGroundFireCount(), M_BaselineGroundFires));
	StartEngagingInfantry();
}

void UFieldKitRoofGrenadeTestSubsystem::StartEngagingInfantry()
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	for (FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		if (not Host.Gunner.IsValid())
		{
			continue;
		}
		const FVector Behind = Host.Gunner->GetActorLocation() - Host.Vehicle->GetActorForwardVector() * NearSquadDistance;
		Host.NearSquad = SpawnEnemySquad(GetGroundNear(Behind));
		Check(Host.NearSquad.IsValid(), TEXT("spawned_near_infantry"), Host.Label);
	}
	EnterPhase(EFieldKitRoofGrenadeTestPhase::EngagingInfantry);
}

void UFieldKitRoofGrenadeTestSubsystem::TickEngagingInfantry()
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	KeepHostsAlive();
	SilenceHostWeapons();
	MatchEnemySoldiersToSquadOwner();
	HoldFarSquadsAway();
	PinNearSquads();
	M_MaxGroundFiresWhileEngaging = FMath::Max(M_MaxGroundFiresWhileEngaging, GetActiveGroundFireCount());
	bool bAllFired = true;
	for (FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		if (not Host.Gunner.IsValid())
		{
			continue;
		}
		if (Host.NearSquadStartHealth <= 0.f)
		{
			Host.NearSquadStartHealth = GetSquadHealth(Host.NearSquad.Get());
		}
		SampleGunner(Host, Host.ShotsAtInfantry, true);
		bAllFired &= Host.ShotsAtInfantry > 0;
	}
	const float Elapsed = GetNow() - M_PhaseStartSeconds;
	if (bAllFired && M_AllFiredSeconds < 0.f)
	{
		M_AllFiredSeconds = Elapsed;
	}
	const bool bBurnSettled = M_AllFiredSeconds >= 0.f && Elapsed - M_AllFiredSeconds >= BurnSettleSeconds;
	if (not bBurnSettled && Elapsed < EngageTimeoutSeconds)
	{
		return;
	}
	FinishEngagingInfantry();
}

void UFieldKitRoofGrenadeTestSubsystem::FinishEngagingInfantry()
{
	const float MaxAllowedTargetDistance = FieldKitRoofGrenadeTestPrivate::GetKitRange()
		+ FieldKitRoofGrenadeTestPrivate::TargetRangeSlack;
	const int32 GroundFires = M_MaxGroundFiresWhileEngaging;
	for (FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		if (Host.ExpectedMount != EFieldKitRoofGrenadeMount::None)
		{
			Check(Host.Gunner.IsValid(), TEXT("gunner_survives_test"),
			      FString::Printf(TEXT("%s host_alive=%d"), *Host.Label, Host.Vehicle.IsValid() ? 1 : 0));
		}
		if (not Host.Gunner.IsValid())
		{
			continue;
		}
		const float NearSquadHealth = GetSquadHealth(Host.NearSquad.Get());
		Check(Host.ShotsAtInfantry > 0 && Host.bTargetedNearSquad, TEXT("fires_at_near_infantry"),
		      FString::Printf(TEXT("%s shots=%d"), *Host.Label, Host.ShotsAtInfantry));
		Check(not Host.bTargetedVehicle && not Host.bTargetedFarSquad, TEXT("never_targets_vehicle_or_far_infantry"),
		      FString::Printf(TEXT("%s vehicle=%d far=%d"), *Host.Label, Host.bTargetedVehicle ? 1 : 0,
		                      Host.bTargetedFarSquad ? 1 : 0));
		Check(Host.MaxTargetDistance <= MaxAllowedTargetDistance,
		      TEXT("targets_only_within_10m"), FString::Printf(TEXT("%s max_target_dist2d=%.0f"), *Host.Label,
		                                                          Host.MaxTargetDistance));
		Check(Host.NearSquadStartHealth > 0.f && NearSquadHealth < Host.NearSquadStartHealth, TEXT("near_infantry_hurt"),
		      FString::Printf(TEXT("%s health=%.0f start=%.0f"), *Host.Label, NearSquadHealth,
		                      Host.NearSquadStartHealth));
		CaptureHost(Host);
	}
	Check(FieldKitRoofGrenadeTestPrivate::IsShrapnelKit() ? GroundFires == M_BaselineGroundFires : GroundFires > M_BaselineGroundFires, TEXT("expected_ground_fire"),
	      FString::Printf(TEXT("max_fires=%d baseline=%d"), GroundFires, M_BaselineGroundFires));
	Finish();
}

void UFieldKitRoofGrenadeTestSubsystem::SampleGunner(FFieldKitRoofGrenadeHostUnderTest& Host, int32& InOutShots,
                                                     const bool bOnlyShotsAtNearSquad)
{
	AEmbeddedInfantryTurret* Gunner = Host.Gunner.Get();
	if (not IsValid(Gunner))
	{
		return;
	}
	const AActor* Target = Gunner->GetCurrentTargetActor();
	const bool bTargetIsNearSquad = GetIsSoldierOfSquad(Target, Host.NearSquad.Get());
	if (IsValid(Target))
	{
		Host.bTargetedVehicle |= Target == Host.EnemyVehicle.Get();
		Host.bTargetedFarSquad |= GetIsSoldierOfSquad(Target, Host.FarSquad.Get());
		Host.bTargetedNearSquad |= GetIsSoldierOfSquad(Target, Host.NearSquad.Get());
		if (Host.LastLoggedTarget.Get() != Target)
		{
			// Measured when the gunner picks the target; a soldier may walk off before the gunner drops him.
			Host.MaxTargetDistance = FMath::Max(Host.MaxTargetDistance,
			                                    FVector::Dist2D(Gunner->GetActorLocation(), Target->GetActorLocation()));
		}
		LogNewTarget(Host, Target);
	}
	TArray<UWeaponState*> Weapons = Gunner->GetWeapons();
	if (Weapons.IsEmpty() || not IsValid(Weapons[0]))
	{
		return;
	}
	const int32 Magazine = Weapons[0]->GetCurrentMagCapacity();
	// A soldier of a neighbouring host's squad that walked within 10 m is a valid target, but not the 8 m squad.
	const bool bCountShots = not bOnlyShotsAtNearSquad || bTargetIsNearSquad;
	if (Host.LastMagazineCount != INDEX_NONE && bCountShots)
	{
		InOutShots += FMath::Max(0, Host.LastMagazineCount - Magazine);
	}
	Host.LastMagazineCount = Magazine;
}

void UFieldKitRoofGrenadeTestSubsystem::LogNewTarget(FFieldKitRoofGrenadeHostUnderTest& Host, const AActor* Target)
{
	if (Host.LastLoggedTarget.Get() == Target)
	{
		return;
	}
	Host.LastLoggedTarget = Target;
	const FVector GunnerLocation = Host.Gunner->GetActorLocation();
	const TCHAR* Kind = Target == Host.EnemyVehicle.Get()
		                    ? TEXT("vehicle")
		                    : GetIsSoldierOfSquad(Target, Host.FarSquad.Get())
		                    ? TEXT("far_squad")
		                    : GetIsSoldierOfSquad(Target, Host.NearSquad.Get())
		                    ? TEXT("near_squad")
		                    : TEXT("other");
	UE_LOG(LogRTSRoofGrenadeTest, Display,
	       TEXT("RTS_ROOFGRENADE_TEST TARGET %s %s %s dist2d=%.0f far_squad_dist2d=%.0f"), *Host.Label, Kind,
	       *GetNameSafe(Target), FVector::Dist2D(GunnerLocation, Target->GetActorLocation()),
	       Host.FarSquad.IsValid() ? FVector::Dist2D(GunnerLocation, Host.FarSquad->GetActorLocation()) : -1.f);
}

void UFieldKitRoofGrenadeTestSubsystem::SilenceHostWeapons() const
{
	// The hosts' own guns stay quiet, so every shot and burn near a host is its grenade gunner's. The enemy vehicle
	// stays quiet too: its gun killed hosts (and so their gunners) faster than KeepHostsAlive healed them.
	for (const FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		SilenceTankWeapons(Cast<ATankMaster>(Host.Vehicle.Get()));
		SilenceTankWeapons(Cast<ATankMaster>(Host.EnemyVehicle.Get()));
	}
}

void UFieldKitRoofGrenadeTestSubsystem::SilenceTankWeapons(const ATankMaster* Tank)
{
	if (not IsValid(Tank))
	{
		return;
	}
	for (ACPPTurretsMaster* Turret : Tank->GetTurrets())
	{
		if (IsValid(Turret) && not Turret->IsA<AEmbeddedInfantryTurret>())
		{
			Turret->DisableTurret();
		}
	}
	for (UHullWeaponComponent* HullWeapon : Tank->GetHullWeapons())
	{
		if (IsValid(HullWeapon))
		{
			HullWeapon->DisableHullWeapon();
		}
	}
}

void UFieldKitRoofGrenadeTestSubsystem::KeepHostsAlive() const
{
	for (const FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		UHealthComponent* Health = Host.Vehicle.IsValid()
			                           ? Host.Vehicle->FindComponentByClass<UHealthComponent>()
			                           : nullptr;
		if (IsValid(Health))
		{
			// AddHealth raises max health; only refill the current health.
			Health->SetCurrentHealth(Health->GetMaxHealth());
		}
	}
}

void UFieldKitRoofGrenadeTestSubsystem::MatchEnemySoldiersToSquadOwner() const
{
	for (const FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		for (ASquadController* Squad : {Host.FarSquad.Get(), Host.NearSquad.Get()})
		{
			if (not IsValid(Squad))
			{
				continue;
			}
			for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
			{
				FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner(Soldier, FieldKitRoofGrenadeTestPrivate::EnemyPlayer);
			}
		}
	}
}

void UFieldKitRoofGrenadeTestSubsystem::HoldFarSquadsAway() const
{
	TArray<FVector> GunnerLocations;
	for (const FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		if (Host.Gunner.IsValid())
		{
			GunnerLocations.Add(Host.Gunner->GetActorLocation());
		}
	}
	for (const FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		if (IsValid(Host.FarSquad.Get()))
		{
			HoldSquadAway(Host.FarSquad.Get(), GunnerLocations);
		}
	}
}

void UFieldKitRoofGrenadeTestSubsystem::HoldSquadAway(ASquadController* Squad,
                                                      const TArray<FVector>& GunnerLocations) const
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	// Squads walk toward the nearest enemy, which can be a neighbouring host; keep them out of every gunner's range.
	for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		for (const FVector& GunnerLocation : GunnerLocations)
		{
			HoldSoldierAwayFrom(Soldier, GunnerLocation);
		}
	}
}

void UFieldKitRoofGrenadeTestSubsystem::HoldSoldierAwayFrom(ASquadUnit* Soldier, const FVector& GunnerLocation) const
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	const FVector SoldierLocation = Soldier->GetActorLocation();
	if (FVector::Dist2D(SoldierLocation, GunnerLocation) >= FarSquadHoldDistance)
	{
		return;
	}
	const FVector Away = (SoldierLocation - GunnerLocation).GetSafeNormal2D();
	const FVector HeldLocation = GunnerLocation + Away * FarSquadDistance;
	Soldier->SetActorLocation(FVector(HeldLocation.X, HeldLocation.Y, SoldierLocation.Z), false, nullptr,
	                          ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* Movement = Soldier->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}
}

void UFieldKitRoofGrenadeTestSubsystem::PinNearSquads()
{
	// The spec's 8 m squad stands at 8 m: squads walk toward the hosts, and an arcing grenade lands where its target
	// stood at launch, so walking soldiers are mostly missed (reported as a balance note, not tested here).
	for (const FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		if (not IsValid(Host.NearSquad.Get()))
		{
			continue;
		}
		for (ASquadUnit* Soldier : Host.NearSquad->GetSquadUnitsChecked())
		{
			PinSoldier(Soldier);
		}
	}
}

void UFieldKitRoofGrenadeTestSubsystem::PinSoldier(ASquadUnit* Soldier)
{
	const TWeakObjectPtr<ASquadUnit> WeakSoldier(Soldier);
	const FVector* const PinnedLocation = M_PinnedSoldierLocations.Find(WeakSoldier);
	if (PinnedLocation == nullptr)
	{
		M_PinnedSoldierLocations.Add(WeakSoldier, Soldier->GetActorLocation());
		return;
	}
	Soldier->SetActorLocation(*PinnedLocation, false, nullptr, ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* Movement = Soldier->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}
}

void UFieldKitRoofGrenadeTestSubsystem::LogHostMeshes(const FFieldKitRoofGrenadeHostUnderTest& Host) const
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	// Variants set their own meshes at runtime; list them so the kit socket can go on the right one.
	const URTSComponent* RTSComponent = Host.Vehicle->FindComponentByClass<URTSComponent>();
	UE_LOG(LogRTSRoofGrenadeTest, Display, TEXT("RTS_ROOFGRENADE_TEST HOST %s class=%s subtype=%s"), *Host.Label,
	       *Host.Vehicle->GetClass()->GetName(),
	       IsValid(RTSComponent) ? *UEnum::GetValueAsString(RTSComponent->GetSubtypeAsTankSubtype()) : TEXT("?"));
	TArray<AActor*> Actors = {Host.Vehicle.Get()};
	Host.Vehicle->GetAttachedActors(Actors, false, true);
	for (const AActor* Actor : Actors)
	{
		TArray<UMeshComponent*> Meshes;
		Actor->GetComponents<UMeshComponent>(Meshes);
		for (const UMeshComponent* Mesh : Meshes)
		{
			const FTransform MeshToVehicle = Mesh->GetComponentTransform().GetRelativeTransform(
				Host.Vehicle->GetActorTransform());
			UE_LOG(LogRTSRoofGrenadeTest, Display,
			       TEXT("RTS_ROOFGRENADE_TEST MESH %s actor=%s component=%s asset=%s visible=%d at=%s rot=%s scale=%s "
				       "kit_socket=%d"),
			       *Host.Label, *Actor->GetClass()->GetName(), *Mesh->GetName(), *GetMeshAssetName(Mesh),
			       Mesh->IsVisible() ? 1 : 0, *MeshToVehicle.GetLocation().ToCompactString(),
			       *MeshToVehicle.Rotator().ToCompactString(), *MeshToVehicle.GetScale3D().ToCompactString(),
			       Mesh->DoesSocketExist(GetKitSocketName()) ? 1 : 0);
		}
	}
}

void UFieldKitRoofGrenadeTestSubsystem::CaptureHost(const FFieldKitRoofGrenadeHostUnderTest& Host)
{
	if (not M_CaptureRig.GetIsEnabled() || not Host.Vehicle.IsValid())
	{
		return;
	}
	const bool bEngaged = M_Phase == EFieldKitRoofGrenadeTestPhase::EngagingInfantry;
	const FString Label = bEngaged ? Host.Label + TEXT("_Engaged") : Host.Label;
	const TArray<FB4HowitzerCameraView> Views = bEngaged
		? TArray<FB4HowitzerCameraView>{
			{TEXT("Wide"), FVector(300.f, -1500.f, 1100.f), FVector(-350.f, 0.f, 100.f), 60.f},
		}
		: TArray<FB4HowitzerCameraView>{
			{TEXT("Side"), FVector(0.f, -720.f, 330.f), FVector(-20.f, 0.f, 220.f), 50.f},
			{TEXT("RearQuarter"), FVector(-620.f, -460.f, 480.f), FVector(-40.f, 0.f, 220.f), 50.f},
			{TEXT("FrontQuarter"), FVector(620.f, -460.f, 420.f), FVector(0.f, 0.f, 220.f), 50.f},
			{TEXT("Top"), FVector(-160.f, -40.f, 950.f), FVector(-40.f, 0.f, 180.f), 55.f},
		};
	M_CaptureRig.CaptureViews(*GetWorld(), Host.Vehicle->GetActorTransform(), Views, Label);
}

TArray<AEmbeddedInfantryTurret*> UFieldKitRoofGrenadeTestSubsystem::GetMountedRoofGunners(
	const AActor* Vehicle) const
{
	TArray<AEmbeddedInfantryTurret*> Gunners;
	if (not IsValid(Vehicle))
	{
		return Gunners;
	}
	TArray<UEmbeddedTurretMountComponent*> Mounts;
	Vehicle->GetComponents<UEmbeddedTurretMountComponent>(Mounts);
	for (const UEmbeddedTurretMountComponent* Mount : Mounts)
	{
		if (not IsValid(Mount) || Mount->GetRequiredTechnology() != FieldKitRoofGrenadeTestPrivate::GetKitTechnology())
		{
			continue;
		}
		if (AEmbeddedInfantryTurret* Gunner = Cast<AEmbeddedInfantryTurret>(Mount->GetMountedTurret()))
		{
			Gunners.Add(Gunner);
		}
	}
	return Gunners;
}

TArray<UEmbeddedTurretMountComponent*> UFieldKitRoofGrenadeTestSubsystem::GetKitMounts(const AActor* Vehicle) const
{
	TArray<UEmbeddedTurretMountComponent*> KitMounts;
	if (not IsValid(Vehicle))
	{
		return KitMounts;
	}
	TArray<UEmbeddedTurretMountComponent*> Mounts;
	Vehicle->GetComponents<UEmbeddedTurretMountComponent>(Mounts);
	for (UEmbeddedTurretMountComponent* Mount : Mounts)
	{
		if (Mount->GetRequiredTechnology() == FieldKitRoofGrenadeTestPrivate::GetKitTechnology())
		{
			KitMounts.Add(Mount);
		}
	}
	return KitMounts;
}

bool UFieldKitRoofGrenadeTestSubsystem::GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const FVector Start(Location2D.X, Location2D.Y, GroundTraceHalfHeight);
	const FVector End(Location2D.X, Location2D.Y, -GroundTraceHalfHeight);
	FHitResult GroundHit;
	const FCollisionObjectQueryParams ObjectParams(ECC_WorldStatic);
	if (not World->LineTraceSingleByObjectType(GroundHit, Start, End, ObjectParams))
	{
		return false;
	}
	OutGround = GroundHit.Location;
	return true;
}

FVector UFieldKitRoofGrenadeTestSubsystem::GetGroundNear(const FVector& Location) const
{
	FVector Ground;
	return GetGroundAt(FVector2D(Location), Ground) ? Ground : Location;
}

AActor* UFieldKitRoofGrenadeTestSubsystem::SpawnUnitForPlayer(const FString& ClassPath, const FTransform& Transform,
                                                              const uint8 OwningPlayer) const
{
	UWorld* World = GetWorld();
	UClass* UnitClass = LoadClass<AActor>(nullptr, *ClassPath);
	if (not IsValid(World) || not IsValid(UnitClass))
	{
		UE_LOG(LogRTSRoofGrenadeTest, Error, TEXT("RTS_ROOFGRENADE_TEST cannot load %s"), *ClassPath);
		return nullptr;
	}
	return FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, UnitClass, Transform, OwningPlayer);
}

ASquadController* UFieldKitRoofGrenadeTestSubsystem::SpawnEnemySquad(const FVector& GroundLocation) const
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	return Cast<ASquadController>(SpawnUnitForPlayer(
		EnemySquadClassPath, FTransform(GroundLocation + FVector(0.f, 0.f, SquadLift)), EnemyPlayer));
}

float UFieldKitRoofGrenadeTestSubsystem::GetSquadHealth(ASquadController* Squad) const
{
	if (not IsValid(Squad))
	{
		return 0.f;
	}
	float TotalHealth = 0.f;
	for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		const UHealthComponent* Health = IsValid(Soldier) ? Soldier->FindComponentByClass<UHealthComponent>() : nullptr;
		TotalHealth += IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
	}
	return TotalHealth;
}

bool UFieldKitRoofGrenadeTestSubsystem::GetIsSoldierOfSquad(const AActor* Actor, ASquadController* Squad) const
{
	if (not IsValid(Actor) || not IsValid(Squad))
	{
		return false;
	}
	for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		if (Soldier == Actor)
		{
			return true;
		}
	}
	return false;
}

int32 UFieldKitRoofGrenadeTestSubsystem::GetActiveGroundFireCount() const
{
	for (TActorIterator<ARTSFireManager> It(GetWorld()); It; ++It)
	{
		return It->GetActiveGroundFireCount();
	}
	return 0;
}

#else

bool UFieldKitRoofGrenadeTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UFieldKitRoofGrenadeTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UFieldKitRoofGrenadeTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitRoofGrenadeTestSubsystem, STATGROUP_Tickables);
}

#endif
