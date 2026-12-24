// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ForgeMeltActor.h"
#include "ForgeMeltDrawTool.h"
#include "ForgeMeltNetwork.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

/** Console commands that lay a sample base on its own hills, to look at the channels before the faction exists. */
namespace ForgeMeltSample
{
	// The base is laid from the tap along +X; these are distances from the tap.
	constexpr double BranchX = 4000.0;
	constexpr double EastEnd = 14200.0;
	constexpr double NorthEnd = 9500.0;
	constexpr double SouthEnd = -4500.0;
	constexpr double RoadY = 7500.0;
	constexpr double RoadStart = 500.0;
	constexpr double RoadEnd = 7500.0;

	constexpr double SnapDistance = 500.0;

	/** @brief A point of a profile: a place and the height there. */
	struct FProfilePoint
	{
		double Place = 0.0;
		double Height = 0.0;
	};

	double GetProfile(const TArray<FProfilePoint>& Points, const double Place)
	{
		if (Place <= Points[0].Place)
		{
			return Points[0].Height;
		}
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			if (Place <= Points[Index].Place)
			{
				return FMath::GetMappedRangeValueClamped(
					FVector2D(Points[Index - 1].Place, Points[Index].Place),
					FVector2D(Points[Index - 1].Height, Points[Index].Height), Place);
			}
		}
		return Points.Last().Height;
	}

	/** @return Height of the invented ground: a slope down from the tap, a dip, a hill, and low land in the north with a road. */
	double GetHillHeight(const FVector2D& Place)
	{
		static const TArray<FProfilePoint> AlongX = {
			{-3500.0, 0.0}, {-1250.0, 760.0}, {0.0, 760.0}, {4500.0, 610.0}, {6000.0, 0.0}, {7250.0, 0.0},
			{8500.0, 580.0}, {9500.0, 560.0}, {12500.0, 1500.0}, {14750.0, 1450.0}, {18000.0, 0.0}
		};
		// Shares of the height along X. All places are on the grid of the mesh, so that it shows the same ground.
		static const TArray<FProfilePoint> AlongY = {
			{-8500.0, 0.0}, {-5250.0, 0.6}, {-750.0, 1.0}, {750.0, 1.0}, {6000.0, 0.0}
		};
		return GetProfile(AlongX, Place.X) * GetProfile(AlongY, Place.Y);
	}

	double FindBaseHeight(const UWorld& World, const FVector2D& Origin)
	{
		constexpr double TraceReach = 20000.0;
		// Over small bumps of the real ground.
		constexpr double Raise = 20.0;
		FHitResult Hit;
		const bool bHasHit = World.LineTraceSingleByChannel(
			Hit, FVector(Origin, TraceReach), FVector(Origin, -TraceReach), COLLISION_TRACE_LANDSCAPE);
		return (bHasHit ? Hit.ImpactPoint.Z : 0.0) + Raise;
	}

	void ClearAll(UWorld& World)
	{
		TArray<AActor*> OldActors;
		for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
		{
			if (Iterator->ActorHasTag(ForgeMeltConsole::ActorTag))
			{
				OldActors.Add(*Iterator);
			}
		}
		for (AActor* Actor : OldActors)
		{
			World.DestroyActor(Actor);
		}
	}

	/** @brief The corners and triangles of the invented ground. */
	struct FHillMesh
	{
		TArray<FVector> Vertices;
		TArray<int32> Triangles;
		TArray<FVector> Normals;
		TArray<FVector2D> TextureCoordinates;
	};

	FHillMesh MakeHillMesh()
	{
		constexpr double CellSize = 250.0;
		constexpr double TextureSize = 1000.0;
		const FVector2D From(-3500.0, -8500.0);
		const FIntPoint Count(87, 77);
		FHillMesh Mesh;
		for (int32 Y = 0; Y < Count.Y; ++Y)
		{
			for (int32 X = 0; X < Count.X; ++X)
			{
				const FVector2D Place = From + FVector2D(X, Y) * CellSize;
				const double SlopeX = (GetHillHeight(Place + FVector2D(CellSize, 0.0)) -
					GetHillHeight(Place - FVector2D(CellSize, 0.0))) / (2.0 * CellSize);
				const double SlopeY = (GetHillHeight(Place + FVector2D(0.0, CellSize)) -
					GetHillHeight(Place - FVector2D(0.0, CellSize))) / (2.0 * CellSize);
				Mesh.Vertices.Add(FVector(Place, GetHillHeight(Place)));
				Mesh.Normals.Add(FVector(-SlopeX, -SlopeY, 1.0).GetSafeNormal());
				Mesh.TextureCoordinates.Add(Place / TextureSize);
			}
		}
		for (int32 Cell = 0; Cell < (Count.X - 1) * (Count.Y - 1); ++Cell)
		{
			const int32 First = Cell / (Count.X - 1) * Count.X + Cell % (Count.X - 1);
			const int32 Above = First + Count.X;
			Mesh.Triangles.Append({First, Above, First + 1, First + 1, Above, Above + 1});
		}
		return Mesh;
	}

	/** Shows the invented ground. It counts as ground for the mouse, so the draw tool works on it; the navmesh does not know it. */
	void ShowHills(UWorld& World, const FVector& Origin)
	{
		AActor* Hills = World.SpawnActor<AActor>(ForgeMeltConsole::MakeSpawnParameters());
		if (not IsValid(Hills))
		{
			return;
		}
		Hills->Tags.Add(ForgeMeltConsole::ActorTag);
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Hills);
		Hills->SetRootComponent(Mesh);
		Hills->AddInstanceComponent(Mesh);
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Mesh->SetCollisionObjectType(ECC_WorldStatic);
		Mesh->SetCollisionResponseToAllChannels(ECR_Block);
		Mesh->SetCollisionResponseToChannel(COLLISION_OBJ_BUILDING_PLACEMENT, ECR_Ignore);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->RegisterComponent();
		Hills->SetActorLocation(Origin);
		const FHillMesh HillMesh = MakeHillMesh();
		Mesh->CreateMeshSection(
			0, HillMesh.Vertices, HillMesh.Triangles, HillMesh.Normals, HillMesh.TextureCoordinates, TArray<FColor>(),
			TArray<FProcMeshTangent>(), true);
		Mesh->SetMaterial(0, LoadObject<UMaterialInterface>(
			nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")));
	}

	void ShowRoad(UWorld& World, const FVector& Origin)
	{
		constexpr double CubeSize = 100.0;
		const FVector Size(RoadEnd - RoadStart, 500.0, 10.0);
		AStaticMeshActor* Road = World.SpawnActor<AStaticMeshActor>(ForgeMeltConsole::MakeSpawnParameters());
		if (not IsValid(Road))
		{
			return;
		}
		Road->Tags.Add(ForgeMeltConsole::ActorTag);
		UStaticMeshComponent* Mesh = Road->GetStaticMeshComponent();
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Road->SetActorTransform(FTransform(
			FRotator::ZeroRotator, Origin + FVector((RoadStart + RoadEnd) * 0.5, RoadY, 0.0), Size / CubeSize));
	}

	FForgeMeltTerrain MakeTerrain(const FVector& Origin)
	{
		FForgeMeltTerrain Terrain;
		Terrain.GroundHeight = [Origin](const FVector2D& Point)
		{
			return Origin.Z + GetHillHeight(Point - FVector2D(Origin));
		};
		FForgeMeltRoad Road;
		Road.Points = {
			FVector2D(Origin) + FVector2D(RoadStart, RoadY), FVector2D(Origin) + FVector2D(RoadEnd, RoadY)
		};
		Terrain.Roads.Add(Road);
		return Terrain;
	}

	/**
	 * @brief Lays the tap, the line over the dip and up the hill, and two branches, as a player would draw them.
	 * @return The first reason why a line was refused.
	 */
	EForgeMeltRefusal LayBase(const FVector& Origin, FForgeMeltNetwork& OutNetwork)
	{
		const FForgeMeltTerrain Terrain = MakeTerrain(Origin);
		const FVector2D Tap(Origin);
		const double TapHeight = Terrain.GetGroundHeight(Tap);
		OutNetwork.SetTap(FVector(Tap, TapHeight + ForgeMeltKit::TapLift), 0.0, TapHeight);

		const FVector2D Branch = Tap + FVector2D(BranchX, 0.0);
		const TArray<TArray<FVector2D>> Lines = {
			{Tap, Tap + FVector2D(EastEnd, 0.0)},
			{Branch, Tap + FVector2D(BranchX, NorthEnd)},
			{Branch, Tap + FVector2D(BranchX, SouthEnd)}
		};
		EForgeMeltRefusal Refusal = EForgeMeltRefusal::None;
		for (const TArray<FVector2D>& Line : Lines)
		{
			const FForgeMeltPlan Plan =
				ForgeMeltPlanner::PlanLine(OutNetwork, Line, Terrain, EForgeMeltNodeKind::Mould, SnapDistance);
			if (Plan.GetIsAllowed())
			{
				OutNetwork = Plan.Network;
				// A line can only start on channels that are built.
				OutNetwork.SetAllBuilt();
				continue;
			}
			Refusal = Refusal == EForgeMeltRefusal::None ? Plan.Refusal : Refusal;
		}
		return Refusal;
	}

	TArray<int32> GetChannelIds(const FForgeMeltNetwork& Network)
	{
		TArray<int32> ChannelIds;
		for (const FForgeMeltChannel& Channel : Network.GetChannels())
		{
			ChannelIds.Add(Channel.Id);
		}
		return ChannelIds;
	}

	/** Destroys a section of the last channel, which is a branch, and a step of every stair. */
	void BreakSome(FForgeMeltNetwork& InOutNetwork)
	{
		for (const int32 ChannelId : GetChannelIds(InOutNetwork))
		{
			const FForgeMeltChannel& Channel = *InOutNetwork.FindChannel(ChannelId);
			const bool bIsStair = Channel.Kind == EForgeMeltChannelKind::Stair;
			if (bIsStair || ChannelId == InOutNetwork.GetChannels().Last().Id)
			{
				InOutNetwork.SetPartBroken(ChannelId, Channel.GetPartCount() / 2, true);
			}
		}
	}

	void LogSample(const FForgeMeltNetwork& Network, const EForgeMeltRefusal Refusal)
	{
		int32 StairCount = 0;
		int32 StepCount = 0;
		int32 LidCount = 0;
		for (const FForgeMeltChannel& Channel : Network.GetChannels())
		{
			const bool bIsStair = Channel.Kind == EForgeMeltChannelKind::Stair;
			StairCount += bIsStair ? 1 : 0;
			StepCount += bIsStair ? Channel.StepCount : 0;
			LidCount += Channel.LidCentres.Num();
		}
		UE_LOG(LogTemp, Display, TEXT("FORGE_MELT_SAMPLE channels=%d stairs=%d steps=%d lids=%d refusal=%s"),
		       Network.GetChannels().Num(), StairCount, StepCount, LidCount,
		       *StaticEnum<EForgeMeltRefusal>()->GetNameStringByValue(static_cast<int64>(Refusal)));
	}

	/** An editor that does not play ticks no actors; there the metal runs by this, for pictures. */
	void RunInEditor(AForgeMeltActor& MeltActor)
	{
		if (MeltActor.GetWorld()->IsGameWorld())
		{
			return;
		}
		const TWeakObjectPtr<AForgeMeltActor> WeakMeltActor(&MeltActor);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakMeltActor](const float DeltaSeconds)
		{
			if (not WeakMeltActor.IsValid())
			{
				return false;
			}
			if (WeakMeltActor->IsActorTickEnabled())
			{
				WeakMeltActor->Tick(DeltaSeconds);
			}
			return true;
		}));
	}

	void ShowSample(const TArray<FString>& Arguments, UWorld* World)
	{
		constexpr int32 PlaceArgumentCount = 2;
		if (not IsValid(World) || Arguments.Num() < PlaceArgumentCount)
		{
			UE_LOG(LogTemp, Warning, TEXT("Use: RTS.ForgeMelt.ShowSample X Y [planned] [broken] [full]"));
			return;
		}
		ClearAll(*World);
		const FVector2D Place(FCString::Atod(*Arguments[0]), FCString::Atod(*Arguments[1]));
		const FVector Origin(Place, FindBaseHeight(*World, Place));
		FForgeMeltNetwork Network;
		const EForgeMeltRefusal Refusal = LayBase(Origin, Network);
		LogSample(Network, Refusal);
		if (Arguments.Contains(TEXT("broken")))
		{
			BreakSome(Network);
		}
		if (Arguments.Contains(TEXT("planned")))
		{
			for (const int32 ChannelId : GetChannelIds(Network))
			{
				Network.SetChannelBuilt(ChannelId, false);
			}
		}
		ShowHills(*World, Origin);
		ShowRoad(*World, Origin);
		AForgeMeltActor* MeltActor = ForgeMeltConsole::SpawnMeltActor(*World);
		if (not IsValid(MeltActor))
		{
			return;
		}
		MeltActor->SetNetwork(Network);
		if (Arguments.Contains(TEXT("full")))
		{
			MeltActor->FillAll();
		}
		RunInEditor(*MeltActor);
	}

	void Clear(const TArray<FString>& Arguments, UWorld* World)
	{
		if (IsValid(World))
		{
			ClearAll(*World);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs ShowSampleCommand(
		TEXT("RTS.ForgeMelt.ShowSample"),
		TEXT("Lay a sample of the melt channels on its own hills: X Y [planned] [broken] [full]."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ShowSample));

	FAutoConsoleCommandWithWorldAndArgs ClearCommand(
		TEXT("RTS.ForgeMelt.Clear"),
		TEXT("Remove the melt channels, the sample and the draw tool that the console commands made."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Clear));
}

#endif
