// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishPerceptionTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/Skirmish/Perception/SkirmishPerceptionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftBombing/GA_AircraftBombing.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftStrafing/GA_AircraftStrafing.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Barrage/GA_Barrage.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GA_ReconFlight.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#endif

bool USkirmishPerceptionTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishPerception"));
#else
	return false;
#endif
}

TStatId USkirmishPerceptionTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishPerceptionTestSubsystem, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS
namespace SkirmishPerceptionFixture
{
	using EBxp = EBuildingExpansionType;
	constexpr int32 SovietPlayer = 3;
	constexpr int32 HumanTeam = 1;
	constexpr int32 AITeam = 2;
	constexpr double ReadinessDelay = 5.0;
	constexpr double StartTimeout = 30.0;
	// Real seconds; the game runs TimeDilation times faster.
	constexpr double BaselineTimeout = 300.0;
	constexpr double AirStrikesTimeout = 240.0;
	constexpr double DecayTimeout = 240.0;
	constexpr double StatusInterval = 15.0;
	constexpr float TimeDilation = 4.f;
	// Enough points that the build order runs on build time, not on the budget.
	constexpr int32 ExtraBuildingPoints = 500;
	// Game seconds. The baseline runs this long at least, and longer while no transport of the AI has flown over.
	constexpr double BaselineMinimumGameSeconds = 60.0;
	constexpr double BaselineOwnAircraftWaitGameSeconds = 200.0;
	constexpr double StrikeIntervalGameSeconds = 20.0;
	// Seven strikes 20 s apart score 5.6 with the default half-life of 180 s: past the second threshold (4.5).
	constexpr int32 StrikesToAim = 7;
	constexpr int32 RequiredWantedPositions = 2;
	// What the simulated armour sighting must reach: 9 armour points pass the second anti-tank threshold (8).
	constexpr float SimulatedArmourPoints = 9.f;
	// After the need is gone and the positions are destroyed: game seconds in which none may be rebuilt.
	constexpr double QuietGameSeconds = 60.0;
	constexpr float OwnAircraftRadius = 6000.f;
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

void USkirmishPerceptionTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace SkirmishPerceptionFixture;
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
	if (not IsValid(GetPerception()) || not IsValid(GetConstruction()))
	{
		Finish(false, TEXT("controller_has_no_perception_or_construction_component"));
		return;
	}
	SampleWorld();
	switch (M_Phase)
	{
	case EPhase::Baseline:
		TickBaseline(Now);
		break;
	case EPhase::AirStrikes:
		TickAirStrikes(Now);
		break;
	case EPhase::Decay:
		TickDecay(Now);
		break;
	case EPhase::AfterDecay:
		TickAfterDecay(Now);
		break;
	}
#endif
}

#if RTS_WITH_MAP_TESTS
bool USkirmishPerceptionTestSubsystem::StartScenario()
{
	using namespace SkirmishPerceptionFixture;
	ACPPController* Player = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not IsValid(Player) || not TryLocateGround(*GetWorld(), BaseLocation, M_BaseAnchor))
	{
		return false;
	}
	UnpauseGame(*Player);
	// The human is the hostile player whose air strikes are perceived; the AI slots share a team.
	for (int32 Slot = RTSPlayers::HumanPlayer; Slot <= RTSPlayers::MaxPlayers; ++Slot)
	{
		FRTSPlayers::SetPlayerTeam(Slot, Slot == RTSPlayers::HumanPlayer ? HumanTeam : AITeam);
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
	M_AirStrikeAbilities.Add(NewObject<UGA_AircraftBombing>(this));
	M_AirStrikeAbilities.Add(NewObject<UGA_AircraftStrafing>(this));
	M_BarrageAbility = NewObject<UGA_Barrage>(this);
	M_ReconAbility = NewObject<UGA_ReconFlight>(this);
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), TimeDilation);
	M_ScenarioStartGameTime = GetGameSeconds();
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_PERCEPTION_TEST fixture P%d base=%s hostile_to_human=%d"), SovietPlayer,
	       *M_BaseAnchor.ToCompactString(), FRTSPlayers::AreHostile(SovietPlayer, RTSPlayers::HumanPlayer) ? 1 : 0);
	return true;
}

USkirmishPerceptionComponent* USkirmishPerceptionTestSubsystem::GetPerception() const
{
	const ASkirmishEnemyController* const Controller = M_Controller.Get();
	return IsValid(Controller) ? Controller->FindComponentByClass<USkirmishPerceptionComponent>() : nullptr;
}

USkirmishConstructionComponent* USkirmishPerceptionTestSubsystem::GetConstruction() const
{
	const ASkirmishEnemyController* const Controller = M_Controller.Get();
	return IsValid(Controller) ? Controller->FindComponentByClass<USkirmishConstructionComponent>() : nullptr;
}

double USkirmishPerceptionTestSubsystem::GetGameSeconds() const
{
	return GetWorld()->GetTimeSeconds();
}

ABuildingExpansion* USkirmishPerceptionTestSubsystem::FindStandingBuilding(const EBuildingExpansionType Type) const
{
	using namespace SkirmishPerceptionFixture;
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		if (Building->GetBuildingExpansionType() == Type && FRTSPlayers::GetOwningPlayerOfActor(*Building) == SovietPlayer
			&& Building->IsUnitAlive() && Building->GetIsStanding())
		{
			return *Building;
		}
	}
	return nullptr;
}

int32 USkirmishPerceptionTestSubsystem::CountBuildings(const EBuildingExpansionType Type, const bool bStandingOnly) const
{
	using namespace SkirmishPerceptionFixture;
	int32 Count = 0;
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		const bool bCounts = Building->GetBuildingExpansionType() == Type
			&& FRTSPlayers::GetOwningPlayerOfActor(*Building) == SovietPlayer && Building->IsUnitAlive()
			&& (not bStandingOnly || Building->GetIsStanding());
		Count += bCounts ? 1 : 0;
	}
	return Count;
}

void USkirmishPerceptionTestSubsystem::SampleWorld()
{
	using namespace SkirmishPerceptionFixture;
	const USkirmishPerceptionComponent* const Perception = GetPerception();
	M_PeakWantedPositions = FMath::Max(M_PeakWantedPositions, Perception->GetWantedAntiAirPositions());
	M_PeakScore = FMath::Max(M_PeakScore, Perception->GetNeedScore(ESkirmishPerceivedNeed::AntiAir));
	M_PeakPositions = FMath::Max(M_PeakPositions, CountBuildings(EBxp::BTX_RusBoforsPosition, false));
	M_PeakStandingPositions = FMath::Max(M_PeakStandingPositions, CountBuildings(EBxp::BTX_RusBoforsPosition, true));
	if (bM_SawOwnAircraftOverBase)
	{
		return;
	}
	// The AI's own transports (drops, harvester escorts) fly over its base: they must never read as air attacks.
	for (TActorIterator<AAircraftMaster> Aircraft(GetWorld()); Aircraft; ++Aircraft)
	{
		if (Aircraft->IsUnitAlive() && FVector::Dist2D(Aircraft->GetActorLocation(), M_BaseAnchor) <= OwnAircraftRadius)
		{
			bM_SawOwnAircraftOverBase = true;
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_PERCEPTION_TEST own_aircraft_over_base %s owner=%d airborne=%d"),
			       *Aircraft->GetName(), FRTSPlayers::GetOwningPlayerOfActor(*Aircraft), Aircraft->GetIsAircraftAirborne() ? 1 : 0);
			return;
		}
	}
}

void USkirmishPerceptionTestSubsystem::LogStatus(const double Now, const TCHAR* Phase)
{
	using namespace SkirmishPerceptionFixture;
	if (Now < M_NextStatusTime)
	{
		return;
	}
	M_NextStatusTime = Now + StatusInterval;
	const USkirmishPerceptionComponent* const Perception = GetPerception();
	const USkirmishConstructionComponent* const Construction = GetConstruction();
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_PERCEPTION_TEST %s game_s=%.0f strikes=%d score=%.2f wanted=%d positions=%d standing=%d started=%d "
		       "buildings=%d sightings=%d own_aircraft_seen=%d"),
	       Phase, GetGameSeconds() - M_ScenarioStartGameTime, M_StrikesAimed,
	       Perception->GetNeedScore(ESkirmishPerceivedNeed::AntiAir), Perception->GetWantedAntiAirPositions(),
	       CountBuildings(EBxp::BTX_RusBoforsPosition, false), CountBuildings(EBxp::BTX_RusBoforsPosition, true),
	       Construction->GetAntiAirPositionsStarted(), Construction->GetConstructedBuildingCount(),
	       Perception->GetAircraftSightingsCounted(), bM_SawOwnAircraftOverBase ? 1 : 0);
}

void USkirmishPerceptionTestSubsystem::TickBaseline(const double Now)
{
	using namespace SkirmishPerceptionFixture;
	LogStatus(Now, TEXT("baseline"));
	const double GameSeconds = GetGameSeconds() - M_ScenarioStartGameTime;
	const bool bBaseStands = IsValid(FindStandingBuilding(EBxp::BTX_RusBarracks));
	const bool bWaitedForAircraft = bM_SawOwnAircraftOverBase || GameSeconds >= BaselineOwnAircraftWaitGameSeconds;
	if (not bBaseStands || GameSeconds < BaselineMinimumGameSeconds || not bWaitedForAircraft)
	{
		if (Now - M_PhaseStartTime > BaselineTimeout)
		{
			Finish(false, bBaseStands ? TEXT("baseline_timeout") : TEXT("barracks_never_built"));
		}
		return;
	}
	if (not CheckBaseline())
	{
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_PERCEPTION_TEST baseline_ok game_s=%.0f buildings=%d own_aircraft_seen=%d"),
	       GameSeconds, GetConstruction()->GetConstructedBuildingCount(), bM_SawOwnAircraftOverBase ? 1 : 0);
	M_Phase = EPhase::AirStrikes;
	M_PhaseStartTime = Now;
	M_NextStrikeGameTime = GetGameSeconds();
}

bool USkirmishPerceptionTestSubsystem::CheckBaseline()
{
	using namespace SkirmishPerceptionFixture;
	const USkirmishPerceptionComponent* const Perception = GetPerception();
	if (not Perception->GetIsListeningToHumanAbilities())
	{
		Finish(false, TEXT("not_listening_to_human_abilities"));
		return false;
	}
	if (Perception->GetNeedScore(ESkirmishPerceivedNeed::AntiAir) > 0.f || Perception->GetAircraftSightingsCounted() > 0)
	{
		Finish(false, TEXT("air_attack_perceived_without_any_attack"));
		return false;
	}
	if (CountBuildings(EBxp::BTX_RusBoforsPosition, false) > 0 || GetConstruction()->GetAntiAirPositionsStarted() > 0)
	{
		Finish(false, TEXT("anti_air_position_built_without_any_attack"));
		return false;
	}
	return true;
}

void USkirmishPerceptionTestSubsystem::AimAbilityAtBase(UGlobalAbility* Ability)
{
	const ACPPController* const Player = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	UGlobalAbilitiesManager* const Manager = IsValid(Player) ? Player->GetGlobalAbilitiesManager() : nullptr;
	const ABuildingExpansion* const Barracks = FindStandingBuilding(EBuildingExpansionType::BTX_RusBarracks);
	if (not IsValid(Manager) || not IsValid(Ability))
	{
		return;
	}
	// The same broadcast a click of the human sends: a point target on the AI's barracks (the base anchor without it).
	const FVector Target = IsValid(Barracks) ? Barracks->GetActorLocation() : M_BaseAnchor;
	Manager->OnPlayerAbilityAimed.Broadcast(Ability, Target, Target);
}

void USkirmishPerceptionTestSubsystem::TickAirStrikes(const double Now)
{
	using namespace SkirmishPerceptionFixture;
	LogStatus(Now, TEXT("air_strikes"));
	USkirmishPerceptionComponent* const Perception = GetPerception();
	const double GameNow = GetGameSeconds();
	if (M_StrikesAimed < StrikesToAim && GameNow >= M_NextStrikeGameTime)
	{
		AimAbilityAtBase(M_AirStrikeAbilities[M_StrikesAimed % M_AirStrikeAbilities.Num()]);
		++M_StrikesAimed;
		M_NextStrikeGameTime = GameNow + StrikeIntervalGameSeconds;
		if (Perception->GetAirStrikeAbilitiesCounted() != M_StrikesAimed)
		{
			Finish(false, TEXT("air_strike_ability_not_perceived"));
			return;
		}
	}
	if (not bM_OtherAbilitiesAimed && M_StrikesAimed >= 1)
	{
		bM_OtherAbilitiesAimed = true;
		AimAbilityAtBase(M_BarrageAbility);
		AimAbilityAtBase(M_ReconAbility);
		Perception->MapTest_ObserveStrength(RTSPlayers::HumanPlayer, ESkirmishPerceivedThreat::Armour, SimulatedArmourPoints);
	}
	const bool bPositionStands = IsValid(FindStandingBuilding(EBxp::BTX_RusBoforsPosition));
	const bool bNeedSeen = M_PeakWantedPositions >= RequiredWantedPositions;
	if (M_StrikesAimed >= StrikesToAim && bPositionStands && bNeedSeen && Perception->GetTrainingTopUps(ESkirmishPerceivedNeed::AntiTank) >= 1)
	{
		if (not CheckOtherReactions())
		{
			return;
		}
		M_StartedAtDecay = GetConstruction()->GetAntiAirPositionsStarted();
		UE_LOG(LogTemp, Display,
		       TEXT("RTS_SKIRMISH_PERCEPTION_TEST air_strikes_ok strikes=%d peak_score=%.2f peak_wanted=%d standing=%d started=%d"),
		       M_StrikesAimed, M_PeakScore, M_PeakWantedPositions, M_PeakStandingPositions, M_StartedAtDecay);
		M_Phase = EPhase::Decay;
		M_PhaseStartTime = Now;
		return;
	}
	if (Now - M_PhaseStartTime <= AirStrikesTimeout)
	{
		return;
	}
	if (not bNeedSeen)
	{
		Finish(false, TEXT("anti_air_need_did_not_rise"));
		return;
	}
	Finish(false, bPositionStands ? TEXT("anti_tank_training_not_topped_up") : TEXT("anti_air_position_never_stood"));
}

bool USkirmishPerceptionTestSubsystem::CheckOtherReactions()
{
	const USkirmishPerceptionComponent* const Perception = GetPerception();
	if (Perception->GetBarrageAbilitiesCounted() != 1 || Perception->GetNeedScore(ESkirmishPerceivedNeed::CounterArtillery) <= 0.f)
	{
		Finish(false, TEXT("barrage_not_perceived_as_artillery"));
		return false;
	}
	// The barrage and the recon flight were aimed at the same spot: neither may count as an air strike.
	if (Perception->GetAirStrikeAbilitiesCounted() != M_StrikesAimed)
	{
		Finish(false, TEXT("barrage_or_recon_counted_as_air_strike"));
		return false;
	}
	return true;
}

void USkirmishPerceptionTestSubsystem::TickDecay(const double Now)
{
	using namespace SkirmishPerceptionFixture;
	LogStatus(Now, TEXT("decay"));
	const USkirmishPerceptionComponent* const Perception = GetPerception();
	if (Perception->GetWantedAntiAirPositions() > 0)
	{
		if (Now - M_PhaseStartTime > DecayTimeout)
		{
			Finish(false, TEXT("anti_air_need_did_not_decay"));
		}
		return;
	}
	if (M_PeakPositions > M_PeakWantedPositions)
	{
		Finish(false, TEXT("more_anti_air_positions_than_wanted"));
		return;
	}
	M_StartedAtDecay = GetConstruction()->GetAntiAirPositionsStarted();
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_PERCEPTION_TEST need_decayed score=%.2f after_game_s=%.0f positions=%d started=%d"),
	       Perception->GetNeedScore(ESkirmishPerceivedNeed::AntiAir), (Now - M_PhaseStartTime) * TimeDilation,
	       CountBuildings(EBxp::BTX_RusBoforsPosition, false), M_StartedAtDecay);
	DestroyAntiAirPositions();
	M_DecayedGameTime = GetGameSeconds();
	M_Phase = EPhase::AfterDecay;
	M_PhaseStartTime = Now;
}

void USkirmishPerceptionTestSubsystem::TickAfterDecay(const double Now)
{
	using namespace SkirmishPerceptionFixture;
	LogStatus(Now, TEXT("after_decay"));
	if (GetGameSeconds() - M_DecayedGameTime < QuietGameSeconds)
	{
		return;
	}
	const int32 Positions = CountBuildings(EBxp::BTX_RusBoforsPosition, false);
	const int32 Started = GetConstruction()->GetAntiAirPositionsStarted();
	if (Positions > 0 || Started != M_StartedAtDecay)
	{
		Finish(false, TEXT("anti_air_position_rebuilt_after_need_decayed"));
		return;
	}
	if (GetPerception()->GetAircraftSightingsCounted() > 0)
	{
		Finish(false, TEXT("own_aircraft_counted_as_air_attack"));
		return;
	}
	Finish(true, TEXT("air_strikes_raise_anti_air_and_need_decays"));
}

void USkirmishPerceptionTestSubsystem::DestroyAntiAirPositions()
{
	using namespace SkirmishPerceptionFixture;
	AActor* const DamageCauser = GetWorld()->GetFirstPlayerController();
	TArray<ABuildingExpansion*> Positions;
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		if (Building->GetBuildingExpansionType() == EBxp::BTX_RusBoforsPosition
			&& FRTSPlayers::GetOwningPlayerOfActor(*Building) == SovietPlayer && Building->IsUnitAlive())
		{
			Positions.Add(*Building);
		}
	}
	for (ABuildingExpansion* const Position : Positions)
	{
		FRTSBlastDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBlastDamageEvent(
			ERTSDamageType::Kinetic, Position->GetActorLocation());
		AActor& PositionActor = *Position;
		PositionActor.TakeDamage(KillDamage, DamageEvent, nullptr, DamageCauser);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_PERCEPTION_TEST destroyed %s alive=%d"), *Position->GetName(),
		       Position->IsUnitAlive() ? 1 : 0);
	}
}

void USkirmishPerceptionTestSubsystem::Finish(const bool bPassed, const TCHAR* Reason)
{
	bM_Finished = true;
	const USkirmishPerceptionComponent* const Perception = GetPerception();
	const USkirmishConstructionComponent* const Construction = GetConstruction();
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_PERCEPTION_TEST summary strikes=%d peak_score=%.2f peak_wanted=%d peak_positions=%d peak_standing=%d "
		       "started=%d strikes_counted=%d barrages_counted=%d sightings=%d anti_tank_top_ups=%d own_aircraft_seen=%d"),
	       M_StrikesAimed, M_PeakScore, M_PeakWantedPositions, M_PeakPositions, M_PeakStandingPositions,
	       IsValid(Construction) ? Construction->GetAntiAirPositionsStarted() : -1,
	       IsValid(Perception) ? Perception->GetAirStrikeAbilitiesCounted() : -1,
	       IsValid(Perception) ? Perception->GetBarrageAbilitiesCounted() : -1,
	       IsValid(Perception) ? Perception->GetAircraftSightingsCounted() : -1,
	       IsValid(Perception) ? Perception->GetTrainingTopUps(ESkirmishPerceivedNeed::AntiTank) : -1,
	       bM_SawOwnAircraftOverBase ? 1 : 0);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_PERCEPTION_TEST RESULT %s reason=%s"), bPassed ? TEXT("PASS") : TEXT("FAIL"),
	       Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif
