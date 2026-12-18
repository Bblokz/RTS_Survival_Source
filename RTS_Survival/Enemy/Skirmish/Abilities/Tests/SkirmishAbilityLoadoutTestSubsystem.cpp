// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishAbilityLoadoutTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Enemy/Skirmish/Abilities/SkirmishAbilityLoadoutComponent.h"
#include "RTS_Survival/Enemy/Skirmish/Perception/SkirmishPerceptionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#endif

bool USkirmishAbilityLoadoutTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishAbilities"));
#else
	return false;
#endif
}

TStatId USkirmishAbilityLoadoutTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishAbilityLoadoutTestSubsystem, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS
namespace SkirmishAbilityLoadoutFixture
{
	constexpr int32 SovietPlayer = 3;
	constexpr int32 HumanTeam = 1;
	constexpr int32 AITeam = 2;
	constexpr double ReadinessDelay = 5.0;
	constexpr double StartTimeout = 30.0;
	// Real seconds; the game runs TimeDilation times faster.
	constexpr double ScenarioTimeout = 420.0;
	constexpr double StatusInterval = 15.0;
	constexpr float TimeDilation = 4.f;
	// Enough points that the build order runs on build time, not on the budget.
	constexpr int32 ExtraBuildingPoints = 500;
	// Game seconds the match runs: past the light strike's unlock on Normal (12 min) with room to send one.
	constexpr double ScenarioGameSeconds = 17.0 * 60.0;
	// On Normal the AI gets recon, a light strike and a barrage.
	constexpr int32 ExpectedSlotsOnNormal = 3;
	const FVector BaseLocation(12796, -15808, 0);
	// Halfway between the AI base and the human's structures on RTS_ToCopySmall: open field, far from both.
	const FVector FieldTargetLocation(-3800, -12050, 0);
	const TCHAR* const FieldTargetTankPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
	// Game seconds: before the light strike unlocks on Normal (12 min), after the map's human army is gone.
	constexpr double FieldTargetsGameSeconds = 11.0 * 60.0;
	// Four medium tanks make one bulk (at least 3 units and score 3) the strategic AI aims strikes at.
	constexpr int32 FieldTargetTanks = 4;
	constexpr float FieldTargetSpacing = 600.f;
	constexpr float SpawnLift = 100.f;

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

void USkirmishAbilityLoadoutTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace SkirmishAbilityLoadoutFixture;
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
	}
	if (not IsValid(GetLoadout()) || not IsValid(GetPerception()))
	{
		Finish(false, TEXT("controller_has_no_loadout_or_perception_component"));
		return;
	}
	SampleAircraft();
	if (not bM_FieldTargetsTried && GetWorld()->GetTimeSeconds() - M_ScenarioStartGameTime >= FieldTargetsGameSeconds)
	{
		SpawnFieldTargets();
	}
	LogStatus(Now);
	const FString Broken = CheckExecutions();
	if (not Broken.IsEmpty())
	{
		Finish(false, Broken);
		return;
	}
	if (GetWorld()->GetTimeSeconds() - M_ScenarioStartGameTime >= ScenarioGameSeconds)
	{
		FinishScenario();
		return;
	}
	if (Now - M_ScenarioStartTime > ScenarioTimeout)
	{
		Finish(false, TEXT("timeout"));
	}
#endif
}

#if RTS_WITH_MAP_TESTS
bool USkirmishAbilityLoadoutTestSubsystem::StartScenario()
{
	using namespace SkirmishAbilityLoadoutFixture;
	ACPPController* Player = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not IsValid(Player) || not TryLocateGround(*GetWorld(), BaseLocation, M_BaseAnchor))
	{
		return false;
	}
	UnpauseGame(*Player);
	for (int32 Slot = RTSPlayers::HumanPlayer; Slot <= RTSPlayers::MaxPlayers; ++Slot)
	{
		FRTSPlayers::SetPlayerTeam(Slot, Slot == RTSPlayers::HumanPlayer ? HumanTeam : AITeam);
	}
	for (TActorIterator<AAircraftMaster> Aircraft(GetWorld()); Aircraft; ++Aircraft)
	{
		M_InitialAircraft.Add(*Aircraft);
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
	M_ScenarioStartGameTime = GetWorld()->GetTimeSeconds();
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ABILITY_TEST fixture P%d base=%s hostile_to_human=%d"), SovietPlayer,
	       *M_BaseAnchor.ToCompactString(), FRTSPlayers::AreHostile(SovietPlayer, RTSPlayers::HumanPlayer) ? 1 : 0);
	return true;
}

USkirmishAbilityLoadoutComponent* USkirmishAbilityLoadoutTestSubsystem::GetLoadout() const
{
	const ASkirmishEnemyController* const Controller = M_Controller.Get();
	return IsValid(Controller) ? Controller->FindComponentByClass<USkirmishAbilityLoadoutComponent>() : nullptr;
}

USkirmishPerceptionComponent* USkirmishAbilityLoadoutTestSubsystem::GetPerception() const
{
	const ASkirmishEnemyController* const Controller = M_Controller.Get();
	return IsValid(Controller) ? Controller->FindComponentByClass<USkirmishPerceptionComponent>() : nullptr;
}

void USkirmishAbilityLoadoutTestSubsystem::SampleAircraft()
{
	using namespace SkirmishAbilityLoadoutFixture;
	for (TActorIterator<AAircraftMaster> Aircraft(GetWorld()); Aircraft; ++Aircraft)
	{
		const TWeakObjectPtr<AAircraftMaster> Weak(*Aircraft);
		if (M_InitialAircraft.Contains(Weak) || M_NewAircraftOfAI.Contains(Weak) || M_NewAircraftOfOthers.Contains(Weak))
		{
			continue;
		}
		const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(*Aircraft);
		(Owner == SovietPlayer ? M_NewAircraftOfAI : M_NewAircraftOfOthers).Add(Weak);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ABILITY_TEST new_aircraft %s owner=%d game_s=%.0f"),
		       *Aircraft->GetName(), Owner, GetWorld()->GetTimeSeconds() - M_ScenarioStartGameTime);
	}
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(GetWorld());
	if (M_FirstAirDropFieldGameTime < 0.0 && IsValid(UnitManager)
		&& UnitManager->GetHasBxpOfTypeForPlayer(SovietPlayer, EBuildingExpansionType::BTX_RusAirDropField))
	{
		M_FirstAirDropFieldGameTime = GetWorld()->GetTimeSeconds() - M_ScenarioStartGameTime;
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ABILITY_TEST air_drop_field_standing game_s=%.0f"),
		       M_FirstAirDropFieldGameTime);
	}
}

void USkirmishAbilityLoadoutTestSubsystem::SpawnFieldTargets()
{
	using namespace SkirmishAbilityLoadoutFixture;
	bM_FieldTargetsTried = true;
	UClass* const TankClass = LoadClass<AActor>(nullptr, FieldTargetTankPath);
	const FBoolProperty* const Invulnerable = FindFProperty<FBoolProperty>(UHealthComponent::StaticClass(),
	                                                                     TEXT("bIsInvulnerable"));
	if (not IsValid(TankClass))
	{
		return;
	}
	for (int32 Index = 0; Index < FieldTargetTanks; ++Index)
	{
		const FVector Offset((Index % 2) * FieldTargetSpacing, (Index / 2) * FieldTargetSpacing, 0.f);
		FVector Ground;
		if (not TryLocateGround(*GetWorld(), FieldTargetLocation + Offset, Ground))
		{
			continue;
		}
		AActor* const Tank = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), TankClass, FTransform(Ground + FVector(0, 0, SpawnLift)), RTSPlayers::HumanPlayer);
		UHealthComponent* const Health = IsValid(Tank) ? Tank->FindComponentByClass<UHealthComponent>() : nullptr;
		if (Invulnerable && IsValid(Health))
		{
			Invulnerable->SetPropertyValue_InContainer(Health, true);
		}
		M_FieldTargetsSpawned += IsValid(Tank) ? 1 : 0;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ABILITY_TEST field_targets=%d at=%s"), M_FieldTargetsSpawned,
	       *FieldTargetLocation.ToCompactString());
}

FString USkirmishAbilityLoadoutTestSubsystem::CheckExecutions() const
{
	// A slot's own unlock is measured from the loadout's match start, which is a moment before the test's.
	constexpr double ClockSlackSeconds = 1.0;
	const USkirmishAbilityLoadoutComponent* const Loadout = GetLoadout();
	TMap<FName, double> LastUseBySlot;
	for (const FSkirmishAbilityExecution& Execution : Loadout->GetExecutions())
	{
		const FString Ability = StaticEnum<EGlobalAbility>()->GetNameStringByValue(static_cast<int64>(Execution.Ability));
		const FSkirmishAbilitySlot* const Slot = Loadout->GetTuning().Slots.FindByPredicate(
			[&Execution](const FSkirmishAbilitySlot& Candidate) { return Candidate.SlotName == Execution.SlotName; });
		const double* const LastUse = LastUseBySlot.Find(Execution.SlotName);
		if (Slot && LastUse && Execution.MatchSeconds - *LastUse + ClockSlackSeconds < Slot->MinSecondsBetweenUses)
		{
			return FString::Printf(TEXT("%s_repeated_after_%.0fs"), *Ability, Execution.MatchSeconds - *LastUse);
		}
		LastUseBySlot.Add(Execution.SlotName, Execution.MatchSeconds);
		if (Execution.MatchSeconds + ClockSlackSeconds < Execution.UnlockSeconds)
		{
			return FString::Printf(TEXT("%s_sent_at_%.0fs_before_unlock_%.0fs"), *Ability, Execution.MatchSeconds,
			                       Execution.UnlockSeconds);
		}
		if (Execution.bIsStrike && Execution.Target == ESkirmishAbilityTarget::Base)
		{
			return FString::Printf(TEXT("%s_struck_a_base_on_normal"), *Ability);
		}
	}
	return FString();
}

void USkirmishAbilityLoadoutTestSubsystem::LogStatus(const double Now) const
{
	if (Now < M_NextStatusTime)
	{
		return;
	}
	const_cast<USkirmishAbilityLoadoutTestSubsystem*>(this)->M_NextStatusTime =
		Now + SkirmishAbilityLoadoutFixture::StatusInterval;
	const USkirmishAbilityLoadoutComponent* const Loadout = GetLoadout();
	const USkirmishPerceptionComponent* const Perception = GetPerception();
	// Strikes aim at the strategic AI's bulks of hostile units: none means no strike can be offered.
	const UEnemyStrategicAIComponent* const StrategicAI = M_Controller.IsValid()
		                                                      ? M_Controller->GetEnemyStrategicAIComponent()
		                                                      : nullptr;
	const int32 Bulks = IsValid(StrategicAI)
		                    ? StrategicAI->GetStrategicAIBlackboard().CurrentPlayerUnitBulkLocations.PlayerUnitBulks.Num()
		                    : -1;
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(GetWorld());
	const int32 HumanTanks = IsValid(UnitManager) ? UnitManager->GetTanksOfPlayerView(RTSPlayers::HumanPlayer).Num() : -1;
	const int32 HumanSoldiers = IsValid(UnitManager)
		                            ? UnitManager->GetSquadUnitsOfPlayerView(RTSPlayers::HumanPlayer).Num()
		                            : -1;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ABILITY_TEST status game_s=%.0f drawn=%d slots=%d sent=%d "
		       "ai_aircraft=%d other_aircraft=%d seen_by_recon=%d known_structures=%d unit_bulks=%d human_tanks=%d "
		       "human_soldiers=%d"),
	       GetWorld()->GetTimeSeconds() - M_ScenarioStartGameTime, Loadout->GetIsLoadoutDrawn() ? 1 : 0,
	       Loadout->GetDrawnAbilities().Num(), Loadout->GetAbilitiesExecuted(), M_NewAircraftOfAI.Num(),
	       M_NewAircraftOfOthers.Num(), Perception->GetSeenThroughReconCount(),
	       Perception->GetKnownHostileStructureCount(), Bulks, HumanTanks, HumanSoldiers);
}

void USkirmishAbilityLoadoutTestSubsystem::FinishScenario()
{
	using namespace SkirmishAbilityLoadoutFixture;
	const USkirmishAbilityLoadoutComponent* const Loadout = GetLoadout();
	const USkirmishPerceptionComponent* const Perception = GetPerception();
	int32 Recons = 0;
	int32 Strikes = 0;
	for (const FSkirmishAbilityExecution& Execution : Loadout->GetExecutions())
	{
		(Execution.bIsStrike ? Strikes : Recons) += 1;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ABILITY_TEST summary slots=%d recons=%d strikes=%d ai_aircraft=%d "
		       "other_aircraft=%d seen_by_recon=%d known_structures=%d air_drop_field_at=%.0f"),
	       Loadout->GetDrawnAbilities().Num(), Recons, Strikes, M_NewAircraftOfAI.Num(), M_NewAircraftOfOthers.Num(),
	       Perception->GetSeenThroughReconCount(), Perception->GetKnownHostileStructureCount(),
	       M_FirstAirDropFieldGameTime);
	// A slot whose every candidate has no ability template in the game is left out of the draw.
	int32 ExpectedSlots = 0;
	for (const FSkirmishAbilitySlot& Slot : Loadout->GetTuning().Slots)
	{
		ExpectedSlots += Slot.MinimumDifficulty <= ERTSGameDifficulty::Normal && not Slot.Candidates.IsEmpty() ? 1 : 0;
	}
	if (not Loadout->GetIsLoadoutDrawn() || Loadout->GetDrawnAbilities().Num() != ExpectedSlots)
	{
		Finish(false, FString::Printf(TEXT("loadout_has_%d_slots_expected_%d"), Loadout->GetDrawnAbilities().Num(),
		                              ExpectedSlots));
		return;
	}
	if (ExpectedSlots < ExpectedSlotsOnNormal)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS_SKIRMISH_ABILITY_TEST %d of %d Normal slots have an ability template"),
		       ExpectedSlots, ExpectedSlotsOnNormal);
	}
	if (Recons == 0)
	{
		Finish(false, TEXT("no_recon_flown"));
		return;
	}
	if (M_FieldTargetsSpawned < FieldTargetTanks)
	{
		Finish(false, TEXT("field_targets_not_spawned"));
		return;
	}
	if (Strikes == 0)
	{
		Finish(false, TEXT("no_strike_at_the_field_group_after_unlock"));
		return;
	}
	if (not M_NewAircraftOfOthers.IsEmpty())
	{
		Finish(false, TEXT("aircraft_of_another_owner_appeared"));
		return;
	}
	if (M_NewAircraftOfAI.IsEmpty())
	{
		Finish(false, TEXT("no_aircraft_flew_for_the_ai"));
		return;
	}
	if (Perception->GetSeenThroughReconCount() == 0)
	{
		Finish(false, TEXT("recon_showed_perception_nothing"));
		return;
	}
	Finish(true, TEXT("loadout_drawn_recon_seen_strike_on_field_rules_kept"));
}

void USkirmishAbilityLoadoutTestSubsystem::Finish(const bool bPassed, const FString& Reason)
{
	bM_Finished = true;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ABILITY_TEST RESULT %s reason=%s"), bPassed ? TEXT("PASS") : TEXT("FAIL"),
	       *Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif
