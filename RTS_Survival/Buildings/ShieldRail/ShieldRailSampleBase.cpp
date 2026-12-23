// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "ShieldRailBaseBuilder.h"
#include "ShieldRailObstacles.h"
#include "ShieldRailPaths.h"
#include "ShieldRailPieceSet.h"
#include "ShieldRailPlates.h"
#include "ShieldRailTrackActor.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif

/** A console command that lays a sample base, to look at the track before the faction exists. */
namespace ShieldRailSampleBase
{
	// As the platforms of the Soviet base.
	constexpr double PlateTop = 12.0;
	constexpr double SnapDistance = 500.0;
	const FName SampleTag(TEXT("ShieldRailSample"));

	double GetGroundHeight(const UWorld& World, const FVector2D& Point)
	{
		constexpr double TraceReach = 20000.0;
		FHitResult Hit;
		const bool bHasHit = World.LineTraceSingleByChannel(
			Hit, FVector(Point, TraceReach), FVector(Point, -TraceReach), ECC_WorldStatic);
		return bHasHit ? Hit.ImpactPoint.Z : 0.0;
	}

	FShieldRailRegion MakeRegion(
		const int32 Id, const FVector2D& Centre, const double YawDegrees, const FVector2D& HalfExtent, const bool bIsHQ)
	{
		FShieldRailRegion Region;
		Region.Id = Id;
		Region.Centre = Centre;
		Region.YawDegrees = YawDegrees;
		Region.HalfExtent = HalfExtent;
		Region.bIsHQ = bIsHQ;
		return Region;
	}

	/** An HQ, a war factory and a barracks on one loop, and a refinery on an island, where a barracks snaps to it later. */
	TArray<FShieldRailRegion> MakeRegions(const FVector2D& Origin)
	{
		return {
			MakeRegion(1, Origin, 0.0, FVector2D(2000.0, 2000.0), true),
			MakeRegion(2, Origin + FVector2D(4800.0, 200.0), 0.0, FVector2D(1900.0, 1800.0), false),
			MakeRegion(3, Origin + FVector2D(-200.0, -3700.0), 0.0, FVector2D(1400.0, 800.0), false),
			MakeRegion(4, Origin + FVector2D(12500.0, -2600.0), 25.0, FVector2D(2200.0, 1900.0), false)
		};
	}

	/** @return The open end of the island's track, on its plate. */
	const FShieldRailNode* FindOpenEnd(const FShieldRailNetwork& Network, const FShieldRailRegion& Island)
	{
		return Network.GetNodes().FindByPredicate([&Network, &Island](const FShieldRailNode& Node)
		{
			return Network.GetEndsAtNode(Node.Id).Num() == 1 &&
				Island.GetOutline().GetDistance(FVector2D(Node.Location)) <= 0.0;
		});
	}

	/** Holds a barracks near the island as a player would, beside its track, and lets it snap. */
	void AddSecondPlate(const FShieldRailNetwork& Network, TArray<FShieldRailRegion>& InOutRegions)
	{
		constexpr double HeldGap = 300.0;
		const FVector2D HalfExtent(1400.0, 800.0);
		const FShieldRailRegion Island = InOutRegions.Last();
		const FShieldRailNode* OpenEnd = FindOpenEnd(Network, Island);
		if (OpenEnd == nullptr)
		{
			return;
		}
		const double TrackYaw = Network.GetOutwardYaw(Network.GetEndsAtNode(OpenEnd->Id)[0]);
		FVector2D Aside = ShieldRailMath::GetRight(TrackYaw);
		Aside *= FVector2D::DotProduct(FVector2D(OpenEnd->Location) - Island.Centre, Aside) < 0.0 ? -1.0 : 1.0;
		const FVector2D Forward = ShieldRailMath::GetDirection(FMath::DegreesToRadians(Island.YawDegrees));
		const double IslandHalf =
			FMath::Abs(FVector2D::DotProduct(Aside, Forward)) > 0.5 ? Island.HalfExtent.X : Island.HalfExtent.Y;
		const FShieldRailRegion Held = MakeRegion(
			Island.Id + 1, Island.Centre + Aside * (IslandHalf + HalfExtent.Y + HeldGap),
			FMath::RadiansToDegrees(TrackYaw) + 10.0, HalfExtent, false);
		const FShieldRailPlateSnap Snap =
			ShieldRailPlates::SnapPlate(Held, InOutRegions, FShieldRailTerrain(), Network);
		UE_LOG(LogTemp, Display, TEXT("ShieldRail sample: second plate snapped %d, refusal %s"), Snap.bIsSnapped,
		       *StaticEnum<EShieldRailRefusal>()->GetNameStringByValue(static_cast<int64>(Snap.Refusal)));
		if (Snap.bIsSnapped)
		{
			InOutRegions.Add(Snap.Region);
		}
	}

	void ClearSample(UWorld& World)
	{
		TArray<AActor*> OldActors;
		for (const TObjectPtr<AActor>& Actor : World.PersistentLevel->Actors)
		{
			if (IsValid(Actor) && Actor->ActorHasTag(SampleTag))
			{
				OldActors.Add(Actor);
			}
		}
		for (AActor* Actor : OldActors)
		{
			World.DestroyActor(Actor);
		}
	}

	void ShowPlate(UWorld& World, const FShieldRailRegion& Region, const double GroundHeight)
	{
		constexpr double CubeSize = 100.0;
		// Most of it is in the ground.
		constexpr double PlateHeight = 110.0;
		AStaticMeshActor* Plate = World.SpawnActor<AStaticMeshActor>();
		if (not IsValid(Plate))
		{
			return;
		}
		Plate->Tags.Add(SampleTag);
		UStaticMeshComponent* Mesh = Plate->GetStaticMeshComponent();
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Plate->SetActorTransform(FTransform(
			FRotator(0.0, Region.YawDegrees, 0.0), FVector(Region.Centre, GroundHeight + PlateTop - PlateHeight * 0.5),
			FVector(Region.HalfExtent * 2.0, PlateHeight) / CubeSize));
	}

	/** Puts a mesh on the ground in the way of the track, as large as asked. */
	void AddObstacle(
		UWorld& World, const TCHAR* MeshPath, const FVector2D& Location, const double YawDegrees, const double HalfWidth)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath);
#if WITH_EDITOR
		// A mesh that was only just loaded has no collision until the editor has compiled it.
		if (IsValid(Mesh))
		{
			FStaticMeshCompilingManager::Get().FinishCompilation({Mesh});
		}
#endif
		AStaticMeshActor* Actor = IsValid(Mesh) ? World.SpawnActor<AStaticMeshActor>() : nullptr;
		if (not IsValid(Actor))
		{
			return;
		}
		Actor->Tags.Add(SampleTag);
		Actor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Actor->GetStaticMeshComponent()->SetStaticMesh(Mesh);
		const FBoxSphereBounds Bounds = Mesh->GetBounds();
		const double Scale = HalfWidth / FMath::Max3(Bounds.BoxExtent.X, Bounds.BoxExtent.Y, 1.0);
		const FRotator Rotation(0.0, YawDegrees, 0.0);
		const FVector Centre = Rotation.RotateVector(FVector(Bounds.Origin.X, Bounds.Origin.Y, 0.0)) * Scale;
		const double Bottom = (Bounds.Origin.Z - Bounds.BoxExtent.Z) * Scale;
		Actor->SetActorTransform(FTransform(
			Rotation, FVector(Location, GetGroundHeight(World, Location) - Bottom) - Centre, FVector(Scale)));
	}

	/** Rocks and sandbag walls where the loop, the link and the dragged tracks would run. */
	void AddObstacles(UWorld& World, const FVector2D& Origin)
	{
		const TCHAR* Rock = TEXT("/Game/LowPolyForest/Models/Rocks/SM_Rock_03.SM_Rock_03");
		const TCHAR* Sandbags = TEXT("/Game/MilitaryBaseCamp/Meshes/SM_SandbagBig.SM_SandbagBig");
		AddObstacle(World, Rock, Origin + FVector2D(-2450.0, 200.0), 30.0, 250.0);
		AddObstacle(World, Rock, Origin + FVector2D(7000.0, 2300.0), 110.0, 220.0);
		AddObstacle(World, Rock, Origin + FVector2D(8700.0, -1700.0), 75.0, 250.0);
		AddObstacle(World, Sandbags, Origin + FVector2D(8400.0, 4850.0), 80.0, 350.0);
		AddObstacle(World, Rock, Origin + FVector2D(19500.0, -3500.0), 10.0, 300.0);
		AddObstacle(World, Sandbags, Origin + FVector2D(19400.0, 500.0), 5.0, 400.0);
	}

	/** Lays a track by hand, as a player would drag it. */
	void DragTrack(const TArray<FVector2D>& Points, const FShieldRailTerrain& Terrain, FShieldRailNetwork& InOutNetwork)
	{
		const FShieldRailTrackPlan Plan = ShieldRailPaths::PlanDraggedTrack(InOutNetwork, Points, Terrain, SnapDistance);
		UE_LOG(LogTemp, Display, TEXT("ShieldRail sample: dragged track, refusal %s, stops at obstacle %d"),
		       *StaticEnum<EShieldRailRefusal>()->GetNameStringByValue(static_cast<int64>(Plan.Refusal)),
		       Plan.bStopsAtObstacle);
		if (Plan.GetIsAllowed())
		{
			InOutNetwork = Plan.Network;
		}
	}

	/** Cuts the middle of the link to the island. */
	void CutLink(FShieldRailNetwork& InOutNetwork)
	{
		const FShieldRailTrack* Link = InOutNetwork.GetTracks().FindByPredicate([](const FShieldRailTrack& Track)
		{
			return Track.Source == EShieldRailTrackSource::Link;
		});
		if (Link != nullptr)
		{
			InOutNetwork.SetSectionCut(Link->Id, Link->GetSectionCount() / 2, true);
		}
	}

	void ShowSampleBase(const TArray<FString>& Arguments, UWorld* World)
	{
		if (not IsValid(World))
		{
			return;
		}
		ClearSample(*World);
		const FVector2D Origin = Arguments.Num() >= 2
			? FVector2D(FCString::Atod(*Arguments[0]), FCString::Atod(*Arguments[1]))
			: FVector2D::ZeroVector;
		TArray<FShieldRailRegion> Regions = MakeRegions(Origin);
		const double Ground = GetGroundHeight(*World, Origin);
		FShieldRailTerrain Terrain;
		Terrain.GroundHeight = [&Regions, Ground](const FVector2D& Point)
		{
			const bool bIsOnPlate = Regions.ContainsByPredicate([&Point](const FShieldRailRegion& Region)
			{
				return Region.GetOutline().GetDistance(Point) <= 0.0;
			});
			return Ground + (bIsOnPlate ? PlateTop : 0.0);
		};
		if (not Arguments.Contains(TEXT("clear")))
		{
			AddObstacles(*World, Origin);
		}
		FShieldRailObstacleQuery Query;
		Query.Area = ShieldRailObstacles::GetAreaAround(Regions, {Origin + FVector2D(19500.0, -7500.0)});
		Query.Height = Ground;
		Query.Regions = Regions;
		const int32 ObstacleCount = ShieldRailObstacles::AddFromWorld(*World, Query, Terrain);
		UE_LOG(LogTemp, Display, TEXT("ShieldRail sample: %d obstacles on the map"), ObstacleCount);
		for (const FShieldRailObstacle& Area : Terrain.BlockedAreas)
		{
			UE_LOG(LogTemp, Display, TEXT("ShieldRail sample: obstacle at %s, radius %.0f"),
			       *(Area.BoundsCentre - Origin).ToString(), Area.BoundsRadius);
		}
		FShieldRailBaseResult Base = ShieldRailBaseBuilder::UpdateBase(Regions, Terrain, FShieldRailNetwork());
		AddSecondPlate(Base.Network, Regions);
		Base = ShieldRailBaseBuilder::UpdateBase(Regions, Terrain, Base.Network);
		UE_LOG(LogTemp, Display, TEXT("ShieldRail sample: %.0f cm of new track for the second plate"), Base.GetNewTrackLength());
		for (const FShieldRailRegionReport& Report : Base.Regions)
		{
			UE_LOG(LogTemp, Display, TEXT("ShieldRail sample: region %d linked %d"), Report.RegionId, Report.bIsLinkedToHQ);
		}
		for (const FShieldRailRegion& Region : Regions)
		{
			ShowPlate(*World, Region, Ground);
			Terrain.BlockedAreas.Add(Region.GetOutline());
		}
		FShieldRailNetwork& Network = Base.Network;
		DragTrack({Origin + FVector2D(4800.0, 2450.0), Origin + FVector2D(6500.0, 4500.0), Origin + FVector2D(10500.0, 5000.0)},
		          Terrain, Network);
		const FShieldRailNode* OpenEnd = FindOpenEnd(Network, Regions[3]);
		if (Arguments.Contains(TEXT("second")) && OpenEnd != nullptr)
		{
			const FVector2D End(OpenEnd->Location);
			const FVector2D Onward = -ShieldRailMath::GetDirection(
				Network.GetOutwardYaw(Network.GetEndsAtNode(OpenEnd->Id)[0]));
			DragTrack({End, End + Onward * 4000.0, Origin + FVector2D(19500.0, -7500.0),
			           Origin + FVector2D(19500.0, 4500.0), Origin + FVector2D(10500.0, 5000.0)}, Terrain, Network);
		}
		if (not Arguments.Contains(TEXT("whole")))
		{
			CutLink(Network);
		}
		TArray<int32> TrackIds;
		for (const FShieldRailTrack& Track : Network.GetTracks())
		{
			TrackIds.Add(Track.Id);
		}
		for (const int32 TrackId : TrackIds)
		{
			Network.SetTrackBuilt(TrackId, not Arguments.Contains(TEXT("planned")));
		}
		AShieldRailTrackActor* TrackActor = World->SpawnActor<AShieldRailTrackActor>();
		if (not IsValid(TrackActor))
		{
			return;
		}
		TrackActor->Tags.Add(SampleTag);
		TrackActor->SetPieceSet(LoadObject<UShieldRailPieceSet>(
			nullptr, TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/DA_ShieldRailPieceSet.DA_ShieldRailPieceSet")));
		TrackActor->ShowNetwork(Network);
	}

	static FAutoConsoleCommandWithWorldAndArgs GShowSampleBaseCommand(
		TEXT("RTS.ShieldRail.ShowSampleBase"),
		TEXT("Lays a sample Shield rail base: X Y [whole] [planned] [second] [clear]. 'whole' leaves out the cut, 'planned' shows the "
		     "preview, 'second' lays a second entry to the island, 'clear' leaves out the "
		     "rocks and sandbags."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ShowSampleBase));
}

#endif
