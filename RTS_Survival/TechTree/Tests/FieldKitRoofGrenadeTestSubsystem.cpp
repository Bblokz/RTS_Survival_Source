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
#include "RTS_Survival/Weapons/Projectile/ArcObstacleClearance/ArcObstacleClearance.h"
#include "Engine/StaticMeshActor.h"
#include "RTS_Survival/Enemy/EnemyUnitAbilityAI/EnemyUnitAbilityAIComponent.h"
#include "RTS_Survival/Enemy/EnemyUnitAbilityAI/EnemyUnitAbilityAISettings.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/RifleGrenadeVolley/RifleGrenadeVolleyAimAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/RifleGrenade/RifleGrenadeBalance.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSRoofGrenadeTest, Log, All);

namespace FieldKitRoofGrenadeTestPrivate
{
	/** The twin roof shrapnel cannon on King Tigers and Jagdpanthers. */
	bool IsHeavyShrapnelKit()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("FieldKitHeavyRoofShrapnelValidate"));
	}

	/** The rifle-grenade gunner on StuG III, Marder, Panzerjager I and Wespe. */
	bool IsRifleGrenadeGunnerKit()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("FieldKitRifleGrenadeGunnerValidate"));
	}

	/** Either roof shrapnel cannon (compact or twin). */
	bool IsShrapnelKit()
	{
		return IsHeavyShrapnelKit() || FParse::Param(FCommandLine::Get(), TEXT("FieldKitRoofShrapnelValidate"));
	}

	ETechnology GetKitTechnology()
	{
		if (IsHeavyShrapnelKit())
		{
			return ETechnology::Tech_FieldKit_HeavyRoofShrapnel;
		}
		if (IsRifleGrenadeGunnerKit())
		{
			return ETechnology::Tech_FieldKit_RifleGrenadeGunner;
		}
		return IsShrapnelKit() ? ETechnology::Tech_FieldKit_RoofShrapnel : ETechnology::Tech_FieldKit_RoofGrenadeLauncher;
	}

	EWeaponName GetShrapnelWeapon()
	{
		return IsHeavyShrapnelKit() ? EWeaponName::HeavyRoofShrapnel : EWeaponName::RoofShrapnel;
	}

	float GetKitRange()
	{
		constexpr float RoofShrapnelRange = 1050.f;
		constexpr float HeavyRoofShrapnelRange = 1250.f;
		if (IsHeavyShrapnelKit())
		{
			return HeavyRoofShrapnelRange;
		}
		if (IsRifleGrenadeGunnerKit())
		{
			return FieldKitWeapons::RifleGrenadeGunnerRange;
		}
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
	constexpr float CompactHostSpacing = 3500.f;
	// The rifle-grenade gunner reaches 20 m: hosts stand further apart so no gunner reaches a neighbour's far squad.
	constexpr float RifleGrenadeHostSpacing = 5500.f;

	float GetHostSpacing()
	{
		return IsRifleGrenadeGunnerKit() ? RifleGrenadeHostSpacing : CompactHostSpacing;
	}
	constexpr float EnemyVehicleDistance = 800.f;
	constexpr float CompactFarSquadDistance = 1500.f;
	// Enemy squads walk toward the hosts; a far soldier that comes closer than this is put back at the far distance.
	constexpr float CompactFarSquadHoldDistance = 1300.f;
	// The twin cannon reaches 12.5 m: its far squads stand and are held further out, so a neighbour's far soldier is
	// never picked in range and then put back out of range.
	constexpr float HeavyFarSquadDistance = 1700.f;
	constexpr float HeavyFarSquadHoldDistance = 1500.f;
	// The rifle-grenade gunner reaches 20 m.
	constexpr float RifleGrenadeFarSquadDistance = 2600.f;
	constexpr float RifleGrenadeFarSquadHoldDistance = 2400.f;

	float GetFarSquadDistance()
	{
		if (IsRifleGrenadeGunnerKit())
		{
			return RifleGrenadeFarSquadDistance;
		}
		return IsHeavyShrapnelKit() ? HeavyFarSquadDistance : CompactFarSquadDistance;
	}

	float GetFarSquadHoldDistance()
	{
		if (IsRifleGrenadeGunnerKit())
		{
			return RifleGrenadeFarSquadHoldDistance;
		}
		return IsHeavyShrapnelKit() ? HeavyFarSquadHoldDistance : CompactFarSquadHoldDistance;
	}

	// A target may be acquired at the range edge and move a little before the next sample.
	constexpr float TargetRangeSlack = 60.f;
	constexpr float NearSquadDistance = 800.f;
	// Rifle-grenade kit: the near squad stands in a line across the path at 8 m (RifleKitSoldierSpacing apart) and a
	// 9 m wall stands halfway. There his default lob (apex 0.36 x distance + 1.5 m) is ~4.4 m above the muzzle and flies
	// into the wall top (~6.6 m above it); the raised arc (AProjectile::RaiseArcOverObstacles) is 8 m or more up and
	// clears it, also with the +-1.6 m scatter. The line keeps soldiers off the wall's far face, out of any lob's reach.
	constexpr float CoverWallDistance = 400.f;
	constexpr float CoverWallHeight = 900.f;
	constexpr float RifleKitSoldierSpacing = 80.f;
	constexpr float CoverWallWidth = 900.f;
	constexpr float CoverWallThickness = 40.f;
	// /Engine/BasicShapes/Cube is 100 cm with its pivot at the centre.
	constexpr float BasicCubeSize = 100.f;
	constexpr float RangeTolerance = 1.f;
	FName GetKitSocketName()
	{
		if (IsHeavyShrapnelKit())
		{
			return TEXT("KitTwinRoofShrapnel");
		}
		if (IsRifleGrenadeGunnerKit())
		{
			return TEXT("KitRifleGrenadeGunner");
		}
		return IsShrapnelKit() ? TEXT("KitRoofShrapnel") : TEXT("KitGrenadeLauncher");
	}
	FString GetLauncherMeshMarker()
	{
		if (IsShrapnelKit())
		{
			return TEXT("RoofShrapnel");
		}
		return IsRifleGrenadeGunnerKit() ? TEXT("Schiessbecher") : TEXT("GrenadeRifle");
	}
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
	return FieldKitRoofGrenadeTestPrivate::IsShrapnelKit() || FieldKitRoofGrenadeTestPrivate::IsRifleGrenadeGunnerKit()
		|| FParse::Param(FCommandLine::Get(), TEXT("FieldKitRoofGrenadeValidate"));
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
	case EFieldKitRoofGrenadeTestPhase::VolleyCard:
		TickVolleyCard();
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
	const bool bShrapnel = FieldKitRoofGrenadeTestPrivate::IsShrapnelKit()
		|| FieldKitRoofGrenadeTestPrivate::IsRifleGrenadeGunnerKit();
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
	if (FieldKitRoofGrenadeTestPrivate::IsHeavyShrapnelKit())
	{
		const FString Tiger = TEXT("Ger_Heavy/TigerII/Ger_Vehicle_TigerII");
		const FString Panther = TEXT("Ger_Heavy/JagdPanther/");
		Add(TEXT("KingTiger"), Tiger, Turret);
		Add(TEXT("KingTiger105"), Tiger + TEXT("_105"), Turret);
		Add(TEXT("KingTigerRocketeer"), Tiger + TEXT("_Rocketeer"), Turret);
		Add(TEXT("Jagdpanther"), Panther + TEXT("Ger_Vehicle_JagdPanther"), Hull);
		Add(TEXT("Bollwerk"), Panther + TEXT("Bollwerk/Ger_Vehicle_JagdPanther_Bollwerk"), Hull);
		Add(TEXT("Flamer"), Panther + TEXT("Flamer/Ger_Vehicle_JagdPanther_Flamer"), Hull);
		Add(TEXT("Pfeil"), Panther + TEXT("Pfeil/Ger_Vehicle_JagdPanther_Pfeil"), Hull);
		Add(TEXT("Control"), TEXT("Ger_Heavy/PantherG/Ger_Vehicle_PantherG"), EFieldKitRoofGrenadeMount::None);
		Add(TEXT("BuiltAfterResearch"), Tiger, Turret);
		M_Hosts.Last().bSpawnedAfterResearch = true;
		return;
	}
	if (FieldKitRoofGrenadeTestPrivate::IsRifleGrenadeGunnerKit())
	{
		const FString Stug = TEXT("Ger_Medium/Stug/Ger_Vehicle_StugIII");
		const FString Marder = TEXT("Ger_Light/Marder1/Ger_Vehicle_Marder");
		const FString Jager = TEXT("Ger_Light/PanzerJager1/");
		const FString Wespe = TEXT("Ger_Light/Wespe/Ger_Vehicle_Wespe");
		Add(TEXT("StugIII"), Stug, Hull);
		Add(TEXT("Marder"), Marder, Hull);
		Add(TEXT("Marder_DualBarrel"), Marder + TEXT("_DualBarrel"), Hull);
		Add(TEXT("PanzerJager1"), Jager + TEXT("Ger_Vehicle_PanzerJager1"), Hull);
		Add(TEXT("PanzerJager1_Bugklappe"), Jager + TEXT("Bugklappe/Ger_Vehicle_PanzerJager1_Bugklappe"), Hull);
		Add(TEXT("PanzerJager1_Drehkranz"), Jager + TEXT("Drehkranz/Ger_Vehicle_PanzerJager1_Drehkranz"), Hull);
		Add(TEXT("PanzerJager_Laser"), Jager + TEXT("Ger_Vehicle_PanzerJager_Laser"), Hull);
		Add(TEXT("Wespe"), Wespe, Hull);
		Add(TEXT("Wespe_CamouflagedNest"), Wespe + TEXT("_CamouflagedNest"), Hull);
		Add(TEXT("Wespe_RadixiteHowitzer"), Wespe + TEXT("_RadixiteHowitzer"), Hull);
		Add(TEXT("Control"), TEXT("Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_F1"), EFieldKitRoofGrenadeMount::None);
		Add(TEXT("BuiltAfterResearch"), Stug, Hull);
		M_Hosts.Last().bSpawnedAfterResearch = true;
		return;
	}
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
	const float HostSpacing = GetHostSpacing();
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
	if (IsRifleGrenadeGunnerKit())
	{
		CheckGunnerSandbags(Host, MountMesh);
	}
}

void UFieldKitRoofGrenadeTestSubsystem::CheckGunnerSandbags(const FFieldKitRoofGrenadeHostUnderTest& Host,
                                                            const UMeshComponent* MountMesh)
{
	// Owner 2026-12-16: only the StuG III and Panzerjager I gunners stand in a ring of sandbags fixed to the hull.
	// By hull mesh, not label: the host built after research is one of the four kinds too.
	const FString HullName = FieldKitRoofGrenadeTestPrivate::GetMeshAssetName(MountMesh);
	// The Turntable Magazine's gunner stands on the mudguard, as the magazine fills the deck: no ring there.
	const bool bExpectsSandbags = HullName.Contains(TEXT("Stug"))
		|| (HullName.Contains(TEXT("PanzerJager")) && not HullName.Contains(TEXT("Drehkranz")));
	TArray<UStaticMeshComponent*> StaticMeshes;
	Host.Gunner->GetComponents<UStaticMeshComponent>(StaticMeshes);
	const UStaticMeshComponent* Sandbags = nullptr;
	for (const UStaticMeshComponent* StaticMesh : StaticMeshes)
	{
		if (StaticMesh->GetName() == TEXT("HostSandbags"))
		{
			Sandbags = StaticMesh;
		}
	}
	const bool bOnHull = IsValid(Sandbags) && IsValid(Sandbags->GetStaticMesh()) && Sandbags->GetAttachParent() == MountMesh;
	Check(bExpectsSandbags ? bOnHull : not IsValid(Sandbags), TEXT("sandbags_only_on_stug_and_panzerjager"),
	      FString::Printf(TEXT("%s hull=%s expected=%d sandbags=%s parent=%s local=%s"), *Host.Label, *HullName,
	                      bExpectsSandbags,
	                      Sandbags ? *GetNameSafe(Sandbags->GetStaticMesh()) : TEXT("none"),
	                      Sandbags ? *GetNameSafe(Sandbags->GetAttachParent()) : TEXT("none"),
	                      Sandbags ? *Host.Vehicle->GetActorTransform().InverseTransformPosition(
		                      Sandbags->GetComponentLocation()).ToCompactString() : TEXT("-")));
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
	Check(WeaponMeshName.Contains(GetLauncherMeshMarker()), TEXT("gunner_holds_launcher"),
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
	bool bCorrectWeapon = Raw.WeaponName == EWeaponName::RoofGrenadeLauncher_30MM_Incendiary && Raw.GroundFire.GetIsEnabled();
	if (IsShrapnelKit())
	{
		bCorrectWeapon = Raw.WeaponName == GetShrapnelWeapon() && not Raw.GroundFire.GetIsEnabled();
	}
	else if (IsRifleGrenadeGunnerKit())
	{
		bCorrectWeapon = Raw.WeaponName == EWeaponName::RifleGrenadeGunner_30MM && not Raw.GroundFire.GetIsEnabled();
	}
	Check(bCorrectWeapon,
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
	Host.FarSquad = SpawnEnemySquad(GetGroundNear(GunnerLocation - Right * GetFarSquadDistance()));
	Check(Host.EnemyVehicle.IsValid() && Host.FarSquad.IsValid(), TEXT("spawned_vehicle_and_far_infantry"), Host.Label);
	// What the host does for an attack order on the vehicle; the gunner must refuse both and keep auto-engaging.
	if (Host.EnemyVehicle.IsValid())
	{
		Host.Gunner->SetEngageSpecificTarget(Host.EnemyVehicle.Get());
		Host.Gunner->SetEngageGroundLocation(Host.EnemyVehicle->GetActorLocation());
	}
	Host.LastMagazineCount = INDEX_NONE;
	Host.bLastSampleTargetedNearSquad = false;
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
		if (IsRifleGrenadeGunnerKit())
		{
			SpawnCoverWall(Host);
		}
	}
	ArcObstacleClearance::ResetStats();
	EnterPhase(EFieldKitRoofGrenadeTestPhase::EngagingInfantry);
}

void UFieldKitRoofGrenadeTestSubsystem::SpawnCoverWall(FFieldKitRoofGrenadeHostUnderTest& Host)
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	UWorld* World = GetWorld();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (not IsValid(World) || not IsValid(Cube))
	{
		Check(false, TEXT("spawned_cover_wall"), Host.Label);
		return;
	}
	const FVector Backward = -Host.Vehicle->GetActorForwardVector().GetSafeNormal2D();
	const FVector Ground = GetGroundNear(Host.Gunner->GetActorLocation() + Backward * CoverWallDistance);
	const FTransform WallTransform(Backward.Rotation(), Ground + FVector(0.f, 0.f, CoverWallHeight * 0.5f),
	                               FVector(CoverWallThickness, CoverWallWidth, CoverWallHeight) / BasicCubeSize);
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Wall = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), WallTransform,
	                                                             SpawnParameters);
	if (not IsValid(Wall))
	{
		Check(false, TEXT("spawned_cover_wall"), Host.Label);
		return;
	}
	UStaticMeshComponent* WallMesh = Wall->GetStaticMeshComponent();
	WallMesh->SetMobility(EComponentMobility::Movable);
	WallMesh->SetStaticMesh(Cube);
	WallMesh->SetCollisionProfileName(TEXT("BlockAll"));
	// Every weapon trace channel too, as a building wall blocks shells.
	WallMesh->SetCollisionResponseToAllChannels(ECR_Block);
	Host.CoverWall = Wall;
	UE_LOG(LogRTSRoofGrenadeTest, Display, TEXT("RTS_ROOFGRENADE_TEST %s cover wall %.0f cm high at %.0f cm"),
	       *Host.Label, CoverWallHeight, CoverWallDistance);
}

void UFieldKitRoofGrenadeTestSubsystem::CheckLobsClearedWalls()
{
	const FArcObstacleClearanceStats& Stats = ArcObstacleClearance::GetStats();
	const FString Details = FString::Printf(TEXT("arcs=%d blocked_at_default_apex=%d raised_clear=%d still_blocked=%d "
		                                        "last_blocker=%s"), Stats.ArcsChecked, Stats.ArcsBlockedAtDefaultApex,
	                                        Stats.ArcsRaisedClear, Stats.ArcsStillBlocked, *Stats.LastBlocker);
	// Without this the wall test proves nothing: the default lob must really come down on the wall.
	Check(Stats.ArcsBlockedAtDefaultApex > 0, TEXT("default_lob_hits_cover_wall"), Details);
	// With the squad lined up beyond the wall every lob can clear it; near_infantry_hurt shows they reach the squad.
	Check(Stats.ArcsRaisedClear > 0 && Stats.ArcsStillBlocked == 0, TEXT("lob_raised_over_cover_wall"), Details);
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
		if (FieldKitRoofGrenadeTestPrivate::IsRifleGrenadeGunnerKit())
		{
			constexpr float MinimumLobPitch = 50.f;
			Check(Host.MaxAimPitch >= MinimumLobPitch, TEXT("raises_rifle_to_lob"),
			      FString::Printf(TEXT("%s max_aim_pitch=%.1f"), *Host.Label, Host.MaxAimPitch));
		}
		Check(Host.ShotsAtInfantry > 0 && Host.bTargetedNearSquad, TEXT("fires_at_near_infantry"),
		      FString::Printf(TEXT("%s shots=%d"), *Host.Label, Host.ShotsAtInfantry));
		Check(not Host.bTargetedVehicle && not Host.bTargetedFarSquad, TEXT("never_targets_vehicle_or_far_infantry"),
		      FString::Printf(TEXT("%s vehicle=%d far=%d"), *Host.Label, Host.bTargetedVehicle ? 1 : 0,
		                      Host.bTargetedFarSquad ? 1 : 0));
		Check(Host.MaxTargetDistance <= MaxAllowedTargetDistance,
		      TEXT("targets_only_within_10m"), FString::Printf(TEXT("%s max_target_dist2d=%.0f"), *Host.Label,
		                                                          Host.MaxTargetDistance));
		Check(Host.NearSquadStartHealth > 0.f && NearSquadHealth < Host.NearSquadStartHealth, TEXT("near_infantry_hurt"),
		      FString::Printf(TEXT("%s health=%.0f start=%.0f behind_wall=%d"), *Host.Label, NearSquadHealth,
		                      Host.NearSquadStartHealth, Host.CoverWall.IsValid() ? 1 : 0));
		if (Host.CoverWall.IsValid())
		{
			// Out of the capture's way.
			Host.CoverWall->Destroy();
		}
		CaptureHost(Host);
	}
	if (FieldKitRoofGrenadeTestPrivate::IsRifleGrenadeGunnerKit())
	{
		CheckLobsClearedWalls();
	}
	const bool bKitBurnsGround = not FieldKitRoofGrenadeTestPrivate::IsShrapnelKit()
		&& not FieldKitRoofGrenadeTestPrivate::IsRifleGrenadeGunnerKit();
	Check(not bKitBurnsGround ? GroundFires == M_BaselineGroundFires : GroundFires > M_BaselineGroundFires, TEXT("expected_ground_fire"),
	      FString::Printf(TEXT("max_fires=%d baseline=%d"), GroundFires, M_BaselineGroundFires));
	if (FieldKitRoofGrenadeTestPrivate::IsRifleGrenadeGunnerKit())
	{
		StartVolleyCard();
		return;
	}
	Finish();
}

void UFieldKitRoofGrenadeTestSubsystem::StartVolleyCard()
{
	for (int32 HostIndex = 0; HostIndex < M_Hosts.Num(); ++HostIndex)
	{
		FFieldKitRoofGrenadeHostUnderTest& Host = M_Hosts[HostIndex];
		int32 CooldownRemaining = 0;
		const bool bHasCard = Host.Vehicle.IsValid() && GetHasVolleyCard(Host.Vehicle.Get(), CooldownRemaining);
		Check(bHasCard == (Host.ExpectedMount != EFieldKitRoofGrenadeMount::None), TEXT("volley_card_only_on_kit_hosts"),
		      FString::Printf(TEXT("%s card=%d after_research=%d"), *Host.Label, bHasCard ? 1 : 0,
		                      Host.bSpawnedAfterResearch ? 1 : 0));
		if (bHasCard && Host.Gunner.IsValid())
		{
			OrderVolley(Host, HostIndex);
		}
	}
	SpawnEnemyKitVehicle();
	EnterPhase(EFieldKitRoofGrenadeTestPhase::VolleyCard);
}

void UFieldKitRoofGrenadeTestSubsystem::SpawnEnemyKitVehicle()
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	constexpr float EnemyKitVehicleDistance = 1500.f;
	const FFieldKitRoofGrenadeHostUnderTest* Target = M_Hosts.FindByPredicate(
		[](const FFieldKitRoofGrenadeHostUnderTest& Host) { return Host.Vehicle.IsValid() && Host.Gunner.IsValid(); });
	if (Target == nullptr)
	{
		Check(false, TEXT("enemy_kit_vehicle_spawned"), TEXT("no player host left to target"));
		return;
	}
	const FVector Spot = GetGroundNear(Target->Vehicle->GetActorLocation()
		- Target->Vehicle->GetActorForwardVector() * EnemyKitVehicleDistance);
	M_EnemyKitVehicle = SpawnUnitForPlayer(Target->ClassPath, FTransform(Spot + FVector(0.f, 0.f, UnitLift)),
	                                       EnemyPlayer);
	Check(M_EnemyKitVehicle.IsValid(), TEXT("enemy_kit_vehicle_spawned"), Target->Label);
	if (not M_EnemyKitVehicle.IsValid())
	{
		return;
	}
	// The enemy has not researched the kit; mount its gunner as an enemy that had would.
	for (UEmbeddedTurretMountComponent* Mount : GetKitMounts(M_EnemyKitVehicle.Get()))
	{
		Mount->RequestMount();
	}
	M_EnemyAbilityAI = NewObject<UEnemyUnitAbilityAIComponent>(this);
}

void UFieldKitRoofGrenadeTestSubsystem::TryEnemyAIVolley()
{
	if (bM_EnemyAIVolleyOrdered || not M_EnemyKitVehicle.IsValid() || not IsValid(M_EnemyAbilityAI))
	{
		return;
	}
	SilenceTankWeapons(Cast<ATankMaster>(M_EnemyKitVehicle.Get()));
	ICommands* Commands = Cast<ICommands>(M_EnemyKitVehicle.Get());
	const FFieldKitRoofGrenadeHostUnderTest* Target = M_Hosts.FindByPredicate(
		[](const FFieldKitRoofGrenadeHostUnderTest& Host) { return Host.Vehicle.IsValid() && Host.Gunner.IsValid(); });
	int32 CooldownRemaining = 0;
	if (Commands == nullptr || Target == nullptr || not GetHasVolleyCard(M_EnemyKitVehicle.Get(), CooldownRemaining))
	{
		// The gunner, and with him the card, mounts a moment after the request.
		return;
	}
	// What TryBuildUnitContext gives an idle enemy vehicle that fights the player host.
	FEnemyAbilityUnitContext Context;
	Context.Commands = Commands;
	Context.UnitActor = M_EnemyKitVehicle.Get();
	Context.ActiveCommand = Commands->GetActiveCommandID();
	Context.bMayUseQueuedAbilities = true;
	Context.CombatTarget = Target->Vehicle.Get();
	Context.bHasWeaponTarget = true;
	const TArray<FUnitAbilityEntry> Card = Commands->GetUnitAbilityEntries();
	bM_EnemyAIVolleyOrdered = M_EnemyAbilityAI->TryUseRifleGrenadeVolley(
		Context, Card, *GetDefault<UEnemyUnitAbilityAISettings>(), GetNow());
	Check(bM_EnemyAIVolleyOrdered, TEXT("enemy_ai_orders_volley_at_player_vehicle"),
	      FString::Printf(TEXT("%s at %s dist=%.0f"), *M_EnemyKitVehicle->GetName(), *Target->Label,
	                      FVector::Dist2D(M_EnemyKitVehicle->GetActorLocation(), Target->Vehicle->GetActorLocation())));
	// One attempt: a refusal is the result.
	M_EnemyAbilityAI = nullptr;
}

void UFieldKitRoofGrenadeTestSubsystem::OrderVolley(FFieldKitRoofGrenadeHostUnderTest& Host, const int32 HostIndex)
{
	// Half the hosts aim at the 8 m enemy vehicle (shaped charges), half at the far squad (anti-personnel).
	Host.bVolleyAtVehicle = HostIndex % 2 == 0 && Host.EnemyVehicle.IsValid();
	FVector Aim;
	if (Host.bVolleyAtVehicle)
	{
		// The player clicks on the hull: the top of the vehicle's bounds.
		FVector Origin;
		FVector Extent;
		Host.EnemyVehicle->GetActorBounds(true, Origin, Extent);
		Aim = Origin + FVector(0.f, 0.f, Extent.Z);
		Host.VolleyTargetStartHealth = GetVehicleHealth(Host.EnemyVehicle.Get());
	}
	else
	{
		ASquadController* Squad = Host.FarSquad.Get();
		const TArray<ASquadUnit*> Soldiers = IsValid(Squad) ? Squad->GetSquadUnitsChecked() : TArray<ASquadUnit*>();
		if (Soldiers.IsEmpty())
		{
			Check(false, TEXT("volley_target_ready"), Host.Label + TEXT(" far squad gone"));
			return;
		}
		Aim = Soldiers[0]->GetActorLocation();
		Host.VolleyTargetStartHealth = GetSquadHealth(Squad);
	}
	ICommands* Commands = Cast<ICommands>(Host.Vehicle.Get());
	const ECommandQueueError Error = Commands
		                                 ? Commands->AimAbility(Aim, true, EAimAbilityType::RifleGrenadeVolley)
		                                 : ECommandQueueError::QueueFull;
	Host.bVolleyOrdered = Error == ECommandQueueError::NoError;
	Check(Host.bVolleyOrdered, TEXT("volley_card_order_accepted"),
	      FString::Printf(TEXT("%s at_vehicle=%d error=%d dist=%.0f"), *Host.Label, Host.bVolleyAtVehicle ? 1 : 0,
	                      static_cast<int32>(Error),
	                      FVector::Dist2D(Aim, Host.Vehicle->GetActorLocation())));
}

void UFieldKitRoofGrenadeTestSubsystem::TickVolleyCard()
{
	constexpr float VolleySeconds = 14.f;
	KeepHostsAlive();
	SilenceHostWeapons();
	MatchEnemySoldiersToSquadOwner();
	HoldFarSquadsAway();
	TryEnemyAIVolley();
	// The first grenade leaves after the 0.8 s raise (plus the turn); this is when it is high in the air.
	constexpr float VolleyCaptureSeconds = 2.4f;
	if (not bM_VolleyCaptured && GetNow() - M_PhaseStartSeconds >= VolleyCaptureSeconds)
	{
		bM_VolleyCaptured = true;
		for (const FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
		{
			if (Host.bVolleyOrdered)
			{
				CaptureVolley(Host);
			}
		}
	}
	if (GetNow() - M_PhaseStartSeconds < VolleySeconds)
	{
		return;
	}
	FinishVolleyCard();
}

void UFieldKitRoofGrenadeTestSubsystem::FinishVolleyCard()
{
	for (FFieldKitRoofGrenadeHostUnderTest& Host : M_Hosts)
	{
		if (not Host.bVolleyOrdered || not Host.Vehicle.IsValid())
		{
			continue;
		}
		const URifleGrenadeVolleyAimAbilityComponent* Volley =
			Host.Vehicle->FindComponentByClass<URifleGrenadeVolleyAimAbilityComponent>();
		const int32 ShapedCharges = IsValid(Volley) ? Volley->GetShapedChargesLaunched() : 0;
		const int32 AntiPersonnel = IsValid(Volley) ? Volley->GetAntiPersonnelLaunched() : 0;
		const int32 Expected = RifleGrenadeBalance::VehicleVolleyGrenades;
		// Each grenade waits (up to 1.5 s) until he faces the spot within 8 degrees.
		constexpr float MaxFacingErrorDegrees = 12.f;
		const float FacingError = IsValid(Volley) ? Volley->GetMaxGunnerYawErrorDegrees() : -1.f;
		Check(FacingError >= 0.f && FacingError <= MaxFacingErrorDegrees, TEXT("volley_gunner_faces_target"),
		      FString::Printf(TEXT("%s max_body_yaw_error=%.1f muzzle_yaw_error=%.1f"), *Host.Label, FacingError,
		                      IsValid(Volley) ? Volley->GetMaxLaunchYawErrorDegrees() : -1.f));
		Check(Host.bVolleyAtVehicle ? ShapedCharges == Expected && AntiPersonnel == 0
			                         : AntiPersonnel == Expected && ShapedCharges == 0,
		      TEXT("volley_fires_grenade_type_for_target"),
		      FString::Printf(TEXT("%s at_vehicle=%d shaped=%d ap=%d"), *Host.Label, Host.bVolleyAtVehicle ? 1 : 0,
		                      ShapedCharges, AntiPersonnel));
		const float TargetHealth = Host.bVolleyAtVehicle
			                           ? GetVehicleHealth(Host.EnemyVehicle.Get())
			                           : GetSquadHealth(Host.FarSquad.Get());
		Check(Host.VolleyTargetStartHealth > 0.f && TargetHealth < Host.VolleyTargetStartHealth,
		      TEXT("volley_hurts_target"),
		      FString::Printf(TEXT("%s at_vehicle=%d health=%.0f start=%.0f"), *Host.Label,
		                      Host.bVolleyAtVehicle ? 1 : 0, TargetHealth, Host.VolleyTargetStartHealth));
		int32 CooldownRemaining = 0;
		GetHasVolleyCard(Host.Vehicle.Get(), CooldownRemaining);
		Check(CooldownRemaining > 0, TEXT("volley_card_on_cooldown"),
		      FString::Printf(TEXT("%s cooldown_left=%d"), *Host.Label, CooldownRemaining));
	}
	const URifleGrenadeVolleyAimAbilityComponent* EnemyVolley = M_EnemyKitVehicle.IsValid()
		? M_EnemyKitVehicle->FindComponentByClass<URifleGrenadeVolleyAimAbilityComponent>()
		: nullptr;
	Check(bM_EnemyAIVolleyOrdered && IsValid(EnemyVolley)
	      && EnemyVolley->GetShapedChargesLaunched() == RifleGrenadeBalance::VehicleVolleyGrenades,
	      TEXT("enemy_ai_volley_fires_shaped_charges"),
	      FString::Printf(TEXT("ordered=%d shaped=%d ap=%d"), bM_EnemyAIVolleyOrdered ? 1 : 0,
	                      IsValid(EnemyVolley) ? EnemyVolley->GetShapedChargesLaunched() : -1,
	                      IsValid(EnemyVolley) ? EnemyVolley->GetAntiPersonnelLaunched() : -1));
	Finish();
}

bool UFieldKitRoofGrenadeTestSubsystem::GetHasVolleyCard(AActor* Vehicle, int32& OutCooldownRemaining)
{
	ICommands* Commands = Cast<ICommands>(Vehicle);
	if (not Commands || not IsValid(Vehicle->FindComponentByClass<URifleGrenadeVolleyAimAbilityComponent>()))
	{
		return false;
	}
	for (const FUnitAbilityEntry& Entry : Commands->GetUnitAbilityEntries())
	{
		if (Entry.AbilityId == EAbilityID::IdAimAbility
			&& Entry.CustomType == static_cast<int32>(EAimAbilityType::RifleGrenadeVolley))
		{
			OutCooldownRemaining = Entry.CooldownRemaining;
			return true;
		}
	}
	return false;
}

float UFieldKitRoofGrenadeTestSubsystem::GetVehicleHealth(const AActor* Vehicle) const
{
	// A destroyed vehicle counts as hurt.
	const UHealthComponent* Health = IsValid(Vehicle) ? Vehicle->FindComponentByClass<UHealthComponent>() : nullptr;
	return IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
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
	// A shot at the near squad also counts when its target died before this sample: the host's own guns (Bollwerk MG
	// and small turret) can kill him between the shot and the sample.
	const bool bCountShots = not bOnlyShotsAtNearSquad || bTargetIsNearSquad || Host.bLastSampleTargetedNearSquad;
	if (Host.LastMagazineCount != INDEX_NONE && bCountShots)
	{
		InOutShots += FMath::Max(0, Host.LastMagazineCount - Magazine);
	}
	Host.LastMagazineCount = Magazine;
	Host.bLastSampleTargetedNearSquad = bTargetIsNearSquad;
	// The rifle-grenade gunner holds his rifle raised for the lob while engaging (TargetPitch drives his aim offset).
	if (const FFloatProperty* PitchProperty = FindFProperty<FFloatProperty>(ACPPTurretsMaster::StaticClass(),
	                                                                        TEXT("TargetPitch")))
	{
		Host.MaxAimPitch = FMath::Max(Host.MaxAimPitch, PitchProperty->GetPropertyValue_InContainer(Gunner));
	}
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
	if (FVector::Dist2D(SoldierLocation, GunnerLocation) >= GetFarSquadHoldDistance())
	{
		return;
	}
	const FVector Away = (SoldierLocation - GunnerLocation).GetSafeNormal2D();
	const FVector HeldLocation = GunnerLocation + Away * GetFarSquadDistance();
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
		const TArray<ASquadUnit*> Soldiers = Host.NearSquad->GetSquadUnitsChecked();
		for (int32 SoldierIndex = 0; SoldierIndex < Soldiers.Num(); ++SoldierIndex)
		{
			if (Host.CoverWall.IsValid())
			{
				LineUpSoldierBehindWall(Host, Soldiers[SoldierIndex], SoldierIndex, Soldiers.Num());
			}
			PinSoldier(Soldiers[SoldierIndex]);
		}
	}
}

void UFieldKitRoofGrenadeTestSubsystem::LineUpSoldierBehindWall(const FFieldKitRoofGrenadeHostUnderTest& Host,
                                                               ASquadUnit* Soldier, const int32 SoldierIndex,
                                                               const int32 SoldierCount)
{
	using namespace FieldKitRoofGrenadeTestPrivate;
	if (not IsValid(Soldier) || M_PinnedSoldierLocations.Contains(TWeakObjectPtr<ASquadUnit>(Soldier))
		|| not Host.Gunner.IsValid() || not Host.Vehicle.IsValid())
	{
		return;
	}
	const FVector Backward = -Host.Vehicle->GetActorForwardVector().GetSafeNormal2D();
	const FVector Across(-Backward.Y, Backward.X, 0.f);
	const float Lateral = (SoldierIndex - (SoldierCount - 1) * 0.5f) * RifleKitSoldierSpacing;
	const FVector Spot = Host.Gunner->GetActorLocation() + Backward * NearSquadDistance + Across * Lateral;
	const float HeightAboveGround = Soldier->GetActorLocation().Z - GetGroundNear(Soldier->GetActorLocation()).Z;
	Soldier->SetActorLocation(GetGroundNear(Spot) + FVector(0.f, 0.f, HeightAboveGround), false, nullptr,
	                          ETeleportType::TeleportPhysics);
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
	// The heavy kit's hosts are taller and longer: lift and widen every view.
	const float Lift = FieldKitRoofGrenadeTestPrivate::IsHeavyShrapnelKit() ? 1.3f : 1.f;
	TArray<FB4HowitzerCameraView> Views = bEngaged
		? TArray<FB4HowitzerCameraView>{
			{TEXT("Wide"), FVector(300.f, -1500.f, 1100.f), FVector(-350.f, 0.f, 100.f), 60.f},
		}
		: TArray<FB4HowitzerCameraView>{
			{TEXT("Side"), FVector(0.f, -720.f, 330.f), FVector(-20.f, 0.f, 220.f), 50.f},
			{TEXT("RearQuarter"), FVector(-620.f, -460.f, 480.f), FVector(-40.f, 0.f, 220.f), 50.f},
			{TEXT("FrontQuarter"), FVector(620.f, -460.f, 420.f), FVector(0.f, 0.f, 220.f), 50.f},
			{TEXT("Top"), FVector(-160.f, -40.f, 950.f), FVector(-40.f, 0.f, 180.f), 55.f},
		};
	for (FB4HowitzerCameraView& View : Views)
	{
		View.Location *= Lift;
		View.LookAt.Z *= Lift;
	}
	M_CaptureRig.CaptureViews(*GetWorld(), Host.Vehicle->GetActorTransform(), Views, Label);
}

void UFieldKitRoofGrenadeTestSubsystem::CaptureVolley(const FFieldKitRoofGrenadeHostUnderTest& Host)
{
	if (not M_CaptureRig.GetIsEnabled() || not Host.Vehicle.IsValid())
	{
		return;
	}
	// The enemy vehicle stands 8 m to the host's right, the far squad 26 m to its left: look over the gunner at it.
	const float Side = Host.bVolleyAtVehicle ? 1.f : -1.f;
	const float Reach = Host.bVolleyAtVehicle ? 500.f : 1500.f;
	TArray<FB4HowitzerCameraView> Views{
		{TEXT("Volley"), FVector(-700.f, -Side * 450.f, 650.f), FVector(0.f, Side * Reach, 250.f), 70.f},
		{TEXT("VolleyGunner"), FVector(250.f, -Side * 380.f, 380.f), FVector(-60.f, 0.f, 260.f), 50.f},
	};
	M_CaptureRig.CaptureViews(*GetWorld(), Host.Vehicle->GetActorTransform(), Views, Host.Label);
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
