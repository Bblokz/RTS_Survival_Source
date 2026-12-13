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
	SpawnHumanOutpost();
	UpdateWatchedValues();
	UpdateIntruders();
	UpdateHumanStartReached();
	if (Now - M_LastStatusAt >= StatusInterval)
	{
		M_LastStatusAt = Now;
		LogStatus();
	}
	if (GetHasPassed())
	{
		Finish(true, TEXT("attacks, base defence and supply capture all seen"));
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
