// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ZilWreckTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/StaticMeshComponent.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/Enemy/Convoy/Convoy.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyDefinition.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyRoute.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckWheelToss.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSZilWreck, Log, All);

namespace ZilWreckTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("ZilWreckValidate");
	const TCHAR* const LocationSwitch = TEXT("ZilWreckAt=");
	const TCHAR* const DirectorySwitch = TEXT("ZilWreckDir=");
	const TCHAR* const HitsOnlySwitch = TEXT("ZilWreckHitsOnly");
	const TCHAR* const TruckClassPaths[] = {
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/ZilCargo/"
			"Rus_ArmoredCar_ZilFuel.Rus_ArmoredCar_ZilFuel_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/ZilCargo/"
			"Rus_ArmoredCar_ZilAmmo.Rus_ArmoredCar_ZilAmmo_C")
	};
	const TCHAR* const ConvoyDefinitionPath = TEXT("/Game/RTS_Survival/Blueprints/Convoy/DA_Convoy_Fuel.DA_Convoy_Fuel");
	const TCHAR* const ScavengerSquadPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/Scavengers/Squad_Ger_Scavengers.Squad_Ger_Scavengers_C");
	constexpr uint8 ScavengerOwner = 1;
	constexpr float ScavengerSpawnDistance = 1500.f;
	constexpr float ScavengerSettleSeconds = 3.f;
	constexpr float MaxScavengeSeconds = 120.f;
	const FName HullMeshName = TEXT("SM_Hull_Zil");
	const FName RackComponentName = TEXT("Rack");
	const FName RearScavSocket = TEXT("Scav_Rear");

	constexpr uint8 TruckOwner = 2;
	constexpr int32 ShooterPlayer = 1;
	constexpr float TruckSpacing = 1500.f;
	// The convoy drives a lane beside the parked trucks.
	constexpr float ConvoyLaneOffset = 4000.f;
	constexpr float ConvoyRouteBack = 3000.f;
	constexpr float ConvoyRouteAhead = 7000.f;
	constexpr float ConvoyRouteSpacing = 400.f;

	constexpr double HudBuildSeconds = 5.0;
	constexpr double MaxStartRealSeconds = 90.0;
	constexpr double MaxRunRealSeconds = 400.0;
	constexpr float TruckSettleSeconds = 2.f;
	constexpr float MaxWreckWaitSeconds = 20.f;
	constexpr float FlightPictureSeconds = 0.7f;
	constexpr float WheelLandSeconds = 10.f;
	constexpr float MaxConvoyTruckSeconds = 60.f;
	constexpr float ConvoyDriveSeconds = 4.f;
	constexpr float MaxConvoyCacheSeconds = 25.f;
	constexpr float KillDamage = 1.0e7f;

	// Ray grid: spacing and how far outside the hull bounds the rays start.
	constexpr float GridSpacing = 20.f;
	constexpr float RayStandOff = 600.f;
	constexpr float WreckSearchRadius = 2500.f;
	constexpr float MaxWheelDistance = 2500.f;
	constexpr float MaxWheelHeightAboveGround = 90.f;
	constexpr float SocketMatchTolerance = 5.f;
	constexpr int32 ScavengersAsked = 5;
	constexpr int32 ExpectedWheelCount = 6;
	constexpr int32 MinThrownWheels = 2;
	constexpr int32 MaxThrownWheels = 4;
	constexpr float CaptureFieldOfView = 60.f;
}

namespace ZilWreckTestPrivate
{
	// Zil cargo trucks and the Ore-mountain trucks on the same hull; the armoured case truck leaves its own cache.
	bool GetIsZilCargoTruck(const FString& ClassName)
	{
		return (ClassName.Contains(TEXT("Zil")) || ClassName.Contains(TEXT("BP_Ore_")))
			&& not ClassName.Contains(TEXT("Case"));
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Subsystem lifecycle

bool UZilWreckTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), ZilWreckTestPrivate::ValidateSwitch);
}

void UZilWreckTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Error dialogs stall unattended runs; they still reach the log.
	RTSFunctionLibrary::PushModalDialogSuppression();
	bM_IsSuppressingErrorDialogs = true;
	bM_IsActive = true;
	bM_HitsOnly = FParse::Param(FCommandLine::Get(), ZilWreckTestPrivate::HitsOnlySwitch);
	FParse::Value(FCommandLine::Get(), ZilWreckTestPrivate::DirectorySwitch, M_PictureDirectory);
	bM_DestroyCargoWreck = FParse::Param(FCommandLine::Get(), TEXT("ZilWreckDestroyCargoWreck"));
	M_ConvoyDefinitionPath = ZilWreckTestPrivate::ConvoyDefinitionPath;
	FParse::Value(FCommandLine::Get(), TEXT("ZilWreckConvoy="), M_ConvoyDefinitionPath);
	M_StartRealSeconds = FPlatformTime::Seconds();
	UE_LOG(LogRTSZilWreck, Display, TEXT("RTS_ZILWRECK started hits_only=%d"), bM_HitsOnly ? 1 : 0);
}

void UZilWreckTestSubsystem::Deinitialize()
{
	if (bM_IsSuppressingErrorDialogs)
	{
		RTSFunctionLibrary::PopModalDialogSuppression();
		bM_IsSuppressingErrorDialogs = false;
	}
	Super::Deinitialize();
}

TStatId UZilWreckTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UZilWreckTestSubsystem, STATGROUP_Tickables);
}

float UZilWreckTestSubsystem::GetGameSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

float UZilWreckTestSubsystem::GetSecondsInStep() const
{
	return GetGameSeconds() - M_StepStartGameSeconds;
}

void UZilWreckTestSubsystem::EnterStep(const EZilWreckTestStep NewStep)
{
	M_Step = NewStep;
	M_StepStartGameSeconds = GetGameSeconds();
}

void UZilWreckTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	(bCondition ? M_PassedCheckCount : M_FailedCheckCount)++;
	UE_LOG(LogRTSZilWreck, Display, TEXT("RTS_ZILWRECK check=%s %s %s"), bCondition ? TEXT("PASS") : TEXT("FAIL"),
	       *Description, *Details);
}

void UZilWreckTestSubsystem::Finish(const TCHAR* Reason)
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	EnterStep(EZilWreckTestStep::Done);
	if (AConvoy* Convoy = M_Convoy.Get())
	{
		Convoy->EndConvoy(true);
	}
	UE_LOG(LogRTSZilWreck, Display, TEXT("RTS_ZILWRECK RESULT %s passed=%d failed=%d reason=%s real_s=%.0f"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount, Reason,
	       FPlatformTime::Seconds() - M_StartRealSeconds);
	FPlatformMisc::RequestExit(false, TEXT("ZilWreckTest"));
}

void UZilWreckTestSubsystem::TakePicture(const FVector& LookAt, const FString& FileName)
{
	UWorld* World = GetWorld();
	if (M_PictureDirectory.IsEmpty() || not IsValid(World))
	{
		return;
	}
	if (not IsValid(M_Capture) || not IsValid(M_RenderTarget))
	{
		ASceneCapture2D* Capture = nullptr;
		UTextureRenderTarget2D* RenderTarget = nullptr;
		if (not FGrenadeTestHelpers::CreateCaptureCamera(*World, ZilWreckTestPrivate::CaptureFieldOfView, Capture,
		                                                 RenderTarget))
		{
			return;
		}
		M_Capture = Capture;
		M_RenderTarget = RenderTarget;
	}
	FGrenadeTestHelpers::AimLikeGameCamera(*M_Capture, LookAt);
	FGrenadeTestHelpers::SaveCapture(*World, *M_RenderTarget, M_PictureDirectory, FileName);
}

void UZilWreckTestSubsystem::Tick(const float DeltaTime)
{
	using namespace ZilWreckTestPrivate;
	UWorld* World = GetWorld();
	if (not bM_IsActive || bM_IsFinished || not IsValid(World))
	{
		return;
	}
	const double RealSeconds = FPlatformTime::Seconds() - M_StartRealSeconds;
	if (M_Step == EZilWreckTestStep::WaitingForGameStart)
	{
		TickWaitingForGameStart(RealSeconds);
		return;
	}
	FGrenadeTestHelpers::KeepGameRunning(*World, M_PlayerController.Get());
	if (RealSeconds > MaxRunRealSeconds)
	{
		Check(false, TEXT("finished_in_time"), TEXT(""));
		Finish(TEXT("timeout"));
		return;
	}
	switch (M_Step)
	{
	case EZilWreckTestStep::WaitingForTrucks:
		TickWaitingForTrucks();
		break;
	case EZilWreckTestStep::WaitingForWreck:
		TickWaitingForWreck();
		break;
	case EZilWreckTestStep::WaitingForWheelsToLand:
		TickWaitingForWheelsToLand();
		break;
	case EZilWreckTestStep::WaitingForConvoyTruck:
		TickWaitingForConvoyTruck();
		break;
	case EZilWreckTestStep::WaitingForConvoyCache:
		TickWaitingForConvoyCache();
		break;
	case EZilWreckTestStep::WaitingForScavengers:
		TickWaitingForScavengers();
		break;
	case EZilWreckTestStep::WaitingForScavenge:
		TickWaitingForScavenge();
		break;
	default:
		break;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Steps

void UZilWreckTestSubsystem::TickWaitingForGameStart(const double RealSeconds)
{
	using namespace ZilWreckTestPrivate;
	if (RealSeconds > MaxStartRealSeconds)
	{
		Check(false, TEXT("game_started"), TEXT(""));
		Finish(TEXT("no_start"));
		return;
	}
	UWorld& World = *GetWorld();
	if (RealSeconds < HudBuildSeconds || not FGrenadeTestHelpers::TryStartGame(World, M_PlayerController))
	{
		return;
	}
	if (not FGrenadeTestHelpers::FindTestSpot(World, LocationSwitch, M_Centre))
	{
		Check(false, TEXT("test_spot_found"), TEXT("pass -ZilWreckAt=X,Y"));
		Finish(TEXT("no_spot"));
		return;
	}
	int32 TruckIndex = 0;
	for (const TCHAR* const ClassPath : TruckClassPaths)
	{
		const FVector Location = M_Centre + FVector(0.f, TruckSpacing * TruckIndex++, 0.f);
		ATankMaster* Truck = Cast<ATankMaster>(FGrenadeTestHelpers::SpawnUnitForPlayer(
			World, ClassPath, FTransform(FRotator::ZeroRotator, Location), TruckOwner));
		Check(IsValid(Truck), TEXT("truck_spawned"), ClassPath);
		M_Trucks.Add(Truck);
	}
	EnterStep(EZilWreckTestStep::WaitingForTrucks);
}

void UZilWreckTestSubsystem::TickWaitingForTrucks()
{
	using namespace ZilWreckTestPrivate;
	if (GetSecondsInStep() < TruckSettleSeconds)
	{
		return;
	}
	for (const TWeakObjectPtr<ATankMaster>& WeakTruck : M_Trucks)
	{
		if (ATankMaster* Truck = WeakTruck.Get())
		{
			CheckHitGrid(*Truck);
		}
	}
	if (bM_HitsOnly)
	{
		Finish(TEXT("hits_only"));
		return;
	}
	ATankMaster* FuelTruck = M_Trucks.IsEmpty() ? nullptr : M_Trucks[0].Get();
	if (not IsValid(FuelTruck))
	{
		Finish(TEXT("no_truck"));
		return;
	}
	M_DeathLocation = FuelTruck->GetActorLocation();
	TakePicture(M_DeathLocation, TEXT("00_truck_alive"));
	KillUnit(*FuelTruck);
	// The ammo truck dies the cook-off way: turret toss path plus the wheel toss.
	if (ATankMaster* AmmoTruck = M_Trucks.IsValidIndex(1) ? M_Trucks[1].Get() : nullptr)
	{
		M_AmmoDeathLocation = AmmoTruck->GetActorLocation();
		AmmoTruck->Debug_DieDuringAmmoCookOff();
	}
	EnterStep(EZilWreckTestStep::WaitingForWreck);
}

void UZilWreckTestSubsystem::TickWaitingForWreck()
{
	using namespace ZilWreckTestPrivate;
	AScavengeableObject* Wreck = M_Wreck.Get();
	if (not IsValid(Wreck))
	{
		Wreck = FindWreckNear(M_DeathLocation);
		M_Wreck = Wreck;
		if (IsValid(Wreck))
		{
			// Fresh this tick: the wheels were just thrown.
			M_StepStartGameSeconds = GetGameSeconds();
			CheckWreckParts(*Wreck);
		}
	}
	if (not IsValid(Wreck))
	{
		if (GetSecondsInStep() > MaxWreckWaitSeconds)
		{
			Check(false, TEXT("wreck_spawned"), TEXT(""));
			StartTestConvoy();
		}
		return;
	}
	if (not bM_TookFlightPicture && GetSecondsInStep() >= FlightPictureSeconds)
	{
		bM_TookFlightPicture = true;
		TakePicture(Wreck->GetActorLocation(), TEXT("01_wheels_flying"));
		EnterStep(EZilWreckTestStep::WaitingForWheelsToLand);
	}
}

void UZilWreckTestSubsystem::TickWaitingForWheelsToLand()
{
	using namespace ZilWreckTestPrivate;
	if (GetSecondsInStep() < WheelLandSeconds)
	{
		return;
	}
	AScavengeableObject* Wreck = M_Wreck.Get();
	if (not IsValid(Wreck))
	{
		Check(false, TEXT("wreck_still_there"), TEXT(""));
		StartTestConvoy();
		return;
	}
	UWorld& World = *GetWorld();
	int32 CheckedWheels = 0;
	for (const TWeakObjectPtr<UStaticMeshComponent>& WeakWheel : M_ThrownWheels)
	{
		UStaticMeshComponent* Wheel = WeakWheel.Get();
		if (not IsValid(Wheel))
		{
			continue;
		}
		++CheckedWheels;
		FVector Ground = Wheel->GetComponentLocation();
		FGrenadeTestHelpers::DropToGround(World, Ground);
		const float Distance = FVector::Dist2D(Wheel->GetComponentLocation(), Wreck->GetActorLocation());
		const float Height = Wheel->GetComponentLocation().Z - Ground.Z;
		const FString Details = FString::Printf(TEXT("%s dist=%.0f height=%.0f sim=%d coll=%d"), *Wheel->GetName(),
		                                        Distance, Height, Wheel->IsSimulatingPhysics() ? 1 : 0,
		                                        static_cast<int32>(Wheel->GetCollisionEnabled()));
		Check(not Wheel->IsSimulatingPhysics() && Distance < MaxWheelDistance && Height < MaxWheelHeightAboveGround,
		      TEXT("thrown_wheel_landed"), Details);
	}
	Check(CheckedWheels >= MinThrownWheels && CheckedWheels == M_ThrownWheels.Num(), TEXT("thrown_wheels_still_there"),
	      FString::Printf(TEXT("%d/%d"), CheckedWheels, M_ThrownWheels.Num()));
	TakePicture(Wreck->GetActorLocation(), TEXT("02_wreck_settled"));
	AScavengeableObject* AmmoWreck = FindWreckNear(M_AmmoDeathLocation);
	Check(IsValid(AmmoWreck) && AmmoWreck->GetClass()->GetName().Contains(TEXT("Ammo")), TEXT("ammo_wreck_spawned"),
	      IsValid(AmmoWreck) ? AmmoWreck->GetName() : TEXT("none"));
	if (IsValid(AmmoWreck))
	{
		M_ThrownWheels.Reset();
		CheckWreckParts(*AmmoWreck);
		TakePicture(AmmoWreck->GetActorLocation(), TEXT("02b_ammo_wreck"));
	}
	StartTestConvoy();
}

void UZilWreckTestSubsystem::StartTestConvoy()
{
	using namespace ZilWreckTestPrivate;
	UConvoyDefinition* Definition = LoadObject<UConvoyDefinition>(nullptr, *M_ConvoyDefinitionPath);
	if (not IsValid(Definition))
	{
		Check(false, TEXT("convoy_definition_loaded"), M_ConvoyDefinitionPath);
		Finish(TEXT("no_convoy_definition"));
		return;
	}
	const FVector Lane = M_Centre + FVector(0.f, ConvoyLaneOffset, 0.f);
	const TArray<FVector> ControlPoints = {
		Lane - FVector(ConvoyRouteBack, 0.f, 0.f), Lane + FVector(ConvoyRouteAhead, 0.f, 0.f)
	};
	bool bReachedEnd = false;
	const FConvoyRoute Route = UConvoyRouteLibrary::BuildNavigableRoute(GetWorld(), ControlPoints, ConvoyRouteSpacing,
	                                                                    TEXT("ZilWreckTest"), bReachedEnd);
	FConvoyStartParams Params;
	Params.OwningPlayer = TruckOwner;
	M_Convoy = AConvoy::StartConvoy(GetWorld(), Definition, Route, Params);
	Check(M_Convoy.IsValid(), TEXT("convoy_started"),
	      FString::Printf(TEXT("route_points=%d reached_end=%d"), Route.Points.Num(), bReachedEnd ? 1 : 0));
	if (not M_Convoy.IsValid())
	{
		Finish(TEXT("no_convoy"));
		return;
	}
	EnterStep(EZilWreckTestStep::WaitingForConvoyTruck);
}

void UZilWreckTestSubsystem::TickWaitingForConvoyTruck()
{
	using namespace ZilWreckTestPrivate;
	AConvoy* Convoy = M_Convoy.Get();
	if (not IsValid(Convoy) || GetSecondsInStep() > MaxConvoyTruckSeconds)
	{
		Check(false, TEXT("convoy_zil_truck_ready"), TEXT(""));
		Finish(TEXT("no_convoy_truck"));
		return;
	}
	if (Convoy->GetConvoyState() == EConvoyState::Spawning || GetSecondsInStep() < ConvoyDriveSeconds)
	{
		return;
	}
	TArray<FConvoyMemberSnapshot> Snapshots;
	Convoy->GetMemberSnapshots(Snapshots);
	for (const FConvoyMemberSnapshot& Snapshot : Snapshots)
	{
		AActor* Truck = Snapshot.Actor.Get();
		const bool bIsLivingZil = Snapshot.Role == EConvoyUnitRole::Truck && IsValid(Truck)
			&& Snapshot.State != EConvoyMemberState::Dead && GetIsZilCargoTruck(Truck->GetClass()->GetName());
		if (not bIsLivingZil)
		{
			continue;
		}
		M_ConvoyTruckMemberId = Snapshot.MemberId;
		M_DeathLocation = Truck->GetActorLocation();
		UE_LOG(LogRTSZilWreck, Display, TEXT("RTS_ZILWRECK convoy kill m%d %s at %s"), Snapshot.MemberId,
		       *Truck->GetClass()->GetName(), *M_DeathLocation.ToCompactString());
		KillUnit(*Truck);
		EnterStep(EZilWreckTestStep::WaitingForConvoyCache);
		return;
	}
}

void UZilWreckTestSubsystem::TickWaitingForConvoyCache()
{
	using namespace ZilWreckTestPrivate;
	const FConvoyCargoCache* Cache = FindConvoyTruckCache();
	if (Cache == nullptr || not Cache->Cache.IsValid())
	{
		if (GetSecondsInStep() > MaxConvoyCacheSeconds)
		{
			Check(false, TEXT("convoy_cache_registered"), Cache == nullptr ? TEXT("no cache") : TEXT("no actor"));
			Finish(TEXT("no_convoy_cache"));
		}
		return;
	}
	AScavengeableObject* CacheActor = Cache->Cache.Get();
	if (bM_DestroyCargoWreck && not bM_DidDestroyCargoWreck)
	{
		bM_DidDestroyCargoWreck = true;
		Check(Cache->bIsTruckWreck, TEXT("cargo_on_truck_wreck_before_destroy"), CacheActor->GetName());
		UE_LOG(LogRTSZilWreck, Display, TEXT("RTS_ZILWRECK destroying cargo wreck %s"), *CacheActor->GetName());
		KillUnit(*CacheActor);
		return;
	}
	if (bM_DidDestroyCargoWreck)
	{
		// The replacement pile spawns from the cache class, not the wreck.
		Check(not Cache->bIsTruckWreck && not CacheActor->GetClass()->GetName().Contains(TEXT("Env_Dest_Zil")),
		      TEXT("cache_class_replaces_destroyed_wreck"), CacheActor->GetName());
	}
	const TMap<ERTSResourceType, float> Expected = CacheActor->GetExpectedScavengeRewards();
	float ExpectedTotal = 0.f;
	for (const TPair<ERTSResourceType, float>& Pair : Expected)
	{
		ExpectedTotal += Pair.Value;
	}
	const FString Details = FString::Printf(TEXT("actor=%s truck_wreck=%d cargo=%d wreck_rewards=%.0f dist=%.0f"),
	                                        *CacheActor->GetName(), Cache->bIsTruckWreck ? 1 : 0,
	                                        Cache->Value.GetTotal(), ExpectedTotal,
	                                        FVector::Dist2D(CacheActor->GetActorLocation(), M_DeathLocation));
	Check(bM_DidDestroyCargoWreck
	      || (Cache->bIsTruckWreck && CacheActor->GetClass()->GetName().Contains(TEXT("Env_Dest_Zil"))),
	      TEXT("convoy_cargo_on_truck_wreck"), Details);
	Check(FMath::IsNearlyEqual(ExpectedTotal, static_cast<float>(Cache->Value.GetTotal()), 0.5f),
	      TEXT("wreck_pays_convoy_cargo"), Details);
	TakePicture(CacheActor->GetActorLocation(), TEXT("03_convoy_wreck"));
	M_CargoWreck = CacheActor;
	// The escort would shoot the scavengers; the convoy stays until its caches are resolved.
	if (AConvoy* Convoy = M_Convoy.Get())
	{
		Convoy->EndConvoy(true);
	}
	const FVector SquadLocation = CacheActor->GetActorLocation() + FVector(ScavengerSpawnDistance, 0.f, 0.f);
	M_ScavengerSquad = Cast<ASquadController>(FGrenadeTestHelpers::SpawnUnitForPlayer(
		*GetWorld(), ScavengerSquadPath, FTransform(FRotator::ZeroRotator, SquadLocation), ScavengerOwner));
	Check(M_ScavengerSquad.IsValid(), TEXT("scavenger_squad_spawned"), ScavengerSquadPath);
	if (not M_ScavengerSquad.IsValid())
	{
		Finish(TEXT("no_squad"));
		return;
	}
	EnterStep(EZilWreckTestStep::WaitingForScavengers);
}

const FConvoyCargoCache* UZilWreckTestSubsystem::FindConvoyTruckCache() const
{
	const AConvoy* Convoy = M_Convoy.Get();
	if (not IsValid(Convoy))
	{
		return nullptr;
	}
	return Convoy->GetCargoCaches().FindByPredicate([this](const FConvoyCargoCache& Candidate)
	{
		return Candidate.TruckMemberId == M_ConvoyTruckMemberId;
	});
}

void UZilWreckTestSubsystem::TickWaitingForScavengers()
{
	using namespace ZilWreckTestPrivate;
	ASquadController* Squad = M_ScavengerSquad.Get();
	AScavengeableObject* Wreck = M_CargoWreck.Get();
	if (not IsValid(Squad) || not IsValid(Wreck))
	{
		Check(false, TEXT("scavenge_ordered"), TEXT("squad or wreck gone"));
		Finish(TEXT("no_scavenge"));
		return;
	}
	if (GetSecondsInStep() < ScavengerSettleSeconds || FGrenadeTestHelpers::GetLivingSoldierCount(*Squad) == 0)
	{
		return;
	}
	ICommands* Commands = Cast<ICommands>(Squad);
	const ECommandQueueError Error = Commands != nullptr
		                                 ? Commands->ScavengeObject(Wreck, true)
		                                 : ECommandQueueError::CommandDataInvalid;
	Check(Error == ECommandQueueError::NoError, TEXT("scavenge_ordered"),
	      FString::Printf(TEXT("error=%d soldiers=%d"), static_cast<int32>(Error),
	                      FGrenadeTestHelpers::GetLivingSoldierCount(*Squad)));
	EnterStep(EZilWreckTestStep::WaitingForScavenge);
}

void UZilWreckTestSubsystem::TickWaitingForScavenge()
{
	using namespace ZilWreckTestPrivate;
	const FConvoyCargoCache* Cache = FindConvoyTruckCache();
	const bool bResolved = Cache != nullptr && (Cache->bScavenged || Cache->bExpired);
	if (not bResolved)
	{
		if (GetSecondsInStep() > MaxScavengeSeconds)
		{
			Check(false, TEXT("convoy_wreck_scavenged"), TEXT("timeout"));
			Finish(TEXT("scavenge_timeout"));
		}
		return;
	}
	Check(Cache->bScavenged && Cache->bScavengeCompleted, TEXT("convoy_wreck_scavenged"),
	      FString::Printf(TEXT("scavenged=%d completed=%d expired=%d cargo=%d after_s=%.0f"), Cache->bScavenged ? 1 : 0,
	                      Cache->bScavengeCompleted ? 1 : 0, Cache->bExpired ? 1 : 0, Cache->Value.GetTotal(),
	                      GetSecondsInStep()));
	Finish(TEXT("done"));
}

// ---------------------------------------------------------------------------------------------------------------
// Checks

void UZilWreckTestSubsystem::CheckHitGrid(ATankMaster& Truck)
{
	using namespace ZilWreckTestPrivate;
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(&Truck);
	const UStaticMeshComponent* Hull = nullptr;
	for (const UStaticMeshComponent* MeshComponent : MeshComponents)
	{
		if (IsValid(MeshComponent) && IsValid(MeshComponent->GetStaticMesh())
			&& MeshComponent->GetStaticMesh()->GetFName() == HullMeshName)
		{
			Hull = MeshComponent;
		}
	}
	if (Hull == nullptr)
	{
		Check(false, TEXT("hull_found"), Truck.GetName());
		return;
	}
	const FBox LocalBox = Hull->GetStaticMesh()->GetBoundingBox();
	const FTransform HullTransform = Hull->GetComponentTransform();
	const ECollisionChannel Channel = FRTSPlayerCollision::GetWeaponTraceChannel(ShooterPlayer);
	FCollisionQueryParams QueryParams(TEXT("ZilWreckHitGrid"), false);
	// Rays travel along -Axis from the Axis side of the box; the other two axes span the grid.
	const TCHAR* const ViewNames[] = {TEXT("front"), TEXT("rear"), TEXT("right"), TEXT("left"), TEXT("top")};
	const FVector ViewAxes[] = {
		FVector::ForwardVector, FVector::BackwardVector, FVector::RightVector, FVector::LeftVector, FVector::UpVector
	};
	FString Summary;
	int32 AllRays = 0;
	int32 AllHits = 0;
	for (int32 ViewIndex = 0; ViewIndex < UE_ARRAY_COUNT(ViewAxes); ++ViewIndex)
	{
		const FVector Axis = ViewAxes[ViewIndex];
		const FVector SpanA = FMath::Abs(Axis.Z) > 0.5f ? FVector::ForwardVector : FVector::UpVector;
		const FVector SpanB = FVector::CrossProduct(Axis, SpanA).GetAbs();
		const FVector Extent = LocalBox.GetExtent();
		const FVector Centre = LocalBox.GetCenter();
		const float HalfA = FVector::DotProduct(Extent, SpanA);
		const float HalfB = FVector::DotProduct(Extent, SpanB);
		const float HalfDepth = FVector::DotProduct(Extent, Axis.GetAbs());
		int32 Rays = 0;
		int32 Hits = 0;
		for (float A = -HalfA + GridSpacing * 0.5f; A < HalfA; A += GridSpacing)
		{
			for (float B = -HalfB + GridSpacing * 0.5f; B < HalfB; B += GridSpacing)
			{
				const FVector LocalStart = Centre + SpanA * A + SpanB * B + Axis * (HalfDepth + RayStandOff);
				const FVector LocalEnd = LocalStart - Axis * (2.f * (HalfDepth + RayStandOff));
				FHitResult Hit;
				GetWorld()->LineTraceSingleByChannel(Hit, HullTransform.TransformPosition(LocalStart),
				                                     HullTransform.TransformPosition(LocalEnd), Channel, QueryParams);
				++Rays;
				Hits += Hit.bBlockingHit && Hit.GetComponent() == Hull ? 1 : 0;
			}
		}
		AllRays += Rays;
		AllHits += Hits;
		Summary += FString::Printf(TEXT("%s=%d/%d(%.0f%%) "), ViewNames[ViewIndex], Hits, Rays,
		                           Rays > 0 ? 100.f * Hits / Rays : 0.f);
	}
	UE_LOG(LogRTSZilWreck, Display, TEXT("RTS_ZILWRECK hitgrid %s hull=%s total=%d/%d(%.0f%%) %s"),
	       *Truck.GetClass()->GetName(), *Hull->GetName(), AllHits, AllRays,
	       AllRays > 0 ? 100.f * AllHits / AllRays : 0.f, *Summary);
	Check(AllHits > 0, TEXT("hull_takes_weapon_hits"), Truck.GetClass()->GetName());
}

void UZilWreckTestSubsystem::CheckWreckParts(AScavengeableObject& Wreck)
{
	using namespace ZilWreckTestPrivate;
	const TArray<UStaticMeshComponent*> Wheels = GetWheelParts(Wreck);
	int32 ThrownCount = 0;
	for (UStaticMeshComponent* Wheel : Wheels)
	{
		if (Wheel->GetAttachParent() == nullptr)
		{
			++ThrownCount;
			M_ThrownWheels.Add(Wheel);
		}
	}
	Check(Wheels.Num() == ExpectedWheelCount, TEXT("wreck_wheel_parts"), FString::FromInt(Wheels.Num()));
	Check(ThrownCount >= MinThrownWheels && ThrownCount <= MaxThrownWheels, TEXT("wheels_thrown"),
	      FString::FromInt(ThrownCount));

	UStaticMeshComponent* Rack = nullptr;
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(&Wreck);
	for (UStaticMeshComponent* MeshComponent : MeshComponents)
	{
		if (IsValid(MeshComponent) && MeshComponent->GetFName() == RackComponentName)
		{
			Rack = MeshComponent;
		}
	}
	if (not IsValid(Rack))
	{
		Check(false, TEXT("rack_found"), Wreck.GetName());
		return;
	}
	Check(Rack->GetCollisionEnabled() == ECollisionEnabled::QueryOnly
	      && Rack->GetCollisionObjectType() == ECC_Destructible, TEXT("rack_has_scavenge_collision"),
	      FString::Printf(TEXT("enabled=%d type=%d"), static_cast<int32>(Rack->GetCollisionEnabled()),
	                      static_cast<int32>(Rack->GetCollisionObjectType())));
	const FVector RearSocket = Rack->GetSocketLocation(RearScavSocket);
	const TArray<FVector> Positions = Wreck.GetScavengePositions(ScavengersAsked);
	const bool bUsesRackSockets = Positions.ContainsByPredicate([&RearSocket](const FVector& Position)
	{
		return FVector::Dist(Position, RearSocket) < SocketMatchTolerance;
	});
	Check(Rack->DoesSocketExist(RearScavSocket) && bUsesRackSockets, TEXT("scavengers_stand_at_rack_sockets"),
	      FString::Printf(TEXT("positions=%d"), Positions.Num()));
	const UStaticMeshComponent* Hull = Cast<UStaticMeshComponent>(Rack->GetAttachParent());
	const FRotator HullTilt = IsValid(Hull)
		                          ? (Hull->GetComponentQuat() * Wreck.GetActorQuat().Inverse()).Rotator()
		                          : FRotator::ZeroRotator;
	UE_LOG(LogRTSZilWreck, Display, TEXT("RTS_ZILWRECK wreck=%s wheels=%d thrown=%d hull_tilt=%s"), *Wreck.GetName(),
	       Wheels.Num(), ThrownCount, *HullTilt.ToCompactString());
}

AScavengeableObject* UZilWreckTestSubsystem::FindWreckNear(const FVector& Location) const
{
	AScavengeableObject* Nearest = nullptr;
	float NearestDistance = ZilWreckTestPrivate::WreckSearchRadius;
	for (TActorIterator<AScavengeableObject> It(GetWorld()); It; ++It)
	{
		AScavengeableObject* Candidate = *It;
		const float Distance = IsValid(Candidate) ? FVector::Dist2D(Candidate->GetActorLocation(), Location) : MAX_flt;
		if (Distance < NearestDistance && Candidate->GetClass()->GetName().Contains(TEXT("Env_Dest_Zil")))
		{
			Nearest = Candidate;
			NearestDistance = Distance;
		}
	}
	return Nearest;
}

TArray<UStaticMeshComponent*> UZilWreckTestSubsystem::GetWheelParts(const AActor& Wreck)
{
	TArray<UStaticMeshComponent*> Wheels;
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(&Wreck);
	for (UStaticMeshComponent* MeshComponent : MeshComponents)
	{
		if (IsValid(MeshComponent) && MeshComponent->ComponentHasTag(FWreckWheelToss::WheelComponentTag))
		{
			Wheels.Add(MeshComponent);
		}
	}
	return Wheels;
}

void UZilWreckTestSubsystem::KillUnit(AActor& Unit)
{
	// No instigator: no player gets credit.
	UGameplayStatics::ApplyDamage(&Unit, ZilWreckTestPrivate::KillDamage, nullptr, nullptr,
	                              UDamageType::StaticClass());
}

#else

bool UZilWreckTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UZilWreckTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
}

void UZilWreckTestSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void UZilWreckTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UZilWreckTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UZilWreckTestSubsystem, STATGROUP_Tickables);
}

#endif
