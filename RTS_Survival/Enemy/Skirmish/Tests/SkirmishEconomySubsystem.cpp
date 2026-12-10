#include "SkirmishEconomySubsystem.h"
#include "RTS_Survival/Missions/MissionProps/FuelDelivery/FuelDeliveryDepotComponent.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Camera/CameraActor.h"
#include "Components/PostProcessComponent.h"
#include "UnrealClient.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpAnimatedCrane/BxpAnimatedCraneComponent.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpCraneRig/BxpCraneRigComponent.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeSettings.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishColdMortarComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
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
		|| FParse::Param(FCommandLine::Get(), TEXT("SkirmishCrane")) || FParse::Param(FCommandLine::Get(), TEXT("SkirmishStrikeCrane"))
		|| FParse::Param(FCommandLine::Get(), TEXT("SkirmishColdMortar")));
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
	// -SkirmishColdMortar: the AI builds its Cold Mortar and fires it at a player defense the test sets down.
	bool IsColdMortarScenario()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("SkirmishColdMortar"));
	}

	// With -SkirmishColdMortar on a rendered run: pictures of the mortar, its shot, the strike and the wreck.
	bool IsColdMortarCapture()
	{
		return IsColdMortarScenario() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishColdMortarCapture"));
	}

	const FRotator ColdMortarCaptureView(-42.f, 215.f, 0.f);
	constexpr float ColdMortarCaptureMortarDistance = 4600.f;
	constexpr float ColdMortarCaptureTargetDistance = 5200.f;
	// The camera looks a little above the ground so the barrel and the climbing shell are in the picture.
	constexpr float ColdMortarCaptureFocusHeight = 500.f;

	// The human player's team in the Cold Mortar scenario: hostile to every AI, so the mortar has an enemy.
	constexpr int32 ColdMortarHumanTeam = 2;
	// Away from the Soviet base, so the pit and the base do not fight while the mortar is being built.
	const FVector ColdMortarTargetOffsets[] = {FVector(9000, 9000, 0), FVector(-9000, 9000, 0), FVector(9000, 0, 0)};
	// Game seconds without a strike after the mortar died; shorter than the AI needs to build the next one.
	constexpr float ColdMortarSilentSeconds = 22.f;
	constexpr float ColdMortarKillDamage = 10000000.f;
	const TCHAR* const ColdMortarTargetClass = TEXT(
		"/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/TwinMG42Pit/Ger_BXP_GerPit_TwinMG42.Ger_BXP_GerPit_TwinMG42_C");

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
		int32 FuelDeliveries = 0;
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
		if (const auto* Route = Building.FindComponentByClass<UFuelDeliveryDepotComponent>())
		{
			Observations.FuelDeliveries += Route->GetCompletedDeliveries();
		}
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

	struct FBuiltMeshCheck
	{
		bool bMeshMatches = true;
		bool bMaterialsMatch = true;
	};

	// A constructed building swaps to the mesh its Blueprint passes to BP_InitBuildingExp; it must be the mesh authored
	// on its own mesh component (a copied placeholder made refineries and research centres finish as MG bunkers).
	FBuiltMeshCheck CheckBuiltMeshMatchesBlueprint(const ABuildingExpansion& Building)
	{
		FBuiltMeshCheck Check;
		const ABuildingExpansion* Defaults = Building.GetClass()->GetDefaultObject<ABuildingExpansion>();
		const UStaticMeshComponent* Shown = Building.GetBuildingMeshComponent();
		const UStaticMeshComponent* Authored = IsValid(Defaults) ? Defaults->GetBuildingMeshComponent() : nullptr;
		if (not IsValid(Shown) || not IsValid(Authored))
		{
			return Check;
		}
		Check.bMeshMatches = Shown->GetStaticMesh() == Authored->GetStaticMesh();
		for (int32 Slot = 0; Check.bMeshMatches && Slot < Authored->GetNumMaterials(); ++Slot)
		{
			Check.bMaterialsMatch &= Shown->GetMaterial(Slot) == Authored->GetMaterial(Slot);
		}
		return Check;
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
	if (IsColdMortarCapture())
	{
		TickColdMortarCapture();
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
	if (not IsCraneScenario() && not IsColdMortarScenario() && M_Controller.IsValid()
		&& not M_Controller->GetIsStrikeDivision())
	{
		ObserveExpansionTruck();
	}
	const bool bObjectivesMet = CheckObjectives(bLog);
	if (bM_SawWrongBuiltMesh)
	{
		Finish(false, TEXT("built_mesh_differs_from_blueprint"));
	}
	else if (bObjectivesMet)
	{
		const TCHAR* const EconomyReason = IsCraneScenario() ? TEXT("crane_defense_queue") : TEXT("expansion_with_natural_income");
		Finish(true, IsColdMortarScenario() ? TEXT("cold_mortar_strikes_structures") : EconomyReason);
	}
	else if (Now - M_ScenarioStartTime > ScenarioTimeout)
	{
		Finish(false, TEXT("objective_timeout"));
	}
#endif
}

#if RTS_WITH_MAP_TESTS
void USkirmishEconomySubsystem::ObserveExpansionTruck()
{
	if (bM_SawReplacementDrive)
	{
		return;
	}
	constexpr double BeyondDeparture = 3000.;
	for (TActorIterator<ATankMaster> Truck(GetWorld()); Truck; ++Truck)
	{
		if (not Truck->ActorHasTag(SkirmishConstruction::ExpansionTruckTag)
			|| FRTSPlayers::GetOwningPlayerOfActor(*Truck) != SkirmishEconomyFixture::SovietPlayer
			|| FVector::Dist2D(Truck->GetActorLocation(), M_BaseAnchor) < BeyondDeparture)
		{
			continue;
		}
		if (not bM_InterceptedExpansionTruck)
		{
			bM_InterceptedExpansionTruck = true;
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY intercept expansion truck %s in transit"), *Truck->GetName());
			Truck->Destroy();
			return;
		}
		bM_SawReplacementDrive = true;
		return;
	}
}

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
		const bool bIsColdMortarEnemy = IsColdMortarScenario() && Slot == RTSPlayers::HumanPlayer;
		FRTSPlayers::SetPlayerTeam(Slot, bIsColdMortarEnemy ? ColdMortarHumanTeam : TestTeam);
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
	if (IsCraneScenario() || IsColdMortarScenario())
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
	if (IsColdMortarScenario())
	{
		return CheckColdMortarObjectives(*Controller, bLog);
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
	TArray<FVector> Outposts;
	TArray<FVector> Pits;
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		if (Building->GetIsStanding() && Building->IsUnitAlive() && FRTSPlayers::GetOwningPlayerOfActor(*Building) == Controller->GetControlledPlayer())
		{
			const auto Type = Building->GetBuildingExpansionType();
			RecordBuiltMesh(**Building);
			if (Building->ActorHasTag(SkirmishConstruction::OutpostTag))
			{
				Outposts.Add(Building->GetActorLocation());
			}
			else if (Type == EBuildingExpansionType::BTX_Rus53KPit || Type == EBuildingExpansionType::BTX_RusDShKPit
				|| Type == EBuildingExpansionType::BTX_RusBS3Pit || Type == EBuildingExpansionType::BTX_Rus120MortarPit)
			{
				Pits.Add(Building->GetActorLocation());
			}
		}
		RecordRefinery(**Building, *Controller, M_HomeField, M_ExpansionField, Observations);
	}
	const USkirmishConstructionComponent* Construction = Controller->FindComponentByClass<USkirmishConstructionComponent>();
	const UEnemyStrategicAIComponent* Economy = Controller->GetEnemyStrategicAIComponent();
	if (bLog)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY P%d home=%d expansion=%d owned_harvesters=%d "
		       "natural_training_points=%d natural_building_points=%d fuel_deliveries=%d building_balance=%d built=%d"),
		       SovietPlayer, Observations.HomeRefineries.Num(), Observations.ExpansionRefineries.Num(), Observations.Harvesters,
		       Observations.HarvestTrainingPoints, Observations.HarvestBuildingPoints, Observations.FuelDeliveries, IsValid(Economy) ? Economy->GetBuildingPoints() : -1,
		       IsValid(Construction) ? Construction->GetConstructedBuildingCount() : -1);
	}
	const bool bFortifiedExpansion = Outposts.ContainsByPredicate([&](const FVector& Outpost)
	{
		constexpr double RefineryRadius = 6000.;
		constexpr double DefenseRadius = 6900.;
		return Observations.ExpansionRefineries.ContainsByPredicate([&](const FVector& Site) { return FVector::Dist2D(Outpost, Site) < RefineryRadius; })
			&& Pits.ContainsByPredicate([&](const FVector& Site) { return FVector::Dist2D(Outpost, Site) < DefenseRadius; });
	});
	const bool bAllConstructed = IsValid(Construction) && Construction->GetConstructedBuildingCount() >= Observations.Structures;
	if (bLog)
	{
		// Which objective holds the run up when it times out.
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY objectives replacement_drive=%d fortified_expansion=%d "
		       "outposts=%d pits=%d all_constructed=%d structures=%d distinct_refineries=%d"),
		       bM_SawReplacementDrive, bFortifiedExpansion, Outposts.Num(), Pits.Num(), bAllConstructed,
		       Observations.Structures, HasDistinctRefineries(Observations));
	}
	return bM_SawReplacementDrive && bFortifiedExpansion && bAllConstructed && IsValid(Economy)
		&& HasDistinctRefineries(Observations) && Observations.FuelDeliveries > 0 && Observations.Harvesters > 0
		&& (Observations.HarvestTrainingPoints > 0 || Observations.HarvestBuildingPoints > 0);
}

void USkirmishEconomySubsystem::RecordBuiltMesh(const ABuildingExpansion& Building) const
{
	using namespace SkirmishEconomyFixture;
	// The crane stands on its pedestal-only mesh once built; that is its own swap, not a Blueprint pin.
	if (Building.GetBuildingExpansionType() == EBuildingExpansionType::BTX_RusConstructionCrane
		|| M_BuiltMeshCheckedClasses.Contains(Building.GetClass()->GetFName()))
	{
		return;
	}
	M_BuiltMeshCheckedClasses.Add(Building.GetClass()->GetFName());
	const FBuiltMeshCheck Check = CheckBuiltMeshMatchesBlueprint(Building);
	const UStaticMeshComponent* Shown = Building.GetBuildingMeshComponent();
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY built_mesh class=%s mesh=%s mesh_ok=%d materials_ok=%d"),
	       *Building.GetClass()->GetName(), IsValid(Shown) ? *GetNameSafe(Shown->GetStaticMesh()) : TEXT("None"),
	       Check.bMeshMatches, Check.bMaterialsMatch);
	bM_SawWrongBuiltMesh |= not Check.bMeshMatches;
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
		if (Building->GetIsStanding())
		{
			RecordBuiltMesh(**Building);
		}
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
	const auto* Route = IsValid(Crane) ? Crane->FindComponentByClass<UFuelDeliveryDepotComponent>() : nullptr;
	return IsValid(Route) && Route->GetCompletedDeliveries() > 0 && Crane->GetBuildingExpansionType() == EBuildingExpansionType::BTX_GerSupplyCrane
		&& IsValid(Rig) && Rig->GetHasParts() && bM_SawStrikeCraneWork
		&& Strike->GetCraneDefenseCount() >= RequiredCraneDefenses && Defenses >= RequiredCraneDefenses;
}

bool USkirmishEconomySubsystem::CheckColdMortarObjectives(const ASkirmishEnemyController& Controller,
                                                          const bool bLog) const
{
	using namespace SkirmishEconomyFixture;
	const USkirmishColdMortarComponent* Mortar = Controller.FindComponentByClass<USkirmishColdMortarComponent>();
	if (not IsValid(Mortar))
	{
		return false;
	}
	const bool bMortarStands = Mortar->GetHasStandingMortar();
	// Set down only once the mortar stands, so the Soviet army has no time to deal with it first.
	if (bMortarStands && not M_ColdMortarTarget.IsValid() && M_StrikesWhenMortarDestroyed == INDEX_NONE)
	{
		M_ColdMortarTarget = SpawnColdMortarTarget();
	}
	const ABuildingExpansion* Target = M_ColdMortarTarget.Get();
	const UHealthComponent* TargetHealth = IsValid(Target) ? Target->GetHealthComponent() : nullptr;
	const bool bAimedAtTarget = IsValid(Target) && Mortar->GetStrikesFired() > 0
		&& Mortar->GetWasLastStrikeAtStructure()
		&& FVector::Dist2D(Mortar->GetLastTargetLocation(), Target->GetActorLocation())
		<= GetDefault<UFreezeStrikeSettings>()->StrikeRadius;
	if (bAimedAtTarget && M_TargetHealthWhenAimedAt < 0.f && IsValid(TargetHealth))
	{
		M_TargetHealthWhenAimedAt = TargetHealth->GetCurrentHealth();
	}
	// Hurt by the strike that was aimed at it, not by whatever came before.
	const bool bTargetHurt = IsValid(TargetHealth) && M_TargetHealthWhenAimedAt >= 0.f
		&& TargetHealth->GetCurrentHealth() < M_TargetHealthWhenAimedAt;
	if (bLog)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY cold_mortar P%d stands=%d target=%d strikes=%d "
		       "aimed_at_target=%d target_hurt=%d destroyed_at_strikes=%d built=%d"), Controller.GetControlledPlayer(),
		       bMortarStands, IsValid(Target), Mortar->GetStrikesFired(), bAimedAtTarget, bTargetHurt,
		       M_StrikesWhenMortarDestroyed,
		       Controller.FindComponentByClass<USkirmishConstructionComponent>()->GetConstructedBuildingCount());
	}
	if (M_StrikesWhenMortarDestroyed == INDEX_NONE)
	{
		if (bMortarStands && bAimedAtTarget && bTargetHurt)
		{
			M_StrikesWhenMortarDestroyed = Mortar->GetStrikesFired();
			M_MortarDestroyedWorldSeconds = GetWorld()->GetTimeSeconds();
			DestroyColdMortar(Controller);
		}
		return false;
	}
	const bool bStayedSilent = Mortar->GetStrikesFired() == M_StrikesWhenMortarDestroyed;
	return bStayedSilent && GetWorld()->GetTimeSeconds() - M_MortarDestroyedWorldSeconds >= ColdMortarSilentSeconds;
}

ABuildingExpansion* USkirmishEconomySubsystem::SpawnColdMortarTarget() const
{
	using namespace SkirmishEconomyFixture;
	UClass* TargetClass = LoadClass<ABuildingExpansion>(nullptr, ColdMortarTargetClass);
	if (not IsValid(TargetClass))
	{
		return nullptr;
	}
	for (const FVector& Offset : ColdMortarTargetOffsets)
	{
		FVector Ground = FVector::ZeroVector;
		if (not TryLocateGround(*GetWorld(), M_BaseAnchor + Offset, Ground))
		{
			continue;
		}
		const FTransform Site(FRotator::ZeroRotator, Ground);
		ABuildingExpansion* Target = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), TargetClass, Site, static_cast<uint8>(RTSPlayers::HumanPlayer),
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [](AActor& Actor)
			{
				if (ABuildingExpansion* Expansion = Cast<ABuildingExpansion>(&Actor))
				{
					Expansion->PrepareForStandaloneConstruction();
				}
			}));
		if (not IsValid(Target))
		{
			continue;
		}
		Target->StartFieldDefenseConstruction(Ground, FRotator::ZeroRotator);
		Target->FinishFieldDefenseConstruction();
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY cold_mortar target %s owner=%d standing=%d turrets=%d at %s"),
		       *Target->GetName(), FRTSPlayers::GetOwningPlayerOfActor(Target), Target->GetIsStanding(),
		       Target->GetTurrets().Num(), *Ground.ToCompactString());
		return Target;
	}
	return nullptr;
}

void USkirmishEconomySubsystem::DestroyColdMortar(const ASkirmishEnemyController& Controller) const
{
	using namespace SkirmishEconomyFixture;
	AActor* DamageCauser = GetWorld()->GetFirstPlayerController();
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		if (Building->GetBuildingExpansionType() != EBuildingExpansionType::BTX_RusColdMortar
			|| FRTSPlayers::GetOwningPlayerOfActor(*Building) != Controller.GetControlledPlayer())
		{
			continue;
		}
		FRTSBlastDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBlastDamageEvent(
			ERTSDamageType::Kinetic, Building->GetActorLocation());
		AActor& MortarActor = **Building;
		MortarActor.TakeDamage(ColdMortarKillDamage, DamageEvent, nullptr, DamageCauser);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY cold_mortar destroyed %s alive=%d"), *Building->GetName(),
		       Building->IsUnitAlive());
	}
}

void USkirmishEconomySubsystem::TickColdMortarCapture()
{
	using namespace SkirmishEconomyFixture;
	const ASkirmishEnemyController* Controller = M_Controller.Get();
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (not IsValid(Controller) || not IsValid(Player))
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	// The Soviet base is out of the player's sight and the fog hides what stands there.
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		Building->SetActorHiddenInGame(false);
	}
	TickColdMortarCapture_QueueShots(*Controller, Now);
	if (M_ColdMortarShots.IsEmpty())
	{
		return;
	}
	if (not M_CaptureCamera.IsValid())
	{
		M_CaptureCamera = GetWorld()->SpawnActor<ACameraActor>();
		DisableFogDarkening();
	}
	const FColdMortarShot& NextShot = M_ColdMortarShots[0];
	M_CaptureCamera->SetActorLocationAndRotation(
		NextShot.Focus - ColdMortarCaptureView.Vector() * NextShot.Distance, ColdMortarCaptureView);
	// The game's own camera takes the view back; it is handed to the capture camera again every frame.
	Player->SetViewTarget(M_CaptureCamera.Get());
	if (Now < NextShot.WorldSeconds)
	{
		return;
	}
	const FString FileName = FPaths::ProjectSavedDir() / TEXT("ColdMortar") / TEXT("Capture")
		/ FString::Printf(TEXT("%02d_%s.png"), M_CaptureShotCount++, *NextShot.Label);
	FScreenshotRequest::RequestScreenshot(FileName, false, false);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY cold_mortar picture %s"), *FileName);
	M_ColdMortarShots.RemoveAt(0);
}

void USkirmishEconomySubsystem::TickColdMortarCapture_QueueShots(const ASkirmishEnemyController& Controller,
                                                                 const float Now)
{
	using namespace SkirmishEconomyFixture;
	const USkirmishColdMortarComponent* Mortar = Controller.FindComponentByClass<USkirmishColdMortarComponent>();
	if (not IsValid(Mortar))
	{
		return;
	}
	const FVector FocusLift(0.f, 0.f, ColdMortarCaptureFocusHeight);
	if (not bM_CaptureSawMortar && Mortar->GetHasStandingMortar())
	{
		bM_CaptureSawMortar = true;
		for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
		{
			if (Building->GetBuildingExpansionType() == EBuildingExpansionType::BTX_RusColdMortar)
			{
				M_CaptureMortarLocation = Building->GetActorLocation();
			}
		}
		// From here on the pictures are of moving things: real time.
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
		QueueColdMortarShot(Now + 4.f, TEXT("standing"), M_CaptureMortarLocation + FocusLift,
		                    ColdMortarCaptureMortarDistance);
	}
	if (not bM_CaptureSawStrike && Mortar->GetStrikesFired() > 0)
	{
		bM_CaptureSawStrike = true;
		const float WarningSeconds = GetDefault<UFreezeStrikeSettings>()->WarningSeconds;
		const FVector MortarFocus = M_CaptureMortarLocation + FocusLift;
		const FVector TargetFocus = Mortar->GetLastTargetLocation();
		QueueColdMortarShot(Now + 0.12f, TEXT("launch_a"), MortarFocus, ColdMortarCaptureMortarDistance);
		QueueColdMortarShot(Now + 0.35f, TEXT("launch_b"), MortarFocus, ColdMortarCaptureMortarDistance);
		QueueColdMortarShot(Now + 0.9f, TEXT("launch_c"), MortarFocus, ColdMortarCaptureMortarDistance);
		QueueColdMortarShot(Now + 4.5f, TEXT("warning"), TargetFocus, ColdMortarCaptureTargetDistance);
		QueueColdMortarShot(Now + WarningSeconds - 0.5f, TEXT("shell_falling"), TargetFocus,
		                    ColdMortarCaptureTargetDistance);
		QueueColdMortarShot(Now + WarningSeconds + 0.35f, TEXT("impact"), TargetFocus,
		                    ColdMortarCaptureTargetDistance);
		QueueColdMortarShot(Now + WarningSeconds + 3.f, TEXT("iced"), TargetFocus, ColdMortarCaptureTargetDistance);
	}
	if (not bM_CaptureSawWreck && M_StrikesWhenMortarDestroyed != INDEX_NONE)
	{
		bM_CaptureSawWreck = true;
		const FVector MortarFocus = M_CaptureMortarLocation + FocusLift;
		QueueColdMortarShot(Now + 5.f, TEXT("destroyed"), MortarFocus, ColdMortarCaptureMortarDistance);
		QueueColdMortarShot(Now + 12.f, TEXT("wreck"), MortarFocus, ColdMortarCaptureMortarDistance);
	}
}

void USkirmishEconomySubsystem::QueueColdMortarShot(const float WorldSeconds, const TCHAR* Label,
                                                    const FVector& Focus, const float Distance)
{
	FColdMortarShot Shot;
	Shot.WorldSeconds = WorldSeconds;
	Shot.Label = Label;
	Shot.Focus = Focus;
	Shot.Distance = Distance;
	M_ColdMortarShots.Add(Shot);
	M_ColdMortarShots.StableSort([](const FColdMortarShot& First, const FColdMortarShot& Second)
	{
		return First.WorldSeconds < Second.WorldSeconds;
	});
}

void USkirmishEconomySubsystem::DisableFogDarkening() const
{
	// The Soviet base is out of the player's sight: the fog post process would black out its pictures.
	for (TActorIterator<AFowManager> FowManager(GetWorld()); FowManager; ++FowManager)
	{
		TArray<UPostProcessComponent*> PostProcesses;
		FowManager->GetComponents<UPostProcessComponent>(PostProcesses);
		for (UPostProcessComponent* PostProcess : PostProcesses)
		{
			if (IsValid(PostProcess))
			{
				PostProcess->bEnabled = false;
			}
		}
	}
}

void USkirmishEconomySubsystem::Finish(const bool bPassed, const TCHAR* Reason)
{
	bM_Finished = true;
	CheckObjectives(true);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ECONOMY RESULT %s reason=%s"), bPassed ? TEXT("PASS") : TEXT("FAIL"), Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif


