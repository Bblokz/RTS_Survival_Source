#include "SkirmishReactTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"

#if RTS_WITH_MAP_TESTS
// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishBaseDefenseComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishScoutingComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSupplyCaptureComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Enemy/Skirmish/Tests/SkirmishLobbyTestLaunch.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

// SkirmishConstructionComponent.cpp: the planner's own repair post, built and attached at once.
ABuildingExpansion* MapTest_BuildSovietRepairPost(UWorld& World, int32 Player);

namespace SkirmishReactTest
{
	constexpr int32 HumanPlayer = 1;
	constexpr int32 AIPlayer = 2;
	const TCHAR* const DefaultMap = TEXT("SK_Domruine");
	const TCHAR* const IntruderClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
	// The human's second building group in split mode: a deployed armoury truck.
	const TCHAR* const OutpostClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughArmory/BF_Armory_Truck.BF_Armory_Truck_C");
	const TCHAR* const SupplyPointClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/Environment/SupplyPoint/BP_SupplyPoint_TowerCrane.BP_SupplyPoint_TowerCrane_C");
	constexpr float TimeDilation = 3.f;

	// Real seconds (the game runs at TimeDilation).
	constexpr double StartDelay = 5;
	constexpr double TestLimit = 540;
	constexpr double StatusInterval = 15;

	// Game seconds.
	// Late enough for the AI to have a base and a few units home. Two tanks at 150 s beside the start razed the base
	// within 90 s and the match ended in a knockout, so it is one tank, further out, for a shorter time.
	constexpr double IntruderSpawnGameTime = 420;
	constexpr double IntruderLifeSeconds = 90;

	constexpr int32 IntruderCount = 1;
	// Along the line from the AI start to the human start: at the edge of the AI base, inside its threat radius.
	constexpr double IntruderDistanceFromAIStart = 5500.0;
	constexpr double IntruderSpacing = 700.0;
	// A defender this close to an intruder has come to fight it.
	constexpr double DefenderContactDistance = 3500.0;
	// A spawned supply point stands this fraction of the way from the AI start to the human start.
	constexpr double SpawnedSupplyPointFraction = 0.3;
	// The AI must have sent this many waves: search patrols plus attack orders on a known structure.
	constexpr int32 RequiredWaves = 4;
	// An AI unit this close to the human start has found it.
	constexpr double ReachedHumanStart = 6000.0;
	// Split mode: the outpost stands this far from the human start, well past the distance at which two structures
	// count as one part of a base (SkirmishAttackPlan::MinTargetSeparation).
	constexpr double OutpostDistance = 6000.0;
	constexpr double OutpostMinDistance = 4500.0;
	// A known structure this close to the outpost is the outpost.
	constexpr double OutpostKnownRadius = 1500.0;
	// Split mode: the groups of one split attack must go at this many different structures.
	constexpr int32 RequiredSplitTargets = 2;

	// Judgement mode. Game seconds: the raid setup early, the guard once the AI has found the human HQ.
	constexpr double RaidSetupGameTime = 60;
	constexpr double DefenderSpawnGameTime = 300;
	// Repair stop: the AI's repair post (built by the test if the AI has none by then) and one vehicle left at this
	// share of its health.
	constexpr double RepairSetupGameTime = 240;
	// Half health: the post's crew of three mends 7.5 HP a second each, well inside the 180 s repair stop.
	constexpr float RepairTestHealthRatio = 0.5f;
	// A heavier vehicle than the raid reserve takes, so the reserve leaves it in the pool.
	const TCHAR* const RepairTankClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476_Soviet.Rus_Vehicle_T3476_Soviet_C");
	constexpr double RepairTankDistanceFromAIStart = 2000.0;
	constexpr int32 DefenderCount = 6;
	// In front of the human HQ as seen from the AI, spread across the way in.
	constexpr double DefenderDistanceFromHq = 2500.0;
	constexpr double DefenderSpacing = 600.0;
	// The harvester stands this far out from the AI start toward the human, and this far off that line, so the AI's
	// units see it but its waves to the human do not run over it.
	constexpr double HarvesterAlongLane = 7000.0;
	constexpr double HarvesterOffLane = 3500.0;
	// The harvester stays invulnerable until a raid goes at it (the AI's base defences and passing waves killed it
	// within seconds otherwise); it is still replaced if it dies, at most this often.
	constexpr int32 MaxHarvesterSpawns = 3;
	// The raiders join the AI pool only once the AI knows the harvester, so search patrols do not take them first;
	// five so a raid of three still leaves light vehicles for the main wave.
	constexpr int32 RaiderCount = 5;
	constexpr double RaiderDistanceFromAIStart = 2500.0;
	constexpr double RaiderSpacing = 500.0;
	const TCHAR* const HarvesterClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Panzer1/Ger_Harvester_Panzer1.Ger_Harvester_Panzer1_C");
	const TCHAR* const RaiderClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/BA-11/Rus_ArmoredCar_BA14_Soviet.Rus_ArmoredCar_BA14_Soviet_C");

	FString GetMapShortName()
	{
		FString MapName;
		return FParse::Value(FCommandLine::Get(), TEXT("SkirmishReactMap="), MapName) ? MapName : FString(DefaultMap);
	}

	bool TryProjectTestSpot(UWorld& World, const FVector& Location, FVector& OutLocation)
	{
		const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		FNavLocation Projected;
		if (not IsValid(Navigation) || not Navigation->ProjectPointToNavigation(Location, Projected, FVector(3000, 3000, 3000)))
		{
			return false;
		}
		OutLocation = Projected.Location;
		return true;
	}
}
#endif

bool USkirmishReactTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishReact"));
#else
	return false;
#endif
}

TStatId USkirmishReactTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishReactTestSubsystem, STATGROUP_Tickables);
}

void USkirmishReactTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace SkirmishReactTest;
	if (bM_Finished)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (M_FirstTick == 0)
	{
		M_FirstTick = Now;
	}
	if (Now - M_FirstTick < StartDelay)
	{
		return;
	}
	const USkirmishMatchSubsystem* const Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
	if (not IsValid(Match) || not Match->GetIsSkirmishMatchRunning())
	{
		// First world: the map was opened directly. Store the lobby setup and load the map again.
		LaunchLobbySetup();
		return;
	}
	if (not bM_MatchChecksStarted)
	{
		StartMatchChecks();
		return;
	}
	CheckReact(Now);
#endif
}

#if RTS_WITH_MAP_TESTS
void USkirmishReactTestSubsystem::LaunchLobbySetup()
{
	using namespace SkirmishReactTest;
	bM_Finished = true;
	const FString MapShortName = GetMapShortName();
	const USkirmishMapDefinition* const Definition = SkirmishLobbyTestLaunch::FindMapDefinition(MapShortName);
	FString MapPackageName;
	if (not IsValid(Definition)
		|| not SkirmishLobbyTestLaunch::TryStoreLobbySetup(*this, *Definition, ESkirmishPersonality::Aggressive, MapPackageName))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST RESULT FAIL reason=no map definition for %s"), *MapShortName);
		FPlatformMisc::RequestExitWithStatus(false, 1);
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST launching %s through the lobby setup"), *MapPackageName);
	UGameplayStatics::OpenLevel(this, FName(*MapPackageName));
}

void USkirmishReactTestSubsystem::StartMatchChecks()
{
	using namespace SkirmishReactTest;
	bM_MatchChecksStarted = true;
	M_MatchStartedAt = FPlatformTime::Seconds();
	if (ACPPController* const Player = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
		Player && Player->GetIsGameOnPause())
	{
		Player->PauseAndLockGame(false);
		Player->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), TimeDilation);
	const USkirmishMatchSubsystem* const Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
	const ASkirmishEnemyController* const Controller = FindAIController();
	if (not Match->TryGetPlayerStartLocation(HumanPlayer, M_HumanStart)
		|| not Match->TryGetPlayerStartLocation(AIPlayer, M_AIStart) || not IsValid(Controller))
	{
		Finish(false, TEXT("no AI controller or start positions"));
		return;
	}
	const AEnemyController* const Registered = FRTS_Statics::GetEnemyControllerForPlayer(this, AIPlayer);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST controller=%s registered=%s"), *Controller->GetName(),
	       *GetNameSafe(Registered));
	if (Registered != Controller)
	{
		Finish(false, TEXT("the match AI controller is not the registered controller of its player"));
		return;
	}
	PrepareSupplyPoints(M_AIStart);
	bM_SplitMode = FParse::Param(FCommandLine::Get(), TEXT("SkirmishReactSplit"));
	bM_JudgementMode = FParse::Param(FCommandLine::Get(), TEXT("SkirmishReactJudgement"));
}

AActor* USkirmishReactTestSubsystem::SpawnTestUnit(const TCHAR* ClassPath, const FVector& Wanted, const FVector& Facing,
	const int32 Player, const bool bInvulnerable) const
{
	UClass* const UnitClass = LoadClass<AActor>(nullptr, ClassPath);
	FVector Ground = FVector::ZeroVector;
	if (not IsValid(UnitClass) || not SkirmishReactTest::TryProjectTestSpot(*GetWorld(), Wanted, Ground))
	{
		return nullptr;
	}
	constexpr double SpawnLift = 100.0;
	AActor* const Unit = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), UnitClass, FTransform(Facing.Rotation(), Ground + FVector(0, 0, SpawnLift)), static_cast<uint8>(Player));
	if (bInvulnerable)
	{
		SetTestUnitInvulnerable(Unit, true);
	}
	return Unit;
}

void USkirmishReactTestSubsystem::SetTestUnitInvulnerable(AActor* Unit, const bool bInvulnerable)
{
	const FBoolProperty* const Invulnerable = FindFProperty<FBoolProperty>(UHealthComponent::StaticClass(), TEXT("bIsInvulnerable"));
	UHealthComponent* const Health = IsValid(Unit) ? Unit->FindComponentByClass<UHealthComponent>() : nullptr;
	if (not Invulnerable || not IsValid(Health))
	{
		return;
	}
	Invulnerable->SetPropertyValue_InContainer(Health, bInvulnerable);
}

void USkirmishReactTestSubsystem::UpdateJudgement()
{
	using namespace SkirmishReactTest;
	const double GameTime = GetWorld()->GetTimeSeconds();
	if (GameTime >= RaidSetupGameTime)
	{
		SpawnRaidSetup();
	}
	if (GameTime >= DefenderSpawnGameTime && not bM_DefendersSpawned)
	{
		SpawnDefenders();
	}
	// Once: a tank killed later on is not replaced.
	if (GameTime >= RepairSetupGameTime && not M_DamagedForRepair.IsValid() && not bM_RepairTankSpawned)
	{
		SetUpRepairStop();
	}
	const ASkirmishEnemyController* const Controller = FindAIController();
	const USkirmishScoutingComponent* const Scouting = Controller->FindComponentByClass<USkirmishScoutingComponent>();
	AActor* const Harvester = M_RaidHarvester.Get();
	if (not IsValid(Scouting) || not IsValid(Harvester))
	{
		return;
	}
	if (not bM_RaidersSpawned && Scouting->GetIsHarvesterKnown(Harvester))
	{
		SpawnRaiders();
	}
	if (not bM_HarvesterRaided && Scouting->GetRaidTargets().Contains(Harvester))
	{
		// Now the raid may kill it.
		bM_HarvesterRaided = true;
		SetTestUnitInvulnerable(Harvester, false);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST judgement harvester %s raided, now vulnerable"),
		       *Harvester->GetName());
	}
}

void USkirmishReactTestSubsystem::SpawnRaidSetup()
{
	using namespace SkirmishReactTest;
	const FVector TowardHuman = (M_HumanStart - M_AIStart).GetSafeNormal2D();
	const FVector Sideways = FVector::CrossProduct(TowardHuman, FVector::UpVector);
	// The harvester died before it was raided: put a new one there (raided ones stay gone).
	const bool bNeedsHarvester = not M_RaidHarvester.IsValid() && not bM_HarvesterRaided && M_HarvesterSpawns < MaxHarvesterSpawns;
	if (bNeedsHarvester)
	{
		++M_HarvesterSpawns;
		M_RaidHarvester = SpawnTestUnit(HarvesterClassPath, M_AIStart + TowardHuman * HarvesterAlongLane + Sideways * HarvesterOffLane,
		                                -TowardHuman, HumanPlayer, true);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST judgement harvester %s spawn=%d invulnerable until raided"),
		       *GetNameSafe(M_RaidHarvester.Get()), M_HarvesterSpawns);
	}
}

void USkirmishReactTestSubsystem::SpawnRaiders()
{
	using namespace SkirmishReactTest;
	bM_RaidersSpawned = true;
	const FVector TowardHuman = (M_HumanStart - M_AIStart).GetSafeNormal2D();
	const FVector Sideways = FVector::CrossProduct(TowardHuman, FVector::UpVector);
	UEnemyDirectControlComponent* const DirectControl = FindAIController()->GetEnemyDirectControlComponent();
	int32 RaidersSpawned = 0;
	for (int32 RaiderIndex = 0; RaiderIndex < RaiderCount && IsValid(DirectControl); ++RaiderIndex)
	{
		const FVector Wanted = M_AIStart + TowardHuman * RaiderDistanceFromAIStart + Sideways * RaiderSpacing * RaiderIndex;
		if (AActor* const Raider = SpawnTestUnit(RaiderClassPath, Wanted, TowardHuman, AIPlayer, false))
		{
			DirectControl->RegisterDirectControlUnit(Raider);
			++RaidersSpawned;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST judgement harvester known, raiders=%d in the AI pool"),
	       RaidersSpawned);
}

void USkirmishReactTestSubsystem::SetUpRepairStop()
{
	using namespace SkirmishReactTest;
	if (not bM_RepairPostTried)
	{
		bM_RepairPostTried = true;
		// Null when the AI's HQ already has its post (or no free slot for one).
		const ABuildingExpansion* const Post = MapTest_BuildSovietRepairPost(*GetWorld(), AIPlayer);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST judgement repair post built_by_test=%s"),
		       *GetNameSafe(Post));
	}
	UEnemyDirectControlComponent* const DirectControl = FindAIController()->GetEnemyDirectControlComponent();
	const FVector TowardHuman = (M_HumanStart - M_AIStart).GetSafeNormal2D();
	AActor* const Tank = IsValid(DirectControl)
		                     ? SpawnTestUnit(RepairTankClassPath, M_AIStart + TowardHuman * RepairTankDistanceFromAIStart,
		                                     TowardHuman, AIPlayer, false)
		                     : nullptr;
	UHealthComponent* const Health = IsValid(Tank) ? Tank->FindComponentByClass<UHealthComponent>() : nullptr;
	if (not IsValid(Health))
	{
		return;
	}
	Health->SetCurrentHealth(Health->GetMaxHealth() * RepairTestHealthRatio);
	DirectControl->RegisterDirectControlUnit(Tank);
	M_DamagedForRepair = Tank;
	bM_RepairTankSpawned = true;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST judgement spawned %s at %.0f%% health (%.0f/%.0f) for a repair stop"),
	       *Tank->GetName(), RepairTestHealthRatio * 100.f, Health->GetCurrentHealth(), Health->GetMaxHealth());
}

void USkirmishReactTestSubsystem::SpawnDefenders()
{
	using namespace SkirmishReactTest;
	bM_DefendersSpawned = true;
	const FVector TowardAI = (M_AIStart - M_HumanStart).GetSafeNormal2D();
	const FVector Sideways = FVector::CrossProduct(TowardAI, FVector::UpVector);
	for (int32 DefenderIndex = 0; DefenderIndex < DefenderCount; ++DefenderIndex)
	{
		const double Offset = (DefenderIndex - (DefenderCount - 1) * 0.5) * DefenderSpacing;
		const FVector Wanted = M_HumanStart + TowardAI * DefenderDistanceFromHq + Sideways * Offset;
		if (AActor* const Defender = SpawnTestUnit(IntruderClassPath, Wanted, TowardAI, HumanPlayer, true))
		{
			M_Defenders.Add(Defender);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST judgement defenders=%d invulnerable at the human HQ"),
	       M_Defenders.Num());
}

FString USkirmishReactTestSubsystem::DescribeJudgementMissing() const
{
	const ASkirmishEnemyController* const Controller = FindAIController();
	const USkirmishScoutingComponent* const Scouting = Controller->FindComponentByClass<USkirmishScoutingComponent>();
	FString Missing;
	if (Scouting->GetStrengthHoldCount() < 1)
	{
		Missing += TEXT(" no_strength_hold");
	}
	if (Scouting->GetHeldWavesSentCount() < 1)
	{
		Missing += TEXT(" no_held_wave_sent");
	}
	if (Scouting->GetRetreatCount() < 1)
	{
		Missing += TEXT(" no_retreat");
	}
	if (Scouting->GetRetreatedUnitsBackInPool() < 1)
	{
		Missing += TEXT(" no_retreated_unit_back_in_pool");
	}
	if (Scouting->GetSquadRetreatOrders() < 1)
	{
		Missing += TEXT(" no_squad_retreat_command");
	}
	if (not bM_HarvesterRaided)
	{
		Missing += FString::Printf(TEXT(" harvester_not_raided(raids=%d)"), Scouting->GetRaidCount());
	}
	if (Scouting->GetRaidsFromReserve() < 1)
	{
		Missing += FString::Printf(TEXT(" no_raid_from_reserve(reserve=%d)"), Scouting->GetRaidReserveCount());
	}
	if (Scouting->GetUnitsSentToRepair() < 1 || Scouting->GetUnitsRepaired() < 1)
	{
		Missing += FString::Printf(TEXT(" no_repair_stop(sent=%d repaired=%d gave_up=%d)"),
		                           Scouting->GetUnitsSentToRepair(), Scouting->GetUnitsRepaired(),
		                           Scouting->GetRepairGiveUps());
	}
	if (Scouting->GetRaidUnitsNotLight() > 0)
	{
		Missing += FString::Printf(TEXT(" raid_took_heavier_units=%d"), Scouting->GetRaidUnitsNotLight());
	}
	if (Scouting->GetRaidCount() > 0 && not Scouting->GetLastRaidWasFromReserve()
		&& Scouting->GetFreeUnitsLeftByLastRaid() < Scouting->GetMainMinimumAtLastRaid())
	{
		Missing += FString::Printf(TEXT(" raid_starved_main_wave=%d<%d"), Scouting->GetFreeUnitsLeftByLastRaid(),
		                           Scouting->GetMainMinimumAtLastRaid());
	}
	return Missing;
}

void USkirmishReactTestSubsystem::SpawnHumanOutpost()
{
	using namespace SkirmishReactTest;
	if (not bM_SplitMode || bM_OutpostSpawnTried)
	{
		return;
	}
	bM_OutpostSpawnTried = true;
	UClass* const OutpostClass = LoadClass<ANomadicVehicle>(nullptr, OutpostClassPath);
	const FVector TowardAI = (M_AIStart - M_HumanStart).GetSafeNormal2D();
	const FVector Sideways = FVector::CrossProduct(TowardAI, FVector::UpVector);
	// Beside the HQ as seen from the AI, so the two groups have different sides to come from; else behind it.
	const FVector Directions[] = {Sideways, -Sideways, -TowardAI};
	const auto StartDeployed = [](AActor& Spawned)
	{
		const FBoolProperty* const StartAsBuilding = FindFProperty<FBoolProperty>(
			ANomadicVehicle::StaticClass(), TEXT("bStartAsConvertedToBuilding"));
		if (StartAsBuilding)
		{
			StartAsBuilding->SetPropertyValue_InContainer(&Spawned, true);
		}
	};
	for (const FVector& Direction : Directions)
	{
		FVector Ground = FVector::ZeroVector;
		if (not IsValid(OutpostClass) || not TryProjectTestSpot(*GetWorld(), M_HumanStart + Direction * OutpostDistance, Ground)
			|| FVector::Dist2D(Ground, M_HumanStart) < OutpostMinDistance)
		{
			continue;
		}
		AActor* const Outpost = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), OutpostClass, FTransform(TowardAI.Rotation(), Ground), static_cast<uint8>(HumanPlayer),
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn, StartDeployed);
		ANomadicVehicle* const OutpostTruck = Cast<ANomadicVehicle>(Outpost);
		const FBoolProperty* const Invulnerable = FindFProperty<FBoolProperty>(UHealthComponent::StaticClass(), TEXT("bIsInvulnerable"));
		if (UHealthComponent* const Health = OutpostTruck ? OutpostTruck->GetHealthComponent() : nullptr;
			Invulnerable && IsValid(Health))
		{
			Invulnerable->SetPropertyValue_InContainer(Health, true);
		}
		M_HumanOutpost = Outpost;
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST human outpost %s at=(%.0f,%.0f) from_hq=%.0f"),
		       *GetNameSafe(Outpost), Ground.X, Ground.Y, FVector::Dist2D(Ground, M_HumanStart));
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST human outpost not spawned: no ground beside the human start"));
}

bool USkirmishReactTestSubsystem::GetIsOutpostKnown(const ASkirmishEnemyController& Controller) const
{
	const AActor* const Outpost = M_HumanOutpost.Get();
	const USkirmishScoutingComponent* const Scouting = Controller.FindComponentByClass<USkirmishScoutingComponent>();
	if (not IsValid(Outpost) || not IsValid(Scouting))
	{
		return false;
	}
	for (const FVector& Known : Scouting->GetKnownHostileStructureLocations())
	{
		if (FVector::Dist2D(Known, Outpost->GetActorLocation()) <= SkirmishReactTest::OutpostKnownRadius)
		{
			return true;
		}
	}
	return false;
}

void USkirmishReactTestSubsystem::ProtectAndDeployHumanHq()
{
	// Nobody plays the human: without this the AI's first patrols kill the HQ truck and the match ends in minutes.
	// The HQ can spawn a moment after the match checks start, so this is tried every tick until it is there.
	ANomadicVehicle* const HumanHq = FRTS_Statics::GetPlayerHq(this);
	if (bM_HumanHqProtected || not IsValid(HumanHq))
	{
		return;
	}
	bM_HumanHqProtected = true;
	const FBoolProperty* const Invulnerable = FindFProperty<FBoolProperty>(UHealthComponent::StaticClass(), TEXT("bIsInvulnerable"));
	if (UHealthComponent* const Health = HumanHq->GetHealthComponent(); Invulnerable && IsValid(Health))
	{
		Invulnerable->SetPropertyValue_InContainer(Health, true);
	}
	// Deployed it is a structure the AI's scouts can report, so the attack-on-structure orders are exercised too.
	constexpr bool bSetUnitToIdle = true;
	const ECommandQueueError DeployResult = HumanHq->CreateBuildingAtLocation(
		HumanHq->GetActorLocation(), HumanHq->GetActorRotation(), bSetUnitToIdle);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST human HQ %s invulnerable, deploy order %s"), *HumanHq->GetName(),
	       DeployResult == ECommandQueueError::NoError ? TEXT("given") : TEXT("refused"));
}

void USkirmishReactTestSubsystem::PrepareSupplyPoints(const FVector& AIStart)
{
	using namespace SkirmishReactTest;
	UWorld& World = *GetWorld();
	TArray<ASupplyPoint*> SupplyPoints;
	for (TActorIterator<ASupplyPoint> It(&World); It; ++It)
	{
		SupplyPoints.Add(*It);
	}
	FVector SpawnLocation = FVector::ZeroVector;
	UClass* const SupplyPointClass = SupplyPoints.IsEmpty() ? LoadClass<ASupplyPoint>(nullptr, SupplyPointClassPath) : nullptr;
	if (SupplyPointClass
		&& TryProjectTestSpot(World, FMath::Lerp(AIStart, M_HumanStart, SpawnedSupplyPointFraction), SpawnLocation))
	{
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ASupplyPoint* const Spawned = World.SpawnActor<ASupplyPoint>(SupplyPointClass, SpawnLocation,
		                                                                  FRotator::ZeroRotator, Parameters))
		{
			SupplyPoints.Add(Spawned);
		}
	}
	for (ASupplyPoint* SupplyPoint : SupplyPoints)
	{
		const int32 OwnerAtStart = SupplyPoint->GetOwningPlayer();
		if (OwnerAtStart == AIPlayer)
		{
			// The AI must be seen taking it.
			SupplyPoint->ForceCaptureByPlayer(SupplyPointConstants::NeutralOwner);
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST supply point=%s owner_at_start=%d at=(%.0f,%.0f)"),
		       *SupplyPoint->GetName(), OwnerAtStart, SupplyPoint->GetActorLocation().X, SupplyPoint->GetActorLocation().Y);
	}
	M_SupplyPointCount = SupplyPoints.Num();
}

void USkirmishReactTestSubsystem::CheckReact(const double Now)
{
	using namespace SkirmishReactTest;
	const ASkirmishEnemyController* const Controller = FindAIController();
	if (not IsValid(Controller))
	{
		Finish(false, TEXT("the AI controller is gone"));
		return;
	}
	ProtectAndDeployHumanHq();
	UpdateWatchedValues();
	if (bM_JudgementMode)
	{
		UpdateJudgement();
	}
	else
	{
		SpawnHumanOutpost();
		UpdateIntruders();
		UpdateHumanStartReached();
	}
	if (Now - M_LastStatusAt >= StatusInterval)
	{
		M_LastStatusAt = Now;
		LogStatus();
	}
	if (GetHasPassed())
	{
		Finish(true, bM_JudgementMode
			             ? TEXT("strength hold, held wave sent, retreat back to the pool and a light harvester raid all seen")
			             : TEXT("attacks, base defence and supply capture all seen"));
		return;
	}
	if (Now - M_MatchStartedAt > TestLimit)
	{
		Finish(false, DescribeMissing());
	}
}

void USkirmishReactTestSubsystem::UpdateWatchedValues()
{
	const ASkirmishEnemyController* const Controller = FindAIController();
	const UEnemyDirectControlComponent* const DirectControl = Controller->GetEnemyDirectControlComponent();
	if (IsValid(DirectControl))
	{
		M_LargestPool = FMath::Max(M_LargestPool, DirectControl->GetRegisteredDirectControlUnits().Num());
	}
}

void USkirmishReactTestSubsystem::UpdateHumanStartReached()
{
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(GetWorld());
	if (bM_HumanStartReached || not IsValid(UnitManager))
	{
		return;
	}
	for (AActor* AIUnit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*UnitManager, SkirmishReactTest::AIPlayer))
	{
		bM_HumanStartReached |= FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*AIUnit), M_HumanStart)
			<= SkirmishReactTest::ReachedHumanStart;
	}
}

void USkirmishReactTestSubsystem::UpdateIntruders()
{
	using namespace SkirmishReactTest;
	const ASkirmishEnemyController* const Controller = FindAIController();
	const USkirmishBaseDefenseComponent* const BaseDefense = Controller->FindComponentByClass<USkirmishBaseDefenseComponent>();
	if (not IsValid(BaseDefense))
	{
		return;
	}
	const double GameTime = GetWorld()->GetTimeSeconds();
	if (not bM_IntrudersSpawned)
	{
		if (GameTime >= IntruderSpawnGameTime && not BaseDefense->GetIsBaseUnderAttack())
		{
			M_AlertsBeforeIntruders = BaseDefense->GetAlertCount();
			SpawnIntruders();
		}
		return;
	}
	if (not bM_IntrudersRemoved)
	{
		bM_AlertRaisedForIntruders |= BaseDefense->GetAlertCount() > M_AlertsBeforeIntruders;
		UpdateDefenderContact();
		if (GameTime - M_IntrudersSpawnedAtGameTime < IntruderLifeSeconds)
		{
			return;
		}
		bM_IntrudersRemoved = true;
		for (const TWeakObjectPtr<AActor>& Intruder : M_Intruders)
		{
			if (Intruder.IsValid())
			{
				Intruder->Destroy();
			}
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST intruders removed alert=%d contact=%d"),
		       bM_AlertRaisedForIntruders ? 1 : 0, bM_DefenderReachedIntruders ? 1 : 0);
		return;
	}
	bM_AlertCleared |= not BaseDefense->GetIsBaseUnderAttack();
}

void USkirmishReactTestSubsystem::SpawnIntruders()
{
	using namespace SkirmishReactTest;
	bM_IntrudersSpawned = true;
	M_IntrudersSpawnedAtGameTime = GetWorld()->GetTimeSeconds();
	UClass* const IntruderClass = LoadClass<AActor>(nullptr, IntruderClassPath);
	const FVector TowardHuman = (M_HumanStart - M_AIStart).GetSafeNormal2D();
	const FVector Sideways = FVector::CrossProduct(TowardHuman, FVector::UpVector);
	for (int32 IntruderIndex = 0; IntruderClass && IntruderIndex < IntruderCount; ++IntruderIndex)
	{
		const FVector Wanted = M_AIStart + TowardHuman * IntruderDistanceFromAIStart + Sideways * IntruderSpacing * IntruderIndex;
		FVector Ground = FVector::ZeroVector;
		if (not TryProjectTestSpot(*GetWorld(), Wanted, Ground))
		{
			continue;
		}
		constexpr double SpawnLift = 100.0;
		AActor* const Intruder = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), IntruderClass, FTransform((-TowardHuman).Rotation(), Ground + FVector(0, 0, SpawnLift)),
			static_cast<uint8>(HumanPlayer));
		if (IsValid(Intruder))
		{
			M_Intruders.Add(Intruder);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST intruders spawned=%d near=(%.0f,%.0f)"), M_Intruders.Num(),
	       (M_AIStart + TowardHuman * IntruderDistanceFromAIStart).X, (M_AIStart + TowardHuman * IntruderDistanceFromAIStart).Y);
}

void USkirmishReactTestSubsystem::UpdateDefenderContact()
{
	using namespace SkirmishReactTest;
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(GetWorld());
	if (bM_DefenderReachedIntruders || not IsValid(UnitManager))
	{
		return;
	}
	const TArray<AActor*> AIUnits = SkirmishUnitOrders::GetCombatUnitsOfPlayer(*UnitManager, AIPlayer);
	for (const TWeakObjectPtr<AActor>& Intruder : M_Intruders)
	{
		if (not Intruder.IsValid())
		{
			// Killed by the defenders or the base: that is contact too.
			bM_DefenderReachedIntruders = true;
			return;
		}
		for (AActor* AIUnit : AIUnits)
		{
			bM_DefenderReachedIntruders |= FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*AIUnit),
			                                               Intruder->GetActorLocation()) <= DefenderContactDistance;
		}
	}
}

bool USkirmishReactTestSubsystem::GetHasPassed() const
{
	return DescribeMissing().IsEmpty();
}

FString USkirmishReactTestSubsystem::DescribeMissing() const
{
	using namespace SkirmishReactTest;
	const ASkirmishEnemyController* const Controller = FindAIController();
	const USkirmishScoutingComponent* const Scouting = Controller->FindComponentByClass<USkirmishScoutingComponent>();
	const USkirmishBaseDefenseComponent* const BaseDefense = Controller->FindComponentByClass<USkirmishBaseDefenseComponent>();
	const USkirmishSupplyCaptureComponent* const SupplyCapture = Controller->FindComponentByClass<USkirmishSupplyCaptureComponent>();
	if (not Scouting || not BaseDefense || not SupplyCapture)
	{
		return TEXT("a skirmish component is missing on the AI controller");
	}
	if (bM_JudgementMode)
	{
		return DescribeJudgementMissing();
	}
	FString Missing;
	const int32 WavesSent = Scouting->GetSearchPatrolCount() + Scouting->GetAttackOrderCount();
	if (WavesSent < RequiredWaves)
	{
		Missing += FString::Printf(TEXT(" waves=%d/%d"), WavesSent, RequiredWaves);
	}
	if (not bM_HumanStartReached)
	{
		Missing += TEXT(" human_start_not_reached");
	}
	if (not bM_AlertRaisedForIntruders || BaseDefense->GetDefenseOrderCount() < 1)
	{
		Missing += TEXT(" no_base_defence_order");
	}
	if (not bM_DefenderReachedIntruders)
	{
		Missing += TEXT(" no_defender_contact");
	}
	if (not bM_AlertCleared)
	{
		Missing += TEXT(" alert_not_cleared");
	}
	if (M_SupplyPointCount > 0 && SupplyCapture->GetPointsCapturedCount() < 1)
	{
		Missing += TEXT(" no_supply_point_captured");
	}
	if (bM_SplitMode && Scouting->GetLargestSplitAssaultTargetCount() < RequiredSplitTargets)
	{
		Missing += FString::Printf(TEXT(" split_assault_targets=%d/%d(split_attacks=%d,outpost_known=%d)"),
		                           Scouting->GetLargestSplitAssaultTargetCount(), RequiredSplitTargets,
		                           Scouting->GetSplitAttackCount(), GetIsOutpostKnown(*Controller) ? 1 : 0);
	}
	return Missing;
}

ASkirmishEnemyController* USkirmishReactTestSubsystem::FindAIController() const
{
	for (TActorIterator<ASkirmishEnemyController> It(GetWorld()); It; ++It)
	{
		if (It->GetControlledPlayer() == SkirmishReactTest::AIPlayer)
		{
			return *It;
		}
	}
	return nullptr;
}

void USkirmishReactTestSubsystem::LogStatus() const
{
	const ASkirmishEnemyController* const Controller = FindAIController();
	const USkirmishScoutingComponent* const Scouting = Controller->FindComponentByClass<USkirmishScoutingComponent>();
	const USkirmishBaseDefenseComponent* const BaseDefense = Controller->FindComponentByClass<USkirmishBaseDefenseComponent>();
	const USkirmishSupplyCaptureComponent* const SupplyCapture = Controller->FindComponentByClass<USkirmishSupplyCaptureComponent>();
	const UEnemyDirectControlComponent* const DirectControl = Controller->GetEnemyDirectControlComponent();
	if (not Scouting || not BaseDefense || not SupplyCapture || not IsValid(DirectControl))
	{
		return;
	}
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_REACT_TEST status t=%.0fs game=%.0fs pool=%d free=%d largest_pool=%d reached_human=%d scouts=%d patrols=%d attack_orders=%d massed=%d known=%d alerts=%d defend_orders=%d under_attack=%d supply_points=%d capture_orders=%d captured=%d split_attacks=%d split_assaults=%d split_targets=%d staging=%d outpost_known=%d"),
	       FPlatformTime::Seconds() - M_MatchStartedAt, GetWorld()->GetTimeSeconds(),
	       DirectControl->GetRegisteredDirectControlUnits().Num(),
	       SkirmishUnitOrders::GetFreePoolUnits(*DirectControl, SkirmishReactTest::AIPlayer).Num(), M_LargestPool,
	       bM_HumanStartReached ? 1 : 0, Scouting->GetScoutMoveCount(), Scouting->GetSearchPatrolCount(), Scouting->GetAttackOrderCount(),
	       Scouting->GetMassedAttackCount(), Scouting->GetObservedHostileBaseCount(), BaseDefense->GetAlertCount(),
	       BaseDefense->GetDefenseOrderCount(), BaseDefense->GetIsBaseUnderAttack() ? 1 : 0, M_SupplyPointCount,
	       SupplyCapture->GetCaptureOrderCount(), SupplyCapture->GetPointsCapturedCount(),
	       Scouting->GetSplitAttackCount(), Scouting->GetSplitAssaultCount(),
	       Scouting->GetLargestSplitAssaultTargetCount(), Scouting->GetIsStagingSplitAttack() ? 1 : 0,
	       GetIsOutpostKnown(*Controller) ? 1 : 0);
	if (not bM_JudgementMode)
	{
		return;
	}
	const AActor* const Harvester = M_RaidHarvester.Get();
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_REACT_TEST judgement holds=%d held_sent=%d hold_timeouts=%d retreats=%d squad_retreat_orders=%d back_in_pool=%d raids=%d raid_not_light=%d own_light_vehicles=%d harvester=%s raided=%d defenders=%d reserve=%d raids_from_reserve=%d repair_sent=%d repaired=%d repair_gave_up=%d wave_to_post=%d"),
	       Scouting->GetStrengthHoldCount(), Scouting->GetHeldWavesSentCount(), Scouting->GetHoldTimeoutCount(),
	       Scouting->GetRetreatCount(), Scouting->GetSquadRetreatOrders(), Scouting->GetRetreatedUnitsBackInPool(),
	       Scouting->GetRaidCount(),
	       Scouting->GetRaidUnitsNotLight(), Scouting->GetLastOwnRaidVehicleCount(), *GetNameSafe(Harvester),
	       bM_HarvesterRaided ? 1 : 0, M_Defenders.Num(), Scouting->GetRaidReserveCount(),
	       Scouting->GetRaidsFromReserve(), Scouting->GetUnitsSentToRepair(), Scouting->GetUnitsRepaired(),
	       Scouting->GetRepairGiveUps(), Scouting->GetWaveVehiclesSentToRepairPost());
}

void USkirmishReactTestSubsystem::Finish(const bool bPassed, const FString& Reason)
{
	bM_Finished = true;
	if (IsValid(FindAIController()))
	{
		LogStatus();
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REACT_TEST RESULT %s reason=%s"), bPassed ? TEXT("PASS") : TEXT("FAIL"),
	       *Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif
