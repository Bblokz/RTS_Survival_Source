// Copyright (C) Bas Blokzijl - All rights reserved.

// Walls that a map holds as bare mesh instances (Coop_Paris: BACK_, the party walls and court backs behind the streets) get
// a real house each, so they can be shot down like the others. Until something touches it the instance goes on drawing the
// wall and the house only stands there for shots and units: the map at rest costs the graphics card nothing extra.

#include "RuinFallSubsystem.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RuinSectionSet.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogRuinCourts, Log, All);

namespace RuinBackWallConstants
{
	const FString HostTagPrefix = TEXT("SpotHost_");
	const FString SpotTagPrefix = TEXT("SpotOf_");
	// A thing on a wall is not further from it than this.
	constexpr double HangReach = 250.;
	// From a wall's block to the court behind it, and between two blocks of one court.
	constexpr double CourtReach = 100.;
	constexpr double CourtJoint = 15.;
	constexpr double WallStep = 50.;
	// The navigation needs a moment to open where the wall stood; later falls beside it may clear the way as well.
	constexpr float GapSeconds = 2.f;
	constexpr int32 GapTries = 30;
	constexpr double GapWidth = 20.;
}

void URuinFallSubsystem::OnWorldComponentsUpdated(UWorld& World)
{
	Super::OnWorldComponentsUpdated(World);
	if (M_Catalog == nullptr)
	{
		return;
	}
	TMap<const UStaticMesh*, UClass*> Houses;
	for (const TPair<FName, FRuinPatterns>& Piece : M_Catalog->Pieces)
	{
		UClass* const HouseClass = Piece.Value.HouseClass.Get();
		if (IsValid(HouseClass) && HouseClass->IsChildOf<ADestructableEnvActor>() && IsValid(Piece.Value.HouseMesh))
		{
			Houses.Add(Piece.Value.HouseMesh, HouseClass);
		}
	}
	TArray<UInstancedStaticMeshComponent*> Walls;
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		if (It->GetClass() != AActor::StaticClass())
		{
			continue;
		}
		It->ForEachComponent(false, [this, &Houses, &Walls](UActorComponent* const Component)
		{
			UBoxComponent* const Box = Cast<UBoxComponent>(Component);
			if (Box != nullptr && Box->bDynamicObstacle)
			{
				M_MapNavBoxes.Add(Box);
				const FVector Place = Box->GetComponentLocation();
				if (M_Catalog->ClosedCourts.ContainsByPredicate([&Place](const FVector& Court) { return Court.Equals(Place, 5.); }))
				{
					M_ClosedCourts.Add(Box);
				}
			}
			// Only solid ones: the same meshes also stand far outside as a backdrop.
			UInstancedStaticMeshComponent* const Instances = Cast<UInstancedStaticMeshComponent>(Component);
			if (Instances != nullptr && Houses.Contains(Instances->GetStaticMesh()) && Instances->IsCollisionEnabled())
			{
				Walls.Add(Instances);
			}
		});
	}
	for (UInstancedStaticMeshComponent* const Instances : Walls)
	{
		MakeHouses(*Instances, *Houses.FindChecked(Instances->GetStaticMesh()));
	}
	if (not M_BackWalls.IsEmpty())
	{
		GiveHostTagsToHouses(World);
		constexpr float LookSeconds = 0.2f;
		World.GetTimerManager().SetTimer(M_BackWallTimer, this, &URuinFallSubsystem::WatchBackWalls, LookSeconds, true);
	}
}

void URuinFallSubsystem::GiveHostTagsToHouses(UWorld& World)
{
	using namespace RuinBackWallConstants;
	TMap<FString, FVector> Spots;
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		for (const FName& Tag : It->Tags)
		{
			FString Key = Tag.ToString();
			if (Key.RemoveFromStart(SpotTagPrefix))
			{
				Spots.Add(Key, It->GetActorLocation());
			}
		}
	}
	TSet<AActor*> Owners;
	for (const FBackWall& Wall : M_BackWalls)
	{
		Owners.Add(Wall.Instances->GetOwner());
	}
	for (AActor* const Owner : Owners)
	{
		const TArray<FName> Tags = Owner->Tags;
		for (const FName& Tag : Tags)
		{
			FString Key = Tag.ToString();
			const FVector* const Spot = Key.RemoveFromStart(HostTagPrefix) ? Spots.Find(Key) : nullptr;
			ADestructableEnvActor* const House = Spot != nullptr ? FindBackHouseAt(*Owner, *Spot) : nullptr;
			if (House != nullptr)
			{
				House->Tags.Add(Tag);
				Owner->Tags.Remove(Tag);
			}
		}
	}
}

ADestructableEnvActor* URuinFallSubsystem::FindBackHouseAt(const AActor& Owner, const FVector& Place) const
{
	ADestructableEnvActor* Best = nullptr;
	double BestDistance = FMath::Square(RuinBackWallConstants::HangReach);
	for (const FBackWall& Wall : M_BackWalls)
	{
		ADestructableEnvActor* const House = Wall.House.Get();
		if (not IsValid(House) || Wall.Instances->GetOwner() != &Owner)
		{
			continue;
		}
		const FVector Local = House->GetActorTransform().InverseTransformPosition(Place);
		const double ToBox = Wall.Instances->GetStaticMesh()->GetBoundingBox().ComputeSquaredDistanceToPoint(Local);
		// The boxes of two walls overlap at a corner; the wall itself decides.
		const URuinSectionSet* const Set = ToBox < BestDistance ? M_Catalog->FindSet(*House) : nullptr;
		const double Distance = Set != nullptr ? FMath::Max(ToBox, FMath::Square(Set->GetWallDistance(Local))) : ToBox;
		if (Distance < BestDistance)
		{
			Best = House;
			BestDistance = Distance;
		}
	}
	return Best;
}

void URuinFallSubsystem::MakeHouses(UInstancedStaticMeshComponent& Instances, UClass& HouseClass)
{
	const TArray<float> Tint = Instances.GetCustomPrimitiveData().Data;
	for (int32 Index = 0; Index < Instances.GetInstanceCount(); ++Index)
	{
		FTransform Place;
		constexpr bool bWorldSpace = true;
		Instances.GetInstanceTransform(Index, Place, bWorldSpace);
		// The name is the network's key for it, so it must be the same on every machine.
		FActorSpawnParameters Parameters;
		Parameters.Name = FName(*FString::Printf(TEXT("RuinBack_%s_%d"), *Instances.GetOwner()->GetName(), Index));
		Parameters.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Required_ReturnNull;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Parameters.ObjectFlags |= RF_Transient;
		ADestructableEnvActor* const House = GetWorld()->SpawnActor<ADestructableEnvActor>(&HouseClass, Place, Parameters);
		if (not IsValid(House))
		{
			continue;
		}
		// Both machines make it before the match counts its actors: from here on it is like an actor of the map.
		House->bNetStartup = true;
		for (UActorComponent* const Component : House->GetComponents())
		{
			UStaticMeshComponent* const Mesh = Cast<UStaticMeshComponent>(Component);
			if (Mesh == nullptr || Mesh->GetFName() != TEXT("StaticMesh"))
			{
				continue;
			}
			for (int32 Slot = 0; Slot < Tint.Num(); ++Slot)
			{
				Mesh->SetCustomPrimitiveDataFloat(Slot, Tint[Slot]);
			}
			Mesh->SetVisibility(false);
		}
		M_BackWalls.Add(FBackWall{House, &Instances, Index});
	}
	Instances.SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void URuinFallSubsystem::ShowHouse(const FBackWall& Wall)
{
	if (UInstancedStaticMeshComponent* const Instances = Wall.Instances.Get())
	{
		// Shrunk, not removed: removing one renumbers the others.
		FTransform Gone;
		Instances->GetInstanceTransform(Wall.Index, Gone, true);
		Gone.SetScale3D(FVector::ZeroVector);
		Instances->UpdateInstanceTransform(Wall.Index, Gone, true, true, true);
	}
	for (UActorComponent* const Component : Wall.House->GetComponents())
	{
		UStaticMeshComponent* const Mesh = Cast<UStaticMeshComponent>(Component);
		if (Mesh != nullptr && Mesh->GetFName() == TEXT("StaticMesh"))
		{
			Mesh->SetVisibility(true);
		}
	}
}

void URuinFallSubsystem::RevealBackWall(const AActor& House)
{
	const int32 Index = M_BackWalls.IndexOfByPredicate([&House](const FBackWall& Wall) { return Wall.House.Get() == &House; });
	if (Index != INDEX_NONE)
	{
		ShowHouse(M_BackWalls[Index]);
		M_BackWalls.RemoveAtSwap(Index);
	}
}

void URuinFallSubsystem::WatchBackWalls()
{
	// The first shell hole comes by itself on a guest, without the sections knowing.
	for (int32 Index = M_BackWalls.Num() - 1; Index >= 0; --Index)
	{
		const ADestructableEnvActor* const House = M_BackWalls[Index].House.Get();
		const UWallHoleDamageComponent* const Holes = IsValid(House) ? House->FindComponentByClass<UWallHoleDamageComponent>() : nullptr;
		if (IsValid(House) && (Holes == nullptr || Holes->GetHoles().IsEmpty()))
		{
			continue;
		}
		if (IsValid(House))
		{
			ShowHouse(M_BackWalls[Index]);
		}
		M_BackWalls.RemoveAtSwap(Index);
	}
}

void URuinFallSubsystem::OpenCourtsBeside(const UBoxComponent& FallenWall)
{
	using namespace RuinBackWallConstants;
	UWorld* const World = GetWorld();
	if (M_ClosedCourts.IsEmpty() || World == nullptr || FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) == nullptr)
	{
		return;
	}
	const FVector Size = FallenWall.GetScaledBoxExtent();
	const bool bAlongX = Size.X > Size.Y;
	const double Half = bAlongX ? Size.X : Size.Y;
	const double Away = (bAlongX ? Size.Y : Size.X) + CourtReach;
	const FTransform Wall = FTransform(FallenWall.GetComponentQuat(), FallenWall.GetComponentLocation());
	FCourtGap Gap;
	Gap.HalfHeight = Size.Z + CourtReach;
	Gap.Side = Wall.TransformVector(bAlongX ? FVector(0., Away, 0.) : FVector(Away, 0., 0.));
	for (double Offset = -Half; Offset <= Half; Offset += WallStep)
	{
		const FVector Point = Wall.TransformPosition(bAlongX ? FVector(Offset, 0., 0.) : FVector(0., Offset, 0.));
		if (FindClosedCourt(Point + Gap.Side) != INDEX_NONE || FindClosedCourt(Point - Gap.Side) != INDEX_NONE)
		{
			Gap.Points.Add(Point);
		}
	}
	if (Gap.Points.IsEmpty())
	{
		return;
	}
	M_CourtGaps.Add(MoveTemp(Gap));
	if (not World->GetTimerManager().IsTimerActive(M_CourtTimer))
	{
		constexpr bool bLoops = true;
		World->GetTimerManager().SetTimer(M_CourtTimer, this, &URuinFallSubsystem::TryCourtGaps, GapSeconds, bLoops);
	}
}

int32 URuinFallSubsystem::FindClosedCourt(const FVector& Point) const
{
	return M_ClosedCourts.IndexOfByPredicate([&Point](const TWeakObjectPtr<UBoxComponent>& Court)
	{
		return Court.IsValid() && Court->Bounds.GetBox().ExpandBy(FVector(RuinBackWallConstants::CourtJoint, RuinBackWallConstants::CourtJoint, 0.)).IsInsideXY(Point);
	});
}

void URuinFallSubsystem::TryCourtGaps()
{
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	for (int32 Index = M_CourtGaps.Num() - 1; Index >= 0 && Navigation != nullptr; --Index)
	{
		FCourtGap& Gap = M_CourtGaps[Index];
		const FVector Extent(RuinBackWallConstants::GapWidth, RuinBackWallConstants::GapWidth, Gap.HalfHeight);
		const auto GetIsFree = [Navigation, &Extent](const FVector& Point)
		{
			FNavLocation Unused;
			return Navigation->ProjectPointToNavigation(Point, Unused, Extent);
		};
		for (const FVector& Point : Gap.Points)
		{
			const bool bCourtAhead = FindClosedCourt(Point + Gap.Side) != INDEX_NONE;
			const int32 Court = FindClosedCourt(bCourtAhead ? Point + Gap.Side : Point - Gap.Side);
			// No street over there: that side is a wall, rubble or another closed court, and a unit would stand in a dead end.
			if (Court != INDEX_NONE && GetIsFree(Point) && GetIsFree(bCourtAhead ? Point - Gap.Side : Point + Gap.Side))
			{
				OpenCourt(Court, Point, (bCourtAhead ? Gap.Side : -Gap.Side).GetSafeNormal2D());
			}
		}
		if (++Gap.Tries >= RuinBackWallConstants::GapTries)
		{
			M_CourtGaps.RemoveAtSwap(Index);
		}
	}
	if (M_CourtGaps.IsEmpty())
	{
		GetWorld()->GetTimerManager().ClearTimer(M_CourtTimer);
	}
}

void URuinFallSubsystem::OpenCourt(const int32 First, const FVector& Gap, const FVector& Inward)
{
	TArray<UBoxComponent*> Opened = {M_ClosedCourts[First].Get()};
	M_ClosedCourts.RemoveAtSwap(First);
	// Each block that opens opens those that touch it.
	for (int32 Next = 0; Next < Opened.Num(); ++Next)
	{
		const FBox Around = Opened[Next]->Bounds.GetBox().ExpandBy(FVector(RuinBackWallConstants::CourtJoint, RuinBackWallConstants::CourtJoint, 0.));
		for (int32 Index = M_ClosedCourts.Num() - 1; Index >= 0; --Index)
		{
			UBoxComponent* const Court = M_ClosedCourts[Index].Get();
			if (Court != nullptr && Court->Bounds.GetBox().IntersectXY(Around))
			{
				Opened.Add(Court);
				M_ClosedCourts.RemoveAtSwap(Index);
			}
		}
	}
	UE_LOG(LogRuinCourts, Log, TEXT("RTS_RUINFALL COURT opened blocks=%d at=%s"), Opened.Num(), *Opened[0]->GetComponentLocation().ToCompactString());
	FOpenedCourt& Record = M_OpenedCourts.AddDefaulted_GetRef();
	Record.Gap = Gap;
	Record.Inward = Inward;
	for (UBoxComponent* const Court : Opened)
	{
		Record.Blocks.Add(Court->Bounds.GetBox());
		Court->DestroyComponent();
	}
}

void URuinFallSubsystem::RemoveMapNavBox(const FVector& Place)
{
	constexpr double SamePlace = 40.;
	for (int32 Index = M_MapNavBoxes.Num() - 1; Index >= 0; --Index)
	{
		UBoxComponent* const Box = M_MapNavBoxes[Index].Get();
		if (Box != nullptr && FVector::DistSquared(Box->GetComponentLocation(), Place) < FMath::Square(SamePlace))
		{
			Box->DestroyComponent();
			M_MapNavBoxes.RemoveAtSwap(Index);
		}
	}
}
