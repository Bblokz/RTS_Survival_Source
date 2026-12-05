// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldFreezeChainManager.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldCampaign/CampaignGeneration/GeneratorWorldCampaign/GeneratorWorldCampaign.h"
#include "RTS_Survival/WorldCampaign/CampaignProgress/WorldCampaignProgressManager.h"
#include "RTS_Survival/WorldCampaign/CampaignProgress/WorldCampaignRules.h"
#include "RTS_Survival/WorldCampaign/CampaignProgress/WorldCampaignRulesSettings.h"
#include "RTS_Survival/WorldCampaign/EnemyTurn/WorldEnemyTurnDirector.h"
#include "RTS_Survival/WorldCampaign/FreezeChain/WorldFreezeChainRules.h"
#include "RTS_Survival/WorldCampaign/FreezeChain/WorldFreezeChainSettings.h"
#include "RTS_Survival/WorldCampaign/WorldMapObjects/AnchorPoint/AnchorPoint.h"
#include "RTS_Survival/WorldCampaign/WorldMapObjects/Connection/Connection.h"
#include "RTS_Survival/WorldCampaign/WorldMapObjects/ConnectionSpline/WorldConnectionSplineRenderer.h"
#include "RTS_Survival/WorldCampaign/WorldPlayer/Controller/WorldPlayerController.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSWorldFreezeChain, Log, All);

namespace WorldFreezeChainManagerPrivate
{
	// The models have their front on +Y after import; the map camera looks along +X.
	constexpr float RelayYawToCamera = 90.f;

	FVector2D GetXY(const FVector& Location)
	{
		return FVector2D(Location.X, Location.Y);
	}

	void AddRoad(TArray<FWorldFreezeChainRoad>& InOutRoads, const AAnchorPoint* AnchorA, const AAnchorPoint* AnchorB)
	{
		if (not IsValid(AnchorA) || not IsValid(AnchorB))
		{
			return;
		}

		FWorldFreezeChainRoad Road;
		Road.AnchorKeyA = AnchorA->GetAnchorKey();
		Road.AnchorKeyB = AnchorB->GetAnchorKey();
		Road.LocationA = GetXY(AnchorA->GetActorLocation());
		Road.LocationB = GetXY(AnchorB->GetActorLocation());
		InOutRoads.Add(Road);
	}

	/** Every pair of places a connection joins; a three-way connection joins all three with each other. */
	void AddRoadsOfConnection(TArray<FWorldFreezeChainRoad>& InOutRoads, const AConnection& Connection)
	{
		const TArray<TObjectPtr<AAnchorPoint>>& ConnectedAnchors = Connection.GetConnectedAnchors();
		for (int32 FirstIndex = 0; FirstIndex < ConnectedAnchors.Num(); ++FirstIndex)
		{
			for (int32 SecondIndex = FirstIndex + 1; SecondIndex < ConnectedAnchors.Num(); ++SecondIndex)
			{
				AddRoad(InOutRoads, ConnectedAnchors[FirstIndex], ConnectedAnchors[SecondIndex]);
			}
		}
	}
}

UWorldFreezeChainManager::UWorldFreezeChainManager()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWorldFreezeChainManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	const AWorldPlayerController* const WorldPlayerController = M_WorldPlayerController.Get();
	UWorldEnemyTurnDirector* const EnemyTurnDirector = IsValid(WorldPlayerController)
		                                                   ? WorldPlayerController->GetWorldEnemyTurnDirector()
		                                                   : nullptr;
	if (IsValid(EnemyTurnDirector))
	{
		EnemyTurnDirector->OnEnemyTurnFinished.RemoveDynamic(this, &UWorldFreezeChainManager::HandleEnemyTurnFinished);
	}

	ClearRelayMeshes();
	Super::EndPlay(EndPlayReason);
}

void UWorldFreezeChainManager::InitializeFreezeChain(AWorldPlayerController* WorldPlayerController)
{
	if (not IsValid(WorldPlayerController))
	{
		return;
	}

	M_WorldPlayerController = WorldPlayerController;
	M_ProgressManager = WorldPlayerController->GetWorldCampaignProgressManager();
	M_WorldGenerator = WorldPlayerController->GetWorldGenerator();
	if (UWorldEnemyTurnDirector* const EnemyTurnDirector = WorldPlayerController->GetWorldEnemyTurnDirector())
	{
		EnemyTurnDirector->OnEnemyTurnFinished.AddUniqueDynamic(this, &UWorldFreezeChainManager::HandleEnemyTurnFinished);
	}

	BuildRoute();
	RefreshFreezeChain();
}

void UWorldFreezeChainManager::HandleEnemyTurnFinished(const FWorldEnemyTurnSummary& /*Summary*/)
{
	RefreshFreezeChain();
}

void UWorldFreezeChainManager::RefreshFreezeChain()
{
	if (not UWorldFreezeChainSettings::Get()->bEnableFreezeChain)
	{
		return;
	}

	if (M_Snapshot.RouteAnchorKeys.Num() == 0)
	{
		BuildRoute();
	}

	UpdateSnapshotFromState();
	RedrawRelays();
	RedrawFrost();
	LogSnapshot();
	OnFreezeChainChanged.Broadcast(M_Snapshot);
}

void UWorldFreezeChainManager::BuildRoute()
{
	M_Snapshot.RouteAnchorKeys.Reset();
	M_Snapshot.RouteLocations.Reset();
	M_Snapshot.RelaySlotCount = 0;
	if (not GetIsValidWorldGenerator())
	{
		return;
	}

	const FWorldCampaignPlacementState& PlacementState = M_WorldGenerator->GetPlacementState();
	TArray<FWorldFreezeChainRoad> Roads;
	for (const TObjectPtr<AConnection>& Connection : PlacementState.CachedConnections)
	{
		if (IsValid(Connection))
		{
			WorldFreezeChainManagerPrivate::AddRoadsOfConnection(Roads, *Connection);
		}
	}

	WorldFreezeChainRules::BuildChainRoute(Roads, PlacementState.EnemyHQAnchorKey, PlacementState.PlayerHQAnchorKey,
	                                       M_Snapshot.RouteAnchorKeys);
	TMap<FGuid, FVector> LocationByKey;
	for (const TObjectPtr<AAnchorPoint>& AnchorPoint : PlacementState.CachedAnchors)
	{
		if (IsValid(AnchorPoint))
		{
			LocationByKey.Add(AnchorPoint->GetAnchorKey(), AnchorPoint->GetActorLocation());
		}
	}

	for (const FGuid& RouteAnchorKey : M_Snapshot.RouteAnchorKeys)
	{
		M_Snapshot.RouteLocations.Add(LocationByKey.FindRef(RouteAnchorKey));
	}
	M_Snapshot.RelaySlotCount = WorldFreezeChainRules::GetRelaySlotCount(M_Snapshot.RouteAnchorKeys.Num());
}

int32 UWorldFreezeChainManager::GetFreezePointsForAllStages()
{
	const FWorldCampaignRuleNumbers& RuleNumbers = UWorldCampaignRulesSettings::GetNumbers();
	int32 PointsForAllStages = 0;
	for (int32 StageIndex = 0; not WorldCampaignRules::GetIsFreezeComplete(RuleNumbers, StageIndex); ++StageIndex)
	{
		PointsForAllStages += WorldCampaignRules::GetFreezePointsNeededForStage(RuleNumbers, StageIndex);
	}
	return PointsForAllStages;
}

int32 UWorldFreezeChainManager::GetFreezePointsPaid(const FWorldEnemyTurnState& EnemyTurnState)
{
	const FWorldCampaignRuleNumbers& RuleNumbers = UWorldCampaignRulesSettings::GetNumbers();
	int32 PointsPaid = FMath::Max(0, EnemyTurnState.FreezeProgressPoints);
	for (int32 StageIndex = 0; StageIndex < EnemyTurnState.FreezeStage; ++StageIndex)
	{
		PointsPaid += WorldCampaignRules::GetFreezePointsNeededForStage(RuleNumbers, StageIndex);
	}
	return PointsPaid;
}

void UWorldFreezeChainManager::UpdateSnapshotFromState()
{
	const FWorldEnemyTurnState* const EnemyTurnState = GetEnemyTurnState();
	if (EnemyTurnState == nullptr)
	{
		M_Snapshot.RelaysBuilt = 0;
		M_Snapshot.WorkingRelays = 0;
		return;
	}

	M_Snapshot.RelaysBuilt = WorldFreezeChainRules::GetRelaysBuilt(
		M_Snapshot.RelaySlotCount, GetFreezePointsPaid(*EnemyTurnState), GetFreezePointsForAllStages());
	M_Snapshot.DestroyedRelaySlot = EnemyTurnState->DestroyedRelaySlot;
	M_Snapshot.RelayRebuildDebt = EnemyTurnState->RelayRebuildDebt;
	M_Snapshot.WorkingRelays = WorldFreezeChainRules::GetWorkingRelayCount(
		M_Snapshot.RelaysBuilt, M_Snapshot.DestroyedRelaySlot);
}

FVector UWorldFreezeChainManager::GetRelayLocationForSlot(const int32 RelaySlot) const
{
	const FVector RoadStart = M_Snapshot.RouteLocations[RelaySlot];
	const FVector RoadEnd = M_Snapshot.RouteLocations[RelaySlot + 1];
	constexpr float HalfWay = 0.5f;
	FVector RoadMiddle = FMath::Lerp(RoadStart, RoadEnd, HalfWay);
	FVector RoadDirection = (RoadEnd - RoadStart).GetSafeNormal2D();

	// The drawn road curves, so its own middle is better than the straight one when the renderer has it.
	const AWorldPlayerController* const WorldPlayerController = M_WorldPlayerController.Get();
	const AWorldConnectionSplineRenderer* const RoadRenderer = IsValid(WorldPlayerController)
		                                                          ? WorldPlayerController->GetConnectionSplineRenderer()
		                                                          : nullptr;
	if (IsValid(RoadRenderer))
	{
		(void)RoadRenderer->TryGetRoadMiddle(M_Snapshot.RouteAnchorKeys[RelaySlot], M_Snapshot.RouteAnchorKeys[RelaySlot + 1],
		                                     RoadMiddle, RoadDirection);
	}

	const FVector SideDirection(-RoadDirection.Y, RoadDirection.X, 0.f);
	FVector RelayLocation = RoadMiddle + SideDirection * UWorldFreezeChainSettings::Get()->RelaySideOffset;
	RelayLocation.Z = RoadStart.Z;
	return RelayLocation;
}

bool UWorldFreezeChainManager::TryGetRelayLocation(const int32 RelaySlot, FVector& OutLocation) const
{
	if (RelaySlot < 0 || RelaySlot >= M_Snapshot.RelaySlotCount || not M_Snapshot.RouteLocations.IsValidIndex(RelaySlot + 1))
	{
		return false;
	}

	OutLocation = GetRelayLocationForSlot(RelaySlot);
	return true;
}

bool UWorldFreezeChainManager::TryGetChainHeadLocation(FVector& OutLocation) const
{
	return TryGetRelayLocation(M_Snapshot.WorkingRelays - 1, OutLocation);
}

bool UWorldFreezeChainManager::GetIsLocationFrozen(const FVector& WorldLocation) const
{
	TArray<FVector2D> RouteLocations2D;
	RouteLocations2D.Reserve(M_Snapshot.RouteLocations.Num());
	for (const FVector& RouteLocation : M_Snapshot.RouteLocations)
	{
		RouteLocations2D.Add(WorldFreezeChainManagerPrivate::GetXY(RouteLocation));
	}

	const UWorldFreezeChainSettings* const Settings = UWorldFreezeChainSettings::Get();
	return Settings->bEnableFreezeChain && WorldFreezeChainRules::GetIsLocationFrozen(
		WorldFreezeChainManagerPrivate::GetXY(WorldLocation), RouteLocations2D, M_Snapshot.WorkingRelays,
		Settings->FrozenCorridorHalfWidth);
}

int32 UWorldFreezeChainManager::GetFreezeStrikeCountAt(const FVector& WorldLocation) const
{
	const FWorldEnemyTurnState* const EnemyTurnState = GetEnemyTurnState();
	if (EnemyTurnState == nullptr || not GetIsLocationFrozen(WorldLocation))
	{
		return 0;
	}

	return UWorldFreezeChainSettings::Get()->GetStrikeCountOnFrozenGround(EnemyTurnState->FreezeStage);
}

bool UWorldFreezeChainManager::DestroyRelay(const int32 RelaySlot)
{
	FWorldEnemyTurnState* const EnemyTurnState = GetMutableEnemyTurnState();
	// Only a working relay can be destroyed, and only one relay lies destroyed at a time.
	if (EnemyTurnState == nullptr || RelaySlot < 0 || RelaySlot >= M_Snapshot.WorkingRelays
		|| EnemyTurnState->DestroyedRelaySlot != INDEX_NONE)
	{
		return false;
	}

	EnemyTurnState->DestroyedRelaySlot = RelaySlot;
	EnemyTurnState->RelayRebuildDebt = FMath::Max(0, UWorldFreezeChainSettings::Get()->RelayRebuildCost);
	RefreshFreezeChain();
	return true;
}

void UWorldFreezeChainManager::ClearRelayMeshes()
{
	for (const TObjectPtr<AStaticMeshActor>& RelayActor : M_RelayMeshes)
	{
		if (IsValid(RelayActor))
		{
			RelayActor->Destroy();
		}
	}
	M_RelayMeshes.Reset();
}

void UWorldFreezeChainManager::RedrawRelays()
{
	ClearRelayMeshes();
	UWorld* const World = GetWorld();
	const UWorldFreezeChainSettings* const Settings = UWorldFreezeChainSettings::Get();
	// Quiet without the meshes: the relay look is optional content, the chain still works.
	UStaticMesh* const RelayMesh = Settings->RelayMesh.LoadSynchronous();
	UStaticMesh* const WreckMesh = Settings->RelayWreckMesh.LoadSynchronous();
	if (not IsValid(World) || not IsValid(RelayMesh))
	{
		return;
	}

	for (int32 RelaySlot = 0; RelaySlot < M_Snapshot.RelaysBuilt; ++RelaySlot)
	{
		FVector RelayLocation;
		const bool bIsDestroyed = RelaySlot == M_Snapshot.DestroyedRelaySlot;
		UStaticMesh* const SlotMesh = bIsDestroyed && IsValid(WreckMesh) ? WreckMesh : RelayMesh;
		if (not TryGetRelayLocation(RelaySlot, RelayLocation))
		{
			continue;
		}

		// An actor of its own: a component on the player controller would not render, a controller is hidden.
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AStaticMeshActor* const RelayActor = World->SpawnActor<AStaticMeshActor>(
			RelayLocation, FRotator(0.f, WorldFreezeChainManagerPrivate::RelayYawToCamera, 0.f), SpawnParameters);
		UStaticMeshComponent* const RelayComponent = IsValid(RelayActor) ? RelayActor->GetStaticMeshComponent() : nullptr;
		if (not IsValid(RelayComponent))
		{
			continue;
		}

		RelayComponent->SetMobility(EComponentMobility::Movable);
		RelayComponent->SetStaticMesh(SlotMesh);
		RelayComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		RelayComponent->SetCanEverAffectNavigation(false);
		RelayActor->SetActorScale3D(FVector(Settings->RelayScale));
		M_RelayMeshes.Add(RelayActor);
		UE_LOG(LogRTSWorldFreezeChain, Display,
		       TEXT("RTS_FREEZECHAIN relay slot=%d %s at (%.0f, %.0f, %.0f) mesh=%s boundsRadius=%.0f registered=%d"),
		       RelaySlot, bIsDestroyed ? TEXT("wreck") : TEXT("standing"), RelayActor->GetActorLocation().X,
		       RelayActor->GetActorLocation().Y, RelayActor->GetActorLocation().Z, *GetNameSafe(SlotMesh),
		       RelayComponent->Bounds.SphereRadius, RelayComponent->IsRegistered() ? 1 : 0);
	}
}

void UWorldFreezeChainManager::RedrawFrost() const
{
	const AWorldPlayerController* const WorldPlayerController = M_WorldPlayerController.Get();
	AWorldConnectionSplineRenderer* const RoadRenderer = IsValid(WorldPlayerController)
		                                                    ? WorldPlayerController->GetConnectionSplineRenderer()
		                                                    : nullptr;
	if (not IsValid(RoadRenderer))
	{
		return;
	}

	TArray<TPair<FGuid, FGuid>> FrostedRoads;
	const int32 FrozenRoadCount = FMath::Min(M_Snapshot.WorkingRelays, M_Snapshot.RelaySlotCount);
	for (int32 RelaySlot = 0; RelaySlot < FrozenRoadCount; ++RelaySlot)
	{
		FrostedRoads.Emplace(M_Snapshot.RouteAnchorKeys[RelaySlot], M_Snapshot.RouteAnchorKeys[RelaySlot + 1]);
	}
	(void)RoadRenderer->SetFrostedRoads(FrostedRoads);
}

void UWorldFreezeChainManager::LogSnapshot() const
{
	UE_LOG(LogRTSWorldFreezeChain, Display,
	       TEXT("RTS_FREEZECHAIN routePlaces=%d slots=%d built=%d working=%d destroyedSlot=%d rebuildDebt=%d relayMeshes=%d"),
	       M_Snapshot.RouteAnchorKeys.Num(), M_Snapshot.RelaySlotCount, M_Snapshot.RelaysBuilt, M_Snapshot.WorkingRelays,
	       M_Snapshot.DestroyedRelaySlot, M_Snapshot.RelayRebuildDebt, M_RelayMeshes.Num());
}

const FWorldEnemyTurnState* UWorldFreezeChainManager::GetEnemyTurnState() const
{
	return GetIsValidProgressManager() ? &M_ProgressManager->GetProgressState().EnemyTurn : nullptr;
}

FWorldEnemyTurnState* UWorldFreezeChainManager::GetMutableEnemyTurnState() const
{
	return GetIsValidProgressManager() ? &M_ProgressManager->GetMutableProgressState().EnemyTurn : nullptr;
}

bool UWorldFreezeChainManager::GetIsValidWorldPlayerController() const
{
	if (M_WorldPlayerController.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, TEXT("M_WorldPlayerController"), TEXT("UWorldFreezeChainManager::GetIsValidWorldPlayerController"), this);
	return false;
}

bool UWorldFreezeChainManager::GetIsValidProgressManager() const
{
	if (M_ProgressManager.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, TEXT("M_ProgressManager"), TEXT("UWorldFreezeChainManager::GetIsValidProgressManager"), this);
	return false;
}

bool UWorldFreezeChainManager::GetIsValidWorldGenerator() const
{
	if (M_WorldGenerator.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, TEXT("M_WorldGenerator"), TEXT("UWorldFreezeChainManager::GetIsValidWorldGenerator"), this);
	return false;
}
