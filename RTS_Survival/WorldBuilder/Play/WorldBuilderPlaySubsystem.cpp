// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPlaySubsystem.h"

#include "Engine/BlockingVolume.h"
#include "Algo/Count.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/GameModeBase.h"
#include "AI/NavDataGenerator.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/SubSystems/EnemyControllerSubsystem/EnemyControllerSubsystem.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopDirector.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopMaps.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Game/WorldBuilderGameMode.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderDoodads.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderPlacement.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderLight.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "TimerManager.h"
#include "WorldBuilderCustomMaps.h"
#include "WorldBuilderMissionSubsystem.h"
#include "WorldBuilderOwnedUnits.h"
#include "WorldBuilderRegionMarks.h"

#define LOCTEXT_NAMESPACE "WorldBuilderPlay"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderPlay, Log, All);

namespace WorldBuilderPlayPrivate
{
	const FName FogOfWarExtentProperty(TEXT("MapExtent"));

	/** The fog of war manager is found by its property, so the builder does not depend on its class. */
	void SetFogOfWarExtent(AActor& Actor, const float HalfExtentCm)
	{
		if (FFloatProperty* FloatProperty = FindFProperty<FFloatProperty>(Actor.GetClass(), FogOfWarExtentProperty))
		{
			FloatProperty->SetPropertyValue_InContainer(&Actor, HalfExtentCm);
		}
	}
}

bool UWorldBuilderPlaySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UWorldBuilderPlaySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	M_ActorsInitializedHandle = FWorldDelegates::OnWorldInitializedActors.AddUObject(
		this, &UWorldBuilderPlaySubsystem::OnActorsInitialized);
}

void UWorldBuilderPlaySubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldInitializedActors.Remove(M_ActorsInitializedHandle);
	M_MapLook.Stop();
	Super::Deinitialize();
}

FGuid UWorldBuilderPlaySubsystem::GetMatchMapId() const
{
	const UWorld* const World = GetWorld();
	const URTSGameInstance* const GameInstance = World ? World->GetGameInstance<URTSGameInstance>() : nullptr;
	const bool bIsBuilder = World && Cast<AWorldBuilderGameMode>(World->GetAuthGameMode()) != nullptr;
	if (not GameInstance || bIsBuilder || not GameInstance->GetHasActiveSkirmishMatch())
	{
		return FGuid();
	}
	const FSkirmishMatchSetup& Setup = GameInstance->GetSkirmishMatchSetup();
	const UWorldBuilderMapDefinition* const Map = Cast<UWorldBuilderMapDefinition>(Setup.MapDefinition.Get());
	const FString Package = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	return Map && Setup.MapPackageName == Package ? Map->MapId : FGuid();
}

void UWorldBuilderPlaySubsystem::OnActorsInitialized(const UWorld::FActorsInitializedParams& Params)
{
	if (Params.World != GetWorld())
	{
		return;
	}
	const bool bIsCoop = GetIsCoopMatch();
	const FGuid MapId = bIsCoop ? FGuid() : GetMatchMapId();
	if (not bIsCoop && not MapId.IsValid())
	{
		return;
	}
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Document = bIsCoop ? LoadCoopDocument(Error) : LoadMatchDocument(MapId, Error);
	if (not Document.IsValid())
	{
		Fail(Error.ToString());
		return;
	}
	if (bIsCoop && URTSLobbyService::Frozen(GetWorld())->Shared.Custom.GetIsShipped())
	{
		JoinShippedLevel(Document.ToSharedRef());
		return;
	}
	ApplyDocument(Document.ToSharedRef());
}

void UWorldBuilderPlaySubsystem::JoinShippedLevel(const TSharedRef<FWorldBuilderDocument>& Document)
{
	UWorldBuilderCoopDirector* const Coop = GetWorld()->GetSubsystem<UWorldBuilderCoopDirector>();
	if (not IsValid(Coop))
	{
		Fail(TEXT("the match has no director"));
		return;
	}
	TArray<TWeakObjectPtr<AActor>> Resources;
	for (TActorIterator<ACPPResourceMaster> It(GetWorld()); It; ++It)
	{
		Resources.Add(*It);
	}
	RemoveTemplateEnemy();
	M_LevelGround = NewObject<UWorldBuilderTerrain>(this);
	M_LevelGround->ReadLevelGround();
	Coop->InitMatch(Document, *M_LevelGround, Resources);
	UE_LOG(LogWorldBuilderPlay, Display, TEXT("RTS_CUSTOM_MAP joined level map=%s starts=%d resources=%d"),
	       *Document->Header.Name, Document->Header.Starts.Num(), Resources.Num());
}

bool UWorldBuilderPlaySubsystem::GetIsCoopMatch() const
{
	const FRTSCoopMatchSetup* const Setup = URTSLobbyService::Frozen(GetWorld());
	// The setup of a match that was left can still be there when the player starts alone on the same map.
	return Setup && Setup->Shared.Map == ERTSCoopMap::Custom && GetWorld()->URL.HasOption(TEXT("RTSCoop"));
}

TSharedPtr<FWorldBuilderDocument> UWorldBuilderPlaySubsystem::LoadCoopDocument(FText& OutError) const
{
	const FRTSCoopMatchSetup* const Setup = URTSLobbyService::Frozen(GetWorld());
	return Setup ? WorldBuilderCoopMaps::Load(Setup->Shared.Custom, OutError) : nullptr;
}

void UWorldBuilderPlaySubsystem::ApplyDocument(const TSharedRef<FWorldBuilderDocument>& Document)
{
	const double StartTime = FPlatformTime::Seconds();
	if (not ApplyTerrain(*Document))
	{
		return;
	}
	const FWorldBuilderDefaultLight DefaultLight = WorldBuilderLight::ReadDefaults(*GetWorld());
	WorldBuilderLight::ApplyFunction(DefaultLight, Document->LightFunction);
	FitLevelToSize(Document->Header.GetHalfExtentCm());
	SpawnObjects(*Document);
	ShowRoads(*Document);
	MakeFog(*Document);
	MakeLamps(*Document);
	M_MapLook.Start(*GetWorld(), DefaultLight, *Document, M_FogSheets, M_LampLights);
	RemoveTemplateEnemy();
	UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	if (Document->Header.Type == EWorldBuilderMapType::Mission && IsValid(Mission))
	{
		Mission->StartMission(Document, *M_Terrain);
	}
	if (UWorldBuilderOwnedUnits* const OwnedUnits = GetWorld()->GetSubsystem<UWorldBuilderOwnedUnits>())
	{
		OwnedUnits->Init(Document, *M_Terrain);
	}
	if (Document->Header.Type != EWorldBuilderMapType::Skirmish)
	{
		GetWorld()->SpawnActor<AWorldBuilderRegionMarks>()->Init(Document->Mission, *M_Terrain);
	}
	UWorldBuilderCoopDirector* const Coop = GetWorld()->GetSubsystem<UWorldBuilderCoopDirector>();
	if (GetIsCoopMatch() && IsValid(Coop))
	{
		Coop->InitMatch(Document, *M_Terrain, M_ObjectActors);
	}
	UE_LOG(LogWorldBuilderPlay, Display, TEXT("RTS_CUSTOM_MAP applied map=%s objects=%d/%d in %.0f ms"), *Document->Header.Name,
	       Algo::CountIf(M_ObjectActors, [](const TWeakObjectPtr<AActor>& Actor) { return Actor.IsValid(); }),
	       Document->Objects.Num(), (FPlatformTime::Seconds() - StartTime) * 1000.0);
}

TSharedPtr<FWorldBuilderDocument> UWorldBuilderPlaySubsystem::LoadMatchDocument(const FGuid& MapId, FText& OutError) const
{
	const TSharedPtr<FWorldBuilderDocument> Document = WorldBuilderMapLibrary::LoadById(MapId, OutError);
	UWorldBuilderCustomMaps* const CustomMaps = GetWorld()->GetGameInstance()->GetSubsystem<UWorldBuilderCustomMaps>();
	if (not Document.IsValid() || not IsValid(CustomMaps))
	{
		return nullptr;
	}
	// The file can have changed since the lobby read it; the match takes its start positions from this entry.
	const UWorldBuilderMapDefinition* const Definition = CustomMaps->UpdateDefinition(Document->Header);
	const FString Package = UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName());
	const bool bFitsLevel = Definition && Definition->Map.ToSoftObjectPath().GetLongPackageName() == Package;
	if (not bFitsLevel || not Document->Header.bIsPlayable)
	{
		OutError = LOCTEXT("MapChanged", "The map file was changed after it was chosen.");
		return nullptr;
	}
	return Document;
}

void UWorldBuilderPlaySubsystem::Fail(const FString& Reason)
{
	RTSFunctionLibrary::ReportError(TEXT("Custom map: ") + Reason);
	UE_LOG(LogWorldBuilderPlay, Error, TEXT("RTS_CUSTOM_MAP failed: %s"), *Reason);
	M_Terrain = nullptr;
	bM_HasFailed = true;
	if (URTSGameInstance* const GameInstance = GetWorld()->GetGameInstance<URTSGameInstance>())
	{
		GameInstance->DeactivateSkirmishMatch();
	}
}

void UWorldBuilderPlaySubsystem::RemoveTemplateEnemy() const
{
	UEnemyControllerSubsystem* const Registry = GetWorld()->GetSubsystem<UEnemyControllerSubsystem>();
	for (TActorIterator<AEnemyController> It(GetWorld()); It; ++It)
	{
		if (IsValid(Registry))
		{
			Registry->ClearEnemyController(*It);
		}
		It->Destroy();
	}
}

bool UWorldBuilderPlaySubsystem::ApplyTerrain(const FWorldBuilderDocument& Document)
{
	M_Terrain = NewObject<UWorldBuilderTerrain>(this);
	FString Error;
	if (not M_Terrain->Bind(UWorldBuilderTerrain::FindLandscape(*GetWorld()), Document.Header.ComponentsPerSide, Error))
	{
		Fail(TEXT("the landscape cannot be changed: ") + Error);
		return false;
	}
	M_Terrain->LoadData(Document.Terrain);
	M_Terrain->ApplyAll();
	return true;
}

void UWorldBuilderPlaySubsystem::SpawnObjects(const FWorldBuilderDocument& Document)
{
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not IsValid(Catalog))
	{
		return;
	}
	const bool bIsCoop = GetIsCoopMatch();
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (const FWorldBuilderObject& Object : Document.Objects)
	{
		const FWorldBuilderCatalogEntry* const Entry = Catalog->FindEntry(Object.CatalogId);
		if (Entry && Entry->GetHasOwner())
		{
			M_ObjectActors.Add(nullptr);
			continue;
		}
		UClass* const ActorClass = Entry ? WorldBuilderDoodads::GetActorClass(*Entry) : nullptr;
		if (not IsValid(ActorClass))
		{
			UE_LOG(LogWorldBuilderPlay, Warning, TEXT("custom map object %s is not in this game version"),
			       *Object.CatalogId.ToString());
			M_ObjectActors.Add(nullptr);
			continue;
		}
		const FTransform Transform = WorldBuilderPlacement::GetObjectTransform(*M_Terrain, *Entry, Object);
		M_ObjectActors.Add(bIsCoop
			                   ? SpawnCoopObject(*ActorClass, Transform, Object.Key)
			                   : GetWorld()->SpawnActor<AActor>(ActorClass, Transform, SpawnParameters));
		WorldBuilderDoodads::InitActor(M_ObjectActors.Last().Get(), *Entry, Object.Key);
	}
}

void UWorldBuilderPlaySubsystem::ShowRoads(const FWorldBuilderDocument& Document)
{
	if (Document.Roads.IsEmpty())
	{
		return;
	}
	M_RoadMeshes = GetWorld()->SpawnActor<AWorldBuilderRoadMeshes>();
	if (not IsValid(M_RoadMeshes))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom map: could not show the roads."));
		return;
	}
	M_RoadMeshes->Init(*M_Terrain);
	M_RoadMeshes->Sync(Document.Roads);
}

void UWorldBuilderPlaySubsystem::MakeFog(const FWorldBuilderDocument& Document)
{
	if (Document.Fog.IsEmpty())
	{
		return;
	}
	M_FogSheets = GetWorld()->SpawnActor<AWorldBuilderFogSheets>();
	if (not IsValid(M_FogSheets))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom map: could not show the local fog."));
		return;
	}
	M_FogSheets->Init(*M_Terrain);
}

void UWorldBuilderPlaySubsystem::MakeLamps(const FWorldBuilderDocument& Document)
{
	if (Document.Lamps.IsEmpty())
	{
		return;
	}
	M_LampLights = GetWorld()->SpawnActor<AWorldBuilderLampLights>();
	if (not IsValid(M_LampLights))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom map: could not show the lights."));
		return;
	}
	M_LampLights->Init(*M_Terrain);
}

AActor* UWorldBuilderPlaySubsystem::SpawnCoopObject(UClass& ActorClass, const FTransform& Transform, const int32 Key) const
{
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParameters.Name = FName(*FString::Printf(TEXT("CustomMapObject_%d"), Key));
	AActor* const Actor = GetWorld()->SpawnActor<AActor>(&ActorClass, Transform, SpawnParameters);
	if (not IsValid(Actor))
	{
		return nullptr;
	}
	// The same as ULevel::InitializeNetworkActors does for the actors saved in a level.
	Actor->bNetStartup = true;
	for (UActorComponent* const Component : Actor->GetComponents())
	{
		if (IsValid(Component))
		{
			Component->SetIsNetStartupComponent(true);
		}
	}
	if (GetWorld()->GetNetMode() == NM_Client)
	{
		// ExchangeNetRoles works once per actor, and the spawn has already used that up.
		Actor->SwapRoles();
	}
	return Actor;
}

void UWorldBuilderPlaySubsystem::FitLevelToSize(const float HalfExtentCm) const
{
	FWorldBuilderMapHeader Largest;
	Largest.ComponentsPerSide = WorldBuilderLimits::LargeMapComponents;
	const double Inwards = Largest.GetHalfExtentCm() - HalfExtentCm;
	if (Inwards <= 0.0)
	{
		return;
	}
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		WorldBuilderPlayPrivate::SetFogOfWarExtent(**It, HalfExtentCm);
		if (not It->IsA<ABlockingVolume>())
		{
			continue;
		}
		// Each wall stands beside one edge, so it moves along the axis where it is far from the centre.
		FVector Location = It->GetActorLocation();
		const bool bIsNorthOrSouth = FMath::Abs(Location.X) > FMath::Abs(Location.Y);
		double& Axis = bIsNorthOrSouth ? Location.X : Location.Y;
		Axis -= FMath::Sign(Axis) * Inwards;
		It->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		It->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void UWorldBuilderPlaySubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	if (bM_HasFailed && IsValid(Session))
	{
		Session->ReturnToMainMenu();
		return;
	}
	if (IsValid(M_Terrain))
	{
		// The actors of the level begin play after this, and its mission manager can start sounds of its own.
		InWorld.GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this] { M_MapLook.StartAmbience(); }));
	}
	// The guest of a two-player match has no navigation on purpose: the host moves every unit.
	const bool bMovesUnits = InWorld.GetNetMode() != NM_Client;
	if (IsValid(M_Terrain) && bMovesUnits && not FinishNavigation())
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom map: the level has no navmesh, units cannot move."));
	}
}

bool UWorldBuilderPlaySubsystem::FinishNavigation() const
{
	UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(Navigation) || Navigation->NavDataSet.IsEmpty())
	{
		return false;
	}
	// The AI gives orders right away, so the navmesh of the new ground must be there before the first frame. This
	// happens behind the loading screen.
	const double StartTime = FPlatformTime::Seconds();
	// The new ground and objects only wait in a queue until the navigation system ticks; a full second lets it take them
	// all at once.
	constexpr float QueueSeconds = 1.f;
	Navigation->Tick(QueueSeconds);
	// The template level holds no navmesh of its own, and only changed ground is queued: build all of it.
	int32 Tiles = 0;
	for (ANavigationData* NavData : Navigation->NavDataSet)
	{
		if (IsValid(NavData))
		{
			NavData->RebuildAll();
			Tiles += NavData->GetGenerator() ? NavData->GetGenerator()->GetNumRemaningBuildTasks() : 0;
			NavData->EnsureBuildCompletion();
		}
	}
	UE_LOG(LogWorldBuilderPlay, Display, TEXT("RTS_CUSTOM_MAP navmesh of %d agents finished in %.1f s, tiles=%d"),
	       Navigation->NavDataSet.Num(), FPlatformTime::Seconds() - StartTime, Tiles);
	return true;
}

#undef LOCTEXT_NAMESPACE
