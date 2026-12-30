// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ClimbableRuinComponent.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NavAreas/NavArea_Null.h"
#include "ClimbableRuinNavArea.h"
#include "ClimbableRuinSubsystem.h"
#include "RuinWalkMeshComponent.h"
#include "TimerManager.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionSet.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallSectionFallSubsystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallTankBreachComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorker.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/NavCollision/NavCollisionEnvObstacle/RTSNavCollisionEnvObstacle.h"
#include "RTS_Survival/Units/Ragdoll/RTSCorpseSubsystem.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogClimbableRuin, Log, All);

const FName UClimbableRuinComponent::FloorMeshTag(TEXT("ClimbableRuinFloor"));

namespace ClimbableRuinConstants
{
	// The wall that holds a floor is looked at every so many cm.
	constexpr float SupportStep = 20.f;
	constexpr float SupportRowOffset = 25.f;
	// A soldier's feet may be this far outside or above the surface he stands on (capsule, steps, snapping), cm.
	constexpr float StandSlackAcross = 60.f;
	constexpr float StandSlackBelow = 60.f;
	constexpr float StandSlackAbove = 130.f;
	// Ground navmesh under the stairs stays: only what lies higher is closed when they are gone.
	constexpr float NavClosedAbove = 90.f;
	constexpr float NavClosedSlack = 70.f;
	// Wall height over the feet that a cover point needs, cm.
	constexpr float CoverHeight = 55.f;
	constexpr float CoverRemovedShare = 0.5f;
	// A ruin that is already broken when it appears (a guest who joins late) is put right without a show.
	constexpr double QuietSeconds = 1.0;
	constexpr float StairContactGrowth = 15.f;
	constexpr int32 MaxScreams = 3;
	// A place this far above the foot of the ruin is upstairs; no ruin reaches further than this from its pivot, cm.
	constexpr float UpstairsHeight = 80.f;
	constexpr double RuinReach = 1500.0;
}

UClimbableRuinComponent::UClimbableRuinComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UClimbableRuinComponent::GetHasZoneFallen(const int32 ZoneIndex) const
{
	return M_Zones.IsValidIndex(ZoneIndex) && M_Zones[ZoneIndex].bHasFallen;
}

TArray<FVector> UClimbableRuinComponent::GetZoneCoverLocations(const int32 ZoneIndex) const
{
	TArray<FVector> Locations;
	if (Zones.IsValidIndex(ZoneIndex) && IsValid(GetOwner()))
	{
		for (const FRTSLocalCoverPoint& Point : Zones[ZoneIndex].CoverPoints)
		{
			Locations.Add(GetOwner()->GetActorTransform().TransformPosition(Point.LocalTransform.GetLocation()));
		}
	}
	return Locations;
}

bool UClimbableRuinComponent::GetIsUpstairs(const FVector& Place) const
{
	using namespace ClimbableRuinConstants;
	if (not IsValid(GetOwner()) || FVector::DistSquared2D(GetOwner()->GetActorLocation(), Place) > FMath::Square(RuinReach))
	{
		return false;
	}
	const FVector LocalPlace = GetOwner()->GetActorTransform().InverseTransformPosition(Place);
	for (int32 ZoneIndex = 0; ZoneIndex < M_Zones.Num(); ++ZoneIndex)
	{
		if (not M_Zones[ZoneIndex].bHasFallen && GetIsStandingOnZone(Zones[ZoneIndex], LocalPlace, UpstairsHeight))
		{
			return true;
		}
	}
	return false;
}

bool UClimbableRuinComponent::GetIsOnSteps(const FVector& Place) const
{
	using namespace ClimbableRuinConstants;
	if (not IsValid(GetOwner()) || FVector::DistSquared2D(GetOwner()->GetActorLocation(), Place) > FMath::Square(RuinReach))
	{
		return false;
	}
	const FVector LocalPlace = GetOwner()->GetActorTransform().InverseTransformPosition(Place);
	for (int32 ZoneIndex = 0; ZoneIndex < M_Zones.Num(); ++ZoneIndex)
	{
		if (not M_Zones[ZoneIndex].bHasFallen && GetIsOnStepsOfZone(Zones[ZoneIndex], LocalPlace))
		{
			return true;
		}
	}
	return false;
}

bool UClimbableRuinComponent::GetIsOnStepsOfZone(const FClimbableRuinZone& Zone, const FVector& LocalFeet)
{
	// A floor is flat; the first and last step count as the floor they touch.
	constexpr double FloorSlack = 30.0;
	const FBox Steps = Zone.StandBox.ExpandBy(FVector(0.0, 0.0, -FloorSlack));
	const bool bIsStairs = Zone.StandBox.IsValid && Zone.StandBox.GetSize().Z > 2.0 * FloorSlack;
	return bIsStairs && Steps.IsInsideOrOn(LocalFeet);
}

float UClimbableRuinComponent::GetLostSupportShare(const FWallHoleField& Field, const FClimbableRuinZone& Zone)
{
	using namespace ClimbableRuinConstants;
	int32 Sampled = 0;
	int32 Lost = 0;
	for (const FVector2D& Support : Zone.Supports)
	{
		for (float U = Support.X; U <= Support.Y; U += SupportStep)
		{
			for (const float Z : {Zone.SupportZ - SupportRowOffset, Zone.SupportZ})
			{
				++Sampled;
				// A floor lies on the inner half of the wall, but a hole through one face leaves the other to carry it.
				Lost += Field.GetIsRemoved(U, Z, true) && Field.GetIsRemoved(U, Z, false) ? 1 : 0;
			}
		}
	}
	return Sampled > 0 ? static_cast<float>(Lost) / Sampled : 0.f;
}

TArray<int32> UClimbableRuinComponent::GetFallOrder(const TConstArrayView<FClimbableRuinZone> InZones, const int32 FirstZone)
{
	TArray<int32> Order;
	if (not InZones.IsValidIndex(FirstZone))
	{
		return Order;
	}
	Order.Add(FirstZone);
	for (int32 Next = 0; Next < Order.Num(); ++Next)
	{
		for (const int32 Other : InZones[Order[Next]].FallsWith)
		{
			if (InZones.IsValidIndex(Other))
			{
				Order.AddUnique(Other);
			}
		}
	}
	return Order;
}

bool UClimbableRuinComponent::GetIsStandingOnZone(const FClimbableRuinZone& Zone, const FVector& LocalFeet, const float DeadlyHeight)
{
	using namespace ClimbableRuinConstants;
	const FBox& Box = Zone.StandBox;
	return Box.IsValid && LocalFeet.Z >= DeadlyHeight
		&& LocalFeet.X >= Box.Min.X - StandSlackAcross && LocalFeet.X <= Box.Max.X + StandSlackAcross
		&& LocalFeet.Y >= Box.Min.Y - StandSlackAcross && LocalFeet.Y <= Box.Max.Y + StandSlackAcross
		&& LocalFeet.Z >= Box.Min.Z - StandSlackBelow && LocalFeet.Z <= Box.Max.Z + StandSlackAbove;
}

void UClimbableRuinComponent::BeginPlay()
{
	Super::BeginPlay();
	AActor* const Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	M_BeganAt = GetWorld()->GetTimeSeconds();
	M_Wall = Owner->FindComponentByClass<UWallHoleDamageComponent>();
	M_Breach = Owner->FindComponentByClass<UWallTankBreachComponent>();
	if (not IsValid(M_Wall))
	{
		RTSFunctionLibrary::ReportError(TEXT("UClimbableRuinComponent: no UWallHoleDamageComponent on ") + Owner->GetName());
		return;
	}
	M_Zones.SetNum(Zones.Num());
	M_CorpseFloors.SetNum(Zones.Num());
	M_StairContacts.SetNum(Zones.Num());
	for (int32 ZoneIndex = 0; ZoneIndex < Zones.Num(); ++ZoneIndex)
	{
		M_Zones[ZoneIndex].HasCover.Init(true, Zones[ZoneIndex].CoverPoints.Num());
		PublishCover(ZoneIndex);
		if (Zones[ZoneIndex].bTanksBreakIt)
		{
			CreateStairContact(ZoneIndex);
		}
	}
	CreateCorpseFloors();
	CreateInteriorNavigation();
	if (UClimbableRuinSubsystem* const Ruins = GetWorld()->GetSubsystem<UClimbableRuinSubsystem>())
	{
		Ruins->RegisterRuin(*this);
	}
	M_Wall->OnFieldChanged.AddUObject(this, &UClimbableRuinComponent::OnWallChanged);
	if (ADestructableEnvActor* const Ruin = Cast<ADestructableEnvActor>(Owner))
	{
		Ruin->GetWallPresentationDelegate().AddUObject(this, &UClimbableRuinComponent::OnOwnerDied);
	}
}

void UClimbableRuinComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UClimbableRuinSubsystem* const Ruins = GetWorld()->GetSubsystem<UClimbableRuinSubsystem>())
	{
		Ruins->UnregisterRuin(*this);
	}
	for (int32 ZoneIndex = 0; ZoneIndex < M_Zones.Num(); ++ZoneIndex)
	{
		WithdrawCover(ZoneIndex);
		GetWorld()->GetTimerManager().ClearTimer(M_Zones[ZoneIndex].FallTimer);
		// Taken away without dying first: whoever is up there loses his floor all the same.
		if (EndPlayReason == EEndPlayReason::Destroyed && not M_Zones[ZoneIndex].bHasFallen)
		{
			M_Zones[ZoneIndex].bHasFallen = true;
			KillSoldiersOn(Zones[ZoneIndex]);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void UClimbableRuinComponent::CreateCorpseFloors()
{
	// The walk meshes answer queries only, so bodies would fall through: these stop bodies and nothing else.
	for (int32 ZoneIndex = 0; ZoneIndex < Zones.Num(); ++ZoneIndex)
	{
		UStaticMeshComponent* const Walk = FindMesh(Zones[ZoneIndex].WalkMeshName);
		if (not IsValid(Walk))
		{
			RTSFunctionLibrary::ReportError(TEXT("UClimbableRuinComponent: no walk mesh ")
				+ Zones[ZoneIndex].WalkMeshName.ToString() + TEXT(" on ") + GetOwner()->GetName());
			continue;
		}
		UStaticMeshComponent* const Floor = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		Floor->SetMobility(EComponentMobility::Movable);
		Floor->SetStaticMesh(Walk->GetStaticMesh());
		Floor->SetHiddenInGame(true);
		Floor->SetVisibility(false);
		Floor->SetCastShadow(false);
		Floor->SetCanEverAffectNavigation(false);
		Floor->SetGenerateOverlapEvents(false);
		Floor->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Floor->SetCollisionObjectType(ECC_WorldStatic);
		Floor->SetCollisionResponseToAllChannels(ECR_Ignore);
		Floor->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
		Floor->SetupAttachment(Walk);
		Floor->RegisterComponent();
		M_CorpseFloors[ZoneIndex] = Floor;
	}
}

void UClimbableRuinComponent::CreateStairContact(const int32 ZoneIndex)
{
	using namespace ClimbableRuinConstants;
	const FBox Box = Zones[ZoneIndex].StandBox;
	UBoxComponent* const Contact = NewObject<UBoxComponent>(GetOwner(), NAME_None, RF_Transient);
	Contact->SetMobility(EComponentMobility::Movable);
	Contact->SetBoxExtent(Box.GetExtent() + FVector(StairContactGrowth, StairContactGrowth, 0.f), false);
	// Like the ruin's wall: the chassis of tanks only overlaps it.
	Contact->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Contact->SetCollisionObjectType(ECC_Destructible);
	Contact->SetCollisionResponseToAllChannels(ECR_Ignore);
	Contact->SetCollisionResponseToChannel(COLLISION_OBJ_PLAYER, ECR_Overlap);
	Contact->SetCollisionResponseToChannel(COLLISION_OBJ_ENEMY, ECR_Overlap);
	Contact->SetGenerateOverlapEvents(true);
	Contact->SetCanEverAffectNavigation(false);
	Contact->SetupAttachment(GetOwner()->GetRootComponent());
	Contact->SetRelativeLocation(Box.GetCenter());
	Contact->OnComponentBeginOverlap.AddDynamic(this, &UClimbableRuinComponent::OnStairsTouched);
	Contact->RegisterComponent();
	M_StairContacts[ZoneIndex] = Contact;
}

void UClimbableRuinComponent::PublishCover(const int32 ZoneIndex)
{
	URTSCoverFinderWorldSubsystem* const CoverFinder = GetWorld()->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	if (not IsValid(CoverFinder))
	{
		return;
	}
	const FClimbableRuinZone& Zone = Zones[ZoneIndex];
	TArray<FRTSCoverPoint> Points;
	for (int32 PointIndex = 0; PointIndex < Zone.CoverPoints.Num(); ++PointIndex)
	{
		if (M_Zones[ZoneIndex].HasCover[PointIndex])
		{
			Points.Add(FCoverFinderAlgorithms::BuildWorldAuthoredPoint(GetOwner()->GetActorTransform(), Zone.CoverPoints[PointIndex]));
		}
	}
	M_Zones[ZoneIndex].CoverRegistration = CoverFinder->RegisterAuthoredCoverProvider(GetOwner(), MoveTemp(Points));
}

void UClimbableRuinComponent::WithdrawCover(const int32 ZoneIndex)
{
	uint64& Registration = M_Zones[ZoneIndex].CoverRegistration;
	URTSCoverFinderWorldSubsystem* const CoverFinder = GetWorld()->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	if (Registration != 0 && IsValid(CoverFinder))
	{
		CoverFinder->UnregisterAuthoredCoverProvider(Registration);
	}
	Registration = 0;
}

void UClimbableRuinComponent::RemoveCoverWithoutWall(const int32 ZoneIndex, const FWallHoleField& Field)
{
	using namespace ClimbableRuinConstants;
	const FClimbableRuinZone& Zone = Zones[ZoneIndex];
	FZoneState& State = M_Zones[ZoneIndex];
	bool bHasLostCover = false;
	for (int32 PointIndex = 0; PointIndex < Zone.CoverPoints.Num(); ++PointIndex)
	{
		if (not State.HasCover[PointIndex])
		{
			continue;
		}
		const FTransform& Point = Zone.CoverPoints[PointIndex].LocalTransform;
		float U = 0.f;
		float Offset = 0.f;
		// The masonry is behind the cover normal. Points at the edge of a floor lie behind a parapet of their own.
		const FVector AtWall = Point.GetLocation() - Point.GetRotation().GetForwardVector() * (45.f + Field.GetThickness() * 0.5f);
		Field.ProjectToPath(AtWall, U, Offset);
		if (FMath::Abs(Offset) > Field.GetThickness())
		{
			continue;
		}
		int32 Lost = 0;
		constexpr float Across[] = {-30.f, 0.f, 30.f};
		for (const float Side : Across)
		{
			const float Z = static_cast<float>(Point.GetLocation().Z) + CoverHeight;
			Lost += Field.GetIsRemoved(U + Side, Z, true) && Field.GetIsRemoved(U + Side, Z, false) ? 1 : 0;
		}
		if (Lost > CoverRemovedShare * UE_ARRAY_COUNT(Across))
		{
			State.HasCover[PointIndex] = false;
			bHasLostCover = true;
		}
	}
	if (bHasLostCover)
	{
		WithdrawCover(ZoneIndex);
		PublishCover(ZoneIndex);
	}
}

void UClimbableRuinComponent::OnWallChanged()
{
	if (bM_IsCheckPending || not IsValid(GetWorld()))
	{
		return;
	}
	bM_IsCheckPending = true;
	GetWorld()->GetTimerManager().SetTimerForNextTick(this, &UClimbableRuinComponent::CheckSupports);
}

void UClimbableRuinComponent::CheckSupports()
{
	bM_IsCheckPending = false;
	if (not IsValid(M_Wall) || not M_Wall->GetField().GetIsInitialised())
	{
		return;
	}
	const FWallHoleField& Field = M_Wall->GetField();
	for (int32 ZoneIndex = 0; ZoneIndex < Zones.Num(); ++ZoneIndex)
	{
		if (M_Zones[ZoneIndex].bHasFallen)
		{
			continue;
		}
		if (GetLostSupportShare(Field, Zones[ZoneIndex]) > MaxLostSupport)
		{
			DropZone(ZoneIndex);
			continue;
		}
		RemoveCoverWithoutWall(ZoneIndex, Field);
	}
}

void UClimbableRuinComponent::OnOwnerDied()
{
	for (int32 ZoneIndex = 0; ZoneIndex < Zones.Num(); ++ZoneIndex)
	{
		// The highest first, so that nothing hangs over what is already down.
		ScheduleDrop(ZoneIndex, FallDelay * (Zones.Num() - 1 - ZoneIndex) * 0.5f);
	}
}

void UClimbableRuinComponent::OnStairsTouched(UPrimitiveComponent* const OverlappedComponent, AActor* const OtherActor,
                                              UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	const int32 ZoneIndex = M_StairContacts.IndexOfByKey(OverlappedComponent);
	const bool bIsBreaker = IsValid(Cast<ATankMaster>(OtherActor)) && IsValid(M_Breach) && M_Breach->GetCanBeBreachedBy(*OtherActor);
	if (bIsBreaker && ZoneIndex != INDEX_NONE)
	{
		DropZone(ZoneIndex);
	}
}

void UClimbableRuinComponent::DropZone(const int32 ZoneIndex)
{
	const TArray<int32> Order = GetFallOrder(Zones, ZoneIndex);
	for (int32 Step = 0; Step < Order.Num(); ++Step)
	{
		ScheduleDrop(Order[Step], FallDelay * Step);
	}
}

void UClimbableRuinComponent::ScheduleDrop(const int32 ZoneIndex, const float Delay)
{
	if (not M_Zones.IsValidIndex(ZoneIndex) || M_Zones[ZoneIndex].bHasFallen)
	{
		return;
	}
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	FTimerHandle& Timer = M_Zones[ZoneIndex].FallTimer;
	if (Delay <= UE_KINDA_SMALL_NUMBER)
	{
		Timers.ClearTimer(Timer);
		DropZoneNow(ZoneIndex);
		return;
	}
	if (not Timers.IsTimerActive(Timer) || Timers.GetTimerRemaining(Timer) > Delay)
	{
		Timers.SetTimer(Timer, FTimerDelegate::CreateUObject(this, &UClimbableRuinComponent::DropZoneNow, ZoneIndex), Delay, false);
	}
}

void UClimbableRuinComponent::DropZoneNow(const int32 ZoneIndex)
{
	if (not M_Zones.IsValidIndex(ZoneIndex) || M_Zones[ZoneIndex].bHasFallen)
	{
		return;
	}
	M_Zones[ZoneIndex].bHasFallen = true;
	const FClimbableRuinZone& Zone = Zones[ZoneIndex];
	UE_LOG(LogClimbableRuin, Display, TEXT("RTS_CLIMBABLE_RUIN zone %d of %s falls"), ZoneIndex, *GetNameSafe(GetOwner()));
	WithdrawCover(ZoneIndex);
	for (UPrimitiveComponent* const Solid : TArray<UPrimitiveComponent*>{
		     FindMesh(Zone.WalkMeshName), M_CorpseFloors[ZoneIndex], M_StairContacts[ZoneIndex]})
	{
		if (IsValid(Solid))
		{
			Solid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	// Before the floor goes from under them: they must still be where they stood.
	KillSoldiersOn(Zone);
	if (URTSCorpseSubsystem* const Corpses = GetWorld()->GetSubsystem<URTSCorpseSubsystem>())
	{
		Corpses->RemoveCorpsesInBox(GetOwner()->GetActorTransform(),
		                            FBox(FVector(Zone.StandBox.Min.X, Zone.StandBox.Min.Y, FMath::Max(Zone.StandBox.Min.Z, 100.)) - FVector(60., 60., 40.),
		                                 Zone.StandBox.Max + FVector(60.)));
	}
	DropMeshes(Zone);
	CloseNavigation(Zone);
	const bool bStandsAnywhere = M_Zones.ContainsByPredicate([](const FZoneState& State) { return not State.bHasFallen; });
	if (not bStandsAnywhere)
	{
		for (URTSNavCollisionEnvObstacle* const Interior : M_InteriorNavigation)
		{
			if (IsValid(Interior))
			{
				Interior->DestroyComponent();
			}
		}
		M_InteriorNavigation.Reset();
	}
}

void UClimbableRuinComponent::DropMeshes(const FClimbableRuinZone& Zone)
{
	UWallSectionFallSubsystem* const Falls = GetWorld()->GetSubsystem<UWallSectionFallSubsystem>();
	const bool bIsQuiet = GetWorld()->GetTimeSeconds() - M_BeganAt < ClimbableRuinConstants::QuietSeconds;
	int32 Free = IsValid(Falls) && IsValid(Look) && not bIsQuiet ? Falls->GetFreePieces() : 0;
	for (const FName MeshName : Zone.MeshNames)
	{
		UStaticMeshComponent* const Mesh = FindMesh(MeshName);
		if (not IsValid(Mesh) || not IsValid(Mesh->GetStaticMesh()))
		{
			continue;
		}
		if (Free > 0)
		{
			--Free;
			const FBox Box = Mesh->GetStaticMesh()->GetBoundingBox();
			FWallSectionFallRequest Request;
			// Straight down at once: nothing holds it, and nobody stands on air while it cracks.
			Request.Kind = EWallFallKind::Overhead;
			Request.Wall = Mesh;
			Request.Look = Look;
			Request.Direction = GetFallDirection();
			Request.Pieces = {Box};
			Request.Areas = {static_cast<float>(Box.GetSize().X * Box.GetSize().Y)};
			TArray<UMaterialInterface*>& Materials = Request.Materials.AddDefaulted_GetRef();
			for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
			{
				Materials.Add(Mesh->GetMaterial(Slot));
			}
			Request.Seed = static_cast<int32>(GetTypeHash(MeshName) ^ GetTypeHash(GetOwner()->GetActorLocation()));
			Falls->StartFall(Request);
		}
		Mesh->SetVisibility(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void UClimbableRuinComponent::CloseNavigation(const FClimbableRuinZone& Zone)
{
	using namespace ClimbableRuinConstants;
	// The infantry navmesh up there is baked into the map: a closed area takes it away, the ground below stays open.
	FBox Closed = Zone.StandBox;
	Closed.Min.Z = FMath::Max(Closed.Min.Z - NavClosedSlack, static_cast<double>(NavClosedAbove));
	Closed.Max.Z += NavClosedSlack;
	if (not Closed.IsValid || Closed.Min.Z >= Closed.Max.Z)
	{
		return;
	}
	M_ClosedNavigation.Add(AddNavigationArea(Closed, UNavArea_Null::StaticClass()));
}

void UClimbableRuinComponent::CreateInteriorNavigation()
{
	for (const FBox& Box : InteriorBoxes)
	{
		if (Box.IsValid)
		{
			M_InteriorNavigation.Add(AddNavigationArea(Box, UNavAreaMeta_ClimbableRuinInterior::StaticClass()));
		}
	}
}

URTSNavCollisionEnvObstacle* UClimbableRuinComponent::AddNavigationArea(const FBox& LocalBox, UClass* const AreaClass)
{
	const FTransform& Place = GetOwner()->GetActorTransform();
	URTSNavCollisionEnvObstacle* const Obstacle = NewObject<URTSNavCollisionEnvObstacle>(GetOwner(), NAME_None, RF_Transient);
	Obstacle->SetAreaClass(AreaClass);
	// The wall's breach switches off the nav modifiers of its actor, but leaves these.
	Obstacle->ComponentTags.Add(FloorMeshTag);
	Obstacle->SetKeepExactBoxWhenOwnerMoves(true);
	Obstacle->RegisterComponent();
	Obstacle->SetUpNavModifierVolume(Place.TransformPosition(LocalBox.GetCenter()),
	                                 LocalBox.GetExtent() * Place.GetScale3D().GetAbs(), Place.GetRotation());
	return Obstacle;
}

void UClimbableRuinComponent::KillSoldiersOn(const FClimbableRuinZone& Zone)
{
	// A guest sees his soldiers die when the host says so.
	if (FRTSNetRole::GetIsConnectedClient(*GetOwner()))
	{
		return;
	}
	const FTransform& Place = GetOwner()->GetActorTransform();
	TArray<ASquadUnit*> Falling;
	for (TActorIterator<ASquadUnit> Soldier(GetWorld()); Soldier; ++Soldier)
	{
		if (not Soldier->IsUnitAlive())
		{
			continue;
		}
		const FVector Feet = Soldier->GetActorLocation() - FVector(0., 0., Soldier->GetSimpleCollisionHalfHeight());
		if (GetIsStandingOnZone(Zone, Place.InverseTransformPosition(Feet), DeadlyHeight))
		{
			Falling.Add(*Soldier);
		}
	}
	// After the search: the last man of a squad takes his squad with him.
	const FVector Middle = Place.TransformPosition(Zone.StandBox.GetCenter());
	int32 Screams = 0;
	for (ASquadUnit* const Soldier : Falling)
	{
		if (IsValid(Soldier))
		{
			Soldier->FallToDeath((Middle - Soldier->GetActorLocation()).GetSafeNormal2D(), Screams++ < ClimbableRuinConstants::MaxScreams);
		}
	}
	UE_CLOG(Falling.Num() > 0, LogClimbableRuin, Display, TEXT("RTS_CLIMBABLE_RUIN %d soldiers fall from %s"), Falling.Num(),
	        *GetNameSafe(GetOwner()));
}

FVector UClimbableRuinComponent::GetFallDirection() const
{
	const FVector Shot = IsValid(M_Wall) ? M_Wall->GetLastShotDirection().GetSafeNormal2D() : FVector::ZeroVector;
	// Into the ruin, away from its street front.
	return Shot.IsNearlyZero() ? -GetOwner()->GetActorForwardVector() : Shot;
}

UStaticMeshComponent* UClimbableRuinComponent::FindMesh(const FName Name) const
{
	TInlineComponentArray<UStaticMeshComponent*> Meshes(GetOwner());
	UStaticMeshComponent* const* const Found = Meshes.FindByPredicate([Name](const UStaticMeshComponent* const Mesh)
	{
		return Mesh->GetFName() == Name;
	});
	return Found != nullptr ? *Found : nullptr;
}
