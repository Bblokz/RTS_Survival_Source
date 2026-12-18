// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishFuelDepotTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/StrategicAIHelpers.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Missions/MissionProps/FuelCrane/MissionFuelCrane.h"
#include "RTS_Survival/Missions/MissionProps/FuelDelivery/FuelDeliveryDepotComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#endif

bool USkirmishFuelDepotTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishFuelDepot"));
#else
	return false;
#endif
}

TStatId USkirmishFuelDepotTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishFuelDepotTestSubsystem, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS
namespace SkirmishFuelDepotFixture
{
	constexpr int32 SovietPlayer = 3;
	constexpr int32 TestTeam = 1;
	constexpr double ReadinessDelay = 5.0;
	constexpr double StartTimeout = 30.0;
	// Real seconds; the game runs TimeDilation times faster.
	constexpr double BuildTimeout = 420.0;
	constexpr double DeliveryTimeout = 420.0;
	constexpr double StatusInterval = 15.0;
	constexpr float TimeDilation = 4.f;
	// Enough points that the build order runs on build time, not on the budget.
	constexpr int32 ExtraBuildingPoints = 500;
	// A truck first seen at least this far from the depot came from out of the base (the map edge behind it).
	constexpr float MinTruckStartDistance = 6000.f;
	constexpr float KillDamage = 10000000.f;
	// Real seconds after the depot is destroyed for its crane to start dying.
	constexpr double CraneDeathTimeout = 10.0;
	const FVector BaseLocation(12796, -15808, 0);

	bool TryLocateGround(const UWorld& World, const FVector& Position, FVector& Ground)
	{
		const FVector VerticalTrace(0, 0, 50000);
		FHitResult Hit;
		if (not World.LineTraceSingleByChannel(Hit, Position + VerticalTrace, Position - VerticalTrace,
		                                     COLLISION_TRACE_LANDSCAPE))
		{
			return false;
		}
		Ground = Hit.ImpactPoint;
		return true;
	}

	void UnpauseGame(ACPPController& Player)
	{
		if (UPlayerStartGameControl* Start = Player.FindComponentByClass<UPlayerStartGameControl>();
			IsValid(Start) && Start->GetIsWaitingForPlayerToStart())
		{
			Start->PlayerStartedGame();
		}
		if (Player.GetIsGameOnPause())
		{
			Player.PauseAndLockGame(false);
			Player.PauseGame(ERTSPauseGameOptions::ForceUnpause);
		}
	}
}
#endif

void USkirmishFuelDepotTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace SkirmishFuelDepotFixture;
	if (bM_Finished)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (M_FirstTickTime == 0.0)
	{
		M_FirstTickTime = Now;
	}
	if (Now - M_FirstTickTime < ReadinessDelay)
	{
		return;
	}
	if (M_ScenarioStartTime == 0.0)
	{
		if (not GetWorld()->GetMapName().EndsWith(TEXT("RTS_ToCopySmall")))
		{
			Finish(false, TEXT("requires_RTS_ToCopySmall"));
			return;
		}
		if (not IsValid(GetWorld()->GetFirstPlayerController()))
		{
			if (Now - M_FirstTickTime > StartTimeout)
			{
				Finish(false, TEXT("player_controller_unavailable"));
			}
			return;
		}
		if (not StartScenario())
		{
			Finish(false, TEXT("fixture_setup_failed"));
			return;
		}
		M_ScenarioStartTime = Now;
		M_PhaseStartTime = Now;
	}
	if (bM_WatchingDeliveries)
	{
		TickWatchDeliveries(Now);
		return;
	}
	TickWaitForDepot(Now);
#endif
}

#if RTS_WITH_MAP_TESTS
bool USkirmishFuelDepotTestSubsystem::StartScenario()
{
	using namespace SkirmishFuelDepotFixture;
	ACPPController* Player = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not IsValid(Player) || not TryLocateGround(*GetWorld(), BaseLocation, M_BaseAnchor))
	{
		return false;
	}
	UnpauseGame(*Player);
	// No combat: every player on one team (the map's own player-2 controller is still present).
	for (int32 Slot = RTSPlayers::HumanPlayer; Slot <= RTSPlayers::MaxPlayers; ++Slot)
	{
		FRTSPlayers::SetPlayerTeam(Slot, TestTeam);
	}
	const FTransform Transform(FRotator::ZeroRotator, M_BaseAnchor);
	ASkirmishEnemyController* Controller = GetWorld()->SpawnActorDeferred<ASkirmishEnemyController>(
		ASkirmishEnemyController::StaticClass(), Transform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Controller))
	{
		return false;
	}
	Controller->ConfigureSkirmishPlayer(SovietPlayer, false, ESkirmishPersonality::Balanced,
	                                    ESkirmishBuildFocus::Normal);
	Controller->FinishSpawning(Transform);
	M_Controller = Controller;
	UEnemyStrategicAIComponent* Economy = Controller->GetEnemyStrategicAIComponent();
	if (not IsValid(Economy))
	{
		return false;
	}
	Economy->AddBuildingPoints(ExtraBuildingPoints);
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), TimeDilation);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_FUELDEPOT fixture P%d base=%s"), SovietPlayer,
	       *M_BaseAnchor.ToCompactString());
	return true;
}

void USkirmishFuelDepotTestSubsystem::CountDepots(int32& OutStanding, int32& OutUnderConstruction,
                                                  ABuildingExpansion*& OutStandingDepot)
{
	using namespace SkirmishFuelDepotFixture;
	OutStanding = 0;
	OutUnderConstruction = 0;
	OutStandingDepot = nullptr;
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		if (Building->GetBuildingExpansionType() != EBuildingExpansionType::BTX_RusFuelDepot
			|| FRTSPlayers::GetOwningPlayerOfActor(*Building) != SovietPlayer || not Building->IsUnitAlive())
		{
			continue;
		}
		if (not Building->GetIsStanding())
		{
			++OutUnderConstruction;
			const UFuelDeliveryDepotComponent* const Component = Building->FindComponentByClass<UFuelDeliveryDepotComponent>();
			bM_CraneBeforeStanding = bM_CraneBeforeStanding || (IsValid(Component) && IsValid(Component->GetCrane()));
			continue;
		}
		++OutStanding;
		OutStandingDepot = *Building;
	}
}

void USkirmishFuelDepotTestSubsystem::TickWaitForDepot(const double Now)
{
	using namespace SkirmishFuelDepotFixture;
	int32 Standing = 0;
	int32 UnderConstruction = 0;
	ABuildingExpansion* Depot = nullptr;
	CountDepots(Standing, UnderConstruction, Depot);
	bM_SawUnderConstruction = bM_SawUnderConstruction || UnderConstruction > 0;
	if (not IsValid(Depot))
	{
		if (Now >= M_NextStatusTime)
		{
			M_NextStatusTime = Now + StatusInterval;
			int32 Buildings = 0;
			for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
			{
				Buildings += FRTSPlayers::GetOwningPlayerOfActor(*Building) == SovietPlayer ? 1 : 0;
			}
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_FUELDEPOT waiting_for_depot buildings=%d under_construction=%d"),
			       Buildings, UnderConstruction);
		}
		if (Now - M_PhaseStartTime > BuildTimeout)
		{
			Finish(false, TEXT("depot_never_built"));
		}
		return;
	}
	if (not IsValid(Depot->FindComponentByClass<UFuelDeliveryDepotComponent>()))
	{
		Finish(false, TEXT("depot_has_no_delivery_component"));
		return;
	}
	M_Depot = Depot;
	bM_WatchingDeliveries = true;
	M_PhaseStartTime = Now;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_FUELDEPOT depot standing %s at=%s yaw=%.0f t=%.0f saw_construction=%d"),
	       *Depot->GetName(), *Depot->GetActorLocation().ToCompactString(), Depot->GetActorRotation().Yaw,
	       Now - M_ScenarioStartTime, bM_SawUnderConstruction);
}

UFuelDeliveryDepotComponent* USkirmishFuelDepotTestSubsystem::GetDepotComponent() const
{
	ABuildingExpansion* const Depot = M_Depot.Get();
	return IsValid(Depot) && Depot->IsUnitAlive() ? Depot->FindComponentByClass<UFuelDeliveryDepotComponent>() : nullptr;
}

void USkirmishFuelDepotTestSubsystem::SampleTruck()
{
	const UFuelDeliveryDepotComponent* const Component = GetDepotComponent();
	AActor* const Truck = IsValid(Component) ? Component->GetTruck() : nullptr;
	if (M_FirstTruckDistance >= 0.f || not IsValid(Truck) || not IsValid(M_Depot.Get()))
	{
		return;
	}
	M_FirstTruck = Truck;
	M_FirstTruckDistance = FVector::Dist2D(Truck->GetActorLocation(), M_Depot->GetActorLocation());
	bM_FirstTruckExcluded = FStrategicAIHelpers::GetIsExcludedFromEnemyUnitPools(Truck);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_FUELDEPOT truck %s first_seen=%s from_depot=%.0f excluded=%d"),
	       *Truck->GetName(), *Truck->GetActorLocation().ToCompactString(), M_FirstTruckDistance, bM_FirstTruckExcluded);
}

void USkirmishFuelDepotTestSubsystem::TickWatchDeliveries(const double Now)
{
	using namespace SkirmishFuelDepotFixture;
	if (M_DepotKillTime > 0.0)
	{
		TickAfterDepotDestroyed(Now);
		return;
	}
	int32 Standing = 0;
	int32 UnderConstruction = 0;
	ABuildingExpansion* Depot = nullptr;
	CountDepots(Standing, UnderConstruction, Depot);
	M_MaxStandingDepots = FMath::Max(M_MaxStandingDepots, Standing + UnderConstruction);
	const UFuelDeliveryDepotComponent* const Component = GetDepotComponent();
	if (not IsValid(Component))
	{
		Finish(false, TEXT("depot_lost"));
		return;
	}
	SampleTruck();
	const int32 Deliveries = Component->GetCompletedDeliveries();
	// No combat in this fixture: a first truck gone after a delivery was removed at its home.
	bM_FirstTruckWentHome = bM_FirstTruckWentHome || (Deliveries > 0 && M_FirstTruckDistance >= 0.f
		&& not M_FirstTruck.IsValid());
	if (Now >= M_NextStatusTime)
	{
		M_NextStatusTime = Now + StatusInterval;
		const AActor* const Truck = Component->GetTruck();
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_FUELDEPOT status t=%.0f state=%s truck=%s at=%s deliveries=%d "
			       "points=%d crane=%d depots=%d"), Now - M_ScenarioStartTime,
		       *UEnum::GetValueAsString(Component->GetDeliveryState()), *GetNameSafe(Truck),
		       IsValid(Truck) ? *Truck->GetActorLocation().ToCompactString() : TEXT("-"), Deliveries,
		       Component->GetTotalTrainingPointsGranted(), IsValid(Component->GetCrane()), M_MaxStandingDepots);
	}
	if (M_MaxStandingDepots > 1)
	{
		Finish(false, TEXT("more_than_one_depot"));
		return;
	}
	const bool bDone = Deliveries > 0 && Component->GetTotalTrainingPointsGranted() > 0 && bM_FirstTruckWentHome;
	if (bDone)
	{
		const bool bFar = M_FirstTruckDistance >= MinTruckStartDistance;
		const TCHAR* Reason = bM_CraneBeforeStanding
			                      ? TEXT("crane_before_depot_stood")
			                      : (not bFar
				                         ? TEXT("truck_started_inside_base")
				                         : (not bM_FirstTruckExcluded ? TEXT("truck_in_ai_pools") : TEXT("none")));
		if (not bM_CraneBeforeStanding && bFar && bM_FirstTruckExcluded)
		{
			DestroyDepot(Now);
			return;
		}
		Finish(false, Reason);
		return;
	}
	if (Now - M_PhaseStartTime > DeliveryTimeout)
	{
		Finish(false, Deliveries > 0 ? TEXT("truck_never_went_home") : TEXT("no_delivery"));
	}
}

void USkirmishFuelDepotTestSubsystem::DestroyDepot(const double Now)
{
	using namespace SkirmishFuelDepotFixture;
	const UFuelDeliveryDepotComponent* const Component = GetDepotComponent();
	ABuildingExpansion* const Depot = M_Depot.Get();
	if (not IsValid(Component) || not IsValid(Depot))
	{
		Finish(false, TEXT("depot_lost_before_kill"));
		return;
	}
	M_Crane = Component->GetCrane();
	M_DepotKillTime = Now;
	FRTSBlastDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBlastDamageEvent(ERTSDamageType::Kinetic,
	                                                                          Depot->GetActorLocation());
	AActor& DepotActor = *Depot;
	DepotActor.TakeDamage(KillDamage, DamageEvent, nullptr, GetWorld()->GetFirstPlayerController());
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_FUELDEPOT destroyed depot alive=%d crane=%s"), Depot->IsUnitAlive(),
	       *GetNameSafe(M_Crane.Get()));
}

void USkirmishFuelDepotTestSubsystem::TickAfterDepotDestroyed(const double Now)
{
	using namespace SkirmishFuelDepotFixture;
	// IsUnitAlive is not const.
	AMissionFuelCrane* const Crane = Cast<AMissionFuelCrane>(M_Crane.Get());
	if (not IsValid(Crane) || not Crane->IsUnitAlive())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_FUELDEPOT crane down %.1fs after the depot"), Now - M_DepotKillTime);
		Finish(true, TEXT("none"));
		return;
	}
	if (Now - M_DepotKillTime > CraneDeathTimeout)
	{
		Finish(false, TEXT("crane_survived_depot"));
	}
}

void USkirmishFuelDepotTestSubsystem::Finish(const bool bPassed, const TCHAR* Reason)
{
	bM_Finished = true;
	const UFuelDeliveryDepotComponent* const Component = GetDepotComponent();
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_FUELDEPOT summary deliveries=%d points=%d truck_start_distance=%.0f "
		       "excluded=%d went_home=%d crane_before_standing=%d saw_construction=%d depots=%d"),
	       IsValid(Component) ? Component->GetCompletedDeliveries() : -1,
	       IsValid(Component) ? Component->GetTotalTrainingPointsGranted() : -1, M_FirstTruckDistance,
	       bM_FirstTruckExcluded, bM_FirstTruckWentHome, bM_CraneBeforeStanding, bM_SawUnderConstruction,
	       M_MaxStandingDepots);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_FUELDEPOT RESULT %s reason=%s"), bPassed ? TEXT("PASS") : TEXT("FAIL"),
	       Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif
