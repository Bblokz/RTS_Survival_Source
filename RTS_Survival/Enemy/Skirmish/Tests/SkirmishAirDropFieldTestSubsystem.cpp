// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishAirDropFieldTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/Skirmish/AirDropField/AirDropFieldComponent.h"
#include "RTS_Survival/Enemy/Skirmish/HarvesterEscort/SkirmishHarvesterEscortComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#endif

bool USkirmishAirDropFieldTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishAirDropField"));
#else
	return false;
#endif
}

TStatId USkirmishAirDropFieldTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishAirDropFieldTestSubsystem, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS
namespace SkirmishAirDropFieldFixture
{
	constexpr int32 SovietPlayer = 3;
	constexpr int32 TestTeam = 1;
	constexpr double ReadinessDelay = 5.0;
	constexpr double StartTimeout = 30.0;
	// Real seconds; the game runs TimeDilation times faster.
	constexpr double BuildTimeout = 420.0;
	constexpr double DropsTimeout = 300.0;
	constexpr double StatusInterval = 15.0;
	constexpr float TimeDilation = 4.f;
	// Enough points that the build order runs on build time, not on the budget.
	constexpr int32 ExtraBuildingPoints = 500;
	// Game seconds between drops in the test (instead of minutes).
	constexpr float TestDropInterval = 30.f;
	constexpr int32 RequiredFinishedDrops = 2;
	// Landed units are counted this far from the pad centre.
	constexpr float NearPadRadius = 4500.f;
	// A drop's aircraft flies over the pad (paratroopers jump past it, cargo planes lower onto it).
	constexpr float AircraftOverPadRadius = 3000.f;
	// A unit idle on the pad longer than this (game seconds) was not cleared.
	constexpr double StuckOnPadSeconds = 14.0;
	// After the field is destroyed: game seconds without a new drop, and for its last air drop to clean up.
	constexpr double SilentGameSeconds = 75.0;
	constexpr float KillDamage = 10000000.f;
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

void USkirmishAirDropFieldTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace SkirmishAirDropFieldFixture;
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
	switch (M_Phase)
	{
	case EPhase::WaitForField:
		TickWaitForField(Now);
		break;
	case EPhase::WatchDrops:
		TickWatchDrops(Now);
		break;
	case EPhase::AfterDestroyed:
		TickAfterDestroyed(Now);
		break;
	}
#endif
}

#if RTS_WITH_MAP_TESTS
bool USkirmishAirDropFieldTestSubsystem::StartScenario()
{
	using namespace SkirmishAirDropFieldFixture;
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
	// The harvester escort's PE-8 transport flies from the base out over the pad; this suite counts the field's
	// aircraft only (escorts have their own suite). Twice an escort drop inside a drop window read as a second plane.
	if (USkirmishHarvesterEscortComponent* Escorts = Controller->FindComponentByClass<USkirmishHarvesterEscortComponent>())
	{
		Escorts->SetTestDropsDisabled(true);
	}
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), TimeDilation);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_AIRDROPFIELD fixture P%d base=%s"), SovietPlayer,
	       *M_BaseAnchor.ToCompactString());
	return true;
}

void USkirmishAirDropFieldTestSubsystem::TickWaitForField(const double Now)
{
	using namespace SkirmishAirDropFieldFixture;
	ABuildingExpansion* const Field = FindStandingField();
	if (not IsValid(Field))
	{
		if (Now >= M_NextStatusTime)
		{
			M_NextStatusTime = Now + StatusInterval;
			int32 Buildings = 0;
			for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
			{
				Buildings += FRTSPlayers::GetOwningPlayerOfActor(*Building) == SovietPlayer ? 1 : 0;
			}
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_AIRDROPFIELD waiting_for_field buildings=%d"), Buildings);
		}
		if (Now - M_PhaseStartTime > BuildTimeout)
		{
			Finish(false, TEXT("field_never_built"));
		}
		return;
	}
	UAirDropFieldComponent* const Component = Field->FindComponentByClass<UAirDropFieldComponent>();
	if (not IsValid(Component))
	{
		Finish(false, TEXT("field_has_no_air_drop_component"));
		return;
	}
	M_Field = Field;
	Component->SetTestDropInterval(TestDropInterval);
	Component->SetTestAlternateKinds(true);
	M_PadCentre = Component->GetLandingPoint();
	M_PadRotation = Field->GetActorRotation();
	M_PadHalfExtent = Component->GetPadHalfExtent();
	M_Phase = EPhase::WatchDrops;
	M_PhaseStartTime = Now;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_AIRDROPFIELD field_built %s at=%s yaw=%.0f pad=%s"), *Field->GetName(),
	       *Field->GetActorLocation().ToCompactString(), M_PadRotation.Yaw, *M_PadCentre.ToCompactString());
}

void USkirmishAirDropFieldTestSubsystem::TickWatchDrops(const double Now)
{
	using namespace SkirmishAirDropFieldFixture;
	const UAirDropFieldComponent* const Component = GetFieldComponent();
	if (not IsValid(Component))
	{
		Finish(false, TEXT("field_lost_before_drops"));
		return;
	}
	SampleAircraft();
	SampleLandedUnits();
	const int32 Stuck = CountUnitsStuckOnPad(GetWorld()->GetTimeSeconds());
	M_MaxStuckOnPad = FMath::Max(M_MaxStuckOnPad, Stuck);
	M_UnitsMovedOffPad = Component->GetUnitsMovedOffPad();
	if (Now >= M_NextStatusTime)
	{
		M_NextStatusTime = Now + StatusInterval;
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_AIRDROPFIELD drops started=%d finished=%d para=%d vehicle=%d "
			       "maxAircraft=%d squadsNearPad=%d tanksNearPad=%d movedOff=%d stuck=%d"),
		       Component->GetDropsStarted(), Component->GetDropsFinished(), Component->GetParatrooperDrops(),
		       Component->GetVehicleDrops(), M_MaxAircraftAtOnce, M_MaxSquadsNearPad, M_MaxTanksNearPad,
		       M_UnitsMovedOffPad, Stuck);
	}
	if (M_MaxAircraftAtOnce > 1)
	{
		Finish(false, TEXT("more_than_one_aircraft_per_drop"));
		return;
	}
	const bool bDropsDone = Component->GetDropsFinished() >= RequiredFinishedDrops
		&& Component->GetParatrooperDrops() >= 1 && Component->GetVehicleDrops() >= 1
		&& not Component->GetIsDropInFlight();
	const bool bUnitsLanded = M_MaxSquadsNearPad >= 1 && M_MaxTanksNearPad >= 1;
	if (bDropsDone && bUnitsLanded && M_UnitsMovedOffPad >= 1)
	{
		if (M_DropsWithOneAircraft < Component->GetDropsFinished())
		{
			Finish(false, TEXT("drop_without_its_aircraft_over_the_pad"));
			return;
		}
		M_DropsWhenDestroyed = Component->GetDropsStarted();
		DestroyField();
		M_Phase = EPhase::AfterDestroyed;
		M_PhaseStartTime = Now;
		return;
	}
	if (Now - M_PhaseStartTime > DropsTimeout)
	{
		Finish(false, TEXT("drops_timeout"));
	}
}

void USkirmishAirDropFieldTestSubsystem::TickAfterDestroyed(const double Now)
{
	using namespace SkirmishAirDropFieldFixture;
	SampleAircraft();
	if (M_Field.IsValid() && M_Field->IsUnitAlive())
	{
		Finish(false, TEXT("field_survived_kill_damage"));
		return;
	}
	// The field's component goes with the field: a new drop would show as a new air drop actor of the field.
	const double GameSecondsSince = (Now - M_PhaseStartTime) * TimeDilation;
	if (GameSecondsSince < SilentGameSeconds)
	{
		return;
	}
	const int32 LiveAirDrops = CountLiveFieldAirDrops();
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_AIRDROPFIELD after_destroyed liveFieldAirDrops=%d dropsAtKill=%d"),
	       LiveAirDrops, M_DropsWhenDestroyed);
	if (LiveAirDrops > 0)
	{
		Finish(false, TEXT("air_drop_still_running_after_field_destroyed"));
		return;
	}
	if (M_MaxStuckOnPad > 0)
	{
		Finish(false, TEXT("units_left_on_pad"));
		return;
	}
	Finish(true, TEXT("field_drops_and_stops"));
}

ABuildingExpansion* USkirmishAirDropFieldTestSubsystem::FindStandingField() const
{
	using namespace SkirmishAirDropFieldFixture;
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		if (Building->GetBuildingExpansionType() == EBuildingExpansionType::BTX_RusAirDropField
			&& FRTSPlayers::GetOwningPlayerOfActor(*Building) == SovietPlayer && Building->IsUnitAlive()
			&& Building->GetIsStanding())
		{
			return *Building;
		}
	}
	return nullptr;
}

UAirDropFieldComponent* USkirmishAirDropFieldTestSubsystem::GetFieldComponent() const
{
	ABuildingExpansion* const Field = M_Field.Get();
	return IsValid(Field) && Field->IsUnitAlive() ? Field->FindComponentByClass<UAirDropFieldComponent>() : nullptr;
}

void USkirmishAirDropFieldTestSubsystem::SampleAircraft()
{
	using namespace SkirmishAirDropFieldFixture;
	const UAirDropFieldComponent* const Component = GetFieldComponent();
	if (not IsValid(Component))
	{
		return;
	}
	if (bM_DropWindowOpen)
	{
		for (TActorIterator<AAircraftMaster> Plane(GetWorld()); Plane; ++Plane)
		{
			if (Plane->IsUnitAlive() && not M_AircraftBeforeDrop.Contains(*Plane)
				&& FVector::Dist2D(Plane->GetActorLocation(), M_PadCentre) <= AircraftOverPadRadius)
			{
				bool bAlreadySeen = false;
				M_DropWindowAircraft.Add(*Plane, &bAlreadySeen);
				if (not bAlreadySeen)
				{
					UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_AIRDROPFIELD drop %d aircraft_over_pad %s"),
					       M_WatchedDropNumber, *Plane->GetName());
				}
			}
		}
		M_MaxAircraftAtOnce = FMath::Max(M_MaxAircraftAtOnce, M_DropWindowAircraft.Num());
		if (Component->GetDropsFinished() >= M_WatchedDropNumber)
		{
			bM_DropWindowOpen = false;
			M_DropsWithOneAircraft += M_DropWindowAircraft.Num() == 1 ? 1 : 0;
			// Still flying out over the pad when the next drop may start this same frame.
			M_AircraftBeforeDrop.Append(M_DropWindowAircraft);
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_AIRDROPFIELD drop %d window_closed aircraftOverPad=%d"),
			       M_WatchedDropNumber, M_DropWindowAircraft.Num());
		}
	}
	if (not bM_DropWindowOpen && Component->GetDropsStarted() > M_WatchedDropNumber)
	{
		// The snapshot is from an earlier frame, so the field's aircraft is never in it, even when it spawns in the
		// frame the drop starts.
		M_WatchedDropNumber = Component->GetDropsStarted();
		M_DropWindowAircraft.Reset();
		bM_DropWindowOpen = true;
		return;
	}
	if (not bM_DropWindowOpen)
	{
		// Aircraft alive while no field drop is in flight belong to something else (other drops spawn on the same
		// enemy edge, often right by the pad).
		M_AircraftBeforeDrop.Reset();
		for (TActorIterator<AAircraftMaster> Plane(GetWorld()); Plane; ++Plane)
		{
			M_AircraftBeforeDrop.Add(*Plane);
		}
	}
}

void USkirmishAirDropFieldTestSubsystem::SampleLandedUnits()
{
	using namespace SkirmishAirDropFieldFixture;
	int32 Squads = 0;
	int32 Tanks = 0;
	const float RadiusSquared = FMath::Square(NearPadRadius);
	for (TActorIterator<ASquadController> Squad(GetWorld()); Squad; ++Squad)
	{
		if (FRTSPlayers::GetOwningPlayerOfActor(*Squad) == SovietPlayer && Squad->GetSquadUnitsCount() > 0
			&& FVector::DistSquared2D(Squad->GetSquadLocation(), M_PadCentre) <= RadiusSquared)
		{
			++Squads;
		}
	}
	for (TActorIterator<ATankMaster> Tank(GetWorld()); Tank; ++Tank)
	{
		if (FRTSPlayers::GetOwningPlayerOfActor(*Tank) == SovietPlayer && Tank->IsUnitAlive()
			&& FVector::DistSquared2D(Tank->GetActorLocation(), M_PadCentre) <= RadiusSquared)
		{
			++Tanks;
		}
	}
	M_MaxSquadsNearPad = FMath::Max(M_MaxSquadsNearPad, Squads);
	M_MaxTanksNearPad = FMath::Max(M_MaxTanksNearPad, Tanks);
}

int32 USkirmishAirDropFieldTestSubsystem::CountUnitsStuckOnPad(const double Now)
{
	using namespace SkirmishAirDropFieldFixture;
	const FTransform Pad(M_PadRotation, M_PadCentre);
	TMap<TWeakObjectPtr<AActor>, double> StillOnPad;
	int32 Stuck = 0;
	const auto Consider = [&](AActor& Unit, const FVector& Location, ICommands& Commands)
	{
		const FVector Local = Pad.InverseTransformPosition(Location);
		if (FRTSPlayers::GetOwningPlayerOfActor(&Unit) != SovietPlayer || FMath::Abs(Local.X) > M_PadHalfExtent
			|| FMath::Abs(Local.Y) > M_PadHalfExtent || not Commands.GetIsUnitIdle())
		{
			return;
		}
		const double* const Since = M_IdleOnPadSince.Find(&Unit);
		const double FirstSeen = Since ? *Since : Now;
		StillOnPad.Add(&Unit, FirstSeen);
		if (Now - FirstSeen > StuckOnPadSeconds)
		{
			++Stuck;
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_AIRDROPFIELD stuck_on_pad %s at=%s idle_for=%.0fs"),
			       *Unit.GetName(), *Location.ToCompactString(), Now - FirstSeen);
		}
	};
	for (TActorIterator<ATankMaster> Tank(GetWorld()); Tank; ++Tank)
	{
		if (Tank->IsUnitAlive())
		{
			Consider(**Tank, Tank->GetActorLocation(), **Tank);
		}
	}
	for (TActorIterator<ASquadController> Squad(GetWorld()); Squad; ++Squad)
	{
		if (Squad->GetSquadUnitsCount() > 0)
		{
			Consider(**Squad, Squad->GetSquadLocation(), **Squad);
		}
	}
	M_IdleOnPadSince = MoveTemp(StillOnPad);
	return Stuck;
}

void USkirmishAirDropFieldTestSubsystem::DestroyField()
{
	using namespace SkirmishAirDropFieldFixture;
	ABuildingExpansion* const Field = M_Field.Get();
	if (not IsValid(Field))
	{
		return;
	}
	AActor* const DamageCauser = GetWorld()->GetFirstPlayerController();
	FRTSBlastDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBlastDamageEvent(
		ERTSDamageType::Kinetic, Field->GetActorLocation());
	AActor& FieldActor = *Field;
	FieldActor.TakeDamage(KillDamage, DamageEvent, nullptr, DamageCauser);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_AIRDROPFIELD destroyed %s alive=%d dropsStarted=%d"),
	       *Field->GetName(), Field->IsUnitAlive(), M_DropsWhenDestroyed);
}

int32 USkirmishAirDropFieldTestSubsystem::CountLiveFieldAirDrops() const
{
	int32 Count = 0;
	for (TActorIterator<AEnemyAirDrop> AirDrop(GetWorld()); AirDrop; ++AirDrop)
	{
		if (AirDrop->GetAirDropId().ToString().StartsWith(TEXT("AirDropField_")) && not AirDrop->IsActorBeingDestroyed())
		{
			++Count;
		}
	}
	return Count;
}

void USkirmishAirDropFieldTestSubsystem::Finish(const bool bPassed, const TCHAR* Reason)
{
	bM_Finished = true;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_AIRDROPFIELD summary maxAircraft=%d squadsNearPad=%d tanksNearPad=%d "
		       "movedOff=%d maxStuck=%d dropsAtKill=%d"), M_MaxAircraftAtOnce, M_MaxSquadsNearPad, M_MaxTanksNearPad,
	       M_UnitsMovedOffPad, M_MaxStuckOnPad, M_DropsWhenDestroyed);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_AIRDROPFIELD RESULT %s reason=%s"), bPassed ? TEXT("PASS") : TEXT("FAIL"),
	       Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif
