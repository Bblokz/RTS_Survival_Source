#include "SkirmishScoutingComponent.h"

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
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitGroundRecovery/RTSUnitGroundRecovery.h"
#include "EngineUtils.h"
#include "LandscapeProxy.h"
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

	// While the base is under attack its free units belong to the defence, not to a wave or a scout run.
	bool GetIsBaseUnderAttack(const ASkirmishEnemyController& Controller)
	{
		const USkirmishBaseDefenseComponent* const BaseDefense = Controller.FindComponentByClass<USkirmishBaseDefenseComponent>();
		return IsValid(BaseDefense) && BaseDefense->GetIsBaseUnderAttack();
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
	if (GetIsBaseUnderAttack(*Controller))
	{
		return;
	}
	DispatchScout(*Controller);
	if (GetWorld()->GetTimeSeconds() < M_NextAttackTime)
	{
		return;
	}
	AActor* BestTarget = nullptr;
	const FKnownStructure* const BestObservation = FindNearestKnownStructure(Controller->GetActorLocation(), BestTarget);
	const bool bHasTarget = BestObservation && IsValid(BestTarget);
	if (not bHasTarget && not bM_IsLobbyMatch)
	{
		return;
	}
	FAttackTiming Timing = GetAttackTiming(*Controller);
	// Wave saving is rolled per wave that could go: a side still short of units just waits for them.
	if (not M_Massing.bActive
		&& not GetHasAttackGroupReady(*Controller, Timing.Minimum, bHasTarget ? TEXT("structure") : TEXT("search")))
	{
		return;
	}
	if (bM_IsLobbyMatch && not TryApplyWaveSaving(*Controller, Timing))
	{
		return;
	}
	const bool bSent = bHasTarget
		                   ? DispatchAttack(*Controller, *BestTarget, *BestObservation, Timing)
		                   : DispatchSearchPatrol(*Controller, Timing);
	if (bSent)
	{
		OnWaveSent(*Controller, Timing);
	}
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
	                                                 Timing.Maximum, Group))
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
		M_KnownStructures.Add(Structure, {Structure->GetActorLocation(), true});
	};

	for (int32 Opponent = RTSPlayers::HumanPlayer; Opponent <= RTSPlayers::MaxPlayers; ++Opponent)
	{
		if (not FRTSPlayers::IsPlayerInMask(Opponent, HostilePlayers))
		{
			continue;
		}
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
	if (Commands->MoveToLocation(Destination, true, (Destination - Origin).Rotation()) != ECommandQueueError::NoError)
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
	                                                 Timing.Maximum, Group))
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
	constexpr bool bSetUnitToIdle = true;
	if (IsValid(VisibleTarget) && Commands->AttackActor(VisibleTarget, bSetUnitToIdle) == ECommandQueueError::NoError)
	{
		return ESkirmishOrderResult::Issued;
	}
	return SkirmishUnitOrders::IssueAttackMove(Unit, LastSeenLocation, ProjectionExtent);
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
