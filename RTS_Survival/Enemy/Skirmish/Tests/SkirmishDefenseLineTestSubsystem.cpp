#include "SkirmishDefenseLineTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishDefenseLineComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#endif

bool USkirmishDefenseLineTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && (FParse::Param(FCommandLine::Get(), TEXT("SkirmishTrench"))
		|| FParse::Param(FCommandLine::Get(), TEXT("SkirmishTrenchCrane"))
		|| FParse::Param(FCommandLine::Get(), TEXT("SkirmishTrenchMan")));
#else
	return false;
#endif
}

TStatId USkirmishDefenseLineTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishDefenseLineTestSubsystem, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS
namespace SkirmishDefenseLineFixture
{
	constexpr int32 SovietPlayer = 3;
	constexpr int32 SovietTeam = 1;
	constexpr int32 HostileTeam = 2;
	constexpr double ReadinessDelay = 5.0;
	constexpr double StartTimeout = 30.0;
	constexpr double ScenarioTimeout = 600.0;
	// -SkirmishTrenchMan runs its manning phases after the lines are dug.
	constexpr double TrenchManScenarioTimeout = 800.0;
	constexpr double ObjectiveCheckInterval = 1.0;
	constexpr double StatusInterval = 20.0;
	constexpr float TimeDilation = 4.f;
	// Points enough that the build order, not the budget, decides when pits come.
	constexpr int32 ScenarioBuildingPoints = 400;
	const FVector BaseLocation(12796, -15808, 0);
	const FVector HomeFieldOffset(0, -3200, 0);
	const FVector PatchOffsets[] = {FVector(-800, 0, 0), FVector(800, 0, 0)};
	const TCHAR* ResourcePaths[] =
	{
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal.Resource_Radixite_Crystal_NoDecal_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_Barrels.Resource_Metal_Barrels_C")
	};
	// The lines' own caps: home 100 m, 180 m once a crane stood; a line never runs longer than its spur and section.
	constexpr float MaximumHomeMetres = 100.f;
	constexpr float MaximumCraneHomeMetres = 180.f;

	/** -SkirmishTrenchCrane: the crane's outer lines and bunkers are objectives too. */
	bool IsCraneMode()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("SkirmishTrenchCrane"));
	}

	/** -SkirmishTrenchMan: after the lines, the AI's infantry must man them against an attacker. */
	bool IsTrenchManMode()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("SkirmishTrenchMan"));
	}

	bool IsBunker(const EBuildingExpansionType Type)
	{
		return Type == EBuildingExpansionType::BTX_RusBunkerMG || Type == EBuildingExpansionType::BTX_RusDomeBunker;
	}
	constexpr float MinimumLineMetres = 9.f;
	// No trench piece comes this close to a production building's mesh box.
	constexpr float BuildingClearance = 300.f;
	constexpr float NavCheckBeyondRing = 2500.f;
	// The map has no hostile HQ of its own; the lines face this one. Tried in order until one stands on reachable ground.
	const TCHAR* const HostileHQPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Ger_HQ_Truck.Ger_HQ_Truck_C");
	const FVector HostileHQOffsets[] = {FVector(-16000, 0, 0), FVector(0, 16000, 0), FVector(-12000, 12000, 0),
	                                   FVector(-9000, 0, 0)};
	const FVector HostileHQNavExtent(500, 500, 1000);
	// The hostile HQ of this run, and its health as last logged (the gone value once it is dead).
	TWeakObjectPtr<ANomadicVehicle> HostileHQ;
	constexpr float HostileHQGoneHealth = -1.f;
	constexpr float HostileHQNeighbourRadius = 12000.f;
	float LastHostileHQHealth = 0.f;
	float HighestHostileHQHealth = 0.f;
	bool bLoggedHostileHQNeighbours = false;
	// Where the hostile HQ stood when it was last seen: a destroyed HQ no longer says where it was.
	FVector LastHostileHQLocation = FVector::ZeroVector;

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

	bool SpawnResourcePair(UWorld& World, const FVector& Site)
	{
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(ResourcePaths); ++Index)
		{
			FVector Ground;
			UClass* ResourceClass = LoadClass<ACPPResourceMaster>(nullptr, ResourcePaths[Index]);
			if (not IsValid(ResourceClass) || not TryLocateGround(World, Site + PatchOffsets[Index], Ground))
			{
				return false;
			}
			FActorSpawnParameters Parameters;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (not IsValid(World.SpawnActor<ACPPResourceMaster>(ResourceClass, Ground, FRotator::ZeroRotator, Parameters)))
			{
				return false;
			}
		}
		return true;
	}

	/** @return Whether a human HQ, deployed as a building, stands far from the base for the lines to face. */
	bool SpawnHostileHQ(UWorld& World, const FVector& BaseAnchor)
	{
		UClass* HQClass = LoadClass<ANomadicVehicle>(nullptr, HostileHQPath);
		const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (not IsValid(HQClass) || not IsValid(Navigation))
		{
			return false;
		}
		for (const FVector& Offset : HostileHQOffsets)
		{
			FVector Ground;
			FNavLocation Projected;
			if (not TryLocateGround(World, BaseAnchor + Offset, Ground)
				|| not Navigation->ProjectPointToNavigation(Ground, Projected, HostileHQNavExtent))
			{
				continue;
			}
			const FTransform SpawnTransform(FRotator::ZeroRotator, Ground);
			ANomadicVehicle* HQ = World.SpawnActorDeferred<ANomadicVehicle>(
				HQClass, SpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (not IsValid(HQ))
			{
				return false;
			}
			// Protected Blueprint setting; set through reflection like a level-placed, already unpacked HQ.
			if (const FBoolProperty* StartAsBuilding = FindFProperty<FBoolProperty>(
				ANomadicVehicle::StaticClass(), TEXT("bStartAsConvertedToBuilding")))
			{
				StartAsBuilding->SetPropertyValue_InContainer(HQ, true);
			}
			HQ->FinishSpawning(SpawnTransform);
			// The map's own Soviet ML-20 pits shell the HQ to death within seconds of a rendered run; the HQ only
			// stands there to give the AI a direction to face. bIsInvulnerable is edit-only: set through reflection.
			const FBoolProperty* Invulnerable = FindFProperty<FBoolProperty>(
				UHealthComponent::StaticClass(), TEXT("bIsInvulnerable"));
			if (UHealthComponent* HQHealth = HQ->GetHealthComponent(); Invulnerable != nullptr && IsValid(HQHealth))
			{
				Invulnerable->SetPropertyValue_InContainer(HQHealth, true);
			}
			HostileHQ = HQ;
			LastHostileHQLocation = Ground;
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCH hostile_hq=%s"), *Ground.ToCompactString());
			return true;
		}
		return false;
	}

	/** @brief Logs the hostile HQ's health whenever it changed, with the armed strangers around it: without the HQ
	 * the AI has nothing to face, so a run that plans no line must show what happened to it. */
	void LogHostileHQHealth(UWorld& World)
	{
		const ANomadicVehicle* HQ = HostileHQ.Get();
		const UHealthComponent* Health = IsValid(HQ) ? HQ->GetHealthComponent() : nullptr;
		const float HealthNow = IsValid(Health) && RTSFunctionLibrary::RTSIsValid(const_cast<ANomadicVehicle*>(HQ))
			? Health->GetCurrentHealth() : HostileHQGoneHealth;
		if (FMath::IsNearlyEqual(HealthNow, LastHostileHQHealth))
		{
			return;
		}
		LastHostileHQHealth = HealthNow;
		if (IsValid(HQ))
		{
			LastHostileHQLocation = HQ->GetActorLocation();
		}
		const FVector HQLocation = LastHostileHQLocation;
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCH hostile_hq_health=%.0f at=%s"), HealthNow,
		       *HQLocation.ToCompactString());
		if (bLoggedHostileHQNeighbours || HealthNow >= HighestHostileHQHealth)
		{
			HighestHostileHQHealth = FMath::Max(HighestHostileHQHealth, HealthNow);
			return;
		}
		bLoggedHostileHQNeighbours = true;
		for (TActorIterator<AActor> Other(&World); Other; ++Other)
		{
			const URTSComponent* RTSComponent = Other->FindComponentByClass<URTSComponent>();
			if (not IsValid(RTSComponent) || RTSComponent->GetOwningPlayer() == RTSPlayers::HumanPlayer
				|| FVector::DistSquared2D(Other->GetActorLocation(), HQLocation) > FMath::Square(HostileHQNeighbourRadius))
			{
				continue;
			}
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCH hostile_hq_neighbour=%s player=%d distance=%.0f"),
			       *Other->GetName(), RTSComponent->GetOwningPlayer(),
			       FVector::Dist2D(Other->GetActorLocation(), HQLocation));
		}
	}

	bool IsProduction(const EBuildingExpansionType Type)
	{
		return Type == EBuildingExpansionType::BTX_RusBarracks || Type == EBuildingExpansionType::BTX_RusFactory
			|| Type == EBuildingExpansionType::BTX_RusIndustrialRefinery || Type == EBuildingExpansionType::BTX_RusAssemblyYard
			|| Type == EBuildingExpansionType::BTX_RusResearchCenter;
	}

	/** @return The first production building whose mesh box (grown by the clearance) holds a trench piece. */
	const ABuildingExpansion* FindBuildingOnTrench(UWorld& World, const ARTSFieldTrench& Trench)
	{
		for (TActorIterator<ABuildingExpansion> Building(&World); Building; ++Building)
		{
			const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Building->GetRootComponent());
			if (FRTSPlayers::GetOwningPlayerOfActor(*Building) != SovietPlayer || not IsProduction(Building->GetBuildingExpansionType())
				|| not IsValid(Mesh) || not IsValid(Mesh->GetStaticMesh()))
			{
				continue;
			}
			const FBox Box = Mesh->GetStaticMesh()->GetBoundingBox();
			const FTransform Frame(Building->GetActorRotation(), Mesh->GetComponentLocation(), Mesh->GetComponentScale());
			for (const FFieldTrenchPieceRuntime& Piece : Trench.GetPieces())
			{
				const FVector Local = Frame.InverseTransformPosition(Piece.GroundTransform.GetLocation());
				if (Local.X > Box.Min.X - BuildingClearance && Local.X < Box.Max.X + BuildingClearance
					&& Local.Y > Box.Min.Y - BuildingClearance && Local.Y < Box.Max.Y + BuildingClearance)
				{
					return *Building;
				}
			}
		}
		return nullptr;
	}

	/** @return Whether the pit's anchor is held by this trench and shows it joined. */
	bool IsPitJoinedToTrench(const ABuildingExpansion& Pit, const ARTSFieldTrench& Trench)
	{
		const UFieldTrenchAnchorComponent* Anchors = Pit.FindComponentByClass<UFieldTrenchAnchorComponent>();
		if (not IsValid(Anchors))
		{
			return false;
		}
		for (int32 AnchorIndex = 0; AnchorIndex < Anchors->GetAnchorCount(); ++AnchorIndex)
		{
			if (Anchors->GetAnchorOccupant(AnchorIndex) == &Trench)
			{
				return true;
			}
		}
		return false;
	}

	/** @return Whether units can still drive from the factory's exit out past the line ring. */
	bool CanLeaveBase(UWorld& World, const FSkirmishDefenseSite& Home)
	{
		const ABuildingExpansion* Factory = nullptr;
		for (TActorIterator<ABuildingExpansion> Building(&World); Building; ++Building)
		{
			if (FRTSPlayers::GetOwningPlayerOfActor(*Building) == SovietPlayer
				&& Building->GetBuildingExpansionType() == EBuildingExpansionType::BTX_RusFactory && Building->GetIsStanding())
			{
				Factory = *Building;
				break;
			}
		}
		if (not IsValid(Factory) || Home.ApproachYaws.IsEmpty())
		{
			return false;
		}
		constexpr float ApronDistance = 1400.f;
		const FVector Apron = Factory->GetActorTransform().TransformPosition(FVector(0.f, ApronDistance, 0.f));
		const float Yaw = FMath::DegreesToRadians(Home.ApproachYaws[0]);
		const FVector Outside = Home.Centre + FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f) * (Home.Radius + NavCheckBeyondRing);
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(&World, Apron, Outside);
		return IsValid(Path) && Path->IsValid() && not Path->IsPartial();
	}
}
#endif

void USkirmishDefenseLineTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace SkirmishDefenseLineFixture;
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
	LogHostileHQHealth(*GetWorld());
	const bool bPassed = CheckObjectives(bLog);
	if (not M_HardFailure.IsEmpty())
	{
		Finish(false, M_HardFailure);
	}
	else if (IsTrenchManMode())
	{
		FString ManningReason;
		const int32 ManningVerdict = UpdateTrenchManning(bPassed, ManningReason);
		if (ManningVerdict != 0)
		{
			Finish(ManningVerdict > 0, ManningReason);
		}
		else if (Now - M_ScenarioStartTime > TrenchManScenarioTimeout)
		{
			Finish(false, TEXT("trench_man_timeout"));
		}
	}
	else if (bPassed)
	{
		Finish(true, TEXT("lines_dug_and_pit_joined"));
	}
	else if (Now - M_ScenarioStartTime > ScenarioTimeout)
	{
		Finish(false, TEXT("objective_timeout"));
	}
#endif
}

#if RTS_WITH_MAP_TESTS
bool USkirmishDefenseLineTestSubsystem::StartScenario()
{
	using namespace SkirmishDefenseLineFixture;
	UWorld& World = *GetWorld();
	ACPPController* Player = Cast<ACPPController>(World.GetFirstPlayerController());
	FVector BaseAnchor;
	FVector HomeField;
	if (not IsValid(Player) || not TryLocateGround(World, BaseLocation, BaseAnchor)
		|| not TryLocateGround(World, BaseAnchor + HomeFieldOffset, HomeField) || not SpawnResourcePair(World, HomeField)
		|| not SpawnHostileHQ(World, BaseAnchor))
	{
		return false;
	}
	UnpauseGame(*Player);
	// Only the human is hostile: the lines face the human HQ, and the map's own AI stays out of it.
	for (int32 Slot = RTSPlayers::HumanPlayer; Slot <= RTSPlayers::MaxPlayers; ++Slot)
	{
		FRTSPlayers::SetPlayerTeam(Slot, Slot == RTSPlayers::HumanPlayer ? HostileTeam : SovietTeam);
	}
	const FTransform Transform(FRotator::ZeroRotator, BaseAnchor);
	ASkirmishEnemyController* Controller = World.SpawnActorDeferred<ASkirmishEnemyController>(
		ASkirmishEnemyController::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Controller))
	{
		return false;
	}
	// Defensive builds its crane right after the refinery: the crane mode then has time for outer lines and bunkers.
	Controller->ConfigureSkirmishPlayer(SovietPlayer, false,
	                                    IsCraneMode() ? ESkirmishPersonality::Defensive : ESkirmishPersonality::Balanced,
	                                    ESkirmishBuildFocus::Normal);
	Controller->FinishSpawning(Transform);
	M_Controller = Controller;
	UEnemyStrategicAIComponent* Economy = Controller->GetEnemyStrategicAIComponent();
	if (not IsValid(Economy))
	{
		return false;
	}
	Economy->AddBuildingPoints(ScenarioBuildingPoints);
	UGameplayStatics::SetGlobalTimeDilation(&World, TimeDilation);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCH fixture P%d base=%s"), SovietPlayer, *BaseAnchor.ToCompactString());
	return true;
}

bool USkirmishDefenseLineTestSubsystem::CheckObjectives(const bool bLog)
{
	using namespace SkirmishDefenseLineFixture;
	const ASkirmishEnemyController* Controller = M_Controller.Get();
	const USkirmishDefenseLineComponent* Lines = IsValid(Controller)
		? Controller->FindComponentByClass<USkirmishDefenseLineComponent>() : nullptr;
	if (not IsValid(Lines) || Lines->GetSites().IsEmpty())
	{
		return false;
	}
	UWorld& World = *GetWorld();
	const FSkirmishDefenseSite& Home = Lines->GetSites()[0];
	bM_SawCrane |= Lines->GetHasStandingCrane();
	int32 DugLines = 0;
	int32 CraneLinesDug = 0;
	int32 SlotPits = 0;
	int32 JoinedPits = 0;
	float LongestLineMetres = 0.f;
	for (const FSkirmishDefenseLine& Line : Home.Lines)
	{
		const ARTSFieldTrench* Trench = Line.Trench.Get();
		if (not IsValid(Trench))
		{
			continue;
		}
		++DugLines;
		CraneLinesDug += Line.bCraneLine ? 1 : 0;
		float Length = 0.f;
		for (const FFieldTrenchPieceRuntime& Piece : Trench->GetPieces())
		{
			Length += Piece.Placement.LengthCm;
		}
		LongestLineMetres = FMath::Max(LongestLineMetres, Length / 100.f);
		if (const ABuildingExpansion* Blocked = FindBuildingOnTrench(World, *Trench))
		{
			M_HardFailure = FString::Printf(TEXT("trench_in_building trench=%s building=%s"), *Trench->GetName(), *Blocked->GetName());
		}
		const ABuildingExpansion* Pit = Line.Pit.Get();
		if (IsValid(Pit))
		{
			++SlotPits;
			// The trench was dug before the pit (slots only exist on dug trenches); now the pit holds its start.
			JoinedPits += Pit->GetIsStanding() && IsPitJoinedToTrench(*Pit, *Trench) ? 1 : 0;
		}
	}
	const float MetresCap = bM_SawCrane ? MaximumCraneHomeMetres : MaximumHomeMetres;
	if (Home.DugMetres > MetresCap || DugLines > Home.Lines.Num())
	{
		M_HardFailure = FString::Printf(TEXT("trench_cap_exceeded metres=%.1f cap=%.0f lines=%d"), Home.DugMetres, MetresCap,
		                                DugLines);
	}
	int32 Bunkers = 0;
	for (TActorIterator<ABuildingExpansion> Building(&World); Building; ++Building)
	{
		if (FRTSPlayers::GetOwningPlayerOfActor(*Building) == SovietPlayer && Building->GetIsStanding()
			&& IsBunker(Building->GetBuildingExpansionType()))
		{
			++Bunkers;
		}
	}
	const bool bCanLeave = DugLines > 0 && CanLeaveBase(World, Home);
	if (bLog)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCH planned=%d approaches=%d radius=%.0f dug_lines=%d longest_m=%.1f "
		       "total_m=%.1f slot_pits=%d joined_pits=%d can_leave=%d crane=%d crane_lines=%d/%d bunkers=%d"),
		       Home.bIsPlanned ? 1 : 0, Home.ApproachYaws.Num(), Home.Radius, DugLines, LongestLineMetres, Home.DugMetres,
		       SlotPits, JoinedPits, bCanLeave ? 1 : 0, bM_SawCrane ? 1 : 0, CraneLinesDug,
		       Home.Lines.FilterByPredicate([](const FSkirmishDefenseLine& Line) { return Line.bCraneLine; }).Num(), Bunkers);
	}
	const bool bLinesDone = DugLines > 0 && LongestLineMetres >= MinimumLineMetres && JoinedPits > 0 && bCanLeave;
	return bLinesDone && (not IsCraneMode() || (CraneLinesDug > 0 && Bunkers > 0));
}

void USkirmishDefenseLineTestSubsystem::Finish(const bool bPassed, const FString& Reason)
{
	bM_Finished = true;
	CheckObjectives(true);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_TRENCH RESULT %s reason=%s"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *Reason);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif
