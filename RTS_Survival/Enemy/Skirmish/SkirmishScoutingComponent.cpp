#include "SkirmishScoutingComponent.h"

#include "SkirmishEnemyController.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyTrainedUnitStandSpots.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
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

	template <typename Action>
	void ForEachPickedUnit(const FBlackboardIdleUnitsResult& Units, Action ProcessUnit)
	{
		for (ASquadController* Squad : Units.SquadControllers)
		{
			if (IsValid(Squad))
			{
				ProcessUnit(*Squad);
			}
		}
		for (ATankMaster* Tank : Units.TankMasters)
		{
			if (IsValid(Tank))
			{
				ProcessUnit(*Tank);
			}
		}
	}

	struct FAttackTiming
	{
		int32 Minimum;
		int32 Maximum;
		double Cooldown;
	};

	FAttackTiming GetAttackTiming(const ASkirmishEnemyController& Controller)
	{
		if (Controller.GetBuildFocus() == ESkirmishBuildFocus::Turtle)
		{
			return {5, 9, 60.0};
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

	int32 CountIdleUnits(const UEnemyDirectControlComponent& DirectControl, const int32 Player)
	{
		const TArray<AActor*> Candidates = DirectControl.GetRegisteredDirectControlUnits();
		int32 IdleCount = 0;
		for (AActor* Candidate : Candidates)
		{
			ICommands* const Commands = Cast<ICommands>(Candidate);
			if (Commands && Commands->GetIsUnitIdle() && FRTSPlayers::GetOwningPlayerOfActor(Candidate) == Player)
			{
				++IdleCount;
			}
		}
		return IdleCount;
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
	ObserveStructures(*UnitManager, Controller->GetControlledPlayer());
	DispatchScout(*Controller);
	if (GetWorld()->GetTimeSeconds() < M_NextAttackTime)
	{
		return;
	}
	const FKnownStructure* BestObservation = nullptr;
	AActor* BestTarget = nullptr;
	double BestDistanceSquared = TNumericLimits<double>::Max();
	for (const auto& Entry : M_KnownStructures)
	{
		AActor* const Target = Entry.Key.Get();
		const double DistanceSquared = FVector::DistSquared2D(Controller->GetActorLocation(),
			Entry.Value.LastSeenLocation);
		if (IsValid(Target) && DistanceSquared < BestDistanceSquared)
		{
			BestDistanceSquared = DistanceSquared;
			BestObservation = &Entry.Value;
			BestTarget = Target;
		}
	}
	if (BestObservation && IsValid(BestTarget))
	{
		DispatchAttack(*Controller, *BestTarget, *BestObservation);
	}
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
		CountIdleUnits(*DirectControl, Player), GetAttackTiming(Controller).Minimum))
	{
		return;
	}
	constexpr int32 ScoutGroupSize = 1;
	const FBlackboardIdleUnitsResult Pick = DirectControl->PreferNoHazmats_PickRandomMinMax(ScoutGroupSize, ScoutGroupSize);
	ForEachPickedUnit(Pick, [this, &Controller, DirectControl](AActor& Unit)
	{
		if (FRTSPlayers::GetOwningPlayerOfActor(&Unit) != Controller.GetControlledPlayer())
		{
			return;
		}
		const bool bOrderIssued = TryIssueScoutMove(Unit);
		ReturnUnitToBlackboard(Unit, *DirectControl, bOrderIssued);
		if (bOrderIssued)
		{
			M_ActiveScout = &Unit;
			++M_ScoutMoveCount;
		}
	});
}

bool USkirmishScoutingComponent::TryIssueScoutMove(AActor& Scout)
{
	UWorld* const World = GetWorld();
	const ANavigationData* const NavData = GetGroundNavigation(World, Scout);
	ICommands* const Commands = Cast<ICommands>(&Scout);
	if (not IsValid(World) || not IsValid(NavData) || not Commands || not Commands->GetIsUnitIdle())
	{
		return false;
	}
	constexpr float ScoutRadius = 16000.f;
	constexpr int32 SampleCount = 12;
	constexpr double MinimumDistance = 2500.0;
	const FVector Origin = Scout.GetActorLocation();
	// A map without a landscape has only its navmesh to go by.
	const bool bHasLandscape = static_cast<bool>(TActorIterator<ALandscapeProxy>(World));
	FNavLocation Destination;
	double BestScore = FMath::Square(MinimumDistance);
	bool bFoundDestination = false;
	for (int32 Sample = 0; Sample < SampleCount; ++Sample)
	{
		FNavLocation Candidate;
		if (not NavData->GetRandomReachablePointInRadius(Origin, ScoutRadius, Candidate)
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
			Destination = Candidate;
			bFoundDestination = true;
		}
	}
	if (not bFoundDestination || Commands->MoveToLocation(Destination.Location, true,
		(Destination.Location - Origin).Rotation()) != ECommandQueueError::NoError)
	{
		return false;
	}

	constexpr int32 RememberedDestinations = 6;
	M_RecentScoutDestinations.Add(Destination.Location);
	if (M_RecentScoutDestinations.Num() > RememberedDestinations)
	{
		M_RecentScoutDestinations.RemoveAt(0);
	}
	return true;
}

void USkirmishScoutingComponent::DispatchAttack(const ASkirmishEnemyController& Controller, AActor& Target,
	const FKnownStructure& Observation)
{
	UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	if (not IsValid(DirectControl))
	{
		return;
	}
	const FAttackTiming Timing = GetAttackTiming(Controller);
	const int32 TargetPlayer = FRTSPlayers::GetOwningPlayerOfActor(&Target);
	const FBlackboardIdleUnitsResult Pick = DirectControl->PreferNoHazmats_PickRandomMinMax(Timing.Minimum, Timing.Maximum);
	// Copy the snapshot before issuing commands because a command can invoke game callbacks.
	const FVector LastSeenLocation = Observation.LastSeenLocation;
	TWeakObjectPtr<AActor> VisibleTarget;
	if (Observation.bCurrentlyVisible)
	{
		VisibleTarget = &Target;
	}
	const int32 PreviousOrderCount = M_AttackOrderCount;
	ForEachPickedUnit(Pick, [this, &Controller, DirectControl, VisibleTarget, LastSeenLocation](AActor& Unit)
	{
		if (FRTSPlayers::GetOwningPlayerOfActor(&Unit) != Controller.GetControlledPlayer())
		{
			return;
		}
		const bool bOrderIssued = TryIssueAttackOrder(Unit, VisibleTarget.Get(), LastSeenLocation);
		ReturnUnitToBlackboard(Unit, *DirectControl, bOrderIssued);
		if (bOrderIssued)
		{
			++M_AttackOrderCount;
		}
	});
	if (M_AttackOrderCount > PreviousOrderCount)
	{
		M_AttackTargetPlayers |= FRTSPlayers::GetPlayerBit(TargetPlayer);
		M_NextAttackTime = GetWorld()->GetTimeSeconds() + Timing.Cooldown;
	}
}

bool USkirmishScoutingComponent::TryIssueAttackOrder(AActor& Unit, AActor* VisibleTarget,
	const FVector& LastSeenLocation) const
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	if (not Commands || not Commands->GetIsUnitIdle() || not Commands->HasAbility(EAbilityID::IdAttack))
	{
		return false;
	}
	if (IsValid(VisibleTarget) && Commands->AttackActor(VisibleTarget, true) == ECommandQueueError::NoError)
	{
		return true;
	}
	UWorld* const World = GetWorld();
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const ANavigationData* const NavData = GetGroundNavigation(World, Unit);
	const FVector SearchExtent(1800.0, 1800.0, 1800.0);
	FNavLocation Destination;
	if (not IsValid(Navigation) || not IsValid(NavData)
		|| not Navigation->ProjectPointToNavigation(LastSeenLocation, Destination, SearchExtent, NavData))
	{
		return false;
	}
	return Commands->AttackMoveToLocation(Destination.Location, true,
		(Destination.Location - Unit.GetActorLocation()).Rotation()) == ECommandQueueError::NoError;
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
#endif
