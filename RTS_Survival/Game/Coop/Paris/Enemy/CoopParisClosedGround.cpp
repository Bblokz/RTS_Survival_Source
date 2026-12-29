// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisClosedGround.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "NavAreas/NavArea_Null.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisClosedGroundPrivate
{
	// The site check looks from just above the ground upwards; a flat box would lie under it.
	constexpr double LeastHalfHeightCm = 300.0;
	// The site check adds 260 cm to every side of a building. The boxes give some of that back, so that the base keeps more
	// ground; a corner moves inwards by 1.41 times this, which has to stay below those 260 cm.
	constexpr double InsetCm = 180.0;
	constexpr double LeastHalfWidthCm = 20.0;
	// The navigation ends at 350 m north and south. A building reaches 2.6 m less far than the strips begin.
	constexpr double EdgeFromCm = 35200.0;
	constexpr double EdgeHalfWidthCm = 3000.0;
	constexpr double EdgeHalfLengthCm = 25000.0;
	constexpr double EdgeHalfHeightCm = 5000.0;

	FVector GetInset(const FVector& Extent)
	{
		return FVector(FMath::Max(Extent.X - InsetCm, LeastHalfWidthCm), FMath::Max(Extent.Y - InsetCm, LeastHalfWidthCm),
		               FMath::Max(Extent.Z, LeastHalfHeightCm));
	}
}

void FCoopParisClosedGround::Start(UWorld& World)
{
	if (M_Holder.IsValid())
	{
		return;
	}
	AActor* const Holder = World.SpawnActor<AActor>();
	if (not IsValid(Holder))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: the Soviet base may stand on houses."));
		return;
	}
	M_Holder = Holder;
	for (TActorIterator<ADestructableEnvActor> It(&World); It; ++It)
	{
		CoverDestructible(*Holder, **It);
	}
	const int32 Walls = CoverWalls(World, *Holder);
	CloseEdges(*Holder);
	UE_LOG(LogTemp, Display, TEXT("RTS_PARIS closed ground: %d boxes keep the Soviet base off destructibles, %d off the back walls"),
	       M_Blocks.Num(), Walls);
}

void FCoopParisClosedGround::Step()
{
	for (int32 Index = M_Blocks.Num() - 1; Index >= 0; --Index)
	{
		const UPrimitiveComponent* const Source = M_Blocks[Index].Source.Get();
		if ((IsValid(Source) && GetClosesGround(*Source)) || GetIsStillClosed(M_Blocks[Index]))
		{
			continue;
		}
		if (UBoxComponent* const Box = M_Blocks[Index].Box.Get())
		{
			Box->DestroyComponent();
		}
		M_Blocks.RemoveAtSwap(Index);
	}
}

bool FCoopParisClosedGround::GetIsStillClosed(const FBlock& Block)
{
	const ADestructableEnvActor* const House = Block.House.Get();
	const UBoxComponent* const Box = Block.Box.Get();
	if (not IsValid(House) || not IsValid(Box))
	{
		return false;
	}
	TInlineComponentArray<UBoxComponent*> Parts(House);
	for (const UBoxComponent* const Part : Parts)
	{
		if (GetClosesGround(*Part) && Part->Bounds.GetBox().IntersectXY(Box->Bounds.GetBox()))
		{
			return true;
		}
	}
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Box->GetWorld());
	if (not IsValid(Navigation))
	{
		return false;
	}
	constexpr double WalkReachCm = 50.0;
	constexpr double WalkHeightCm = 500.0;
	FNavLocation Unused;
	return not Navigation->ProjectPointToNavigation(Box->GetComponentLocation(), Unused, FVector(WalkReachCm, WalkReachCm, WalkHeightCm));
}

void FCoopParisClosedGround::CoverDestructible(AActor& Holder, const ADestructableEnvActor& Actor)
{
	// The planner keeps clear of the fields by itself, and its refinery has to come close to them.
	if (Actor.IsA<ACPPResourceMaster>())
	{
		return;
	}
	const int32 BlocksBefore = M_Blocks.Num();
	TInlineComponentArray<UBoxComponent*> Boxes(&Actor);
	for (const UBoxComponent* const Source : Boxes)
	{
		if (GetClosesGround(*Source))
		{
			M_Blocks.Add({Source, CoverSource(Holder, *Source), &Actor});
		}
	}
	// A house is as large as its closed ground; its mesh would close the courtyards too.
	if (M_Blocks.Num() > BlocksBefore)
	{
		return;
	}
	TInlineComponentArray<UStaticMeshComponent*> Meshes(&Actor);
	for (const UStaticMeshComponent* const Source : Meshes)
	{
		const UStaticMesh* const Mesh = Source->GetStaticMesh();
		if (IsValid(Mesh) && not Source->IsA<UInstancedStaticMeshComponent>() && GetClosesGround(*Source))
		{
			M_Blocks.Add({Source, CoverMesh(Holder, *Mesh, Source->GetComponentTransform())});
		}
	}
}

bool FCoopParisClosedGround::GetClosesGround(const UPrimitiveComponent& Source)
{
	const UBoxComponent* const Box = Cast<UBoxComponent>(&Source);
	if (not IsValid(Box))
	{
		return Source.GetCollisionObjectType() == ECC_Destructible && Source.IsQueryCollisionEnabled();
	}
	const TSubclassOf<UNavAreaBase> Area = Box->GetDesiredAreaClass();
	return Box->bDynamicObstacle && Box->CanEverAffectNavigation() && Area && Area->IsChildOf<UNavArea_Null>();
}

UBoxComponent* FCoopParisClosedGround::CoverMesh(AActor& Holder, const UStaticMesh& Mesh, const FTransform& Place)
{
	const FBox Bounds = Mesh.GetBoundingBox();
	const FVector Extent = Bounds.GetExtent() * Place.GetScale3D().GetAbs();
	return AddBox(Holder, FTransform(Place.GetRotation(), Place.TransformPosition(Bounds.GetCenter())),
	              CoopParisClosedGroundPrivate::GetInset(Extent));
}

UBoxComponent* FCoopParisClosedGround::CoverSource(AActor& Holder, const UBoxComponent& Source)
{
	return AddBox(Holder, FTransform(Source.GetComponentQuat(), Source.GetComponentLocation()),
	              CoopParisClosedGroundPrivate::GetInset(Source.GetScaledBoxExtent()));
}

int32 FCoopParisClosedGround::CoverWalls(UWorld& World, AActor& Holder)
{
	int32 Count = 0;
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		if (It->IsA<ADestructableEnvActor>())
		{
			continue;
		}
		TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(*It);
		for (const UInstancedStaticMeshComponent* const Group : Groups)
		{
			Count += CoverGroup(Holder, *Group);
		}
	}
	return Count;
}

int32 FCoopParisClosedGround::CoverGroup(AActor& Holder, const UInstancedStaticMeshComponent& Group)
{
	const UStaticMesh* const Mesh = Group.GetStaticMesh();
	if (not IsValid(Mesh) || Group.GetCollisionObjectType() != ECC_Destructible || not Group.IsQueryCollisionEnabled())
	{
		return 0;
	}
	for (int32 Index = 0; Index < Group.GetInstanceCount(); ++Index)
	{
		FTransform Place;
		constexpr bool bInWorldSpace = true;
		Group.GetInstanceTransform(Index, Place, bInWorldSpace);
		CoverMesh(Holder, *Mesh, Place);
	}
	return Group.GetInstanceCount();
}

void FCoopParisClosedGround::CloseEdges(AActor& Holder)
{
	using namespace CoopParisClosedGroundPrivate;
	for (const double Side : {-1.0, 1.0})
	{
		AddBox(Holder, FTransform(FVector(0.0, Side * (EdgeFromCm + EdgeHalfWidthCm), 0.0)),
		       FVector(EdgeHalfLengthCm, EdgeHalfWidthCm, EdgeHalfHeightCm));
	}
}

UBoxComponent* FCoopParisClosedGround::AddBox(AActor& Holder, const FTransform& Place, const FVector& Extent)
{
	UBoxComponent* const Box = NewObject<UBoxComponent>(&Holder);
	Box->SetBoxExtent(Extent, false);
	Box->SetWorldLocationAndRotation(Place.GetLocation(), Place.GetRotation());
	Box->SetMobility(EComponentMobility::Static);
	Box->SetHiddenInGame(true);
	Box->SetCanEverAffectNavigation(false);
	Box->SetGenerateOverlapEvents(false);
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	// A search by object type finds the box all the same; for any other trace it is not there.
	Box->SetCollisionObjectType(COLLISION_OBJ_BUILDING_PLACEMENT);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->RegisterComponent();
	return Box;
}
