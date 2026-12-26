// Copyright (C) Bas Blokzijl - All rights reserved.

#include "LaidAssaultBridge.h"

#include "BridgeLayZone.h"
#include "BridgeNavLinkComponent.h"
#include "BridgeSiteCheck.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NavAreas/NavArea_Default.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpCharacterObjectsMaster.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpPawnMaster.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintComponent.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintSubsystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSLaidBridge, Log, All);

namespace LaidBridgeConstants
{
	constexpr float LinkEndX = 490.f;
	// Searched outward from LinkEndX until the class finds navmesh.
	constexpr float LinkEndSearchStep = 40.f;
	constexpr int32 LinkEndSearchSteps = 4;
	const FVector LinkProjectExtent(35.f, 35.f, 150.f);
	constexpr float LinkSnapRadius = 60.f;
	constexpr float KeepClearEndX = 900.f;
	// Added to the radius of the widest class that may cross.
	constexpr float KeepClearMargin = 40.f;
	constexpr float HeavyRadius = 200.f;
	constexpr float MediumRadius = 160.f;
	constexpr float LightRadius = 120.f;
}

ALaidAssaultBridge::ALaidAssaultBridge(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	BridgeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BridgeMesh"));
	SetRootComponent(BridgeMesh);
	BridgeMesh->SetCanEverAffectNavigation(false);

	DeckCollision = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DeckCollision"));
	DeckCollision->SetupAttachment(BridgeMesh);
	DeckCollision->SetHiddenInGame(true);
	DeckCollision->SetCastShadow(false);
	DeckCollision->SetCanEverAffectNavigation(false);

	NavLinks = CreateDefaultSubobject<UBridgeNavLinkComponent>(TEXT("NavLinks"));
	NavLinks->SetupAttachment(BridgeMesh);
}

void ALaidAssaultBridge::InitialiseBridge(const FAssaultBridgeMissionOptions& Options, const float HealthLeft)
{
	MissionOptions = Options;
	MissionOptions.BridgeHealth = HealthLeft;
	bM_WasLaidByVehicle = true;
}

void ALaidAssaultBridge::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// The base takes the first mesh it finds, which could be the deck.
	FieldConstructionMesh = BridgeMesh;
}

void ALaidAssaultBridge::BeginPlay()
{
	// Before the Blueprint's begin play, which may show the health.
	Health = MissionOptions.BridgeHealth;
	Super::BeginPlay();
	ApplyDeckCollision();
	if (FRTSNetRole::GetIsConnectedClient(*this) || not GetWorld())
	{
		return;
	}
	M_Zone = FBridgeSiteCheck::FindZone(*GetWorld(), GetActorLocation());
	if (M_Zone.IsValid())
	{
		M_Zone->NoteBridgeLaid(this);
	}
	if (bM_WasLaidByVehicle)
	{
		// The vehicle opens it once its arm is out of the way.
		return;
	}
	OpenForTraffic();
}

void ALaidAssaultBridge::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		// A mission may destroy an open bridge directly.
		CloseForTraffic();
		if (M_Zone.IsValid())
		{
			M_Zone->NoteBridgeGone(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void ALaidAssaultBridge::OnOwningPlayerChanged(const uint8 OldOwningPlayer, const uint8 NewOwningPlayer)
{
	// The base gives every mesh the weapon collision of the owner, the deck included.
	Super::OnOwningPlayerChanged(OldOwningPlayer, NewOwningPlayer);
	ApplyDeckCollision();
}

bool ALaidAssaultBridge::GetIsValidDeckCollision() const
{
	if (IsValid(DeckCollision))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "DeckCollision", "GetIsValidDeckCollision", this);
	return false;
}

bool ALaidAssaultBridge::GetIsValidNavLinks() const
{
	if (IsValid(NavLinks))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "NavLinks", "GetIsValidNavLinks", this);
	return false;
}

void ALaidAssaultBridge::ApplyDeckCollision() const
{
	if (not GetIsValidDeckCollision())
	{
		return;
	}
	FRTS_CollisionSetup::SetupGroundEnvActorCollision(DeckCollision, false, false);
	// Shots hit the visible trusses, not the invisible filling between the lanes.
	DeckCollision->SetCollisionResponseToChannel(COLLISION_TRACE_PLAYER, ECR_Ignore);
	DeckCollision->SetCollisionResponseToChannel(COLLISION_TRACE_ENEMY, ECR_Ignore);
	DeckCollision->SetCollisionResponseToChannel(COLLISION_OBJ_PROJECTILE, ECR_Ignore);
}

void ALaidAssaultBridge::OpenForTraffic()
{
	if (bM_IsOpen || not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this) || not GetIsValidNavLinks())
	{
		return;
	}
	bM_IsOpen = true;

	TArray<FNavigationLink> NewLinks;
	const float Lane = AssaultBridgeShape::LaneCentreY;
	if (MissionOptions.bInfantryMayCross)
	{
		AddLinksForAgent(ERTSNavAgents::Character, {-Lane, Lane}, NewLinks);
	}
	if (MissionOptions.bLightVehiclesMayCross)
	{
		AddLinksForAgent(ERTSNavAgents::LightTank, {0.f}, NewLinks);
	}
	if (MissionOptions.bMediumVehiclesMayCross)
	{
		AddLinksForAgent(ERTSNavAgents::MediumTank, {0.f}, NewLinks);
	}
	if (MissionOptions.bHeavyVehiclesMayCross)
	{
		AddLinksForAgent(ERTSNavAgents::HeavyTank, {0.f}, NewLinks);
	}
	NavLinks->SetBridgeLinks(NewLinks);
	EnableSideBlocker();
	NotifyNavigationChanged(false);
}

void ALaidAssaultBridge::CloseForTraffic()
{
	if (not bM_IsOpen || FRTSNetRole::GetIsConnectedClient(*this) || not GetIsValidNavLinks())
	{
		return;
	}
	bM_IsOpen = false;
	NavLinks->SetBridgeLinks({});
	if (IsValid(M_SideBlocker))
	{
		M_SideBlocker->SetFootprintEnabled(false);
	}
	NotifyNavigationChanged(true);
}

bool ALaidAssaultBridge::GetMayAnyVehicleCross() const
{
	return MissionOptions.bLightVehiclesMayCross || MissionOptions.bMediumVehiclesMayCross
		|| MissionOptions.bHeavyVehiclesMayCross;
}

void ALaidAssaultBridge::EnableSideBlocker()
{
	using namespace LaidBridgeConstants;
	if (not GetIsValidDeckCollision())
	{
		return;
	}
	float WidestRadius = LightRadius;
	WidestRadius = MissionOptions.bMediumVehiclesMayCross ? MediumRadius : WidestRadius;
	WidestRadius = MissionOptions.bHeavyVehiclesMayCross ? HeavyRadius : WidestRadius;

	// Without the lane the grown footprint would also close the ramps themselves.
	FRTSNavKeepClearLane Lane;
	Lane.Start = FVector2D(GetActorTransform().TransformPosition(FVector(-KeepClearEndX, 0.f, 0.f)));
	Lane.End = FVector2D(GetActorTransform().TransformPosition(FVector(KeepClearEndX, 0.f, 0.f)));
	Lane.HalfWidth = WidestRadius + KeepClearMargin;

	M_SideBlocker = URTSVehicleNavFootprintComponent::FindOrCreate(*this);
	if (not IsValid(M_SideBlocker))
	{
		return;
	}
	M_SideBlocker->SetSourceComponents({DeckCollision.Get()});
	M_SideBlocker->SetKeepClearLanes(GetMayAnyVehicleCross() ? TArray<FRTSNavKeepClearLane>{Lane}
		                                 : TArray<FRTSNavKeepClearLane>());
	M_SideBlocker->SetFootprintEnabled(true);
}

FBox ALaidAssaultBridge::GetCrossingBounds() const
{
	const float EndX = LaidBridgeConstants::KeepClearEndX;
	const FBox Local(FVector(-EndX, -AssaultBridgeShape::HalfWidth, -300.f),
	                 FVector(EndX, AssaultBridgeShape::HalfWidth, 300.f));
	return Local.TransformBy(GetActorTransform());
}

void ALaidAssaultBridge::NotifyNavigationChanged(const bool bIsNowClosed) const
{
	UWorld* World = GetWorld();
	URTSVehicleNavFootprintSubsystem* Subsystem = World
		? World->GetSubsystem<URTSVehicleNavFootprintSubsystem>()
		: nullptr;
	if (not IsValid(Subsystem))
	{
		return;
	}
	Subsystem->OnFootprintChanged(GetCrossingBounds());
	if (bIsNowClosed)
	{
		// Soldiers follow private copies of a path, which the navmesh does not warn.
		Subsystem->OnInfantryCrossingClosed(GetCrossingBounds());
	}
}

void ALaidAssaultBridge::AddLinksForAgent(const ERTSNavAgents Agent, const TConstArrayView<float> LanesY,
                                          TArray<FNavigationLink>& OutLinks) const
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(Navigation))
	{
		return;
	}
	const FString AgentName = Global_GetRTSNavAgentName(Agent);
	const int32 AgentIndex = Navigation->GetSupportedAgents().IndexOfByPredicate(
		[&AgentName](const FNavDataConfig& Config) { return Config.Name.ToString() == AgentName; });
	if (AgentIndex == INDEX_NONE)
	{
		RTSFunctionLibrary::ReportError("Laid bridge: no navmesh agent named " + AgentName);
		return;
	}

	const FTransform ToLocal = NavLinks->GetComponentTransform();
	for (const float LaneY : LanesY)
	{
		// A parked vehicle can cover an end for now; the link connects by itself once the tile is rebuilt without it.
		const FVector LocalNear(-LaidBridgeConstants::LinkEndX, LaneY, 0.f);
		const FVector LocalFar(LaidBridgeConstants::LinkEndX, LaneY, 0.f);
		FVector Near = GetActorTransform().TransformPosition(LocalNear);
		FVector Far = GetActorTransform().TransformPosition(LocalFar);
		const bool bIsNearOnNavMesh = TryProjectForAgent(Agent, LocalNear, Near);
		const bool bIsFarOnNavMesh = TryProjectForAgent(Agent, LocalFar, Far);
		UE_LOG(LogRTSLaidBridge, Verbose, TEXT("%s: %s link, lane %.0f: %s (on navmesh %d) to %s (on navmesh %d)"),
		       *GetName(), *AgentName, LaneY, *Near.ToCompactString(), bIsNearOnNavMesh ? 1 : 0,
		       *Far.ToCompactString(), bIsFarOnNavMesh ? 1 : 0);
		FNavigationLink Link(ToLocal.InverseTransformPosition(Near), ToLocal.InverseTransformPosition(Far));
		Link.Direction = ENavLinkDirection::BothWays;
		Link.SnapRadius = LaidBridgeConstants::LinkSnapRadius;
		Link.SetAreaClass(UNavArea_Default::StaticClass());
		Link.SupportedAgents.Empty();
		Link.SupportedAgents.Set(AgentIndex);
		Link.SupportedAgents.MarkInitialized();
		OutLinks.Add(Link);
	}
}

bool ALaidAssaultBridge::TryProjectForAgent(const ERTSNavAgents Agent, const FVector& Local, FVector& OutWorld) const
{
	using namespace LaidBridgeConstants;
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(Navigation))
	{
		return false;
	}
	const FString AgentName = Global_GetRTSNavAgentName(Agent);
	const TObjectPtr<ANavigationData>* NavData = Navigation->NavDataSet.FindByPredicate(
		[&AgentName](const TObjectPtr<ANavigationData>& Data)
		{
			return IsValid(Data) && Data->GetConfig().Name.ToString() == AgentName;
		});
	if (NavData == nullptr)
	{
		return false;
	}
	const float Outward = FMath::Sign(Local.X);
	for (int32 Step = 0; Step <= LinkEndSearchSteps; ++Step)
	{
		const FVector Try = Local + FVector(Outward * LinkEndSearchStep * Step, 0.f, 0.f);
		FNavLocation Projected;
		if (Navigation->ProjectPointToNavigation(GetActorTransform().TransformPosition(Try), Projected,
		                                         LinkProjectExtent, NavData->Get()))
		{
			OutWorld = Projected.Location;
			return true;
		}
	}
	return false;
}

FBox ALaidAssaultBridge::GetDeckBox()
{
	return FBox(FVector(-AssaultBridgeShape::TipHalfLength, -AssaultBridgeShape::HalfWidth,
	                    AssaultBridgeShape::DeckBoxMinZ),
	            FVector(AssaultBridgeShape::TipHalfLength, AssaultBridgeShape::HalfWidth,
	                    AssaultBridgeShape::DeckBoxMaxZ));
}

bool ALaidAssaultBridge::GetIsOverLaidBridge(const UWorld& World, const FVector& Location)
{
	const FBox Deck = GetDeckBox();
	for (TActorIterator<ALaidAssaultBridge> It(&World); It; ++It)
	{
		if (IsValid(*It) && It->IsUnitAlive()
			&& Deck.IsInsideXY(It->GetActorTransform().InverseTransformPosition(Location)))
		{
			return true;
		}
	}
	return false;
}

void ALaidAssaultBridge::CollectActorsOnDeck(TArray<AActor*>& OutActors) const
{
	const UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	const FBox Deck = GetDeckBox();
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_PLAYER);
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY);
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY_HULL);

	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, GetActorTransform().TransformPosition(Deck.GetCenter()),
	                                GetActorQuat(), Objects, FCollisionShape::MakeBox(Deck.GetExtent()),
	                                FCollisionQueryParams(SCENE_QUERY_STAT(AssaultBridgeDeck), false, this));
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Unit = Overlap.GetActor();
		// The centre must be over the deck: a tank parked against the ramp is not on the bridge.
		if (not IsValid(Unit)
			|| not Deck.IsInsideXY(GetActorTransform().InverseTransformPosition(Unit->GetActorLocation())))
		{
			continue;
		}
		const bool bIsUnit = Unit->IsA<AHpPawnMaster>() || Unit->IsA<ACharacterObjectsMaster>();
		if (bIsUnit)
		{
			OutActors.AddUnique(Unit);
		}
	}
}

bool ALaidAssaultBridge::GetHasUnitsOnDeck() const
{
	TArray<AActor*> Units;
	CollectActorsOnDeck(Units);
	return not Units.IsEmpty();
}

bool ALaidAssaultBridge::GetCanBePickedUp()
{
	return MissionOptions.bCanBePickedUp && IsUnitAlive() && not GetHasUnitsOnDeck();
}

void ALaidAssaultBridge::KillUnit(AActor& Unit)
{
	if (AHpPawnMaster* Vehicle = Cast<AHpPawnMaster>(&Unit))
	{
		Vehicle->TriggerDestroyActor(ERTSDeathType::Kinetic);
		return;
	}
	if (ACharacterObjectsMaster* Soldier = Cast<ACharacterObjectsMaster>(&Unit))
	{
		Soldier->TriggerDestroyActor(ERTSDeathType::Kinetic);
	}
}

void ALaidAssaultBridge::KillUnitsOnDeck() const
{
	TArray<AActor*> Units;
	CollectActorsOnDeck(Units);
	for (AActor* Unit : Units)
	{
		// An earlier death may have taken this one along.
		if (IsValid(Unit))
		{
			KillUnit(*Unit);
		}
	}
}

float ALaidAssaultBridge::TakeDamage(const float DamageAmount, FDamageEvent const& DamageEvent,
                                     AController* EventInstigator, AActor* DamageCauser)
{
	if (not MissionOptions.bCanBeDestroyed)
	{
		return 0.f;
	}
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void ALaidAssaultBridge::OnUnitDies(const ERTSDeathType DeathType)
{
	if (not IsUnitAlive() || bM_IsCollapsing)
	{
		return;
	}
	bM_IsCollapsing = true;
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		CloseForTraffic();
		if (MissionOptions.bKillUnitsWhenDestroyed)
		{
			KillUnitsOnDeck();
		}
		OnBridgeDestroyed.Broadcast(this);
	}
	if (GetIsValidDeckCollision())
	{
		// Nothing may stand on the air where the bridge was.
		DeckCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	// The Blueprint swaps to the broken mesh in BP_OnUnitDies.
	Super::OnUnitDies(DeathType);
}

void ALaidAssaultBridge::RemoveForPickUp()
{
	CloseForTraffic();
	Destroy();
}
