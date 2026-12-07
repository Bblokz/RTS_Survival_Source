#include "SkirmishMapSmokeSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallGate/WallGateNavigation.h"
#include "RTS_Survival/Environment/Splines/DestructibleSpline/DestructibleSplineActor.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/NavCollision/NavCollisionEnvObstacle/RTSNavCollisionEnvObstacle.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkirmishMapSmoke, Log, All);

namespace SkirmishMapSmoke
{
	constexpr double StartDelaySeconds = 5.0;
	// Runtime nav modifiers rebuild their tiles asynchronously after BeginPlay.
	constexpr double NavCheckDelaySeconds = 25.0;
	constexpr double StatusIntervalSeconds = 30.0;
	constexpr double TimeLimitSeconds = 900.0;
	constexpr float TimeDilation = 3.f;
	constexpr int32 RequiredBuildingsPerAI = 3;
	const FVector PolyQueryExtent(150.0, 150.0, 400.0);
	const FVector RouteQueryExtent(800.0, 800.0, 2000.0);

	bool SegmentsCross2D(const FVector& A, const FVector& B, const FVector& C, const FVector& D)
	{
		const auto Cross = [](const FVector& P, const FVector& Q, const FVector& R)
		{
			return (Q.X - P.X) * (R.Y - P.Y) - (Q.Y - P.Y) * (R.X - P.X);
		};
		const double D1 = Cross(C, D, A);
		const double D2 = Cross(C, D, B);
		const double D3 = Cross(A, B, C);
		const double D4 = Cross(A, B, D);
		return ((D1 > 0 && D2 < 0) || (D1 < 0 && D2 > 0)) && ((D3 > 0 && D4 < 0) || (D3 < 0 && D4 > 0));
	}

	struct FSmokeRoute
	{
		bool bFound = false;
		float Length = -1.f;
		TArray<FVector> Points;
	};

	/**
	 * Vehicle routes run on the widest vehicle agent's navmesh (HeavyTank, 200 cm radius), so gates and gaps are tested
	 * at tank width; the default navmesh is the 35 cm Character agent. Falls back to the default when the map has none.
	 */
	ARecastNavMesh& FindVehicleNavMesh(UWorld& World, ARecastNavMesh& Fallback)
	{
		static const FName VehicleAgentName(TEXT("HeavyTank"));
		for (TActorIterator<ARecastNavMesh> It(&World); It; ++It)
		{
			if (It->GetConfig().Name == VehicleAgentName)
			{
				return **It;
			}
		}
		UE_LOG(LogSkirmishMapSmoke, Warning, TEXT("RTS_SKIRMISH_MAP no HeavyTank navmesh: vehicle routes use the default"));
		return Fallback;
	}

	/** Infantry routes exclude the breachable pipe area, as the RTS filter does for every infantry querier. */
	FSmokeRoute FindRoute(UNavigationSystemV1& NavSystem, ARecastNavMesh& NavMesh, const FVector& Start, const FVector& End,
	                      const bool bInfantry)
	{
		FSmokeRoute Route;
		FNavLocation From;
		FNavLocation To;
		if (not NavSystem.ProjectPointToNavigation(Start, From, RouteQueryExtent, &NavMesh)
			|| not NavSystem.ProjectPointToNavigation(End, To, RouteQueryExtent, &NavMesh))
		{
			return Route;
		}
		FSharedConstNavQueryFilter Filter = NavMesh.GetDefaultQueryFilter();
		if (bInfantry)
		{
			FSharedNavQueryFilter InfantryFilter = Filter->GetCopy();
			InfantryFilter->SetExcludedArea(static_cast<uint8>(NavMesh.GetAreaID(UNavArea_BreachableAnyVehicle::StaticClass())));
			Filter = InfantryFilter;
		}
		const FPathFindingResult Result = NavSystem.FindPathSync(FPathFindingQuery(nullptr, NavMesh, From.Location, To.Location, Filter));
		if (not Result.IsSuccessful() || not Result.Path.IsValid() || Result.IsPartial())
		{
			return Route;
		}
		Route.bFound = true;
		Route.Length = Result.Path->GetLength();
		for (const FNavPathPoint& Point : Result.Path->GetPathPoints())
		{
			Route.Points.Add(Point.Location);
		}
		return Route;
	}

	/** Path corners as "x,y x,y ..." so map tools can draw the route. */
	FString RoutePointsToString(const TArray<FVector>& Points)
	{
		FString Text;
		for (const FVector& Point : Points)
		{
			Text += FString::Printf(TEXT("%.0f,%.0f "), Point.X, Point.Y);
		}
		return Text;
	}

	struct FExtraRoute
	{
		FString Name;
		FVector Start;
		FVector End;
	};

	/** -SkirmishRoutes=name:x1,y1,x2,y2;name2:... (extra routes to measure, logged only). */
	TArray<FExtraRoute> ParseExtraRoutes()
	{
		constexpr int32 CoordinatesPerRoute = 4;
		TArray<FExtraRoute> Routes;
		FString Spec;
		if (not FParse::Value(FCommandLine::Get(), TEXT("SkirmishRoutes="), Spec, false))
		{
			return Routes;
		}
		TArray<FString> Entries;
		Spec.ParseIntoArray(Entries, TEXT(";"));
		for (const FString& Entry : Entries)
		{
			FString Name;
			FString Coordinates;
			TArray<FString> Numbers;
			if (not Entry.Split(TEXT(":"), &Name, &Coordinates)
				|| Coordinates.ParseIntoArray(Numbers, TEXT(",")) != CoordinatesPerRoute)
			{
				continue;
			}
			Routes.Add({Name, FVector(FCString::Atod(*Numbers[0]), FCString::Atod(*Numbers[1]), 0.0),
			            FVector(FCString::Atod(*Numbers[2]), FCString::Atod(*Numbers[3]), 0.0)});
		}
		return Routes;
	}
}
#endif

bool USkirmishMapSmokeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishMapSmoke"));
#else
	return false;
#endif
}

TStatId USkirmishMapSmokeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishMapSmokeSubsystem, STATGROUP_Tickables);
}

void USkirmishMapSmokeSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace SkirmishMapSmoke;
	if (bM_Finished)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (M_FirstTick == 0)
	{
		M_FirstTick = Now;
	}
	if (Now - M_FirstTick < StartDelaySeconds)
	{
		return;
	}
	if (M_StartedAt == 0)
	{
		if (not StartMatch())
		{
			Finish(false);
			return;
		}
		M_StartedAt = Now;
	}
	if (not bM_NavChecked && Now - M_StartedAt > NavCheckDelaySeconds)
	{
		bM_NavChecked = true;
		const bool bPipes = CheckPipelineNav();
		const bool bRoutes = CheckRoutes();
		bM_NavPassed = bPipes && bRoutes;
	}
	if (Now - M_LastStatusAt >= StatusIntervalSeconds)
	{
		M_LastStatusAt = Now;
		const int32 ReadyAIs = LogAIProgress();
		int32 AICount = 0;
		for (TActorIterator<ASkirmishEnemyController> It(GetWorld()); It; ++It)
		{
			++AICount;
		}
		if (bM_NavChecked && AICount > 0 && ReadyAIs == AICount)
		{
			Finish(bM_NavPassed);
			return;
		}
	}
	if (Now - M_StartedAt > TimeLimitSeconds)
	{
		Finish(false);
	}
#endif
}

#if RTS_WITH_MAP_TESTS
bool USkirmishMapSmokeSubsystem::StartMatch() const
{
	if (URTSGameInstance* Instance = GetWorld()->GetGameInstance<URTSGameInstance>(); Instance && not Instance->GetHasPlayerFaction())
	{
		Instance->SetPlayerFaction(ERTSFaction::GerStrikeDivision);
	}
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (not Player)
	{
		UE_LOG(LogSkirmishMapSmoke, Error, TEXT("RTS_SKIRMISH_MAP no player controller"));
		return false;
	}
	if (ACPPController* RTSPlayer = Cast<ACPPController>(Player); RTSPlayer && RTSPlayer->GetIsGameOnPause())
	{
		RTSPlayer->PauseAndLockGame(false);
		RTSPlayer->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	if (auto* Start = Player->FindComponentByClass<UPlayerStartGameControl>())
	{
		if (Start->GetIsWaitingForPlayerToStart())
		{
			Start->PlayerStartedGame();
		}
	}
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), SkirmishMapSmoke::TimeDilation);
	UE_LOG(LogSkirmishMapSmoke, Display, TEXT("RTS_SKIRMISH_MAP started map=%s"), *GetWorld()->GetMapName());
	return true;
}

bool USkirmishMapSmokeSubsystem::CheckPipelineNav() const
{
	using namespace SkirmishMapSmoke;
	const UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ARecastNavMesh* NavMesh = NavSystem ? Cast<ARecastNavMesh>(NavSystem->GetDefaultNavDataInstance()) : nullptr;
	if (not NavMesh)
	{
		UE_LOG(LogSkirmishMapSmoke, Error, TEXT("RTS_SKIRMISH_MAP no recast navmesh"));
		return false;
	}
	int32 Pipes = 0;
	int32 Boxes = 0;
	int32 BreachablePolys = 0;
	for (TActorIterator<ADestructibleSplineActor> It(GetWorld()); It; ++It)
	{
		TInlineComponentArray<URTSNavCollisionEnvObstacle*> NavBoxes(*It);
		if (NavBoxes.IsEmpty())
		{
			continue;
		}
		++Pipes;
		for (const URTSNavCollisionEnvObstacle* NavBox : NavBoxes)
		{
			++Boxes;
			const FVector Centre = NavBox->GetNavigationBounds().GetCenter();
			const NavNodeRef Poly = NavMesh->FindNearestPoly(Centre, PolyQueryExtent);
			const UClass* Area = Poly != INVALID_NAVNODEREF ? NavMesh->GetAreaClass(NavMesh->GetPolyAreaID(Poly)) : nullptr;
			if (Area == UNavArea_BreachableAnyVehicle::StaticClass())
			{
				++BreachablePolys;
			}
		}
	}
	const bool bPassed = Pipes > 0 && Boxes > 0 && BreachablePolys * 10 >= Boxes * 9;
	UE_LOG(LogSkirmishMapSmoke, Display, TEXT("RTS_SKIRMISH_MAP pipes=%d nav_boxes=%d breachable_polys=%d %s"),
	       Pipes, Boxes, BreachablePolys, bPassed ? TEXT("OK") : TEXT("FAIL"));
	return bPassed;
}

bool USkirmishMapSmokeSubsystem::CheckRoutes() const
{
	using namespace SkirmishMapSmoke;
	UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	ARecastNavMesh* NavMesh = NavSystem ? Cast<ARecastNavMesh>(NavSystem->GetDefaultNavDataInstance()) : nullptr;
	const APlayerStart* Human = nullptr;
	for (TActorIterator<APlayerStart> It(GetWorld()); It && not Human; ++It)
	{
		Human = *It;
	}
	const ASkirmishEnemyController* AI = nullptr;
	for (TActorIterator<ASkirmishEnemyController> It(GetWorld()); It && not AI; ++It)
	{
		AI = *It;
	}
	if (not NavMesh || not Human || not AI)
	{
		UE_LOG(LogSkirmishMapSmoke, Error, TEXT("RTS_SKIRMISH_MAP routes: missing navmesh, player start or AI"));
		return false;
	}
	const FVector Start = Human->GetActorLocation();
	const FVector End = AI->GetActorLocation();
	const FSmokeRoute Infantry = FindRoute(*NavSystem, *NavMesh, Start, End, true);
	const FSmokeRoute Vehicle = FindRoute(*NavSystem, FindVehicleNavMesh(*GetWorld(), *NavMesh), Start, End, false);
	const int32 InfantryPipeCrossings = CountPipeCrossings(Infantry.Points);
	UE_LOG(LogSkirmishMapSmoke, Display,
	       TEXT("RTS_SKIRMISH_MAP routes straight=%.0f infantry=%s len=%.0f pipe_crossings=%d vehicle=%s len=%.0f"),
	       FVector::Dist2D(Start, End), Infantry.bFound ? TEXT("OK") : TEXT("FAIL"), Infantry.Length,
	       InfantryPipeCrossings, Vehicle.bFound ? TEXT("OK") : TEXT("FAIL"), Vehicle.Length);
	UE_LOG(LogSkirmishMapSmoke, Display, TEXT("RTS_SKIRMISH_MAP path name=bases kind=infantry pts=%s"),
	       *RoutePointsToString(Infantry.Points));
	UE_LOG(LogSkirmishMapSmoke, Display, TEXT("RTS_SKIRMISH_MAP path name=bases kind=vehicle pts=%s"),
	       *RoutePointsToString(Vehicle.Points));
	LogExtraRoutes(*NavSystem, *NavMesh);
	return Infantry.bFound && Vehicle.bFound && InfantryPipeCrossings == 0;
}

int32 USkirmishMapSmokeSubsystem::CountPipeCrossings(const TArray<FVector>& Points) const
{
	int32 Crossings = 0;
	for (TActorIterator<ADestructibleSplineActor> It(GetWorld()); It; ++It)
	{
		TInlineComponentArray<URTSNavCollisionEnvObstacle*> NavBoxes(*It);
		for (const URTSNavCollisionEnvObstacle* NavBox : NavBoxes)
		{
			const FBox Box = NavBox->GetNavigationBounds();
			const FVector Centre = Box.GetCenter();
			const FVector Extent = Box.GetExtent();
			const bool bAlongX = Extent.X > Extent.Y;
			const FVector A = bAlongX ? Centre - FVector(Extent.X, 0, 0) : Centre - FVector(0, Extent.Y, 0);
			const FVector B = bAlongX ? Centre + FVector(Extent.X, 0, 0) : Centre + FVector(0, Extent.Y, 0);
			for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
			{
				Crossings += SkirmishMapSmoke::SegmentsCross2D(Points[Index], Points[Index + 1], A, B) ? 1 : 0;
			}
		}
	}
	return Crossings;
}

void USkirmishMapSmokeSubsystem::LogExtraRoutes(UNavigationSystemV1& NavSystem, ARecastNavMesh& NavMesh) const
{
	using namespace SkirmishMapSmoke;
	ARecastNavMesh& VehicleNavMesh = FindVehicleNavMesh(*GetWorld(), NavMesh);
	for (const FExtraRoute& Extra : ParseExtraRoutes())
	{
		// Kind 0: infantry (pipes excluded); 1: vehicle (crushes pipes, HeavyTank navmesh); 2: vehicle_gated (HeavyTank
		// navmesh with pipes excluded), which proves every gate and gap is wide enough for the widest tank.
		for (const int32 Kind : {0, 1, 2})
		{
			const bool bExcludePipes = Kind != 1;
			const FSmokeRoute Route = FindRoute(NavSystem, Kind == 0 ? NavMesh : VehicleNavMesh, Extra.Start, Extra.End,
			                                    bExcludePipes);
			const TCHAR* const KindName = Kind == 0 ? TEXT("infantry") : Kind == 1 ? TEXT("vehicle") : TEXT("vehicle_gated");
			UE_LOG(LogSkirmishMapSmoke, Display,
			       TEXT("RTS_SKIRMISH_MAP path name=%s kind=%s found=%d straight=%.0f len=%.0f pipe_crossings=%d pts=%s"),
			       *Extra.Name, KindName, Route.bFound ? 1 : 0,
			       FVector::Dist2D(Extra.Start, Extra.End), Route.Length, CountPipeCrossings(Route.Points),
			       *RoutePointsToString(Route.Points));
		}
	}
}

int32 USkirmishMapSmokeSubsystem::LogAIProgress() const
{
	int32 Ready = 0;
	for (TActorIterator<ASkirmishEnemyController> It(GetWorld()); It; ++It)
	{
		const auto* Construction = It->FindComponentByClass<USkirmishConstructionComponent>();
		UEnemyStrategicAIComponent* Strategy = It->GetEnemyStrategicAIComponent();
		const int32 Buildings = Construction ? Construction->GetConstructedBuildingCount() : 0;
		const int32 Units = Strategy ? Strategy->GetAliveBuildingTrainedUnitCount() : 0;
		UE_LOG(LogSkirmishMapSmoke, Display, TEXT("RTS_SKIRMISH_MAP P%d buildings=%d trained=%d at=%s"),
		       It->GetControlledPlayer(), Buildings, Units, *It->GetActorLocation().ToCompactString());
		Ready += Buildings >= SkirmishMapSmoke::RequiredBuildingsPerAI && Units > 0 ? 1 : 0;
	}
	return Ready;
}

void USkirmishMapSmokeSubsystem::Finish(const bool bPassed)
{
	bM_Finished = true;
	LogAIProgress();
	UE_LOG(LogSkirmishMapSmoke, Display, TEXT("RTS_SKIRMISH_MAP RESULT %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"));
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif
