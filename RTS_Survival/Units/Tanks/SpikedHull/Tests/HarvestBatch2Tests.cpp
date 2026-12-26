// Copyright (C) Bas Blokzijl - All rights reserved.
// Batch 2 steps of UHarvestVariantsTestSubsystem, run with -RTSHarvestBatch2Test.

#include "HarvestVariantsTestSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Units/Tanks/HarvestVersions/HarvestRotorComponent.h"
#include "EngineUtils.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelsComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/HarvestVersions/HarvestChargedShotComponent.h"
#include "RTS_Survival/Units/Tanks/SpikedHull/SpikedHullComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSHarvestBatch2, Log, All);

namespace HarvestBatch2
{
	const TCHAR* const Root = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/");
	const TCHAR* const TargetClass = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
		"Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F.Ger_Vehicle_PanzerII_F_C");

	struct FKit
	{
		const TCHAR* Name;
		const TCHAR* Stock;
		const TCHAR* Asset;
		ETankSubtype Subtype;
		ETankSubtype Base;
		float HealthMlt;
		const TCHAR* Gun;
	};

	const FKit Kits[] = {
		{TEXT("Karusel"), TEXT("T34/Rus_Vehicle_T3485"), TEXT("T34/Harvest/Rus_Vehicle_T3485_Harvest_Karusel"),
			ETankSubtype::Tank_T34_85_Karusel, ETankSubtype::Tank_T34_85, 1.2f, TEXT("Karusel_85MM")},
		{TEXT("Yozh85"), TEXT("T34/Rus_Vehicle_T3485"), TEXT("T34/Harvest/Rus_Vehicle_T3485_Harvest_Yozh"),
			ETankSubtype::Tank_T34_85_Yozh, ETankSubtype::Tank_T34_85, 1.35f, nullptr},
		{TEXT("Rubin"), TEXT("T34/Rus_Vehicle_T3485"), TEXT("T34/Harvest/Rus_Vehicle_T3485_Harvest_Rubin"),
			ETankSubtype::Tank_T34_85_Rubin, ETankSubtype::Tank_T34_85, 1.2f, TEXT("Rubin_85MM")},
		{TEXT("Yozh100"), TEXT("T34/Rus_Vehicle_T34100"), TEXT("T34/Harvest/Rus_Vehicle_T34100_Harvest_Yozh"),
			ETankSubtype::Tank_T34_100_Yozh, ETankSubtype::Tank_T34_100, 1.35f, nullptr},
		{TEXT("Nakal"), TEXT("T34/Rus_Vehicle_T34100"), TEXT("T34/Harvest/Rus_Vehicle_T34100_Harvest_Nakal"),
			ETankSubtype::Tank_T34_100_Nakal, ETankSubtype::Tank_T34_100, 1.2f, TEXT("Nakal_100MM")},
		{TEXT("Thresher"), TEXT("Su100/Rus_Vehicle_Su100"), TEXT("Su100/Harvest/Rus_Vehicle_Su100_Harvest_Thresher"),
			ETankSubtype::Tank_SU_100_Thresher, ETankSubtype::Tank_SU_100, 1.2f, nullptr},
		{TEXT("RedSickle"), TEXT("Su100/Rus_Vehicle_Su100"),
			TEXT("Su100/Harvest/Rus_Vehicle_Su100_Harvest_RedSickle"),
			ETankSubtype::Tank_SU_100_RedSickle, ETankSubtype::Tank_SU_100, 1.2f, TEXT("RedSickle_100MM")},
	};
	constexpr int32 KitCount = UE_ARRAY_COUNT(Kits);
	constexpr float Spacing = 900.f;
	constexpr float SettleSeconds = 4.f;
	constexpr float PictureSeconds = 1.5f;
	constexpr uint8 GermanPlayer = 1;
	constexpr uint8 SovietPlayer = 2;

	FString ClassPath(const TCHAR* Asset)
	{
		const FString Path = FString(Root) + Asset;
		return Path + TEXT(".") + FPaths::GetBaseFilename(Path) + TEXT("_C");
	}

	ACPPTurretsMaster* Turret(const ATankMaster* Tank)
	{
		const TArray<ACPPTurretsMaster*> Turrets = IsValid(Tank) ? Tank->GetTurrets() : TArray<ACPPTurretsMaster*>();
		return Turrets.IsEmpty() ? nullptr : Turrets[0];
	}

	float SpeedMltOf(const ETankSubtype Subtype)
	{
		return Subtype == ETankSubtype::Tank_T34_85_Yozh || Subtype == ETankSubtype::Tank_T34_100_Yozh ? 0.9f : 1.f;
	}

	UWeaponState* MainGun(const ATankMaster* Tank)
	{
		ACPPTurretsMaster* const First = Turret(Tank);
		return IsValid(First) ? First->GetMainGun() : nullptr;
	}

	FString GunName(const UWeaponState* Gun)
	{
		return IsValid(Gun)
			       ? StaticEnum<EWeaponName>()->GetNameStringByValue(
				       static_cast<int64>(Gun->GetRawWeaponData().WeaponName))
			       : FString(TEXT("none"));
	}

	UStaticMeshComponent* Part(const ATankMaster* Tank, const TCHAR* Name)
	{
		TArray<AActor*> Actors = {const_cast<ATankMaster*>(Tank)};
		if (ACPPTurretsMaster* const First = Turret(Tank))
		{
			Actors.Add(First);
		}
		for (const AActor* const Actor : Actors)
		{
			TInlineComponentArray<UStaticMeshComponent*> Meshes(Actor);
			for (UStaticMeshComponent* const Mesh : Meshes)
			{
				if (Mesh->GetName() == Name)
				{
					return Mesh;
				}
			}
		}
		return nullptr;
	}
}

void UHarvestVariantsTestSubsystem::TickLineup()
{
	using namespace HarvestBatch2;
	if (M_Phase == 0)
	{
		M_Versions.Reset();
		for (int32 Kit = 0; Kit < KitCount; ++Kit)
		{
			const FVector Spot = M_Base + FVector(0.f, (Kit - 3) * Spacing, 0.f);
			const FString VersionPath = ClassPath(Kits[Kit].Asset);
			ATankMaster* const Version = SpawnTank(*VersionPath, Spot, 0.f, SovietPlayer);
			M_Versions.Add(Version);
			DisableGuns(Version);
			// A stock tank beside it for the health ratio.
			const FString StockPath = ClassPath(Kits[Kit].Stock);
			ATankMaster* const Stock = SpawnTank(*StockPath, Spot - FVector(1500.f, 0.f, 0.f), 0.f, SovietPlayer);
			DisableGuns(Stock);
			M_Versions.Add(Stock);
		}
		M_Phase = 1;
		return;
	}
	if (M_Phase == 1)
	{
		if (GetStepGameSeconds() < SettleSeconds)
		{
			return;
		}
		for (int32 Kit = 0; Kit < KitCount; ++Kit)
		{
			CheckVersion(Kit);
		}
		M_Phase = 2;
		M_Kit = 0;
		M_LastShotSeconds = GetWorld()->GetTimeSeconds();
		return;
	}
	// One portrait per version, then the whole row.
	const float Waited = GetWorld()->GetTimeSeconds() - M_LastShotSeconds;
	if (M_Kit <= KitCount)
	{
		const bool bRow = M_Kit == KitCount;
		const ATankMaster* const Version = bRow ? nullptr : M_Versions[M_Kit * 2].Get();
		if (bRow)
		{
			AimCamera(M_Base, FVector(5200.f, 0.f, 2600.f));
		}
		else if (IsValid(Version))
		{
			AimCamera(Version->GetActorLocation(), FVector(720.f, -560.f, 340.f));
		}
		if (Waited >= PictureSeconds)
		{
			SavePicture(bRow ? FString(TEXT("Batch2_Lineup")) : FString::Printf(TEXT("%s_InGame"), Kits[M_Kit].Name));
			++M_Kit;
			M_LastShotSeconds = GetWorld()->GetTimeSeconds();
		}
		return;
	}
	M_Kit = 0;
	EnterStep(EHarvestVariantsTestStep::Guns);
}

void UHarvestVariantsTestSubsystem::CheckVersion(const int32 Kit)
{
	using namespace HarvestBatch2;
	const FKit& Info = Kits[Kit];
	const ATankMaster* const Version = M_Versions[Kit * 2].Get();
	const ATankMaster* const Stock = M_Versions[Kit * 2 + 1].Get();
	Expect(IsValid(Version) && IsValid(Stock), FString::Printf(TEXT("%s and its stock tank spawn"), Info.Name));
	if (not IsValid(Version) || not IsValid(Stock))
	{
		return;
	}
	const URTSComponent* const RTSComponent = Version->FindComponentByClass<URTSComponent>();
	Expect(IsValid(RTSComponent) && RTSComponent->GetSubtypeAsTankSubtype() == Info.Subtype,
	       FString::Printf(TEXT("%s reports its own subtype"), Info.Name));
	const UHealthComponent* const Health = Version->FindComponentByClass<UHealthComponent>();
	const UHealthComponent* const StockHealth = Stock->FindComponentByClass<UHealthComponent>();
	if (IsValid(Health) && IsValid(StockHealth) && StockHealth->GetMaxHealth() > 0.f)
	{
		const float Ratio = Health->GetMaxHealth() / StockHealth->GetMaxHealth();
		Expect(FMath::IsNearlyEqual(Ratio, Info.HealthMlt, 0.03f), FString::Printf(
			TEXT("%s health %.0f is %.2f x stock %.0f (wanted %.2f)"), Info.Name, Health->GetMaxHealth(), Ratio,
			StockHealth->GetMaxHealth(), Info.HealthMlt));
	}
	if (const ACPPGameState* const GameState = GetWorld()->GetGameState<ACPPGameState>())
	{
		const FTankData Data = GameState->GetTankDataOfPlayer(SovietPlayer, Info.Subtype);
		const FTankData BaseData = GameState->GetTankDataOfPlayer(SovietPlayer, Info.Base);
		const float TurnMlt = Info.Subtype == ETankSubtype::Tank_SU_100_Thresher ? 0.75f : 1.f;
		Expect(FMath::IsNearlyEqual(static_cast<float>(Data.VehicleMaxSpeedKmh),
		                            static_cast<float>(BaseData.VehicleMaxSpeedKmh) * SpeedMltOf(Info.Subtype), 1.f)
		       && FMath::IsNearlyEqual(static_cast<float>(Data.VehicleRotationSpeed),
		                               static_cast<float>(BaseData.VehicleRotationSpeed) * TurnMlt, 1.f),
		       FString::Printf(TEXT("%s speed %.0f turn %.0f from base %.0f / %.0f"), Info.Name,
		                       static_cast<float>(Data.VehicleMaxSpeedKmh),
		                       static_cast<float>(Data.VehicleRotationSpeed),
		                       static_cast<float>(BaseData.VehicleMaxSpeedKmh),
		                       static_cast<float>(BaseData.VehicleRotationSpeed)));
	}
	for (TActorIterator<ARTSAsyncSpawner> Spawner(GetWorld()); Spawner; ++Spawner)
	{
		const FTrainingOption Option(EAllUnitType::UNType_Tank, static_cast<uint8>(Info.Subtype));
		const TSoftClassPtr<AActor> Mapped = Spawner->GetTrainingOptionClassForPlayer(Option, SovietPlayer);
		Expect(Mapped.ToSoftObjectPath().ToString() == ClassPath(Info.Asset),
		       FString::Printf(TEXT("%s is what the spawner builds for its subtype (%s)"), Info.Name,
		                       *Mapped.ToSoftObjectPath().ToString()));
		break;
	}
	const bool bPlates = Version->FindComponentByClass<UAddOnArmorPanelsComponent>() != nullptr;
	const bool bSpikes = Version->FindComponentByClass<USpikedHullComponent>() != nullptr;
	const bool bAbility = Version->FindComponentByClass<UHarvestChargedShotComponent>() != nullptr;
	UE_LOG(LogRTSHarvestBatch2, Display, TEXT("RTS_HARVEST %s plates=%d spikes=%d ability=%d gun=%s"), Info.Name,
	       bPlates, bSpikes, bAbility, *GunName(MainGun(Version)));
}

void UHarvestVariantsTestSubsystem::TickGuns()
{
	using namespace HarvestBatch2;
	if (M_Kit >= KitCount)
	{
		EnterStep(EHarvestVariantsTestStep::Wrecks);
		return;
	}
	if (M_Phase == 0)
	{
		StartGunKit();
		return;
	}
	const FKit& Info = Kits[M_Kit];
	ATankMaster* const Version = M_Versions[M_Kit * 2].Get();
	const float Elapsed = GetStepGameSeconds();
	UWeaponState* const Gun = MainGun(Version);
	if (IsValid(Gun) && GunName(Gun) == Info.Gun && M_CountedGun.Get() != Gun)
	{
		M_CountedGun = Gun;
		const int32 Full = Gun->GetRawWeaponData().MagCapacity;
		// A round left the magazine (or started charging); a full magazine is a finished reload.
		Gun->OnMagConsumed.AddWeakLambda(this, [this, Full](const int32 Rounds)
		{
			if (Rounds < Full)
			{
				++M_PendingShots;
			}
		});
	}
	for (; M_PendingShots > 0; --M_PendingShots)
	{
		++M_Shots;
		const float Now = GetWorld()->GetTimeSeconds();
		if (M_Shots > 1)
		{
			M_LongestGapSeconds = FMath::Max(M_LongestGapSeconds, Now - M_LastShotSeconds);
		}
		M_LastShotSeconds = Now;
		UE_LOG(LogRTSHarvestBatch2, Display, TEXT("RTS_HARVEST %s shot %d at %.1f s"), Info.Name, M_Shots, Elapsed);
		M_Phase = 2;
	}
	// A picture just after the first shot, while the charge or the blast is on screen.
	if (M_Phase == 2 && IsValid(Version) && GetWorld()->GetTimeSeconds() - M_LastShotSeconds > 0.4f)
	{
		SavePicture(FString::Printf(TEXT("%s_Firing"), Info.Name));
		M_Phase = 3;
	}
	// Karusel empties its drum and reloads (16 s + 48 s); the coil guns need one full cycle or two.
	const float Limit = M_Kit == 0 ? 80.f : (Kits[M_Kit].Subtype == ETankSubtype::Tank_SU_100_RedSickle ? 34.f : 14.f);
	if (Elapsed >= Limit)
	{
		FinishGunKit();
	}
}

void UHarvestVariantsTestSubsystem::StartGunKit()
{
	using namespace HarvestBatch2;
	const FKit& Info = Kits[M_Kit];
	ATankMaster* const Version = M_Versions[M_Kit * 2].Get();
	if (Info.Gun == nullptr || not IsValid(Version))
	{
		// The plated ones and the Thresher keep the stock gun; the Thresher's drum must turn.
		if (IsValid(Version) && Info.Subtype == ETankSubtype::Tank_SU_100_Thresher)
		{
			UStaticMeshComponent* const Rotor = Part(Version, TEXT("Rotor"));
			Expect(IsValid(Rotor), TEXT("Thresher has its drum"));
			if (IsValid(Rotor))
			{
				const FRotator Turn = Rotor->GetRelativeRotation();
				Expect(not Turn.Equals(FRotator::ZeroRotator, 1.f), TEXT("Thresher drum turns"));
			}
			// A hedgehog against the drum; checked before the wrecks.
			UClass* const HedgehogClass = LoadClass<AActor>(nullptr, TEXT("/Game/RTS_Survival/Blueprints/Squads/"
				"FieldConstructions/Ger_Hedgehog_FieldConstruction.Ger_Hedgehog_FieldConstruction_C"));
			if (HedgehogClass)
			{
				FActorSpawnParameters Parameters;
				Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				const FVector Spot = Version->GetActorLocation() + Version->GetActorForwardVector() * 420.f;
				M_Hedgehog = GetWorld()->SpawnActor<AActor>(HedgehogClass, OnGround(Spot), FRotator::ZeroRotator,
				                                            Parameters);
			}
			Expect(M_Hedgehog.IsValid(), TEXT("hedgehog spawns in front of the Thresher"));
		}
		++M_Kit;
		return;
	}
	const FVector Ahead = Version->GetActorLocation() + FVector(2200.f, 0.f, 0.f);
	M_GunTarget = SpawnTank(TargetClass, Ahead, 180.f, GermanPlayer);
	DisableGuns(M_GunTarget.Get());
	if (M_GunTarget.IsValid())
	{
		if (UHealthComponent* const Health = M_GunTarget->FindComponentByClass<UHealthComponent>())
		{
			Health->SetMaxHealth(1000000.f);
		}
	}
	// DisableGuns silenced the version at spawn; a fresh one takes its place with its guns on.
	const FTransform Transform = Version->GetActorTransform();
	Version->Destroy();
	const FString VersionPath = ClassPath(Info.Asset);
	M_Versions[M_Kit * 2] = SpawnTank(*VersionPath, Transform.GetLocation(), 0.f, SovietPlayer);
	M_Shots = 0;
	M_PendingShots = 0;
	M_CountedGun.Reset();
	M_LongestGapSeconds = 0.f;
	M_PartRotation = FRotator::ZeroRotator;
	M_StepStartGameSeconds = GetWorld()->GetTimeSeconds();
	AimCamera(Ahead - FVector(1100.f, 0.f, 0.f), FVector(-300.f, -2100.f, 800.f));
	M_Phase = 1;
	// The guns are set up a moment after spawning; orders are given once they exist.
	const TWeakObjectPtr<UHarvestVariantsTestSubsystem> WeakThis(this);
	const int32 Kit = M_Kit;
	FTimerHandle Handle;
	GetWorld()->GetTimerManager().SetTimer(Handle, [WeakThis, Kit]()
	{
		UHarvestVariantsTestSubsystem* const This = WeakThis.Get();
		if (not This || This->M_Kit != Kit || not This->M_GunTarget.IsValid())
		{
			return;
		}
		ATankMaster* const Tank = This->M_Versions[Kit * 2].Get();
		if (not IsValid(Tank))
		{
			return;
		}
		UHarvestChargedShotComponent* const Ability = Tank->FindComponentByClass<UHarvestChargedShotComponent>();
		if (IsValid(Ability))
		{
			This->Expect(Ability->GetAttachedWeaponAbilityRange() > 1000.f, FString::Printf(
				TEXT("%s ability range %.0f"), HarvestBatch2::Kits[Kit].Name, Ability->GetAttachedWeaponAbilityRange()));
			Ability->ExecuteAttachedWeaponAbility(This->M_GunTarget->GetActorLocation());
			return;
		}
		if (ICommands* const Commands = Cast<ICommands>(Tank))
		{
			const bool bOrdered = Commands->AttackGround(This->M_GunTarget->GetActorLocation(), true)
				== ECommandQueueError::NoError;
			This->Expect(bOrdered, FString::Printf(TEXT("%s accepts the attack order"), HarvestBatch2::Kits[Kit].Name));
		}
	}, 2.5f, false);
}

void UHarvestVariantsTestSubsystem::FinishGunKit()
{
	using namespace HarvestBatch2;
	const FKit& Info = Kits[M_Kit];
	ATankMaster* const Version = M_Versions[M_Kit * 2].Get();
	const bool bAbility = IsValid(Version) && Version->FindComponentByClass<UHarvestChargedShotComponent>();
	if (bAbility)
	{
		Expect(M_Shots == 1, FString::Printf(TEXT("%s fires exactly one charged shot (%d)"), Info.Name, M_Shots));
		const FString Now = GunName(MainGun(Version));
		Expect(Now != Info.Gun, FString::Printf(TEXT("%s has its main gun back (%s)"), Info.Name, *Now));
	}
	else if (Info.Subtype == ETankSubtype::Tank_T34_85_Karusel)
	{
		Expect(M_Shots >= 9, FString::Printf(TEXT("Karusel empties the drum and reloads (%d shots)"), M_Shots));
		Expect(M_LongestGapSeconds > 30.f, FString::Printf(TEXT("Karusel long reload %.1f s"), M_LongestGapSeconds));
		UStaticMeshComponent* const Drum = Part(Version, TEXT("Revolver"));
		Expect(IsValid(Drum) && not Drum->GetRelativeRotation().Equals(FRotator::ZeroRotator, 1.f),
		       TEXT("Karusel drum has turned"));
		const ACPPTurretsMaster* const Mount = Turret(Version);
		const UHarvestRotorComponent* const Rotor =
			IsValid(Mount) ? Mount->FindComponentByClass<UHarvestRotorComponent>() : nullptr;
		Expect(Rotor && Rotor->GetHasThinnedRear(), TEXT("Karusel turret rear is thinned"));
	}
	else
	{
		Expect(M_Shots >= 2, FString::Printf(TEXT("%s fires repeatedly (%d shots)"), Info.Name, M_Shots));
		Expect(M_LongestGapSeconds > 11.f && M_LongestGapSeconds < 18.f,
		       FString::Printf(TEXT("%s shot interval %.1f s"), Info.Name, M_LongestGapSeconds));
	}
	if (M_GunTarget.IsValid())
	{
		M_GunTarget->Destroy();
	}
	DisableGuns(Version);
	++M_Kit;
	M_Phase = 0;
}

void UHarvestVariantsTestSubsystem::TickWrecks()
{
	using namespace HarvestBatch2;
	if (M_Phase == 0)
	{
		const ADestructableEnvActor* const Obstacle = Cast<ADestructableEnvActor>(M_Hedgehog.Get());
		UE_LOG(LogRTSHarvestBatch2, Display, TEXT("RTS_HARVEST hedgehog valid=%d health=%.0f"), M_Hedgehog.IsValid(),
		       Obstacle ? Obstacle->GetCurrentHealth() : -1.f);
		Expect(not M_Hedgehog.IsValid() || (Obstacle && Obstacle->GetCurrentHealth() <= 0.f),
		       TEXT("the drum has broken the hedgehog"));
		for (int32 Kit = 0; Kit < KitCount; ++Kit)
		{
			KillActor(M_Versions[Kit * 2].Get());
		}
		M_Phase = 1;
		M_StepStartGameSeconds = GetWorld()->GetTimeSeconds();
		AimCamera(M_Base, FVector(5200.f, 0.f, 2600.f));
		return;
	}
	if (GetStepGameSeconds() < 6.f)
	{
		return;
	}
	SavePicture(TEXT("Batch2_Wrecks"));
	Finish();
}
