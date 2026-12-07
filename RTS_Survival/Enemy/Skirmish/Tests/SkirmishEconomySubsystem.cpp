#include "SkirmishEconomySubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpAnimatedCrane/BxpAnimatedCraneComponent.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpCraneRig/BxpCraneRigComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/StrikeDivisionSkirmishComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/SovietRefinery/SovietRefineryComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#endif

bool USkirmishEconomySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && (FParse::Param(FCommandLine::Get(), TEXT("SkirmishEconomy")) || FParse::Param(FCommandLine::Get(), TEXT("SkirmishStrikeEconomy"))
		|| FParse::Param(FCommandLine::Get(), TEXT("SkirmishCrane")) || FParse::Param(FCommandLine::Get(), TEXT("SkirmishStrikeCrane")));
#else
	return false;
#endif
}

TStatId USkirmishEconomySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishEconomySubsystem, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS
namespace SkirmishEconomyFixture
{
	constexpr int32 SovietPlayer = 3;
	constexpr int32 TestTeam = 1;
	constexpr double ReadinessDelay = 5.0;
	constexpr double StartTimeout = 30.0;
	constexpr double ScenarioTimeout = 600.0;
	constexpr double ObjectiveCheckInterval = 0.5;
	constexpr double StatusInterval = 20.0;
	constexpr float TimeDilation = 4.f;
	constexpr double SiteServiceRadius = 6200.0;
	constexpr double MinimumRefinerySeparation = 6000.0;
	const FVector BaseLocation(12796, -15808, 0);
	const FVector HomeOffset(0, -3200, 0);
	const FVector PatchOffsets[] = {FVector(-800, 0, 0), FVector(800, 0, 0)};
	// -SkirmishCrane: enough building points that the crane queue is limited by build time, not by the budget.
	constexpr int32 CraneScenarioBuildingPoints = 400;
	// More defenses than the Balanced build order's one of each type: only the crane queue builds the rest.
	constexpr int32 BuildOrderDefenseCount = 4;
	constexpr int32 RequiredCraneDefenses = 2;

	// -SkirmishStrikeCrane: the Strike Division builds the German supply crane and runs its defense queue.
	bool IsStrikeCraneScenario()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("SkirmishStrikeCrane"));
	}

	bool IsCraneScenario()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("SkirmishCrane")) || IsStrikeCraneScenario();
	}
	const TCHAR* ResourcePaths[] =
	{
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal.Resource_Radixite_Crystal_NoDecal_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_Barrels.Resource_Metal_Barrels_C")
	};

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

	bool CanUseResourceSite(UWorld& World, const FVector& Centre)
	{
		const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (not IsValid(Navigation))
		{
			return false;
		}
		for (const FVector& Offset : PatchOffsets)
		{
			FVector Ground;
			FNavLocation NavLocation;
			if (not TryLocateGround(World, Centre + Offset, Ground)
				|| not Navigation->ProjectPointToNavigation(Ground, NavLocation, FVector(500, 500, 500)))
			{
				return false;
			}
		}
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

	struct FRefineryObservations
	{
		TArray<FVector> HomeRefineries;
		TArray<FVector> ExpansionRefineries;
		int32 Structures = 0;
		int32 Harvesters = 0;
		int32 HarvestTrainingPoints = 0;
		int32 HarvestBuildingPoints = 0;
	};

	void RecordRefinery(ABuildingExpansion& Building, const ASkirmishEnemyController& Controller,
	                    const FVector& HomeField, const FVector& ExpansionField, FRefineryObservations& Observations)
	{
		const USovietRefineryComponent* Refinery = Building.FindComponentByClass<USovietRefineryComponent>();
		if (not IsValid(Refinery) || not Building.IsUnitAlive() || not Building.GetIsStanding()
			|| not Refinery->GetIsRefineryActive() || FRTS_Statics::GetEnemyControllerOfUnit(&Building) != &Controller)
		{
			return;
		}
		const FVector Position = Building.GetActorLocation();
		if (FVector::DistSquared2D(Position, HomeField) <= FMath::Square(SiteServiceRadius))
		{
			Observations.HomeRefineries.Add(Position);
		}
		else if (FVector::DistSquared2D(Position, ExpansionField) <= FMath::Square(SiteServiceRadius))
		{
			Observations.ExpansionRefineries.Add(Position);
		}
		else
		{
			return;
		}
		++Observations.Structures;
		for (const AActor* Harvester : Refinery->GetHarvesters())
		{
			if (FRTSPlayers::GetOwningPlayerOfActor(Harvester) == SovietPlayer)
			{
				++Observations.Harvesters;
			}
		}
		Observations.HarvestTrainingPoints += Refinery->GetTotalTrainingPointsGranted();
		Observations.HarvestBuildingPoints += Refinery->GetTotalBuildingPointsGranted();
	}

	bool HasDistinctRefineries(const FRefineryObservations& Observations)
	{
		for (const FVector& HomeRefinery : Observations.HomeRefineries)
		{
			if (Observations.ExpansionRefineries.ContainsByPredicate([&HomeRefinery](const FVector& Position)
			{
				return FVector::DistSquared2D(HomeRefinery, Position) >= FMath::Square(MinimumRefinerySeparation);
			}))
			{
				return true;
			}
		}
		return false;
	}
}
#endif

void USkirmishEconomySubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace SkirmishEconomyFixture;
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
	if (Now < M_NextObjectiveCheck)
	{
		return;
	}
	M_NextObjectiveCheck = Now + ObjectiveCheckInterval;
	const bool bLog = Now - M_LastStatusTime >= StatusInterval;
	if (bLog)
	{
		M_LastStatusTime = Now;
	}
	if (CheckObjectives(bLog))
	{
		Finish(true, IsCraneScenario() ? TEXT("crane_defense_queue") : TEXT("expansion_with_natural_income"));
	}
	else if (Now - M_ScenarioStartTime > ScenarioTimeout)
	{
		Finish(false, TEXT("objective_timeout"));
	}
#endif
}

#if RTS_WITH_MAP_TESTS
bool USkirmishEconomySubsystem::TryFindFixtureLocations()
{
	using namespace SkirmishEconomyFixture;
	UWorld& World = *GetWorld();
	if (not TryLocateGround(World, BaseLocation, M_BaseAnchor)
		|| not TryLocateGround(World, M_BaseAnchor + HomeOffset, M_HomeField)
		|| not CanUseResourceSite(World, M_HomeField))
	{
		return false;
	}

	const FVector CandidateOffsets[] = {FVector(-15800, 0, 0), FVector(-12500, 10500, 0),
	                                    FVector(0, 16500, 0), FVector(-15000, 3900, 0)};
	for (const FVector& Offset : CandidateOffsets)
	{
		if (TryLocateGround(World, M_HomeField + Offset, M_ExpansionField) && CanUseResourceSite(World, M_ExpansionField))
		{
			return true;
		}
	}
	return false;
}

bool USkirmishEconomySubsystem::StartScenario()
{
	using namespace SkirmishEconomyFixture;
	ACPPController* Player = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not IsValid(Player))
	{
		return false;
	}
	UnpauseGame(*Player);
	if (not TryFindFixtureLocations() || not SpawnResourcePair(M_HomeField) || not SpawnResourcePair(M_ExpansionField))
	{
		return false;
	}
	for (int32 Slot = RTSPlayers::HumanPlayer; Slot <= RTSPlayers::MaxPlayers; ++Slot)
	{
		// Isolate the economy from combat; the map's own player-2 controller is still present.
		FRTSPlayers::SetPlayerTeam(Slot, TestTeam);
	}
	const FTransform Transform(FRotator::ZeroRotator, M_BaseAnchor);
	ASkirmishEnemyController* Controller = GetWorld()->SpawnActorDeferred<ASkirmishEnemyController>(
		ASkirmishEnemyController::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Controller))
	{
		return false;
	}
	const bool bStrike = FParse::Param(FCommandLine::Get(), TEXT("SkirmishStrikeEconomy")) || IsStrikeCraneScenario();
	Controller->ConfigureSkirmishPlayer(SovietPlayer, bStrike, ESkirmishPersonality::Balanced,
		bStrike && not IsStrikeCraneScenario() ? ESkirmishBuildFocus::HeavyTankRoller : ESkirmishBuildFocus::Normal);
	Controller->FinishSpawning(Transform);
	M_Controller = Controller;
	if (IsCraneScenario())
	{
		UEnemyStrategicAIComponent* Economy = Controller->GetEnemyStrategicAIComponent();
		if (not IsValid(Economy))
		{
			return false;
		}
		Economy->AddBuildingPoints(CraneScenarioBuildingPoints);
	}
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), bStrike ? 2.f : TimeDilation);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY fixture P%d home=%s expansion=%s"),
	       SovietPlayer, *M_HomeField.ToCompactString(), *M_ExpansionField.ToCompactString());
	return true;
}

bool USkirmishEconomySubsystem::SpawnResourcePair(const FVector& Site) const
{
	using namespace SkirmishEconomyFixture;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ResourcePaths); ++Index)
	{
		FVector Ground;
		UClass* ResourceClass = LoadClass<ACPPResourceMaster>(nullptr, ResourcePaths[Index]);
		if (not IsValid(ResourceClass) || not TryLocateGround(*GetWorld(), Site + PatchOffsets[Index], Ground))
		{
			return false;
		}
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const ACPPResourceMaster* Deposit = GetWorld()->SpawnActor<ACPPResourceMaster>(
			ResourceClass, Ground, FRotator::ZeroRotator, Parameters);
		const UResourceComponent* Resources = IsValid(Deposit) ? Deposit->GetResourceComponent() : nullptr;
		if (not IsValid(Resources) || Resources->GetTotalAmount() <= 0)
		{
			return false;
		}
	}
	return true;
}

bool USkirmishEconomySubsystem::CheckObjectives(const bool bLog) const
{
	using namespace SkirmishEconomyFixture;
	const ASkirmishEnemyController* Controller = M_Controller.Get();
	if (not IsValid(Controller))
	{
		return false;
	}
	if (IsCraneScenario())
	{
		return CheckCraneObjectives(*Controller, bLog);
	}
	if (Controller->GetIsStrikeDivision())
	{
		const auto* Strike = Controller->FindComponentByClass<UStrikeDivisionSkirmishComponent>();
		if (not Strike)
		{
			return false;
		}
		bool bHasRemoteDropOff = false;
		for (TActorIterator<ANomadicVehicle> Truck(GetWorld()); Truck; ++Truck)
		{
			const auto* RTS = Truck->FindComponentByClass<URTSComponent>();
			if (not RTS || RTS->GetOwningPlayer() != Controller->GetControlledPlayer() || not Truck->IsBuildingAbleToExpand())
			{
				continue;
			}
			const ENomadicSubtype Type = RTS->GetSubtypeAsNomadicSubtype();
			if ((Type == ENomadicSubtype::Nomadic_GerRefinery || Type == ENomadicSubtype::Nomadic_GerMetalVault)
				&& FVector::Dist2D(Truck->GetActorLocation(), M_ExpansionField) <= SiteServiceRadius)
			{
				bHasRemoteDropOff = true;
				break;
			}
		}
		const int32 Income = Strike->GetHarvestTrainingPoints() + Strike->GetHarvestBuildingPoints();
		if (bLog)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY Strike expansions=%d remote=%d harvesters=%d income=%d buildings=%d military=%d"),
				Strike->GetExpansionCount(), bHasRemoteDropOff, Strike->GetManagedHarvesterCount(), Income,
				Strike->GetDeployedBuildingCount(), Strike->GetProducedUnitCount());
		}
		return bHasRemoteDropOff && Strike->GetExpansionCount() > 0 && Strike->GetManagedHarvesterCount() > 0 && Income > 0;
	}
	FRefineryObservations Observations;
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		RecordRefinery(**Building, *Controller, M_HomeField, M_ExpansionField, Observations);
	}
	const USkirmishConstructionComponent* Construction = Controller->FindComponentByClass<USkirmishConstructionComponent>();
	const UEnemyStrategicAIComponent* Economy = Controller->GetEnemyStrategicAIComponent();
	if (bLog)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY P%d home=%d expansion=%d owned_harvesters=%d "
		       "natural_training_points=%d natural_building_points=%d building_balance=%d built=%d"),
		       SovietPlayer, Observations.HomeRefineries.Num(), Observations.ExpansionRefineries.Num(), Observations.Harvesters,
		       Observations.HarvestTrainingPoints, Observations.HarvestBuildingPoints, IsValid(Economy) ? Economy->GetBuildingPoints() : -1,
		       IsValid(Construction) ? Construction->GetConstructedBuildingCount() : -1);
	}
	return IsValid(Construction) && IsValid(Economy) && Construction->GetConstructedBuildingCount() >= Observations.Structures
		&& HasDistinctRefineries(Observations) && Observations.Harvesters > 0
		&& (Observations.HarvestTrainingPoints > 0 || Observations.HarvestBuildingPoints > 0);
}

bool USkirmishEconomySubsystem::CheckCraneObjectives(const ASkirmishEnemyController& Controller, const bool bLog) const
{
	using namespace SkirmishEconomyFixture;
	if (IsStrikeCraneScenario())
	{
		return CheckStrikeCraneObjectives(Controller, bLog);
	}
	const USkirmishConstructionComponent* Construction = Controller.FindComponentByClass<USkirmishConstructionComponent>();
	if (not IsValid(Construction))
	{
		return false;
	}
	int32 Defenses = 0;
	int32 StandingCranes = 0;
	int32 CraneCycles = 0;
	bool bCraneShown = false;
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		if (FRTSPlayers::GetOwningPlayerOfActor(*Building) != Controller.GetControlledPlayer() || not Building->IsUnitAlive())
		{
			continue;
		}
		const EBuildingExpansionType Type = Building->GetBuildingExpansionType();
		if (Type == EBuildingExpansionType::BTX_RusDShKPit || Type == EBuildingExpansionType::BTX_Rus53KPit
			|| Type == EBuildingExpansionType::BTX_Rus120MortarPit || Type == EBuildingExpansionType::BTX_RusBS3Pit)
		{
			Defenses += Building->GetIsStanding() ? 1 : 0;
		}
		const UBxpAnimatedCraneComponent* Crane = Building->FindComponentByClass<UBxpAnimatedCraneComponent>();
		if (Type != EBuildingExpansionType::BTX_RusConstructionCrane || not Building->GetIsStanding() || not IsValid(Crane))
		{
			continue;
		}
		++StandingCranes;
		CraneCycles += Crane->GetStartedCycleCount();
		bCraneShown |= Crane->GetIsShown() && Crane->GetHasCrane();
	}
	if (bLog)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY crane P%d cranes=%d shown=%d cycles=%d crane_defenses=%d "
		       "standing_defenses=%d crane_busy=%d built=%d"), Controller.GetControlledPlayer(), StandingCranes,
		       bCraneShown, CraneCycles, Construction->GetCraneDefenseCount(), Defenses,
		       Construction->GetIsCraneQueueBusy(), Construction->GetConstructedBuildingCount());
	}
	return StandingCranes > 0 && bCraneShown && CraneCycles > 0
		&& Construction->GetCraneDefenseCount() >= RequiredCraneDefenses && Defenses > BuildOrderDefenseCount;
}

bool USkirmishEconomySubsystem::CheckStrikeCraneObjectives(const ASkirmishEnemyController& Controller, const bool bLog) const
{
	using namespace SkirmishEconomyFixture;
	const auto* Strike = Controller.FindComponentByClass<UStrikeDivisionSkirmishComponent>();
	if (not IsValid(Strike))
	{
		return false;
	}
	const ABuildingExpansion* Crane = Strike->GetStandingCrane();
	const UBxpCraneRigComponent* Rig = IsValid(Crane) ? Crane->FindComponentByClass<UBxpCraneRigComponent>() : nullptr;
	if (IsValid(Rig) && Rig->GetPhase() != EBxpCraneRigPhase::Idle)
	{
		bM_SawStrikeCraneWork = true;
	}
	int32 Defenses = 0;
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		if (FRTSPlayers::GetOwningPlayerOfActor(*Building) == Controller.GetControlledPlayer() && Building->IsUnitAlive()
			&& Building->GetBuildingExpansionType() != EBuildingExpansionType::BTX_GerSupplyCrane && Building->GetIsStanding())
		{
			++Defenses;
		}
	}
	if (bLog)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY strike_crane P%d crane=%d type_ok=%d rig=%d rig_phase=%d saw_work=%d "
		       "crane_defenses=%d crane_busy=%d standing_bxps=%d buildings=%d"), Controller.GetControlledPlayer(),
		       IsValid(Crane), IsValid(Crane) && Crane->GetBuildingExpansionType() == EBuildingExpansionType::BTX_GerSupplyCrane,
		       IsValid(Rig) && Rig->GetHasParts(), IsValid(Rig) ? static_cast<int32>(Rig->GetPhase()) : -1,
		       bM_SawStrikeCraneWork, Strike->GetCraneDefenseCount(), Strike->GetIsCraneQueueBusy(), Defenses,
		       Strike->GetDeployedBuildingCount());
	}
	return IsValid(Crane) && Crane->GetBuildingExpansionType() == EBuildingExpansionType::BTX_GerSupplyCrane
		&& IsValid(Rig) && Rig->GetHasParts() && bM_SawStrikeCraneWork
		&& Strike->GetCraneDefenseCount() >= RequiredCraneDefenses && Defenses >= RequiredCraneDefenses;
}

void USkirmishEconomySubsystem::Finish(const bool bPassed, const TCHAR* Reason)
{
	bM_Finished = true;
	CheckObjectives(true);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY RESULT %s reason=%s"), bPassed ? TEXT("PASS") : TEXT("FAIL"), Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif


