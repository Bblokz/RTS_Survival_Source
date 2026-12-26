#include "SkirmishScoutingComponent.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "SkirmishEnemyController.h"
#include "SkirmishBaseDefenseComponent.h"
#include "SkirmishUnitOrders.h"
#include "Difficulty/SkirmishDifficultyBonusComponent.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyTrainedUnitStandSpots.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitGroundRecovery/RTSUnitGroundRecovery.h"
#include "EngineUtils.h"
#include "LandscapeProxy.h"
#include "Misc/CommandLine.h"
#include "TimerManager.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif
namespace SkirmishScoutingConstants
{
	// A search spot counts as checked once a unit of the side stands this close, even if its vision is shorter.
	constexpr double SpotReachedRadius = 3000.0;
	// A checked spot is searched again after this long: the enemy may have moved a nomadic base back there.
	constexpr double SpotRecheckSeconds = 180.0;
	// Start positions lie under the HQ footprint: project them onto the navmesh with a wide extent.
	constexpr double SpotProjectionExtent = 4000.0;
	constexpr double StructureProjectionExtent = 1800.0;
	// Exploration once every spot is checked: further than a scout hop, groups cover the map faster.
	constexpr float PatrolExploreRadius = 25000.f;
	constexpr double PatrolExploreMinimumDistance = 6000.0;
	constexpr float ScoutExploreRadius = 16000.f;
	constexpr double ScoutExploreMinimumDistance = 2500.0;
	constexpr double WaitLogIntervalSeconds = 30.0;
}
namespace
{
	/**
	 * @brief Whether a scout destination, and the ground a squad spreads over around it, lies on the landscape.
	 * Navmesh can hang over the map border: scouts sent to such a point walked off the map and were lost.
	 * @param World The world to trace in.
	 * @param Location The navmesh point a scout would be sent to.
	 * @return False when the point or one of the points around it has no landscape under it.
	 */
	bool GetIsScoutPointOnLandscape(const UWorld& World, const FVector& Location)
	{
		constexpr float SquadSpreadCm = 600.f;
		const FVector2D Offsets[] = {
			FVector2D::ZeroVector, FVector2D(SquadSpreadCm, 0.f), FVector2D(-SquadSpreadCm, 0.f),
			FVector2D(0.f, SquadSpreadCm), FVector2D(0.f, -SquadSpreadCm)
		};
		for (const FVector2D& Offset : Offsets)
		{
			FVector Surface;
			if (not FRTSUnitGroundRecovery::TryFindLandscapeSurface(World, Location + FVector(Offset, 0.f), Surface))
			{
				return false;
			}
		}
		return true;
	}
	const ANavigationData* GetGroundNavigation(UWorld* World, AActor& Unit)
	{
		ASquadController* const Squad = Cast<ASquadController>(&Unit);
		if (not IsValid(Squad))
		{
			return EnemyTrainedUnitStandSpots::GetNavDataForUnit(World, &Unit);
		}
		const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
		for (const ASquadUnit* Soldier : Soldiers)
		{
			if (IsValid(Soldier))
			{
				return EnemyTrainedUnitStandSpots::GetNavDataForUnit(World, Soldier);
			}
		}
		return nullptr;
	}
	void ReturnUnitToBlackboard(AActor& Unit, UEnemyDirectControlComponent& DirectControl, const bool bOrderIssued)
	{
		if (bOrderIssued)
		{
			if (ICommands* const Commands = Cast<ICommands>(&Unit))
			{
				Commands->RegisterAsBlackboardIdle(false);
			}
			return;
		}
		DirectControl.RegisterDirectControlUnit(&Unit);
	}
	struct FScoutVision
	{
		FVector Location;
		double RadiusSquared;
	};
	void AddVision(const AActor* Unit, TArray<FScoutVision>& Vision)
	{
		if (not IsValid(Unit))
		{
			return;
		}
		const UFowComp* const Fog = Unit->FindComponentByClass<UFowComp>();
		if (IsValid(Fog) && Fog->GetVisionRadius() > 0.f)
		{
			Vision.Add({Unit->GetActorLocation(), FMath::Square(static_cast<double>(Fog->GetVisionRadius()))});
		}
	}
	bool IsInVision(const FVector& Location, TConstArrayView<FScoutVision> Vision)
	{
		return Vision.ContainsByPredicate([&Location](const FScoutVision& Observer)
		{
			return FVector::DistSquared2D(Observer.Location, Location) <= Observer.RadiusSquared;
		});
	}
	bool IsSearchSpotSeen(const FVector& Location, TConstArrayView<FScoutVision> Vision)
	{
		const double ReachedSquared = FMath::Square(SkirmishScoutingConstants::SpotReachedRadius);
		return Vision.ContainsByPredicate([&Location, ReachedSquared](const FScoutVision& Observer)
		{
			const double DistanceSquared = FVector::DistSquared2D(Observer.Location, Location);
			return DistanceSquared <= Observer.RadiusSquared || DistanceSquared <= ReachedSquared;
		});
	}
	using FAttackTiming = FSkirmishAttackTiming;
	FAttackTiming GetBaseAttackTiming(const ASkirmishEnemyController& Controller)
	{
		if (Controller.GetBuildFocus() == ESkirmishBuildFocus::Turtle)
		{
			return {5, 9, 60.0};
		}
		if (const FSkirmishAttackStyle* const Style = Controller.GetAttackStyleOverride())
		{
			const int32 Minimum = FMath::Max(1, Style->MinUnitsPerAttack);
			return {Minimum, FMath::Max(Minimum, Style->MaxUnitsPerAttack), FMath::Max(0.0, double(Style->CooldownSeconds))};
		}
		switch (Controller.GetPersonality())
		{
		case ESkirmishPersonality::Aggressive:
			return {1, 4, 20.0};
		case ESkirmishPersonality::Defensive:
			return {4, 8, 50.0};
		case ESkirmishPersonality::Steamroller:
			return {6, 14, 45.0};
		default:
			return {2, 6, 30.0};
		}
	}
	// The personality's (or build focus') timing, scaled by the match difficulty's bonus.
	FAttackTiming GetAttackTiming(const ASkirmishEnemyController& Controller)
	{
		FAttackTiming Timing = GetBaseAttackTiming(Controller);
		USkirmishDifficultyBonusComponent::ScaleAttackTiming(Controller.GetDifficultyBonus(), Timing.Minimum,
		                                                     Timing.Maximum, Timing.Cooldown);
		return Timing;
	}
	/** How a personality saves waves: the chance per attack to start, and the most waves it sends as one group. */
	struct FWaveSavingRule
	{
		float StartChance = 0.f;
		int32 MaxWavesSaved = 2;
	};
	// Saving fewer than two waves is just a normal attack.
	constexpr int32 MinWavesSaved = 2;
	// A saved group that still lacks idle units this many cooldowns after its release time goes with a normal group.
	constexpr double WaveSavingGraceCooldowns = 2.0;

	/** Steamroller already sends big groups, so it saves only two of them; the others save up to three. */
	FWaveSavingRule GetWaveSavingRule(const ESkirmishPersonality Personality)
	{
		switch (Personality)
		{
		case ESkirmishPersonality::Aggressive:
			return {0.2f, 3};
		case ESkirmishPersonality::Defensive:
			return {0.3f, 3};
		case ESkirmishPersonality::Steamroller:
			return {0.3f, 2};
		default:
			return {0.25f, 3};
		}
	}

	enum class EWaveSavingStep : uint8
	{
		Send,
		Hold
	};

	/**
	 * @brief One attack opportunity of the wave-saving state machine, free of randomness so tests can drive it.
	 * @param State The side's saving state.
	 * @param Rule The personality's rule.
	 * @param WavesSent Waves the side already sent; saving never starts before the first.
	 * @param StartRoll Uniform 0..1 roll compared with the rule's start chance.
	 * @param WavesToSaveRoll Rolled number of waves to save, clamped to the rule.
	 * @param Now World time.
	 * @param InOutTiming The personality's group size; grown to the saved group on release.
	 * @return Hold when this wave waits; Send when an attack goes (saved or normal).
	 */
	EWaveSavingStep StepWaveSaving(FSkirmishAttackMassing& State, const FWaveSavingRule& Rule, const int32 WavesSent,
		const float StartRoll, const int32 WavesToSaveRoll, const double Now, FAttackTiming& InOutTiming)
	{
		if (not State.bActive)
		{
			if (WavesSent < 1 || StartRoll >= Rule.StartChance)
			{
				return EWaveSavingStep::Send;
			}
			State = FSkirmishAttackMassing();
			State.bActive = true;
			State.WavesToSave = FMath::Clamp(WavesToSaveRoll, MinWavesSaved, FMath::Max(MinWavesSaved, Rule.MaxWavesSaved));
			State.WavesHeld = 1;
			return EWaveSavingStep::Hold;
		}
		// The last saved wave is the one that goes: three saved waves are two holds and one big attack.
		if (State.WavesHeld < State.WavesToSave - 1)
		{
			++State.WavesHeld;
			return EWaveSavingStep::Hold;
		}
		if (not State.bReleasing)
		{
			State.bReleasing = true;
			State.ReleaseSince = Now;
		}
		const bool bGraceOver = Now - State.ReleaseSince >= InOutTiming.Cooldown * WaveSavingGraceCooldowns;
		if (not bGraceOver)
		{
			InOutTiming.Minimum *= State.WavesToSave;
		}
		InOutTiming.Maximum *= State.WavesToSave;
		return EWaveSavingStep::Send;
	}

	bool ShouldDispatchScout(const uint8 ActiveHostiles, const uint8 KnownHostiles, const bool bHasScouted,
		const int32 IdleUnits, const int32 MinimumAttackGroup)
	{
		if (ActiveHostiles == 0 || IdleUnits == 0)
		{
			return false;
		}
		const uint8 KnownActiveHostiles = ActiveHostiles & KnownHostiles;
		if (KnownActiveHostiles == 0)
		{
			return true;
		}
		// Commit one scout only when the rest of the idle force can still form an attack group.
		return (not bHasScouted || KnownActiveHostiles != ActiveHostiles) && IdleUnits > MinimumAttackGroup;
	}

	// Units an attack, patrol or scout can take right now.
	int32 CountFreeUnits(const UEnemyDirectControlComponent& DirectControl, const int32 Player)
	{
		return SkirmishUnitOrders::GetFreePoolUnits(DirectControl, Player).Num();
	}

	// While the base defence holds units home its free units belong to it, not to a wave or a scout run.
	/** Where one group of a split attack wants to gather, and the structure it must be able to reach from there. */
	struct FStagingSearch
	{
		FVector BaseCentre;
		double BaseRadius;
		FVector AttackerBase;
		double BearingOffsetDegrees;
		FVector TargetLocation;
	};

	/**
	 * @brief Finds a gathering point the group can reach: on its flank at full stand-off first, then nearer to the
	 * base, then less far round it, and last straight in front of the base on the attacker's own side.
	 * @param Unit A unit of the group; its navmesh is searched.
	 * @param Search The wanted flank and the group's structure.
	 * @param OutLocation Receives the gathering point.
	 * @return False when none of the tries lies on reachable ground.
	 */
	bool TryFindStagingLocation(AActor& Unit, const FStagingSearch& Search, FVector& OutLocation)
	{
		constexpr double NearStandOffScale = 0.5;
		constexpr double NarrowFlankScale = 0.5;
		const double Offset = Search.BearingOffsetDegrees;
		const double FullStandOff = SkirmishAttackPlan::StagingStandOff;
		const TPair<double, double> Tries[] = {
			{Offset, FullStandOff}, {Offset, FullStandOff * NearStandOffScale},
			{Offset * NarrowFlankScale, FullStandOff}, {0.0, FullStandOff}
		};
		for (const TPair<double, double>& Try : Tries)
		{
			const FVector Wanted = SkirmishAttackPlan::GetStagingLocation(Search.BaseCentre, Search.BaseRadius,
			                                                              Search.AttackerBase, Try.Key, Try.Value);
			if (SkirmishUnitOrders::TryFindGatherPoint(Unit, Wanted, SkirmishScoutingConstants::SpotProjectionExtent,
			                                           Search.TargetLocation, OutLocation))
			{
				return true;
			}
		}
		return false;
	}

	/**
	 * @brief Sends one unit of a split attack to its group's gathering point. No return order is queued behind the
	 * move: a unit back in the pool at its gathering point would be taken by the next wave, scout or capture before
	 * its group goes in.
	 * @param Unit A unit taken from the pool.
	 * @param StagingLocation The group's gathering point.
	 * @param DirectControl The side's pool; a unit that refuses goes straight back into it.
	 * @param OutRefusals Gets " unit:reason" appended when the unit did not take the order.
	 * @return True when the unit is on its way.
	 */
	bool TryOrderUnitToStagingPoint(AActor& Unit, const FVector& StagingLocation,
		UEnemyDirectControlComponent& DirectControl, FString& OutRefusals)
	{
		const ESkirmishOrderResult Result = SkirmishUnitOrders::IssueAttackMove(
			Unit, StagingLocation, SkirmishScoutingConstants::SpotProjectionExtent);
		if (Result == ESkirmishOrderResult::Issued)
		{
			return true;
		}
		DirectControl.RegisterDirectControlUnit(&Unit);
		OutRefusals += FString::Printf(TEXT(" %s:%s"), *Unit.GetName(), SkirmishUnitOrders::ToString(Result));
		return false;
	}

	/** Hands every unit of a group that will not attack back to the pool and empties the group. */
	void ReleaseStagedUnits(FSkirmishStagedProng& Prong, UEnemyDirectControlComponent& DirectControl)
	{
		for (const TWeakObjectPtr<AActor>& WeakUnit : Prong.Units)
		{
			if (AActor* const Unit = WeakUnit.Get(); IsValid(Unit))
			{
				DirectControl.RegisterDirectControlUnit(Unit);
			}
		}
		Prong.Units.Reset();
	}

	/** @return True when the unit fired or was hit a moment ago: its group no longer gathers unseen. */
	bool GetIsStagedUnitInContact(const AActor& Unit)
	{
		constexpr float ContactSeconds = 8.f;
		const URTSComponent* const RTSComponent = Unit.FindComponentByClass<URTSComponent>();
		return IsValid(RTSComponent) && RTSComponent->GetSecondsSinceLastCombatEvent() < ContactSeconds;
	}

	bool GetIsBaseDefenseHoldingUnits(const ASkirmishEnemyController& Controller)
	{
		const USkirmishBaseDefenseComponent* const BaseDefense = Controller.FindComponentByClass<USkirmishBaseDefenseComponent>();
		return IsValid(BaseDefense) && BaseDefense->GetIsHoldingUnitsHome();
	}
}

void USkirmishScoutingComponent::BeginPlay()
{
	Super::BeginPlay();
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	constexpr float UpdateIntervalSeconds = 4.f;
	constexpr float FirstUpdateDelaySeconds = 10.f;
	World->GetTimerManager().SetTimer(M_UpdateTimer, this, &USkirmishScoutingComponent::UpdateScouting,
		UpdateIntervalSeconds, true, FirstUpdateDelaySeconds);
#if RTS_WITH_MAP_TESTS
	bM_ForceSplitAttacks = FParse::Param(FCommandLine::Get(), TEXT("SkirmishForceSplitAttacks"));
	bM_ForceRaids = FParse::Param(FCommandLine::Get(), TEXT("SkirmishForceRaids"));
#endif
}

void USkirmishScoutingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_UpdateTimer);
	}
	Super::EndPlay(EndPlayReason);
}

TArray<FVector> USkirmishScoutingComponent::GetKnownHostileStructureLocations() const
{
	TArray<FVector> Locations;
	const ASkirmishEnemyController* const Controller = Cast<ASkirmishEnemyController>(GetOwner());
	if (not IsValid(Controller))
	{
		return Locations;
	}
	const int32 Player = Controller->GetControlledPlayer();
	Locations.Reserve(M_KnownStructures.Num());
	for (const auto& Entry : M_KnownStructures)
	{
		const AActor* const Structure = Entry.Key.Get();
		if (IsValid(Structure) && FRTSPlayers::IsActorHostileToPlayer(Structure, Player))
		{
			Locations.Add(Entry.Value.LastSeenLocation);
		}
	}
	return Locations;
}

bool USkirmishScoutingComponent::HasOrderedAttackAgainstPlayer(const int32 Player) const
{
	return FRTSPlayers::IsPlayerInMask(Player, M_AttackTargetPlayers);
}

void USkirmishScoutingComponent::UpdateScouting()
{
	if (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->War())
	{
		return;
	}
	const ASkirmishEnemyController* const Controller = Cast<ASkirmishEnemyController>(GetOwner());
	if (not IsValid(Controller))
	{
		return;
	}
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(Controller);
	if (not IsValid(UnitManager))
	{
		return;
	}
	if (not bM_SearchSpotsInitialised)
	{
		InitSearchSpots(*Controller);
	}
	ObserveStructures(*UnitManager, Controller->GetControlledPlayer());
	// Before the base defence hold: groups gathering at the enemy base are far from home and must still go in.
	UpdateStagedAttack(*Controller);
	// Also while the base defence holds units home: a wave losing its fight far away must still be called back.
	UpdateTrackedWaves(*Controller);
	// Also during a defence: repaired vehicles must get back into the pool, and the reserve keeps its raiders.
	UpdateHeldUnits(*Controller);
	if (GetIsBaseDefenseHoldingUnits(*Controller) || not Controller->GetMayAttack() || not Controller->GetSendsWaves())
	{
		return;
	}
	DispatchScout(*Controller);
	if (GetWorld()->GetTimeSeconds() >= M_NextAttackTime)
	{
		AActor* BestTarget = nullptr;
		const FKnownStructure* const BestObservation = FindNearestKnownStructure(Controller->GetActorLocation(), BestTarget);
		TrySendWave(*Controller, BestTarget, BestObservation);
	}
	// After the wave: a wave that leaves now takes its units first; its own raid roll pushes this one back.
	TryRaidBetweenWaves(*Controller, GetAttackTiming(*Controller).Minimum);
}

void USkirmishScoutingComponent::TrySendWave(const ASkirmishEnemyController& Controller, AActor* NearestTarget,
	const FKnownStructure* Observation)
{
	const bool bHasTarget = Observation && IsValid(NearestTarget);
	if (not bHasTarget && not bM_IsLobbyMatch)
	{
		return;
	}
	if (not bHasTarget)
	{
		// A split that waited for units has lost its base: the next known base gets a fresh roll.
		M_SplitHold = FSkirmishSplitHold();
	}
	FAttackTiming Timing = GetAttackTiming(Controller);
	const int32 UnmassedMinimum = Timing.Minimum;
	// Wave saving is rolled per wave that could go: a side still short of units just waits for them.
	if (not M_Massing.bActive
		&& not GetHasAttackGroupReady(Controller, Timing.Minimum, bHasTarget ? TEXT("structure") : TEXT("search")))
	{
		return;
	}
	// Before wave saving: a wave too weak for its target waits here, so saving is not rolled again every update.
	int32 JudgedUnits = 0;
	float RequiredValue = 0.f;
	if (bHasTarget && not TryJudgeWave(Controller, NearestTarget, Observation, JudgedUnits, RequiredValue))
	{
		return;
	}
	// A wave already waiting for the units of a split attack is not held a second time by wave saving.
	if (bM_IsLobbyMatch && not M_SplitHold.bActive && not TryApplyWaveSaving(Controller, Timing))
	{
		return;
	}
	// The strength check only ever grows the group: saving and the personality's own size still apply.
	Timing.Minimum = FMath::Max(Timing.Minimum, JudgedUnits);
	Timing.Maximum = FMath::Max(Timing.Maximum, JudgedUnits);
	if (not bHasTarget)
	{
		if (DispatchSearchPatrol(Controller, Timing))
		{
			OnWaveSent(Controller, Timing);
		}
		return;
	}
	// Light vehicles leave for a harvester first, but only when the main wave keeps its group and its strength. A
	// wave already waiting for its split groups rolled its raid when it started waiting.
	if (not M_SplitHold.bActive)
	{
		TrySendRaid(Controller, Timing.Minimum, RequiredValue);
	}
	const ESkirmishSplitSend SplitSend = TrySendSplitAttack(Controller, *NearestTarget, Timing, UnmassedMinimum);
	if (SplitSend == ESkirmishSplitSend::Held)
	{
		return;
	}
	if (SplitSend == ESkirmishSplitSend::Sent || DispatchAttack(Controller, *NearestTarget, *Observation, Timing))
	{
		OnWaveSent(Controller, Timing);
	}
}

FSkirmishAttackSplitRule USkirmishScoutingComponent::GetSplitRule(const ASkirmishEnemyController& Controller)
{
	const USkirmishDifficultyBonusComponent* const Difficulty =
		Controller.FindComponentByClass<USkirmishDifficultyBonusComponent>();
	// Until the match difficulty is known the side attacks in one group: New To RTS must never see a split.
	if (not bM_IsLobbyMatch || not IsValid(Difficulty) || (not Difficulty->GetIsBonusApplied() && not bM_ForceSplitAttacks))
	{
		return FSkirmishAttackSplitRule();
	}
	const FSkirmishAttackSplitRule Rule = bM_ForceSplitAttacks
		                                      ? FSkirmishAttackSplitRule{SkirmishAttackPlan::MaxProngsAllowed, 1.f}
		                                      : SkirmishAttackPlan::ResolveSplitRule(
			                                      Controller.GetPersonality(),
			                                      Controller.GetBuildFocus() == ESkirmishBuildFocus::Turtle,
			                                      Controller.GetAttackStyleOverride(), Difficulty->GetAppliedDifficulty());
	const bool bIsSameAsLogged = Rule.MaxProngs == M_LoggedSplitRule.MaxProngs
		&& FMath::IsNearlyEqual(Rule.SplitChance, M_LoggedSplitRule.SplitChance);
	if (not bIsSameAsLogged)
	{
		M_LoggedSplitRule = Rule;
		UE_LOG(LogTemp, Display,
		       TEXT("RTS_SKIRMISH_ATTACK player=%d split_rule max_prongs=%d chance=%.2f difficulty=%d turtle=%d forced=%d"),
		       Controller.GetControlledPlayer(), Rule.MaxProngs, Rule.SplitChance,
		       static_cast<int32>(Difficulty->GetAppliedDifficulty()),
		       Controller.GetBuildFocus() == ESkirmishBuildFocus::Turtle ? 1 : 0, bM_ForceSplitAttacks ? 1 : 0);
	}
	return Rule;
}

void USkirmishScoutingComponent::GetKnownStructuresOfPlayer(const int32 Player, TArray<AActor*>& OutStructures,
	TArray<FVector>& OutLocations) const
{
	OutStructures.Reset();
	OutLocations.Reset();
	for (const auto& Entry : M_KnownStructures)
	{
		AActor* const Structure = Entry.Key.Get();
		if (IsValid(Structure) && FRTSPlayers::GetOwningPlayerOfActor(Structure) == Player)
		{
			OutStructures.Add(Structure);
			OutLocations.Add(Entry.Value.LastSeenLocation);
		}
	}
}

ESkirmishSplitSend USkirmishScoutingComponent::TrySendSplitAttack(const ASkirmishEnemyController& Controller,
	const AActor& NearestTarget, const FSkirmishAttackTiming& Timing, const int32 UnmassedMinimum)
{
	const FSkirmishAttackSplitRule Rule = GetSplitRule(Controller);
	const UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	// One split attack at a time: while its groups gather, the side's waves go out as normal attacks.
	if (Rule.MaxProngs < 2 || M_StagedAttack.bActive || not IsValid(DirectControl))
	{
		M_SplitHold = FSkirmishSplitHold();
		return ESkirmishSplitSend::NotSplit;
	}
	TArray<AActor*> Structures;
	TArray<FVector> Locations;
	GetKnownStructuresOfPlayer(FRTSPlayers::GetOwningPlayerOfActor(&NearestTarget), Structures, Locations);
	TArray<int32> TargetIndices = SkirmishAttackPlan::ChooseProngTargets(Locations, Controller.GetActorLocation(),
	                                                                     Rule.MaxProngs);
	FSkirmishSplitWave Wave;
	Wave.TargetCount = TargetIndices.Num();
	Wave.FreeUnits = CountFreeUnits(*DirectControl, Controller.GetControlledPlayer());
	Wave.MaximumGroup = Timing.Maximum;
	Wave.UnitsPerProng = SkirmishAttackPlan::GetUnitsPerProng(UnmassedMinimum);
	Wave.bIsMassedWave = M_Massing.bActive;
	Wave.Cooldown = Timing.Cooldown;
	const bool bWasHolding = M_SplitHold.bActive;
	const FSkirmishSplitDecision Decision = SkirmishAttackPlan::StepSplit(M_SplitHold, Rule, Wave, FMath::FRand(),
	                                                                      GetWorld()->GetTimeSeconds());
	if (Decision.Step == ESkirmishSplitStep::SendSplit)
	{
		TargetIndices.SetNum(Decision.Prongs);
		return DispatchSplitAttack(Controller, Structures, Locations, TargetIndices, Timing, Wave.UnitsPerProng)
			       ? ESkirmishSplitSend::Sent
			       : ESkirmishSplitSend::NotSplit;
	}
	const bool bIsHolding = Decision.Step == ESkirmishSplitStep::Hold;
	if (bIsHolding != bWasHolding)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ATTACK player=%d kind=split %s targets=%d free=%d need=%d"),
		       Controller.GetControlledPlayer(), bIsHolding ? TEXT("hold") : TEXT("hold_given_up"), Wave.TargetCount,
		       Wave.FreeUnits, 2 * Wave.UnitsPerProng);
	}
	return bIsHolding ? ESkirmishSplitSend::Held : ESkirmishSplitSend::NotSplit;
}

bool USkirmishScoutingComponent::DispatchSplitAttack(const ASkirmishEnemyController& Controller,
	const TArray<AActor*>& Structures, const TArray<FVector>& Locations, const TArray<int32>& TargetIndices,
	const FSkirmishAttackTiming& Timing, const int32 UnitsPerProng)
{
	UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	if (not IsValid(DirectControl))
	{
		return false;
	}
	const int32 Player = Controller.GetControlledPlayer();
	const int32 UnitsNeeded = TargetIndices.Num() * UnitsPerProng;
	TArray<AActor*> Group;
	// A saved wave keeps its saved size: splitting never makes a wave smaller than it would have been.
	SkirmishUnitOrders::TryTakeGroupFromPool(*DirectControl, Player, FMath::Max(UnitsNeeded, Timing.Minimum),
	                                         Timing.Maximum, Group, GetShouldKeepRaidersBack(Controller));
	FSkirmishStagedAttack Attack;
	FString Refusals;
	const bool bPlanned = Group.Num() >= UnitsNeeded
		&& TryPlanProngs(Controller, Group, Structures, Locations, TargetIndices, Attack);
	const int32 UnitsStaging = bPlanned ? OrderProngsToStage(Attack, *DirectControl, Refusals) : 0;
	if (Attack.Prongs.Num() < 2)
	{
		// No split after all: every unit goes back, also those already walking, and the wave goes as a normal attack.
		for (AActor* Unit : Group)
		{
			DirectControl->RegisterDirectControlUnit(Unit);
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ATTACK player=%d kind=split failed picked=%d need=%d planned=%d refused=%s"),
		       Player, Group.Num(), UnitsNeeded, bPlanned ? 1 : 0, *Refusals);
		return false;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	FString StagingText;
	for (const FSkirmishStagedProng& Prong : Attack.Prongs)
	{
		StagingText += FString::Printf(TEXT(" %s:%d@(%.0f,%.0f)"), *GetNameSafe(Prong.Target.Get()), Prong.Units.Num(),
		                               Prong.StagingLocation.X, Prong.StagingLocation.Y);
	}
	M_StagedAttack = MoveTemp(Attack);
	M_StagedAttack.bActive = true;
	M_StagedAttack.StartedAt = Now;
	++M_SplitAttackCount;
	M_NextAttackTime = Now + Timing.Cooldown;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ATTACK player=%d kind=split prongs=%d units=%d next_in=%.0fs staging=%s refused=%s"),
	       Player, M_StagedAttack.Prongs.Num(), UnitsStaging, Timing.Cooldown, *StagingText, *Refusals);
	return true;
}

bool USkirmishScoutingComponent::TryPlanProngs(const ASkirmishEnemyController& Controller, const TArray<AActor*>& Group,
	const TArray<AActor*>& Structures, const TArray<FVector>& Locations, const TArray<int32>& TargetIndices,
	FSkirmishStagedAttack& OutAttack) const
{
	TArray<FVector> TargetLocations;
	for (const int32 TargetIndex : TargetIndices)
	{
		TargetLocations.Add(Locations[TargetIndex]);
	}
	double BaseRadius = 0.0;
	const FVector BaseCentre = SkirmishAttackPlan::GetBaseCentre(Locations, BaseRadius);
	const FVector AttackerBase = Controller.GetActorLocation();
	const TArray<double> BearingOffsets = SkirmishAttackPlan::GetStagingBearingOffsets(TargetLocations, BaseCentre,
	                                                                                   AttackerBase);
	const TArray<int32> GroupSizes = SkirmishAttackPlan::SplitGroupSizes(Group.Num(), TargetIndices.Num());
	int32 NextUnit = 0;
	for (int32 ProngIndex = 0; ProngIndex < TargetIndices.Num(); ++ProngIndex)
	{
		FSkirmishStagedProng Prong;
		Prong.Target = Structures[TargetIndices[ProngIndex]];
		Prong.TargetLocation = TargetLocations[ProngIndex];
		for (int32 UnitIndex = 0; UnitIndex < GroupSizes[ProngIndex]; ++UnitIndex)
		{
			Prong.Units.Add(Group[NextUnit++]);
		}
		const FStagingSearch Search{BaseCentre, BaseRadius, AttackerBase, BearingOffsets[ProngIndex], Prong.TargetLocation};
		if (not TryFindStagingLocation(*Group[NextUnit - 1], Search, Prong.StagingLocation))
		{
			return false;
		}
		OutAttack.Prongs.Add(MoveTemp(Prong));
	}
	return true;
}

int32 USkirmishScoutingComponent::OrderProngsToStage(FSkirmishStagedAttack& InOutAttack,
	UEnemyDirectControlComponent& DirectControl, FString& OutRefusals) const
{
	int32 UnitsStaging = 0;
	for (FSkirmishStagedProng& Prong : InOutAttack.Prongs)
	{
		// Copy before issuing commands because a command can invoke game callbacks.
		const FVector StagingLocation = Prong.StagingLocation;
		const TArray<TWeakObjectPtr<AActor>> Units = Prong.Units;
		Prong.Units.Reset();
		for (const TWeakObjectPtr<AActor>& WeakUnit : Units)
		{
			AActor* const Unit = WeakUnit.Get();
			if (IsValid(Unit) && TryOrderUnitToStagingPoint(*Unit, StagingLocation, DirectControl, OutRefusals))
			{
				Prong.Units.Add(Unit);
			}
		}
		// Refusals can leave a group too small to be an attack: its units go back and the group is dropped.
		if (Prong.Units.Num() < SkirmishAttackPlan::MinUnitsPerProng)
		{
			ReleaseStagedUnits(Prong, DirectControl);
		}
		UnitsStaging += Prong.Units.Num();
	}
	InOutAttack.Prongs.RemoveAll([](const FSkirmishStagedProng& Prong) { return Prong.Units.IsEmpty(); });
	return UnitsStaging;
}

void USkirmishScoutingComponent::UpdateStagedAttack(const ASkirmishEnemyController& Controller)
{
	UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	if (not M_StagedAttack.bActive || not IsValid(DirectControl))
	{
		return;
	}
	PruneStagedUnits(Controller, *DirectControl);
	if (M_StagedAttack.Prongs.IsEmpty())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ATTACK player=%d kind=split_assault cancelled reason=no_units_left"),
		       Controller.GetControlledPlayer());
		M_StagedAttack = FSkirmishStagedAttack();
		return;
	}
	TArray<bool> ProngsStaged;
	bool bAnyInContact = false;
	for (const FSkirmishStagedProng& Prong : M_StagedAttack.Prongs)
	{
		ProngsStaged.Add(GetIsStagedProngReady(Prong, bAnyInContact));
	}
	const ESkirmishStagingStep Step = SkirmishAttackPlan::StepStaging(
		ProngsStaged, bAnyInContact, GetWorld()->GetTimeSeconds() - M_StagedAttack.StartedAt);
	if (Step != ESkirmishStagingStep::Wait)
	{
		LaunchStagedAttack(Controller, SkirmishAttackPlan::ToString(Step));
	}
}

void USkirmishScoutingComponent::PruneStagedUnits(const ASkirmishEnemyController& Controller,
	const UEnemyDirectControlComponent& DirectControl)
{
	const USkirmishBaseDefenseComponent* const Defense = Controller.FindComponentByClass<USkirmishBaseDefenseComponent>();
	const TArray<AActor*> PoolUnits = DirectControl.GetRegisteredDirectControlUnits();
	const TArray<TWeakObjectPtr<AActor>> RetreatingUnits = DirectControl.GetRetreatGroupUnitsToExclude();
	// These units already have another owner that returns them to the pool (the defence queues the return behind its
	// own order): they only leave the prong.
	const auto IsLostToProng = [&](const TWeakObjectPtr<AActor>& WeakUnit)
	{
		AActor* const Unit = WeakUnit.Get();
		if (not RTSFunctionLibrary::RTSIsValid(Unit) || PoolUnits.Contains(Unit) || RetreatingUnits.Contains(WeakUnit))
		{
			return true;
		}
		return IsValid(Defense) && Defense->GetWasOrderedToDefendSince(Unit, M_StagedAttack.StartedAt);
	};
	for (FSkirmishStagedProng& Prong : M_StagedAttack.Prongs)
	{
		Prong.Units.RemoveAll(IsLostToProng);
	}
	M_StagedAttack.Prongs.RemoveAll([](const FSkirmishStagedProng& Prong) { return Prong.Units.IsEmpty(); });
}

bool USkirmishScoutingComponent::GetIsStagedProngReady(const FSkirmishStagedProng& Prong, bool& bInOutAnyInContact) const
{
	const double ArrivedRadiusSquared = FMath::Square(SkirmishAttackPlan::StagingArrivedRadius);
	int32 UnitsAlive = 0;
	int32 UnitsArrivedOrStopped = 0;
	for (const TWeakObjectPtr<AActor>& WeakUnit : Prong.Units)
	{
		AActor* const Unit = WeakUnit.Get();
		ICommands* const Commands = Cast<ICommands>(Unit);
		if (not IsValid(Unit) || not Commands)
		{
			continue;
		}
		++UnitsAlive;
		bInOutAnyInContact |= GetIsStagedUnitInContact(*Unit);
		const FVector UnitLocation = SkirmishUnitOrders::GetUnitLocation(*Unit);
		const bool bArrived = FVector::DistSquared2D(UnitLocation, Prong.StagingLocation) <= ArrivedRadiusSquared;
		UnitsArrivedOrStopped += (bArrived || Commands->GetIsUnitIdle()) ? 1 : 0;
	}
	return SkirmishAttackPlan::GetIsProngStaged(UnitsAlive, UnitsArrivedOrStopped);
}

void USkirmishScoutingComponent::LaunchStagedAttack(const ASkirmishEnemyController& Controller, const TCHAR* Reason)
{
	UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	if (not IsValid(DirectControl))
	{
		return;
	}
	// Taken out of the member first: an order can invoke game callbacks, and the attack is over either way.
	FSkirmishStagedAttack Attack = MoveTemp(M_StagedAttack);
	M_StagedAttack = FSkirmishStagedAttack();
	const double SecondsStaged = GetWorld()->GetTimeSeconds() - Attack.StartedAt;
	TSet<const AActor*> TargetsAttacked;
	FString TargetText;
	FString Refusals;
	int32 OrdersIssued = 0;
	for (FSkirmishStagedProng& Prong : Attack.Prongs)
	{
		const int32 ProngOrders = LaunchProng(Prong, *DirectControl, Refusals);
		const AActor* const Target = Prong.Target.Get();
		if (ProngOrders == 0 || not IsValid(Target))
		{
			continue;
		}
		TArray<AActor*> ProngUnits;
		for (const TWeakObjectPtr<AActor>& WeakUnit : Prong.Units)
		{
			if (AActor* const Unit = WeakUnit.Get(); IsValid(Unit))
			{
				ProngUnits.Add(Unit);
			}
		}
		const FKnownStructure* const Known = M_KnownStructures.Find(Prong.Target);
		TrackWave(ProngUnits, Target->GetName(), Known ? Known->LastSeenLocation : Prong.TargetLocation,
		          ESkirmishWaveJob::Assault);
		OrdersIssued += ProngOrders;
		TargetsAttacked.Add(Target);
		M_AttackTargetPlayers |= FRTSPlayers::GetPlayerBit(FRTSPlayers::GetOwningPlayerOfActor(Target));
		TargetText += FString::Printf(TEXT(" %s:%d"), *Target->GetName(), ProngOrders);
	}
	M_AttackOrderCount += OrdersIssued;
	M_SplitAssaultCount += OrdersIssued > 0 ? 1 : 0;
	M_LargestSplitAssaultTargetCount = FMath::Max(M_LargestSplitAssaultTargetCount, TargetsAttacked.Num());
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_ATTACK player=%d kind=split_assault reason=%s prongs=%d targets=%d units=%d staged_for=%.0fs at=%s refused=%s"),
	       Controller.GetControlledPlayer(), Reason, Attack.Prongs.Num(), TargetsAttacked.Num(), OrdersIssued,
	       SecondsStaged, *TargetText, *Refusals);
}

int32 USkirmishScoutingComponent::LaunchProng(FSkirmishStagedProng& Prong, UEnemyDirectControlComponent& DirectControl,
	FString& OutRefusals)
{
	// A group whose structure fell while it gathered goes at the nearest one still known.
	AActor* Target = Prong.Target.Get();
	const FKnownStructure* Observation = IsValid(Target) ? M_KnownStructures.Find(Prong.Target) : nullptr;
	if (not Observation)
	{
		Observation = FindNearestKnownStructure(Prong.StagingLocation, Target);
	}
	Prong.Target = Observation ? Target : nullptr;
	// Copy the snapshot before issuing commands because a command can invoke game callbacks.
	const bool bHasTarget = Observation != nullptr;
	const FVector TargetLocation = bHasTarget ? Observation->LastSeenLocation : FVector::ZeroVector;
	const TWeakObjectPtr<AActor> VisibleTarget = bHasTarget && Observation->bCurrentlyVisible ? Target : nullptr;
	const TArray<TWeakObjectPtr<AActor>> Units = Prong.Units;
	int32 OrdersIssued = 0;
	for (const TWeakObjectPtr<AActor>& WeakUnit : Units)
	{
		AActor* const Unit = WeakUnit.Get();
		if (not IsValid(Unit))
		{
			continue;
		}
		const ESkirmishOrderResult Result = bHasTarget
			                                    ? SkirmishUnitOrders::IssueAttackOnTarget(
				                                    *Unit, VisibleTarget.Get(), TargetLocation,
				                                    SkirmishScoutingConstants::StructureProjectionExtent)
			                                    : ESkirmishOrderResult::CommandRefused;
		const bool bOrderIssued = Result == ESkirmishOrderResult::Issued;
		// The one way out of a prong: back to the pool, behind the attack order when it has one.
		ReturnUnitToBlackboard(*Unit, DirectControl, bOrderIssued);
		OrdersIssued += bOrderIssued ? 1 : 0;
		if (not bOrderIssued)
		{
			OutRefusals += FString::Printf(TEXT(" %s:%s"), *Unit->GetName(),
			                               bHasTarget ? SkirmishUnitOrders::ToString(Result) : TEXT("no_target"));
		}
	}
	return OrdersIssued;
}

const USkirmishScoutingComponent::FKnownStructure* USkirmishScoutingComponent::FindNearestKnownStructure(
	const FVector& From, AActor*& OutStructure) const
{
	const FKnownStructure* BestObservation = nullptr;
	double BestDistanceSquared = TNumericLimits<double>::Max();
	for (const auto& Entry : M_KnownStructures)
	{
		AActor* const Target = Entry.Key.Get();
		const double DistanceSquared = FVector::DistSquared2D(From, Entry.Value.LastSeenLocation);
		if (IsValid(Target) && DistanceSquared < BestDistanceSquared)
		{
			BestDistanceSquared = DistanceSquared;
			BestObservation = &Entry.Value;
			OutStructure = Target;
		}
	}
	return BestObservation;
}

bool USkirmishScoutingComponent::GetHasAttackGroupReady(const ASkirmishEnemyController& Controller,
	const int32 MinimumUnits, const TCHAR* Kind)
{
	const UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	if (not IsValid(DirectControl))
	{
		return false;
	}
	if (CountFreeUnits(*DirectControl, Controller.GetControlledPlayer()) >= MinimumUnits)
	{
		return true;
	}
	LogAttackWait(Controller, *DirectControl, Kind, MinimumUnits);
	return false;
}

int32 USkirmishScoutingComponent::OrderGroup(const TArray<AActor*>& Group, UEnemyDirectControlComponent& DirectControl,
	const TWeakObjectPtr<AActor> VisibleTarget, const FVector& Location, const double ProjectionExtent,
	FString& OutRefusals) const
{
	int32 OrdersIssued = 0;
	for (AActor* Unit : Group)
	{
		if (not IsValid(Unit))
		{
			continue;
		}
		const ESkirmishOrderResult Result = TryIssueAttackOrder(*Unit, VisibleTarget.Get(), Location, ProjectionExtent);
		const bool bOrderIssued = Result == ESkirmishOrderResult::Issued;
		ReturnUnitToBlackboard(*Unit, DirectControl, bOrderIssued);
		OrdersIssued += bOrderIssued ? 1 : 0;
		if (not bOrderIssued)
		{
			OutRefusals += FString::Printf(TEXT(" %s:%s"), *Unit->GetName(), SkirmishUnitOrders::ToString(Result));
		}
	}
	return OrdersIssued;
}

bool USkirmishScoutingComponent::TryApplyWaveSaving(const ASkirmishEnemyController& Controller,
	FSkirmishAttackTiming& InOutTiming)
{
	const FWaveSavingRule Rule = GetWaveSavingRule(Controller.GetPersonality());
	const bool bWasActive = M_Massing.bActive;
	const double Now = GetWorld()->GetTimeSeconds();
	const EWaveSavingStep Step = StepWaveSaving(M_Massing, Rule, M_WavesSent, FMath::FRand(),
	                                            FMath::RandRange(MinWavesSaved, Rule.MaxWavesSaved), Now, InOutTiming);
	if (Step == EWaveSavingStep::Send)
	{
		return true;
	}
	M_NextAttackTime = Now + InOutTiming.Cooldown;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_WAVE_SAVING player=%d %s held=%d of=%d next_in=%.0fs"),
	       Controller.GetControlledPlayer(), bWasActive ? TEXT("hold") : TEXT("start"), M_Massing.WavesHeld,
	       M_Massing.WavesToSave, InOutTiming.Cooldown);
	return false;
}

void USkirmishScoutingComponent::OnWaveSent(const ASkirmishEnemyController& Controller,
	const FSkirmishAttackTiming& Timing)
{
	++M_WavesSent;
	OnJudgedWaveSent();
	if (not M_Massing.bActive)
	{
		return;
	}
	++M_MassedAttackCount;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_WAVE_SAVING player=%d released waves=%d group=%d-%d"),
	       Controller.GetControlledPlayer(), M_Massing.WavesToSave, Timing.Minimum, Timing.Maximum);
	M_Massing = FSkirmishAttackMassing();
}

void USkirmishScoutingComponent::InitSearchSpots(const ASkirmishEnemyController& Controller)
{
	bM_SearchSpotsInitialised = true;
	if (FCoopEnemyPolicy::AppliesTo(this))
	{
		bM_IsLobbyMatch = true;
		for (const FVector& Start : FCoopEnemyPolicy::Active->Starts())
		{
			M_SearchSpots.Add({Start});
		}
		return;
	}
	const USkirmishMatchSubsystem* const Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
	if (not IsValid(Match) || not Match->GetIsSkirmishMatchRunning())
	{
		return;
	}
	bM_IsLobbyMatch = true;
	for (const FVector& Location : Match->GetStartLocationsToSearch(Controller.GetControlledPlayer()))
	{
		M_SearchSpots.Add({Location});
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SEARCH player=%d spot=(%.0f,%.0f)"),
		       Controller.GetControlledPlayer(), Location.X, Location.Y);
	}
}

void USkirmishScoutingComponent::MarkSeenSearchSpots(const TFunctionRef<bool(const FVector&)> IsSeen)
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (FSearchSpot& Spot : M_SearchSpots)
	{
		const bool bDue = not Spot.bChecked || Now - Spot.CheckedAt >= SkirmishScoutingConstants::SpotRecheckSeconds;
		if (not bDue || not IsSeen(Spot.Location))
		{
			continue;
		}
		Spot.bChecked = true;
		Spot.CheckedAt = Now;
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SEARCH player=%d checked=(%.0f,%.0f) known_structures=%d"),
		       FRTSPlayers::GetOwningPlayerOfActor(GetOwner()), Spot.Location.X, Spot.Location.Y,
		       M_KnownStructures.Num());
	}
}

bool USkirmishScoutingComponent::TryGetSearchSpot(const FVector& From, FVector& OutLocation) const
{
	const double Now = GetWorld()->GetTimeSeconds();
	double BestDistanceSquared = TNumericLimits<double>::Max();
	bool bFound = false;
	for (const FSearchSpot& Spot : M_SearchSpots)
	{
		const bool bDue = not Spot.bChecked || Now - Spot.CheckedAt >= SkirmishScoutingConstants::SpotRecheckSeconds;
		const double DistanceSquared = FVector::DistSquared2D(From, Spot.Location);
		if (bDue && DistanceSquared < BestDistanceSquared)
		{
			BestDistanceSquared = DistanceSquared;
			OutLocation = Spot.Location;
			bFound = true;
		}
	}
	return bFound;
}

bool USkirmishScoutingComponent::DispatchSearchPatrol(const ASkirmishEnemyController& Controller,
	const FSkirmishAttackTiming& Timing)
{
	UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	if (not IsValid(DirectControl))
	{
		return false;
	}
	TArray<AActor*> Group;
	if (not SkirmishUnitOrders::TryTakeGroupFromPool(*DirectControl, Controller.GetControlledPlayer(), Timing.Minimum,
	                                                 Timing.Maximum, Group, GetShouldKeepRaidersBack(Controller)))
	{
		LogAttackWait(Controller, *DirectControl, TEXT("search"), Timing.Minimum);
		return false;
	}
	using namespace SkirmishScoutingConstants;
	FVector Destination = FVector::ZeroVector;
	const TCHAR* Source = TEXT("start");
	bool bHasDestination = TryGetSearchSpot(Controller.GetActorLocation(), Destination);
	if (not bHasDestination)
	{
		Source = TEXT("explore");
		bHasDestination = TryPickExplorationPoint(*Group[0], PatrolExploreRadius, PatrolExploreMinimumDistance, Destination);
	}
	FString Refusals = bHasDestination ? FString() : FString(TEXT(" no_destination"));
	int32 OrdersIssued = 0;
	if (bHasDestination)
	{
		OrdersIssued = OrderGroup(Group, *DirectControl, nullptr, Destination, SpotProjectionExtent, Refusals);
	}
	else
	{
		// Without a destination every unit of the group goes straight back to the pool.
		DirectControl->RegisterDirectControlUnits(Group);
	}
	if (OrdersIssued == 0)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ATTACK player=%d kind=search failed source=%s picked=%d refused=%s"),
		       Controller.GetControlledPlayer(), Source, Group.Num(), *Refusals);
		return false;
	}
	if (FCString::Strcmp(Source, TEXT("explore")) == 0)
	{
		RememberDestination(Destination);
	}
	++M_SearchPatrolCount;
	M_NextAttackTime = GetWorld()->GetTimeSeconds() + Timing.Cooldown;
	TrackWave(Group, FString::Printf(TEXT("search_%s"), Source), Destination, ESkirmishWaveJob::Assault);
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_ATTACK player=%d kind=search source=%s units=%d dest=(%.0f,%.0f) next_in=%.0fs refused=%s"),
	       Controller.GetControlledPlayer(), Source, OrdersIssued, Destination.X, Destination.Y, Timing.Cooldown, *Refusals);
	return true;
}

void USkirmishScoutingComponent::LogAttackWait(const ASkirmishEnemyController& Controller,
	const UEnemyDirectControlComponent& DirectControl, const TCHAR* Kind, const int32 UnitsNeeded)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < M_NextWaitLogTime)
	{
		return;
	}
	M_NextWaitLogTime = Now + SkirmishScoutingConstants::WaitLogIntervalSeconds;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ATTACK_WAIT player=%d kind=%s idle=%d need=%d known_structures=%d"),
	       Controller.GetControlledPlayer(), Kind, CountFreeUnits(DirectControl, Controller.GetControlledPlayer()),
	       UnitsNeeded, M_KnownStructures.Num());
}

uint8 USkirmishScoutingComponent::GetKnownHostilePlayersMask() const
{
	uint8 KnownPlayers = 0;
	for (const auto& Entry : M_KnownStructures)
	{
		const AActor* const Structure = Entry.Key.Get();
		if (IsValid(Structure))
		{
			KnownPlayers |= FRTSPlayers::GetPlayerBit(FRTSPlayers::GetOwningPlayerOfActor(Structure));
		}
	}
	return KnownPlayers;
}

void USkirmishScoutingComponent::ObserveStructures(const UGameUnitManager& UnitManager, const int32 Player)
{
	const uint8 HostilePlayers = FRTSPlayers::GetActiveHostileMask(Player);
	TArray<FScoutVision> Vision;
	for (const ASquadUnit* Soldier : UnitManager.GetSquadUnitsOfPlayerView(Player))
	{
		AddVision(Soldier, Vision);
	}
	for (const ATankMaster* Tank : UnitManager.GetTanksOfPlayerView(Player))
	{
		AddVision(Tank, Vision);
	}
	for (auto It = M_KnownStructures.CreateIterator(); It; ++It)
	{
		const AActor* const Structure = It.Key().Get();
		if (not IsValid(Structure) ||
			not FRTSPlayers::IsPlayerInMask(FRTSPlayers::GetOwningPlayerOfActor(Structure), HostilePlayers))
		{
			It.RemoveCurrent();
			continue;
		}
		It.Value().bCurrentlyVisible = false;
	}
	const auto Observe = [this, &Vision](AActor* Structure, const bool bDeployed)
	{
		if (not IsValid(Structure) || not IsInVision(Structure->GetActorLocation(), Vision))
		{
			return;
		}
		if (not bDeployed)
		{
			M_KnownStructures.Remove(Structure);
			return;
		}
		const ABuildingExpansion* const Expansion = Cast<ABuildingExpansion>(Structure);
		const float DefenseValue = IsValid(Expansion)
			                           ? SkirmishAttackJudgement::GetDefenseValue(Expansion->GetAllWeapons().Num())
			                           : 0.f;
		M_KnownStructures.Add(Structure, {Structure->GetActorLocation(), true, DefenseValue});
	};
	const auto IsSeen = [&Vision](const FVector& Location)
	{
		return IsInVision(Location, Vision);
	};

	ForgetStaleHostileUnits();
	for (int32 Opponent = RTSPlayers::HumanPlayer; Opponent <= RTSPlayers::MaxPlayers; ++Opponent)
	{
		if (not FRTSPlayers::IsPlayerInMask(Opponent, HostilePlayers))
		{
			continue;
		}
		ObserveHostileUnits(UnitManager, Opponent, IsSeen);
		for (ABuildingExpansion* Expansion : UnitManager.GetPlayerBxps(Opponent))
		{
			Observe(Expansion, true);
		}
		for (ATankMaster* Tank : UnitManager.GetTanksOfPlayerView(Opponent))
		{
			if (ANomadicVehicle* Nomad = Cast<ANomadicVehicle>(Tank))
			{
				Observe(Nomad, Nomad->IsBuildingAbleToExpand());
			}
		}
	}
	MarkSeenSearchSpots([&Vision](const FVector& Location)
	{
		return IsSearchSpotSeen(Location, Vision);
	});
}

void USkirmishScoutingComponent::DispatchScout(const ASkirmishEnemyController& Controller)
{
	AActor* const ActiveScout = M_ActiveScout.Get();
	ICommands* const ActiveCommands = Cast<ICommands>(ActiveScout);
	if (ActiveCommands && not ActiveCommands->GetIsUnitIdle())
	{
		return;
	}
	UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	if (not IsValid(DirectControl))
	{
		return;
	}
	const int32 Player = Controller.GetControlledPlayer();
	const uint8 ActiveHostiles = FRTSPlayers::GetActiveHostileMask(Player);
	const uint8 KnownHostiles = GetKnownHostilePlayersMask();
	if (not ShouldDispatchScout(ActiveHostiles, KnownHostiles, M_ScoutMoveCount > 0,
		CountFreeUnits(*DirectControl, Player), GetAttackTiming(Controller).Minimum))
	{
		return;
	}
	constexpr int32 ScoutGroupSize = 1;
	TArray<AActor*> Group;
	if (not SkirmishUnitOrders::TryTakeGroupFromPool(*DirectControl, Player, ScoutGroupSize, ScoutGroupSize, Group))
	{
		return;
	}
	AActor& Scout = *Group[0];
	const bool bOrderIssued = TryIssueScoutMove(Scout);
	ReturnUnitToBlackboard(Scout, *DirectControl, bOrderIssued);
	if (bOrderIssued)
	{
		M_ActiveScout = &Scout;
		++M_ScoutMoveCount;
	}
}

bool USkirmishScoutingComponent::TryIssueScoutMove(AActor& Scout)
{
	UWorld* const World = GetWorld();
	const ANavigationData* const NavData = GetGroundNavigation(World, Scout);
	ICommands* const Commands = Cast<ICommands>(&Scout);
	if (not IsValid(World) || not IsValid(NavData) || not Commands || not SkirmishUnitOrders::GetIsFreeForOrders(Scout))
	{
		return false;
	}
	using namespace SkirmishScoutingConstants;
	const FVector Origin = SkirmishUnitOrders::GetUnitLocation(Scout);
	FVector Destination = FVector::ZeroVector;
	bool bToSearchSpot = false;
	FVector Spot;
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	FNavLocation ProjectedSpot;
	if (TryGetSearchSpot(Origin, Spot) && IsValid(Navigation) && Navigation->ProjectPointToNavigation(
		Spot, ProjectedSpot, FVector(SpotProjectionExtent), NavData))
	{
		Destination = ProjectedSpot.Location;
		bToSearchSpot = true;
	}
	else if (not TryPickExplorationPoint(Scout, ScoutExploreRadius, ScoutExploreMinimumDistance, Destination))
	{
		return false;
	}
	if ((FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->Order(Scout,Destination,true))
		|| Commands->MoveToLocation(Destination, true, (Destination - Origin).Rotation()) != ECommandQueueError::NoError)
	{
		return false;
	}
	RememberDestination(Destination);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SCOUT player=%d unit=%s source=%s dest=(%.0f,%.0f)"),
	       FRTSPlayers::GetOwningPlayerOfActor(&Scout), *Scout.GetName(), bToSearchSpot ? TEXT("start") : TEXT("explore"),
	       Destination.X, Destination.Y);
	return true;
}

bool USkirmishScoutingComponent::TryPickExplorationPoint(AActor& Unit, const float Radius, const double MinimumDistance,
	FVector& OutPoint) const
{
	UWorld* const World = GetWorld();
	const ANavigationData* const NavData = GetGroundNavigation(World, Unit);
	if (not IsValid(World) || not IsValid(NavData))
	{
		return false;
	}
	constexpr int32 SampleCount = 12;
	const FVector Origin = SkirmishUnitOrders::GetUnitLocation(Unit);
	// A map without a landscape has only its navmesh to go by.
	const bool bHasLandscape = static_cast<bool>(TActorIterator<ALandscapeProxy>(World));
	double BestScore = FMath::Square(MinimumDistance);
	bool bFoundDestination = false;
	for (int32 Sample = 0; Sample < SampleCount; ++Sample)
	{
		FNavLocation Candidate;
		if (not NavData->GetRandomReachablePointInRadius(Origin, Radius, Candidate)
			|| (bHasLandscape && not GetIsScoutPointOnLandscape(*World, Candidate.Location)))
		{
			continue;
		}
		double Score = FVector::DistSquared2D(Origin, Candidate.Location);
		for (const FVector& Previous : M_RecentScoutDestinations)
		{
			Score = FMath::Min(Score, FVector::DistSquared2D(Previous, Candidate.Location));
		}
		if (Score > BestScore)
		{
			BestScore = Score;
			OutPoint = Candidate.Location;
			bFoundDestination = true;
		}
	}
	return bFoundDestination;
}

void USkirmishScoutingComponent::RememberDestination(const FVector& Destination)
{
	constexpr int32 RememberedDestinations = 6;
	M_RecentScoutDestinations.Add(Destination);
	if (M_RecentScoutDestinations.Num() > RememberedDestinations)
	{
		M_RecentScoutDestinations.RemoveAt(0);
	}
}

bool USkirmishScoutingComponent::DispatchAttack(const ASkirmishEnemyController& Controller, AActor& Target,
	const FKnownStructure& Observation, const FSkirmishAttackTiming& Timing)
{
	UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	if (not IsValid(DirectControl))
	{
		return false;
	}
	const int32 TargetPlayer = FRTSPlayers::GetOwningPlayerOfActor(&Target);
	// Copy the snapshot before issuing commands because a command can invoke game callbacks.
	const FVector LastSeenLocation = Observation.LastSeenLocation;
	TWeakObjectPtr<AActor> VisibleTarget;
	if (Observation.bCurrentlyVisible)
	{
		VisibleTarget = &Target;
	}
	const FString TargetName = Target.GetName();
	TArray<AActor*> Group;
	if (not SkirmishUnitOrders::TryTakeGroupFromPool(*DirectControl, Controller.GetControlledPlayer(), Timing.Minimum,
	                                                 Timing.Maximum, Group, GetShouldKeepRaidersBack(Controller)))
	{
		LogAttackWait(Controller, *DirectControl, TEXT("structure"), Timing.Minimum);
		return false;
	}
	FString Refusals;
	const int32 OrdersIssued = OrderGroup(Group, *DirectControl, VisibleTarget, LastSeenLocation,
	                                      SkirmishScoutingConstants::StructureProjectionExtent, Refusals);
	if (OrdersIssued == 0)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ATTACK player=%d kind=structure failed target=%s picked=%d refused=%s"),
		       Controller.GetControlledPlayer(), *TargetName, Group.Num(), *Refusals);
		return false;
	}
	M_AttackOrderCount += OrdersIssued;
	M_AttackTargetPlayers |= FRTSPlayers::GetPlayerBit(TargetPlayer);
	M_NextAttackTime = GetWorld()->GetTimeSeconds() + Timing.Cooldown;
	TrackWave(Group, TargetName, LastSeenLocation, ESkirmishWaveJob::Assault);
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_ATTACK player=%d kind=structure target=%s visible=%d units=%d at=(%.0f,%.0f) next_in=%.0fs refused=%s"),
	       Controller.GetControlledPlayer(), *TargetName, VisibleTarget.IsValid() ? 1 : 0, OrdersIssued,
	       LastSeenLocation.X, LastSeenLocation.Y, Timing.Cooldown, *Refusals);
	return true;
}

ESkirmishOrderResult USkirmishScoutingComponent::TryIssueAttackOrder(AActor& Unit, AActor* VisibleTarget,
	const FVector& LastSeenLocation, const double ProjectionExtent) const
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	if (not Commands)
	{
		return ESkirmishOrderResult::NoCommandInterface;
	}
	if (not SkirmishUnitOrders::GetIsFreeForOrders(Unit))
	{
		return ESkirmishOrderResult::UnitBusy;
	}
	if (not Commands->HasAbility(EAbilityID::IdAttack))
	{
		return ESkirmishOrderResult::CannotAttack;
	}
	return SkirmishUnitOrders::IssueAttackOnTarget(Unit, VisibleTarget, LastSeenLocation, ProjectionExtent);
}


#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishScoutVisionTest, "RTS.Skirmish.Scouting.ObservesFromOwnUnits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishScoutVisionTest::RunTest(const FString& Parameters)
{
	constexpr double ScoutRange = 1000.0;
	const FVector ScoutLocation(2000.0, 1000.0, 50.0);
	const FVector HomeLocation(300.0, 400.0, 50.0);
	const FVector EnemyBaseLocation(2900.0, 1000.0, 200.0);
	const TArray<FScoutVision> HomeVision = {{HomeLocation, FMath::Square(ScoutRange)}};
	const TArray<FScoutVision> ScoutVision = {{ScoutLocation, FMath::Square(ScoutRange)}};
	TestFalse(TEXT("A base beyond the home units remains undiscovered"), IsInVision(EnemyBaseLocation, HomeVision));
	TestTrue(TEXT("A moving scout can bring that base into vision"), IsInVision(EnemyBaseLocation, ScoutVision));
	TestFalse(TEXT("Another side with no observers cannot see the same base"), IsInVision(EnemyBaseLocation, {}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishFrontierScoutingTest, "RTS.Skirmish.Scouting.ReservesAttackGroup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishFrontierScoutingTest::RunTest(const FString& Parameters)
{
	const uint8 FirstHostile = FRTSPlayers::GetPlayerBit(RTSPlayers::HumanPlayer);
	const uint8 SecondHostile = FRTSPlayers::GetPlayerBit(RTSPlayers::MaxPlayers);
	const uint8 ActiveHostiles = FirstHostile | SecondHostile;
	constexpr int32 MinimumAttackGroup = 2;
	TestFalse(TEXT("No scouting without an active hostile"), ShouldDispatchScout(0, 0, false, 3, MinimumAttackGroup));
	TestFalse(TEXT("No scouting without an idle unit"), ShouldDispatchScout(ActiveHostiles, 0, false, 0,
		MinimumAttackGroup));
	TestTrue(TEXT("A first scout can explore with just one unit"), ShouldDispatchScout(ActiveHostiles, 0, false, 1,
		MinimumAttackGroup));
	TestFalse(TEXT("A known base takes priority when only an attack group is available"),
		ShouldDispatchScout(ActiveHostiles, FirstHostile, true, MinimumAttackGroup, MinimumAttackGroup));
	TestFalse(TEXT("The first scout also preserves an attack group when a base is already known"),
		ShouldDispatchScout(ActiveHostiles, FirstHostile, false, MinimumAttackGroup, MinimumAttackGroup));
	TestTrue(TEXT("A spare unit can look for a second active hostile"),
		ShouldDispatchScout(ActiveHostiles, FirstHostile, true, MinimumAttackGroup + 1, MinimumAttackGroup));
	TestFalse(TEXT("Frontier scouting stops after observing a base for every active hostile"),
		ShouldDispatchScout(ActiveHostiles, ActiveHostiles, true, MinimumAttackGroup + 1, MinimumAttackGroup));
	TestTrue(TEXT("An inactive opponent's cached base cannot satisfy exploration"),
		ShouldDispatchScout(SecondHostile, FirstHostile, true, 1, MinimumAttackGroup));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishWaveSavingTest, "RTS.Skirmish.Scouting.WaveSaving",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishWaveSavingTest::RunTest(const FString& Parameters)
{
	const FWaveSavingRule Balanced = GetWaveSavingRule(ESkirmishPersonality::Balanced);
	const FWaveSavingRule Steamroller = GetWaveSavingRule(ESkirmishPersonality::Steamroller);
	const FAttackTiming BalancedTiming{2, 6, 30.0};
	const FAttackTiming SteamrollerTiming{6, 14, 45.0};
	constexpr float AlwaysStart = 0.f;
	constexpr float NeverStart = 1.f;
	constexpr int32 RollThree = 3;

	FSkirmishAttackMassing State;
	FAttackTiming Timing = BalancedTiming;
	TestTrue(TEXT("The first attack never saves waves"),
		StepWaveSaving(State, Balanced, 0, AlwaysStart, RollThree, 0.0, Timing) == EWaveSavingStep::Send
		&& not State.bActive && Timing.Minimum == 2);
	TestTrue(TEXT("A roll above the chance sends a normal wave"),
		StepWaveSaving(State, Balanced, 1, NeverStart, RollThree, 0.0, Timing) == EWaveSavingStep::Send
		&& not State.bActive && Timing.Maximum == 6);

	// Balanced, three waves: two holds, then one attack three groups big.
	TestTrue(TEXT("Saving starts by holding the wave"),
		StepWaveSaving(State, Balanced, 1, AlwaysStart, RollThree, 10.0, Timing) == EWaveSavingStep::Hold);
	TestTrue(TEXT("The second of three waves is held too"),
		StepWaveSaving(State, Balanced, 1, AlwaysStart, RollThree, 40.0, Timing) == EWaveSavingStep::Hold);
	TestTrue(TEXT("The third wave goes as one group of three waves"),
		StepWaveSaving(State, Balanced, 1, AlwaysStart, RollThree, 70.0, Timing) == EWaveSavingStep::Send
		&& Timing.Minimum == 6 && Timing.Maximum == 18);

	// Steamroller saves at most two waves even when three are rolled.
	State = FSkirmishAttackMassing();
	Timing = SteamrollerTiming;
	TestTrue(TEXT("Steamroller holds one wave"),
		StepWaveSaving(State, Steamroller, 2, AlwaysStart, RollThree, 10.0, Timing) == EWaveSavingStep::Hold
		&& State.WavesToSave == 2);
	TestTrue(TEXT("Steamroller then sends two of its waves together"),
		StepWaveSaving(State, Steamroller, 2, AlwaysStart, RollThree, 55.0, Timing) == EWaveSavingStep::Send
		&& Timing.Minimum == 12 && Timing.Maximum == 28);

	// Without enough idle units the saved group waits, then goes with a normal minimum after the grace time.
	Timing = SteamrollerTiming;
	StepWaveSaving(State, Steamroller, 2, AlwaysStart, RollThree, 55.0 + 2.0 * 45.0, Timing);
	TestTrue(TEXT("Past the grace time the saved group needs only a normal minimum"),
		Timing.Minimum == 6 && Timing.Maximum == 28);
	return true;
}
#endif
