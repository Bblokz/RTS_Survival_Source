// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RelayDefenceTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMuster.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Missions/Berlin/Relay/BerlinRelayDefenceSubsystem.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackMission.h"
#include "RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackSettings.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Missions/MissionProps/SovietCargoTrain/SovietCargoTrain.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSRelayTest, Log, All);

namespace RelayDefenceTest
{
	const TCHAR* Switch = TEXT("RelayDefenceValidate");
	const FVector Bunker(-10500., -43000., 0.);
	// The heavy tanks of the battalion appear here, beside the harbour basin.
	const FVector Quay(9300., -44000., 0.);
	constexpr double QuayCm = 3000.;
	constexpr double ParkedThere = -1.;
	// Instead of the 12 minutes of the data asset (only in this process, never saved).
	constexpr float RailRepeatSeconds = 20.f;
	// The counterattack comes after the alarm (its stage fails) and the response force.
	constexpr double StageRunsSeconds = 4.;
	const TCHAR* AlarmStage = TEXT("Mission_Berlin_StayUndetected");
	const TCHAR* ResponseStage = TEXT("Mission_Berlin_ResponseForce");
	constexpr float KillDamage = 1.0e7f;
	// The player's HQ deploys first.
	constexpr double SettleSeconds = 20.;
	const TCHAR* Stage = TEXT("Mission_Berlin_HoldRelay");
	const TCHAR* EarlierStages[] = {TEXT("Mission_Berlin_Arrival"), TEXT("Mission_Berlin_ReachLeitturm")};
	constexpr double TurnSeconds = 60.;
	constexpr double GiveUpSeconds = 260.;
}

bool URelayDefenceTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), RelayDefenceTest::Switch);
#else
	return false;
#endif
}

TStatId URelayDefenceTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URelayDefenceTestSubsystem, STATGROUP_Tickables);
}

void URelayDefenceTestSubsystem::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	using namespace RelayDefenceTest;
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step < 0)
	{
		return;
	}
	auto* const Player = FRTS_Statics::GetRTSController(World);
	if (IsValid(Player) && Player->GetIsGameOnPause())
	{
		Player->PauseGame(ERTSPauseGameOptions::ForceUnpause);
		return;
	}
	const auto* const Defence = UBerlinRelayDefenceSubsystem::Get(World);
	const double InStep = World->GetTimeSeconds() - M_StepSeconds;
	if (M_Step == 0)
	{
		if (InStep >= SettleSeconds && OpenRelayStage())
		{
			MoveInfantryIn();
			WatchQuay();
			// Whatever already stands there is no battalion tank.
			for (auto& Parked : M_QuayTanks)
			{
				Parked.Value = RelayDefenceTest::ParkedThere;
			}
			AEnemyBattalionMuster::StartAllBattalionMusters(this);
			NextStep(TEXT("infantry in the bunker"));
		}
		else if (InStep > GiveUpSeconds)
		{
			Check(false, TEXT("relay_stage_opens"), TEXT(""));
			Finish();
		}
		return;
	}
	HoldPosition();
	WatchQuay();
	WatchRailway();
	M_MostDefenders = FMath::Max(M_MostDefenders, Defence->GetDefenderCount());
	if (M_Step == 1 && Defence->GetIsDefenceRunning())
	{
		NextStep(TEXT("transfer started"));
	}
	else if (M_Step == 1 && InStep > TurnSeconds)
	{
		Check(false, TEXT("mission_starts_the_defence"), TEXT("the transfer never started"));
		Finish();
	}
	else if (M_Step == 2 && InStep >= TurnSeconds)
	{
		CheckDefenders();
		NextStep(TEXT("defenders checked"));
	}
	else if (M_Step == 3 && (not Defence->GetIsDefenceRunning() || InStep > GiveUpSeconds))
	{
		CheckEnd();
		Finish();
	}
#endif
}

void URelayDefenceTestSubsystem::NextStep(const TCHAR* Name)
{
	++M_Step;
	M_StepSeconds = GetWorld()->GetTimeSeconds();
	UE_LOG(LogRTSRelayTest, Display, TEXT("RTS_RELAY_TEST step %d %s at %.0f s"), M_Step, Name, M_StepSeconds);
}

bool URelayDefenceTestSubsystem::OpenRelayStage() const
{
	const AMissionManager* const Manager = FRTS_Statics::GetGameMissionManager(this);
	if (not IsValid(Manager))
	{
		return false;
	}
	// A copy: a completed stage leaves the manager's list at once.
	const TArray<UMissionBase*> Missions = Manager->GetActiveMissions();
	for (UMissionBase* const Mission : Missions)
	{
		if (not IsValid(Mission))
		{
			continue;
		}
		const FString Name = Mission->GetClass()->GetName();
		if (Name.StartsWith(RelayDefenceTest::Stage))
		{
			return true;
		}
		for (const TCHAR* const Earlier : RelayDefenceTest::EarlierStages)
		{
			if (Name.StartsWith(Earlier))
			{
				Mission->OnMissionComplete();
				return false;
			}
		}
	}
	return false;
}

void URelayDefenceTestSubsystem::MoveInfantryIn()
{
	constexpr int32 HumanSeat = 1;
	int32 Moved = 0;
	for (TActorIterator<ASquadUnit> It(GetWorld()); It; ++It)
	{
		const auto* const Component = It->GetRTSComponent();
		if (IsValid(Component) && Component->GetOwningPlayer() == HumanSeat)
		{
			// They must live through the whole transfer.
			It->SetCanBeDamaged(false);
			const FVector Spot = RelayDefenceTest::Bunker + FVector(100. * (Moved % 5) - 200., 100. * (Moved / 5), 120.);
			It->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
			++Moved;
		}
	}
	Check(Moved > 0, TEXT("player_infantry_moved_in"), FString::FromInt(Moved));
	const auto* const Enemy = FRTS_Statics::GetEnemyControllerForPlayer(this, FRTSPlayers::EnemySeat());
	TArray<AActor*> Units;
	if (IsValid(Enemy) && Enemy->GetEnemyFormationController())
	{
		Enemy->GetEnemyFormationController()->GetAttackAndPatrolUnits(Units);
	}
	for (AActor* const Unit : Units)
	{
		M_Distances.Add(Unit, FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), RelayDefenceTest::Bunker));
	}
	Check(M_Distances.Num() > 0, TEXT("patrols_on_the_map"), FString::FromInt(M_Distances.Num()));
}

void URelayDefenceTestSubsystem::HoldPosition() const
{
	// Enemy infantry inside pauses the transfer. That rule is not under test, so whoever gets in dies.
	for (TActorIterator<ASquadUnit> It(GetWorld()); It; ++It)
	{
		const auto* const Component = It->GetRTSComponent();
		const bool bInside = FVector::Dist2D(It->GetActorLocation(), RelayDefenceTest::Bunker) < 1500.;
		if (M_Step == 3 && bInside && IsValid(Component) && Component->GetOwningPlayer() == FRTSPlayers::EnemySeat())
		{
			It->TriggerDestroyActor(ERTSDeathType::Kinetic);
		}
	}
}

void URelayDefenceTestSubsystem::WatchRailway()
{
	using namespace RelayDefenceTest;
	const double Now = GetWorld()->GetTimeSeconds();
	const AMissionManager* const Manager = FRTS_Statics::GetGameMissionManager(this);
	if (not M_Counterattack.IsValid() && IsValid(Manager))
	{
		// A copy: a completed stage leaves the manager's list at once.
		const TArray<UMissionBase*> Missions = Manager->GetActiveMissions();
		for (UMissionBase* const Mission : Missions)
		{
			// A stage is listed before it starts, and only a started counterattack knows its waves.
			if (not IsValid(Mission) || not Mission->GetIsMissionTriggered()
				|| Now - M_StageSeconds.FindOrAdd(Mission, Now) < StageRunsSeconds)
			{
				continue;
			}
			const FString Name = Mission->GetClass()->GetName();
			if (Name.StartsWith(AlarmStage))
			{
				Mission->OnMissionFailed();
				return;
			}
			if (Name.StartsWith(ResponseStage))
			{
				Mission->OnMissionComplete();
				return;
			}
			auto* const Counterattack = Cast<USovietCounterattackMission>(Mission);
			if (IsValid(Counterattack) && IsValid(Counterattack->Settings))
			{
				Check(Counterattack->Settings->RepeatLastWaveSeconds == 720.f, TEXT("trains_every_12_minutes"),
				      FString::SanitizeFloat(Counterattack->Settings->RepeatLastWaveSeconds));
				Counterattack->Settings->RepeatLastWaveSeconds = RailRepeatSeconds;
				M_Counterattack = Counterattack;
				M_CounterattackSeconds = Now;
				Counterattack->OnMissionComplete();
				return;
			}
		}
		return;
	}
	if (not M_Counterattack.IsValid() || M_SabotageSeconds > 0.)
	{
		return;
	}
	const TActorIterator<ASovietCargoTrain> Train(GetWorld());
	if (not Train)
	{
		return;
	}
	Check(true, TEXT("train_comes_after_the_counterattack"),
	      FString::Printf(TEXT("%.0f s later"), Now - M_CounterattackSeconds));
	M_SabotageSeconds = Now;
	int32 Killed = 0;
	for (const TSoftClassPtr<AActor>& TargetClass : M_Counterattack->Settings->RailwayTargetClasses)
	{
		for (TActorIterator<AActor> It(GetWorld(), TargetClass.Get()); TargetClass.Get() && It; ++It)
		{
			UGameplayStatics::ApplyDamage(*It, KillDamage, nullptr, nullptr, UDamageType::StaticClass());
			++Killed;
		}
	}
	Check(Killed == 2, TEXT("rail_yard_targets_blown_up"), FString::FromInt(Killed));
}

void URelayDefenceTestSubsystem::CheckRailway()
{
	Check(M_SabotageSeconds > 0., TEXT("railway_checked"), TEXT(""));
	const double Since = GetWorld()->GetTimeSeconds() - M_SabotageSeconds;
	Check(M_Counterattack.IsValid() && Since > 2. * RelayDefenceTest::RailRepeatSeconds
	      && not M_Counterattack->GetIsRepeatingLastWave(), TEXT("sabotage_stops_the_trains"),
	      FString::Printf(TEXT("%.0f s after it"), Since));
}

void URelayDefenceTestSubsystem::WatchQuay()
{
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		const auto* const Component = It->GetRTSComponent();
		if (IsValid(Component) && Component->GetOwningPlayer() == FRTSPlayers::EnemySeat()
			&& FVector::Dist2D(It->GetActorLocation(), RelayDefenceTest::Quay) < RelayDefenceTest::QuayCm)
		{
			M_QuayTanks.FindOrAdd(*It, GetWorld()->GetTimeSeconds());
		}
	}
}

void URelayDefenceTestSubsystem::CheckQuay()
{
	constexpr double LeavesWithinSeconds = 60.;
	int32 Old = 0;
	int32 Left = 0;
	for (const auto& Entry : M_QuayTanks)
	{
		const auto* const Tank = Entry.Key.Get();
		if (not IsValid(Tank) || Entry.Value == RelayDefenceTest::ParkedThere
			|| GetWorld()->GetTimeSeconds() - Entry.Value < LeavesWithinSeconds)
		{
			continue;
		}
		const double Distance = FVector::Dist2D(Tank->GetActorLocation(), RelayDefenceTest::Quay);
		++Old;
		Left += Distance > RelayDefenceTest::QuayCm;
		UE_LOG(LogRTSRelayTest, Display, TEXT("RTS_RELAY_TEST INFO harbour %s %.0f m from the quay after %.0f s, z %.0f"),
		       *Tank->GetName(), Distance / 100., GetWorld()->GetTimeSeconds() - Entry.Value, Tank->GetActorLocation().Z);
	}
	Check(Old > 0 && Left == Old, TEXT("heavy_tanks_leave_the_harbour"), FString::Printf(TEXT("%d of %d"), Left, Old));
}

int32 URelayDefenceTestSubsystem::CountUntouched() const
{
	const auto* const Enemy = FRTS_Statics::GetEnemyControllerForPlayer(this, FRTSPlayers::EnemySeat());
	const auto* const Fallback = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(this);
	TArray<AActor*> Units;
	if (IsValid(Enemy) && Enemy->GetEnemyFormationController())
	{
		Enemy->GetEnemyFormationController()->GetAttackAndPatrolUnits(Units);
	}
	int32 Count = 0;
	for (const AActor* const Unit : Units)
	{
		const bool bRuns = Fallback && Fallback->GetIsFleeing(Unit);
		if (UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit) && not bRuns
			&& not UBerlinRelayDefenceSubsystem::GetIsDefending(Unit))
		{
			UE_LOG(LogRTSRelayTest, Display, TEXT("RTS_RELAY_TEST INFO untouched %s"), *Unit->GetName());
			++Count;
		}
	}
	return Count;
}

void URelayDefenceTestSubsystem::CheckDefenders()
{
	const auto* const Defence = UBerlinRelayDefenceSubsystem::Get(this);
	M_FirstText = Defence->GetShownProgress().ToString();
	Check(Defence->GetDefenderCount() > 0, TEXT("units_defend_the_bunker"),
	      FString::FromInt(Defence->GetDefenderCount()));
	Check(CountUntouched() == 0, TEXT("no_patrol_or_wave_left_out"), TEXT(""));
	Check(Defence->GetFallenBackCount() > 0, TEXT("far_infantry_retreats"),
	      FString::FromInt(Defence->GetFallenBackCount()));
	int32 Closer = 0;
	int32 Alive = 0;
	for (const auto& Entry : M_Distances)
	{
		AActor* const Unit = Entry.Key.Get();
		if (not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit)
			|| not UBerlinRelayDefenceSubsystem::GetIsDefending(Unit))
		{
			continue;
		}
		const double Now = FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), RelayDefenceTest::Bunker);
		++Alive;
		constexpr double ClosedInCm = 1000.;
		constexpr double AtBunkerCm = 4000.;
		const bool bCloser = Now < Entry.Value - ClosedInCm || Now < AtBunkerCm;
		Closer += bCloser;
		UE_LOG(LogRTSRelayTest, Display, TEXT("RTS_RELAY_TEST INFO %s %.0f m -> %.0f m"), *Unit->GetName(),
		       Entry.Value / 100., Now / 100.);
	}
	// A long way through the ruins may first lead away from the bunker.
	Check(Alive > 0 && Closer * 4 >= Alive * 3, TEXT("defenders_close_in"),
	      FString::Printf(TEXT("%d of %d"), Closer, Alive));
	Check(M_FirstText.Contains(TEXT("/ 150 s")), TEXT("seconds_shown_above_bunker"), M_FirstText);
}

void URelayDefenceTestSubsystem::CheckEnd()
{
	const auto* const Defence = UBerlinRelayDefenceSubsystem::Get(this);
	Check(not Defence->GetIsDefenceRunning(), TEXT("defence_ends_with_the_transfer"), TEXT(""));
	Check(Defence->GetShownProgress().IsEmpty(), TEXT("seconds_gone_at_the_end"), Defence->GetShownProgress().ToString());
	CheckQuay();
	CheckRailway();
	UE_LOG(LogRTSRelayTest, Display, TEXT("RTS_RELAY_TEST INFO most defenders at once %d"), M_MostDefenders);
}

void URelayDefenceTestSubsystem::Check(const bool bCondition, const TCHAR* Name, const FString& Detail)
{
	UE_LOG(LogRTSRelayTest, Display, TEXT("RTS_RELAY_TEST %s %s %s"), bCondition ? TEXT("PASS") : TEXT("FAIL"), Name,
	       *Detail);
	M_Failed += not bCondition;
}

void URelayDefenceTestSubsystem::Finish()
{
	UE_LOG(LogRTSRelayTest, Display, TEXT("RTS_RELAY_TEST SUMMARY %s failed=%d"),
	       M_Failed ? TEXT("FAIL") : TEXT("PASS"), M_Failed);
	M_Step = -1;
	if (APlayerController* const Player = GetWorld()->GetFirstPlayerController())
	{
		Player->ConsoleCommand(TEXT("quit"));
	}
}
